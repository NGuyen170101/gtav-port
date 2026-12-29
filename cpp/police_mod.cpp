#include <android/log.h>
#include <dlfcn.h>
#include <jni.h>
#include <pthread.h>
#include <unistd.h>

#include <atomic>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <queue>
#include <string>

#include "And64InlineHook.hpp"
#include "natives.h"

#define LOG_TAG "PoliceMod"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, LOG_TAG, __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, LOG_TAG, __VA_ARGS__)

static constexpr const char* kLogFilePath =
    "/sdcard/Android/data/com.thegwchr.fuzzy/files/police_mod.log";
static constexpr const char* kShvNativesPath =
    "/sdcard/Android/data/com.thegwchr.fuzzy/files/userdata/shv_natives.txt";

// Exact exported mangled symbols verified in libgtav.so (v1.73)
static constexpr const char* kSymNativeInsert =
    "_ZN4rage14scrCommandHashIPFvRNS_9scrThread4InfoEEE6InsertEmS5_";
static constexpr const char* kSymScrThreadWait =
    "_ZN4rage9scrThread4WaitERNS0_4InfoE";

// Commands from PoliceHud.java
enum PoliceCmd : int {
    CMD_TOGGLE_DUTY      = 1,
    CMD_DISPATCH_CALLOUT = 2,
    CMD_TRAFFIC_STOP     = 3,
    CMD_ARREST_CUFF      = 4,
    CMD_ESCORT_VEHICLE   = 5,
    CMD_CALL_BACKUP      = 6,
    CMD_CLEAR_CALLOUT    = 7
};

static void FileLog(const char* fmt, ...) {
    FILE* f = std::fopen(kLogFilePath, "a");
    if (!f) return;
    va_list ap;
    va_start(ap, fmt);
    std::vfprintf(f, fmt, ap);
    std::fprintf(f, "\n");
    va_end(ap);
    std::fclose(f);
}

// ---- Police Mode State ----
struct PoliceState {
    bool onDuty = false;
    bool hooksInstalled = false;
    bool libFound = false;
    bool insertHooked = false;
    bool waitHooked = false;
    int  arrestCount = 0;

    // Pending model streaming (non-blocking across script ticks)
    uint32_t pendingDutyModel = 0;
    uint32_t pendingCarModel = 0;
    bool     waitingCalloutSpawn = false;
    bool     calloutIsPursuit = true;
    uint32_t pendingSuspectModel = 0;
    uint32_t pendingSuspectVehModel = 0;
    bool     waitingBackupSpawn = false;

    // Active entities
    int patrolCar = 0;
    int suspectPed = 0;
    int suspectVeh = 0;
    int suspectBlip = 0;
    bool suspectCuffed = false;
    bool suspectInPatrolCar = false;
    int backupVeh = 0;
    int backupCop1 = 0;
    int backupCop2 = 0;

    uint32_t tickCounter = 0;
};

static PoliceState gState;
static std::mutex gCmdMutex;
static std::queue<int> gCmdQueue;

static float Dist3D(const rage::Vector3& a, const rage::Vector3& b) {
    float dx = a.x - b.x;
    float dy = a.y - b.y;
    float dz = a.z - b.z;
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}

static void CleanupCallout(bool notify) {
    if (gState.suspectBlip != 0) {
        N::REMOVE_BLIP(&gState.suspectBlip);
        gState.suspectBlip = 0;
    }
    gState.suspectPed = 0;
    gState.suspectVeh = 0;
    gState.suspectCuffed = false;
    gState.suspectInPatrolCar = false;
    gState.waitingCalloutSpawn = false;
    if (notify) {
        N::SHOW_NOTIFICATION("~b~[LSPD]~s~ Da ket thuc su co hien tai.");
    }
}

static void HandleCommand(int cmd) {
    int player = N::PLAYER_ID();
    int ped = N::PLAYER_PED_ID();

    switch (cmd) {
        case CMD_TOGGLE_DUTY: {
            gState.onDuty = !gState.onDuty;
            if (gState.onDuty) {
                gState.pendingDutyModel = Joaat("s_m_y_cop_01");
                gState.pendingCarModel = Joaat("police3");
                N::REQUEST_MODEL(gState.pendingDutyModel);
                N::REQUEST_MODEL(gState.pendingCarModel);
                N::SET_MAX_WANTED_LEVEL(0);
                N::CLEAR_PLAYER_WANTED_LEVEL(player);
                N::SET_POLICE_IGNORE_PLAYER(player, 1);
                N::SHOW_NOTIFICATION("~b~[LSPD]~s~ Dang vao ca truc... (Dang tai dong phuc & xe)");
                FileLog("Duty ON requested. Natives count=%zu shvLoaded=%d",
                        NativeRegistry::Instance().Count(),
                        NativeRegistry::Instance().ShvLoaded() ? 1 : 0);
            } else {
                CleanupCallout(false);
                N::SET_MAX_WANTED_LEVEL(5);
                N::SET_POLICE_IGNORE_PLAYER(player, 0);
                N::SHOW_NOTIFICATION("~y~[LSPD]~s~ Da ket thuc ca truc.");
            }
            break;
        }

        case CMD_DISPATCH_CALLOUT: {
            if (!gState.onDuty) {
                N::SHOW_NOTIFICATION("~r~[LSPD]~s~ Hay bat Vao Ca Truc truoc!");
                break;
            }
            CleanupCallout(false);
            gState.calloutIsPursuit = (std::rand() % 2 == 0);
            gState.pendingSuspectModel = Joaat("g_m_y_mexgoon_01");
            gState.pendingSuspectVehModel = Joaat("sultan");
            N::REQUEST_MODEL(gState.pendingSuspectModel);
            if (gState.calloutIsPursuit) {
                N::REQUEST_MODEL(gState.pendingSuspectVehModel);
            }
            gState.waitingCalloutSpawn = true;
            N::SHOW_NOTIFICATION("~b~[DISPATCH]~s~ Dang nhan tin bao su co...");
            break;
        }

        case CMD_TRAFFIC_STOP: {
            if (!gState.onDuty) break;
            if (gState.suspectVeh != 0 && N::DOES_ENTITY_EXIST(gState.suspectVeh)) {
                auto pPos = N::GET_ENTITY_COORDS(ped);
                auto vPos = N::GET_ENTITY_COORDS(gState.suspectVeh);
                if (Dist3D(pPos, vPos) <= 35.0f) {
                    N::SET_VEHICLE_FORWARD_SPEED(gState.suspectVeh, 0.0f);
                    N::SET_VEHICLE_ENGINE_ON(gState.suspectVeh, 0, 1, 1);
                    if (gState.suspectPed != 0 && N::DOES_ENTITY_EXIST(gState.suspectPed)) {
                        N::CLEAR_PED_TASKS_IMMEDIATELY(gState.suspectPed);
                        N::TASK_HANDS_UP(gState.suspectPed, 30000, ped);
                    }
                    N::SHOW_NOTIFICATION("~b~[LSPD]~s~ Da yeu cau xe nghi pham dung lai!");
                } else {
                    N::SHOW_NOTIFICATION("~y~[LSPD]~s~ Lai gan xe nghi pham (< 35m) de chan xe.");
                }
            } else {
                N::SHOW_NOTIFICATION("~y~[LSPD]~s~ Chua co xe nghi pham trong su co.");
            }
            break;
        }

        case CMD_ARREST_CUFF: {
            if (!gState.onDuty) break;
            if (gState.suspectPed == 0 || !N::DOES_ENTITY_EXIST(gState.suspectPed)) {
                N::SHOW_NOTIFICATION("~y~[LSPD]~s~ Chua co nghi pham de bat giu.");
                break;
            }
            if (N::IS_ENTITY_DEAD(gState.suspectPed)) {
                N::SHOW_NOTIFICATION("~r~[LSPD]~s~ Nghi pham da tu vong. Ket thuc vu an.");
                CleanupCallout(false);
                break;
            }
            auto pPos = N::GET_ENTITY_COORDS(ped);
            auto sPos = N::GET_ENTITY_COORDS(gState.suspectPed);
            if (Dist3D(pPos, sPos) > 10.0f) {
                N::SHOW_NOTIFICATION("~y~[LSPD]~s~ Lai gan nghi pham (< 10m) de cong tay.");
                break;
            }
            N::REMOVE_ALL_PED_WEAPONS(gState.suspectPed);
            N::CLEAR_PED_TASKS_IMMEDIATELY(gState.suspectPed);
            N::TASK_HANDS_UP(gState.suspectPed, 60000, ped);
            N::SET_ENABLE_HANDCUFFS(gState.suspectPed, 1);
            gState.suspectCuffed = true;
            N::SHOW_NOTIFICATION("~g~[LSPD]~s~ Da cong tay nghi pham! Bam 'Dua Len Xe' de ap giai.");
            break;
        }

        case CMD_ESCORT_VEHICLE: {
            if (!gState.onDuty || !gState.suspectCuffed ||
                gState.suspectPed == 0 || !N::DOES_ENTITY_EXIST(gState.suspectPed)) {
                N::SHOW_NOTIFICATION("~y~[LSPD]~s~ Hay cong tay nghi pham truoc.");
                break;
            }
            int targetVeh = N::GET_VEHICLE_PED_IS_IN(ped, 1); // last vehicle
            if (targetVeh == 0) targetVeh = gState.patrolCar;
            if (targetVeh == 0 || !N::DOES_ENTITY_EXIST(targetVeh)) {
                N::SHOW_NOTIFICATION("~r~[LSPD]~s~ Khong tim thay xe tuan tra gan day.");
                break;
            }
            N::TASK_ENTER_VEHICLE(gState.suspectPed, targetVeh, 15000, 1, 1.5f, 1);
            gState.suspectInPatrolCar = true;
            N::SHOW_NOTIFICATION("~b~[LSPD]~s~ Dang dua nghi pham len ghe sau. Lai ve don Mission Row LSPD!");
            break;
        }

        case CMD_CALL_BACKUP: {
            if (!gState.onDuty) break;
            N::REQUEST_MODEL(Joaat("police"));
            N::REQUEST_MODEL(Joaat("s_m_y_cop_01"));
            gState.waitingBackupSpawn = true;
            N::SHOW_NOTIFICATION("~b~[DISPATCH]~s~ Dang dieu dong xe chi vien LSPD...");
            break;
        }

        case CMD_CLEAR_CALLOUT: {
            CleanupCallout(true);
            break;
        }
    }
}

static void OnPoliceTick() {
    gState.tickCounter++;

    // Try loading shv_natives.txt once after engine boots
    if (!NativeRegistry::Instance().ShvLoaded() && (gState.tickCounter % 120 == 0)) {
        NativeRegistry::Instance().LoadShvNativesFile(kShvNativesPath);
    }

    // Drain queued UI commands on the safe Script Thread
    {
        std::lock_guard<std::mutex> lock(gCmdMutex);
        while (!gCmdQueue.empty()) {
            int cmd = gCmdQueue.front();
            gCmdQueue.pop();
            HandleCommand(cmd);
        }
    }

    int player = N::PLAYER_ID();
    int ped = N::PLAYER_PED_ID();

    // Keep Never Wanted active while on duty
    if (gState.onDuty && (gState.tickCounter % 30 == 0)) {
        N::CLEAR_PLAYER_WANTED_LEVEL(player);
    }

    // Complete pending On-Duty model & patrol car spawn
    if (gState.pendingDutyModel != 0 && N::HAS_MODEL_LOADED(gState.pendingDutyModel)) {
        N::SET_PLAYER_MODEL(player, gState.pendingDutyModel);
        N::SET_MODEL_AS_NO_LONGER_NEEDED(gState.pendingDutyModel);
        gState.pendingDutyModel = 0;

        ped = N::PLAYER_PED_ID();
        N::SET_PED_AS_COP(ped, 1);
        N::SET_PED_ARMOUR(ped, 100);
        N::GIVE_WEAPON_TO_PED(ped, Joaat("WEAPON_NIGHTSTICK"), 1, 0, 0);
        N::GIVE_WEAPON_TO_PED(ped, Joaat("WEAPON_STUNGUN"), 1, 0, 0);
        N::GIVE_WEAPON_TO_PED(ped, Joaat("WEAPON_COMBATPISTOL"), 120, 0, 1);
        N::GIVE_WEAPON_TO_PED(ped, Joaat("WEAPON_PUMPSHOTGUN"), 32, 0, 0);
    }

    if (gState.pendingCarModel != 0 && N::HAS_MODEL_LOADED(gState.pendingCarModel)) {
        auto pos = N::GET_ENTITY_COORDS(ped);
        float h = N::GET_ENTITY_HEADING(ped);
        float rad = h * 3.14159265f / 180.0f;
        float sx = pos.x - std::sin(rad) * 5.0f;
        float sy = pos.y + std::cos(rad) * 5.0f;
        gState.patrolCar = N::CREATE_VEHICLE(gState.pendingCarModel, sx, sy, pos.z + 0.5f, h);
        N::SET_MODEL_AS_NO_LONGER_NEEDED(gState.pendingCarModel);
        gState.pendingCarModel = 0;
        N::SHOW_NOTIFICATION("~g~[LSPD]~s~ Da vao ca truc! Xe tuan tra san sang.");
    }

    // Complete pending Callout spawn
    if (gState.waitingCalloutSpawn) {
        bool pedReady = N::HAS_MODEL_LOADED(gState.pendingSuspectModel) != 0;
        bool vehReady = !gState.calloutIsPursuit || (N::HAS_MODEL_LOADED(gState.pendingSuspectVehModel) != 0);
        if (pedReady && vehReady) {
            auto pPos = N::GET_ENTITY_COORDS(ped);
            float angle = (std::rand() % 360) * 3.14159265f / 180.0f;
            float dist = 140.0f + (std::rand() % 120);
            rage::Vector3 nodePos(pPos.x + std::cos(angle) * dist,
                                  pPos.y + std::sin(angle) * dist,
                                  pPos.z);
            rage::Vector3 roadPos;
            if (N::GET_CLOSEST_VEHICLE_NODE(nodePos.x, nodePos.y, nodePos.z, &roadPos)) {
                nodePos = roadPos;
            }

            if (gState.calloutIsPursuit) {
                gState.suspectVeh = N::CREATE_VEHICLE(gState.pendingSuspectVehModel,
                                                      nodePos.x, nodePos.y, nodePos.z + 0.5f, 0.0f);
                gState.suspectPed = N::CREATE_PED(26, gState.pendingSuspectModel,
                                                  nodePos.x + 2.0f, nodePos.y, nodePos.z + 0.5f, 0.0f);
                N::TASK_WARP_PED_INTO_VEHICLE(gState.suspectPed, gState.suspectVeh, -1);
                N::TASK_VEHICLE_DRIVE_WANDER(gState.suspectPed, gState.suspectVeh, 32.0f, 786468);
                N::SHOW_NOTIFICATION("~r~[CALLOUT]~s~ Xe bo chay! Theo diem do tren ban do.");
            } else {
                gState.suspectPed = N::CREATE_PED(26, gState.pendingSuspectModel,
                                                  nodePos.x, nodePos.y, nodePos.z + 0.5f, 0.0f);
                N::GIVE_WEAPON_TO_PED(gState.suspectPed, Joaat("WEAPON_PISTOL"), 60, 0, 1);
                N::TASK_COMBAT_PED(gState.suspectPed, ped);
                N::SHOW_NOTIFICATION("~r~[CALLOUT]~s~ Doi tuong co vu khi! Can than tiep can.");
            }

            gState.suspectBlip = N::ADD_BLIP_FOR_ENTITY(gState.suspectPed);
            N::SET_BLIP_COLOUR(gState.suspectBlip, 1); // Red
            N::SET_BLIP_ROUTE(gState.suspectBlip, 1);

            N::SET_MODEL_AS_NO_LONGER_NEEDED(gState.pendingSuspectModel);
            if (gState.calloutIsPursuit) {
                N::SET_MODEL_AS_NO_LONGER_NEEDED(gState.pendingSuspectVehModel);
            }
            gState.waitingCalloutSpawn = false;
        }
    }

    // Complete pending Backup spawn
    if (gState.waitingBackupSpawn) {
        uint32_t vehM = Joaat("police");
        uint32_t copM = Joaat("s_m_y_cop_01");
        if (N::HAS_MODEL_LOADED(vehM) && N::HAS_MODEL_LOADED(copM)) {
            auto pPos = N::GET_ENTITY_COORDS(ped);
            rage::Vector3 spawnPos(pPos.x + 25.0f, pPos.y + 25.0f, pPos.z);
            rage::Vector3 roadPos;
            if (N::GET_CLOSEST_VEHICLE_NODE(spawnPos.x, spawnPos.y, spawnPos.z, &roadPos)) {
                spawnPos = roadPos;
            }
            gState.backupVeh = N::CREATE_VEHICLE(vehM, spawnPos.x, spawnPos.y, spawnPos.z + 0.5f, 0.0f);
            N::SET_VEHICLE_SIREN(gState.backupVeh, 1);
            gState.backupCop1 = N::CREATE_PED(6, copM, spawnPos.x + 1.5f, spawnPos.y, spawnPos.z + 0.5f, 0.0f);
            gState.backupCop2 = N::CREATE_PED(6, copM, spawnPos.x - 1.5f, spawnPos.y, spawnPos.z + 0.5f, 0.0f);
            N::SET_PED_AS_COP(gState.backupCop1, 1);
            N::SET_PED_AS_COP(gState.backupCop2, 1);
            N::GIVE_WEAPON_TO_PED(gState.backupCop1, Joaat("WEAPON_COMBATPISTOL"), 90, 0, 1);
            N::GIVE_WEAPON_TO_PED(gState.backupCop2, Joaat("WEAPON_CARBINERIFLE"), 90, 0, 1);
            if (gState.suspectPed != 0 && N::DOES_ENTITY_EXIST(gState.suspectPed)) {
                N::TASK_COMBAT_PED(gState.backupCop1, gState.suspectPed);
                N::TASK_COMBAT_PED(gState.backupCop2, gState.suspectPed);
            }
            N::SET_MODEL_AS_NO_LONGER_NEEDED(vehM);
            N::SET_MODEL_AS_NO_LONGER_NEEDED(copM);
            gState.waitingBackupSpawn = false;
            N::SHOW_NOTIFICATION("~b~[LSPD]~s~ Chi vien da toi hien truong!");
        }
    }

    // Check drop-off at Mission Row LSPD (441.0, -981.0, 30.6)
    if (gState.suspectInPatrolCar && gState.suspectPed != 0 && (gState.tickCounter % 20 == 0)) {
        auto pPos = N::GET_ENTITY_COORDS(ped);
        rage::Vector3 station(441.0f, -981.0f, 30.6f);
        if (Dist3D(pPos, station) < 25.0f) {
            int s = gState.suspectPed;
            N::DELETE_PED(&s);
            gState.arrestCount++;
            CleanupCallout(false);
            char msg[128];
            std::snprintf(msg, sizeof(msg),
                          "~g~[LSPD]~s~ Da ban giao nghi pham tai don! Tong vu bat: %d",
                          gState.arrestCount);
            N::SHOW_NOTIFICATION(msg);
        }
    }
}

// ---- Hook trampolines ----
using InsertFn = void (*)(void* self, uint64_t hash, rage::NativeHandler handler);
using WaitFn   = void (*)(rage::scrThreadInfo& info);

static InsertFn gOrigInsert = nullptr;
static WaitFn   gOrigWait   = nullptr;
static std::atomic<bool> gInPoliceTick{false};

static void HookedInsert(void* self, uint64_t hash, rage::NativeHandler handler) {
    if (handler) {
        NativeRegistry::Instance().Register(hash, handler);
    }
    if (gOrigInsert) {
        gOrigInsert(self, hash, handler);
    }
}

static void HookedWait(rage::scrThreadInfo& info) {
    if (gOrigWait) {
        gOrigWait(info);
    }
    // Re-entrancy guard: run Police tick once per frame window
    bool expected = false;
    if (gInPoliceTick.compare_exchange_strong(expected, true)) {
        OnPoliceTick();
        gInPoliceTick.store(false);
    }
}

static void* HookWatcherThread(void*) {
    FileLog("PoliceMod watcher started (pid=%d)", getpid());
    void* handle = nullptr;
    for (int i = 0; i < 60000; ++i) { // wait up to 60s for libgtav.so
        handle = dlopen("libgtav.so", RTLD_NOLOAD);
        if (handle) break;
        usleep(1000);
    }
    if (!handle) {
        FileLog("ERROR: timeout waiting for libgtav.so");
        return nullptr;
    }

    gState.libFound = true;
    void* symInsert = dlsym(handle, kSymNativeInsert);
    void* symWait   = dlsym(handle, kSymScrThreadWait);
    FileLog("libgtav.so loaded. symInsert=%p symWait=%p", symInsert, symWait);

    if (symInsert) {
        A64HookFunction(symInsert, reinterpret_cast<void*>(HookedInsert),
                        reinterpret_cast<void**>(&gOrigInsert));
        gState.insertHooked = true;
        FileLog("Hooked Insert OK (orig=%p)", reinterpret_cast<void*>(gOrigInsert));
    }
    if (symWait) {
        A64HookFunction(symWait, reinterpret_cast<void*>(HookedWait),
                        reinterpret_cast<void**>(&gOrigWait));
        gState.waitHooked = true;
        FileLog("Hooked Wait OK (orig=%p)", reinterpret_cast<void*>(gOrigWait));
    }

    gState.hooksInstalled = (symWait != nullptr);
    return nullptr;
}

__attribute__((constructor))
static void PoliceModInit() {
    pthread_t tid;
    pthread_create(&tid, nullptr, HookWatcherThread, nullptr);
    pthread_detach(tid);
}

// ---- JNI exports called from PoliceBridge.java ----
extern "C" JNIEXPORT void JNICALL
Java_com_thegwchr_fuzzy_police_PoliceBridge_nativeCommand(JNIEnv*, jclass, jint cmd) {
    std::lock_guard<std::mutex> lock(gCmdMutex);
    gCmdQueue.push(static_cast<int>(cmd));
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_thegwchr_fuzzy_police_PoliceBridge_nativeGetStatus(JNIEnv* env, jclass) {
    char buf[160];
    std::snprintf(buf, sizeof(buf), "Duty:%s | N:%zu | T:%u | L:%d I:%d W:%d", gState.onDuty ? "ON" : "OFF", NativeRegistry::Instance().Count(), gState.tickCounter, gState.libFound ? 1 : 0, gState.insertHooked ? 1 : 0, gState.waitHooked ? 1 : 0);
    return env->NewStringUTF(buf);
}
