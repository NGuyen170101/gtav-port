#include <dlfcn.h>
#include <elf.h>
#include <jni.h>
#include <link.h>
#include <pthread.h>
#include <unistd.h>

#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <queue>
#include <string>
#include <vector>

#include "And64InlineHook.hpp"
#include "natives.h"

static constexpr const char* kSymScrThreadWait   = "_ZN4rage9scrThread4WaitERNS0_4InfoE";
static constexpr const char* kSymScrThreadUpdate = "_ZN4rage9scrThread6UpdateEi";

enum PoliceCmd : int {
    CMD_TOGGLE_DUTY      = 1,
    CMD_DISPATCH_CALLOUT = 2,
    CMD_TRAFFIC_STOP     = 3,
    CMD_ARREST_CUFF      = 4,
    CMD_ESCORT_VEHICLE   = 5,
    CMD_CALL_BACKUP      = 6,
    CMD_CLEAR_OR_TICKET  = 7,
    CMD_TOGGLE_AUTO      = 8,
    CMD_RADAR_ALPR       = 9,
    CMD_ID_FRISK         = 10,
    CMD_TRANSPORT        = 11,
    CMD_SPIKE_STRIP      = 12,
    CMD_CALL_SWAT        = 13,
    CMD_CYCLE_CAR        = 14,
    CMD_CYCLE_UNIFORM    = 15
};

static const char* kPatrolCars[] = { "police3", "policeb", "fbi", "riot", "sheriff2" };
static const char* kUniforms[]   = { "s_m_y_cop_01", "s_m_y_hwaycop_01", "s_m_y_sheriff_01", "s_m_y_swat_01" };
static const char* kUniformLabels[] = { "LSPD", "HIGHWAY", "SHERIFF", "SWAT" };

struct Station { const char* name; float x, y, z; };
static const Station kStations[] = {
    { "Mission Row LSPD", 441.0f,  -981.0f, 30.6f },
    { "Vinewood LSPD",    638.0f,     1.7f, 82.7f },
    { "Vespucci LSPD",  -1108.0f,  -845.0f, 19.3f },
    { "Sandy Sheriff",   1853.0f,  3686.0f, 34.2f }
};

struct PoliceState {
    bool onDuty = false;
    bool autoDispatch = true;
    bool libFound = false;
    bool coreMatched = false;
    bool waitHooked = false;
    int  arrestCount = 0;
    int  ticketsCount = 0;
    int  carIdx = 0;
    int  uniformIdx = 0;

    uint32_t pendingDutyModel = 0;
    uint32_t pendingCarModel = 0;
    bool     waitingCalloutSpawn = false;
    int      calloutType = 0; // 0:Pursuit 1:Armed 2:Gang2 3:DUI 4:FootPursuit 5:StolenSuper
    uint32_t pendingSuspectModel = 0;
    uint32_t pendingSuspectVehModel = 0;
    bool     waitingBackupSpawn = false;
    bool     waitingSwatSpawn = false;
    bool     waitingSpikeSpawn = false;
    bool     waitingTransport = false;
    uint32_t transportFinishTick = 0;

    int patrolCar = 0;
    int suspectPed = 0;
    int suspectPed2 = 0;
    int suspectVeh = 0;
    int suspectBlip = 0;
    int stationBlip = 0;
    int targetStationIdx = 0;
    int spikeObj = 0;
    rage::Vector3 spikePos{};
    bool spikePopped = false;

    bool isTrafficStop = false;
    bool suspectCuffed = false;
    bool suspectInPatrolCar = false;
    int  suspectRecord = 0; // 0:Clean 1:Expired 2:Warrant 3:Narcotics/Weapon

    uint32_t tickCounter = 0;
    uint32_t nextAutoCalloutTick = 0;
    std::string lastMsg = "San sang. Bam ON/OFF DUTY.";
};

static PoliceState gState;
static std::mutex gCmdMutex;
static std::mutex gMsgMutex;
static std::queue<int> gCmdQueue;

static void SetMsg(const std::string& m, const char* gameNotif = nullptr) {
    {
        std::lock_guard<std::mutex> lk(gMsgMutex);
        gState.lastMsg = m;
    }
    if (gameNotif) N::SHOW_NOTIFICATION(gameNotif);
}

static float Dist3D(const rage::Vector3& a, const rage::Vector3& b) {
    float dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z;
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}

static int FindNearestStation(const rage::Vector3& p) {
    int best = 0;
    float bestD = 1e9f;
    for (int i = 0; i < 4; ++i) {
        float d = Dist3D(p, rage::Vector3(kStations[i].x, kStations[i].y, kStations[i].z));
        if (d < bestD) { bestD = d; best = i; }
    }
    return best;
}

static void CleanupCallout(bool notify) {
    if (gState.suspectBlip != 0) { N::REMOVE_BLIP(&gState.suspectBlip); gState.suspectBlip = 0; }
    if (gState.stationBlip != 0) { N::REMOVE_BLIP(&gState.stationBlip); gState.stationBlip = 0; }
    gState.suspectPed = 0;
    gState.suspectPed2 = 0;
    gState.suspectVeh = 0;
    gState.isTrafficStop = false;
    gState.suspectCuffed = false;
    gState.suspectInPatrolCar = false;
    gState.waitingCalloutSpawn = false;
    gState.waitingTransport = false;
    gState.nextAutoCalloutTick = gState.tickCounter + 3600;
    if (notify) {
        SetMsg("Da dong vu an / phat tien xong.", "~b~[LSPD]~s~ Da dong su co hien tai.");
    }
}

static void StartNewCallout() {
    CleanupCallout(false);
    gState.calloutType = std::rand() % 6;
    gState.pendingSuspectModel = (gState.calloutType == 2) ? Joaat("g_m_y_ballaorig_01") : Joaat("g_m_y_mexgoon_01");
    if (gState.calloutType == 0) gState.pendingSuspectVehModel = Joaat("sultan");
    else if (gState.calloutType == 2) gState.pendingSuspectVehModel = Joaat("kuruma");
    else if (gState.calloutType == 3) gState.pendingSuspectVehModel = Joaat("asea");
    else if (gState.calloutType == 5) gState.pendingSuspectVehModel = Joaat("zentorno");
    else gState.pendingSuspectVehModel = 0;

    N::REQUEST_MODEL(gState.pendingSuspectModel);
    if (gState.pendingSuspectVehModel != 0) N::REQUEST_MODEL(gState.pendingSuspectVehModel);
    gState.waitingCalloutSpawn = true;
    N::PLAY_SOUND_FRONTEND("5_SEC_WARNING", "HUD_MINI_GAME_SOUNDSET");
    SetMsg("Tong dai dang phat su co moi...", "~b~[DISPATCH]~s~ Dang nhan tin bao su co moi...");
}

static int FindTargetVehicleAhead(int ped) {
    int myVeh = N::GET_VEHICLE_PED_IS_IN(ped, 0);
    auto pos = N::GET_ENTITY_COORDS(ped);
    float h = N::GET_ENTITY_HEADING(ped);
    float rad = h * 3.14159265f / 180.0f;
    float ax = pos.x - std::sin(rad) * 10.0f;
    float ay = pos.y + std::cos(rad) * 10.0f;
    int v = N::GET_CLOSEST_VEHICLE(ax, ay, pos.z, 22.0f);
    if (v != 0 && v != myVeh && v != gState.patrolCar) return v;
    v = N::GET_CLOSEST_VEHICLE(pos.x, pos.y, pos.z, 28.0f);
    if (v != 0 && v != myVeh && v != gState.patrolCar) return v;
    return 0;
}

static void HandleCommand(int cmd) {
    int player = N::PLAYER_ID();
    int ped = N::PLAYER_PED_ID();

    switch (cmd) {
        case CMD_TOGGLE_DUTY: {
            gState.onDuty = !gState.onDuty;
            if (gState.onDuty) {
                gState.pendingDutyModel = Joaat(kUniforms[gState.uniformIdx]);
                gState.pendingCarModel = Joaat(kPatrolCars[gState.carIdx]);
                N::REQUEST_MODEL(gState.pendingDutyModel);
                N::REQUEST_MODEL(gState.pendingCarModel);
                N::SET_MAX_WANTED_LEVEL(0);
                N::CLEAR_PLAYER_WANTED_LEVEL(player);
                N::SET_POLICE_IGNORE_PLAYER(player, 1);
                gState.nextAutoCalloutTick = gState.tickCounter + 2400;
                SetMsg("Dang vao ca truc LSPD...", "~b~[LSPD]~s~ Dang vao ca truc & goi xe tuan tra...");
            } else {
                CleanupCallout(false);
                N::SET_MAX_WANTED_LEVEL(5);
                N::SET_POLICE_IGNORE_PLAYER(player, 0);
                SetMsg("Da ket thuc ca truc.", "~y~[LSPD]~s~ Da ket thuc ca truc.");
            }
            break;
        }
        case CMD_TOGGLE_AUTO: {
            gState.autoDispatch = !gState.autoDispatch;
            gState.nextAutoCalloutTick = gState.tickCounter + 2400;
            SetMsg(gState.autoDispatch ? "Auto Dispatch: BAT (tu bao vu moi)" : "Auto Dispatch: TAT (bam CALLOUT thu cong)");
            break;
        }
        case CMD_DISPATCH_CALLOUT: {
            if (!gState.onDuty) { SetMsg("Hay bat ON/OFF DUTY truoc!"); break; }
            StartNewCallout();
            break;
        }
        case CMD_RADAR_ALPR: {
            int v = FindTargetVehicleAhead(ped);
            if (v == 0 || !N::DOES_ENTITY_EXIST(v)) {
                SetMsg("ALPR: Khong co xe nao trong tam 25m.");
                break;
            }
            const char* plate = N::GET_VEHICLE_NUMBER_PLATE_TEXT(v);
            if (!plate || !plate[0]) plate = "N/A";
            int kmh = static_cast<int>(N::GET_ENTITY_SPEED(v) * 3.6f);
            bool speeder = (kmh >= 85);
            char buf[160];
            std::snprintf(buf, sizeof(buf), "ALPR [%s] %d km/h%s",
                          plate, kmh, speeder ? " - VUOT TOC DO!" : " - Binh thuong");
            char nbuf[180];
            std::snprintf(nbuf, sizeof(nbuf), "~b~[RADAR]~s~ Bien so ~y~%s~s~ | %d km/h %s",
                          plate, kmh, speeder ? "~r~(VI PHAM TOC DO)" : "~g~(OK)");
            SetMsg(buf, nbuf);
            break;
        }
        case CMD_TRAFFIC_STOP: {
            if (!gState.onDuty) { SetMsg("Hay bat ON/OFF DUTY truoc!"); break; }
            int targetVeh = 0;
            if (gState.suspectVeh != 0 && N::DOES_ENTITY_EXIST(gState.suspectVeh)) {
                auto pPos = N::GET_ENTITY_COORDS(ped);
                auto vPos = N::GET_ENTITY_COORDS(gState.suspectVeh);
                if (Dist3D(pPos, vPos) <= 40.0f) targetVeh = gState.suspectVeh;
            }
            if (targetVeh == 0) {
                targetVeh = FindTargetVehicleAhead(ped);
                if (targetVeh != 0) {
                    int drv = N::GET_PED_IN_VEHICLE_SEAT(targetVeh, -1);
                    if (drv != 0 && N::DOES_ENTITY_EXIST(drv)) {
                        CleanupCallout(false);
                        gState.suspectVeh = targetVeh;
                        gState.suspectPed = drv;
                        gState.isTrafficStop = true;
                        gState.suspectRecord = std::rand() % 4;
                        N::SET_ENTITY_AS_MISSION_ENTITY(targetVeh, 1, 1);
                        N::SET_ENTITY_AS_MISSION_ENTITY(drv, 1, 1);
                        gState.suspectBlip = N::ADD_BLIP_FOR_ENTITY(drv);
                        N::SET_BLIP_COLOUR(gState.suspectBlip, 3);
                    }
                }
            }
            if (targetVeh != 0) {
                N::SET_VEHICLE_FORWARD_SPEED(targetVeh, 0.0f);
                N::SET_VEHICLE_ENGINE_ON(targetVeh, 0, 1, 1);
                if (gState.suspectPed != 0 && N::DOES_ENTITY_EXIST(gState.suspectPed)) {
                    N::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(gState.suspectPed, 1);
                    N::CLEAR_PED_TASKS_IMMEDIATELY(gState.suspectPed);
                    if (!gState.isTrafficStop) {
                        N::TASK_LEAVE_VEHICLE(gState.suspectPed, targetVeh, 0);
                        N::TASK_HANDS_UP(gState.suspectPed, 45000, ped);
                    }
                }
                const char* plate = N::GET_VEHICLE_NUMBER_PLATE_TEXT(targetVeh);
                if (!plate || !plate[0]) plate = "N/A";
                char msg[128];
                std::snprintf(msg, sizeof(msg), "Da chan xe [%s]. Bam ID/FRISK hoac ARREST.", plate);
                SetMsg(msg, "~b~[TRAFFIC STOP]~s~ Xe da dung! Lai gan bam ID/FRISK hoac ARREST.");
            } else {
                SetMsg("Khong tim thay xe nao gan (< 30m) de chan.");
            }
            break;
        }
        case CMD_ID_FRISK: {
            if (!gState.onDuty || gState.suspectPed == 0 || !N::DOES_ENTITY_EXIST(gState.suspectPed)) {
                SetMsg("Chua co doi tuong nao de kiem tra ID/kham nguoi.");
                break;
            }
            int r = gState.isTrafficStop ? gState.suspectRecord : 2;
            if (r == 0) {
                SetMsg("MDT: Giay to HOP LE, khong hang cam -> Bam TICKET/CLEAR de tha.",
                       "~g~[MDT]~s~ Giay to hop le, kham nguoi sach se.");
            } else if (r == 1) {
                SetMsg("MDT: Bang lai HET HAN -> Bam TICKET/CLEAR de phat $250.",
                       "~y~[MDT]~s~ Phat hien bang lai HET HAN! Co the lap bien ban phat.");
            } else if (r == 2) {
                SetMsg("MDT: DANG BI TRUY NA! -> Bam ARREST de bat giu ngay!",
                       "~r~[MDT CANH BAO]~s~ Doi tuong DANG BI TRUY NA! Bat giu ngay!");
                N::PLAY_SOUND_FRONTEND("5_SEC_WARNING", "HUD_MINI_GAME_SOUNDSET");
            } else {
                SetMsg("FRISK: Phat hien HANG CAM / SUNG LAU -> Bam ARREST!",
                       "~r~[FRISK]~s~ Phat hien ma tuy & vu khi trai phep! Bat giu ngay!");
            }
            break;
        }
        case CMD_ARREST_CUFF: {
            if (!gState.onDuty) { SetMsg("Hay bat ON/OFF DUTY truoc!"); break; }
            if (gState.suspectPed == 0 || !N::DOES_ENTITY_EXIST(gState.suspectPed)) {
                SetMsg("Chua co nghi pham nao de cong tay.");
                break;
            }
            if (N::IS_ENTITY_DEAD(gState.suspectPed)) {
                SetMsg("Nghi pham da tu vong. Dong vu an.", "~r~[LSPD]~s~ Nghi pham da tu vong.");
                CleanupCallout(false);
                break;
            }
            auto pPos = N::GET_ENTITY_COORDS(ped);
            auto sPos = N::GET_ENTITY_COORDS(gState.suspectPed);
            if (Dist3D(pPos, sPos) > 12.0f) {
                SetMsg("Lai gan nghi pham (< 12m) de cong tay!");
                break;
            }
            if (N::IS_PED_IN_ANY_VEHICLE(gState.suspectPed, 0)) {
                int sv = N::GET_VEHICLE_PED_IS_IN(gState.suspectPed, 0);
                N::TASK_LEAVE_VEHICLE(gState.suspectPed, sv, 0);
            }
            N::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(gState.suspectPed, 1);
            N::REMOVE_ALL_PED_WEAPONS(gState.suspectPed);
            N::CLEAR_PED_TASKS_IMMEDIATELY(gState.suspectPed);
            N::SET_ENABLE_HANDCUFFS(gState.suspectPed, 1);
            N::TASK_FOLLOW_TO_OFFSET_OF_ENTITY(gState.suspectPed, ped, 0.0f, -1.6f, 0.0f, 1.5f, -1, 1.5f, 1);
            gState.suspectCuffed = true;
            SetMsg("Da cong tay! Nghi pham dang di theo -> Bam ESCORT hoac TRANSPORT.",
                   "~g~[LSPD]~s~ Da cong tay! Nghi pham dang di theo ban ra xe.");
            break;
        }
        case CMD_ESCORT_VEHICLE: {
            if (!gState.onDuty || !gState.suspectCuffed || gState.suspectPed == 0 || !N::DOES_ENTITY_EXIST(gState.suspectPed)) {
                SetMsg("Hay cong tay nghi pham (ARREST) truoc.");
                break;
            }
            int targetVeh = N::GET_VEHICLE_PED_IS_IN(ped, 1);
            if (targetVeh == 0 || !N::DOES_ENTITY_EXIST(targetVeh)) targetVeh = gState.patrolCar;
            if (targetVeh == 0 || !N::DOES_ENTITY_EXIST(targetVeh)) {
                SetMsg("Khong tim thay xe tuan tra gan day.");
                break;
            }
            N::TASK_ENTER_VEHICLE(gState.suspectPed, targetVeh, 15000, 1, 1.5f, 1);
            gState.suspectInPatrolCar = true;

            auto pPos = N::GET_ENTITY_COORDS(ped);
            gState.targetStationIdx = FindNearestStation(pPos);
            const auto& st = kStations[gState.targetStationIdx];
            if (gState.stationBlip != 0) N::REMOVE_BLIP(&gState.stationBlip);
            gState.stationBlip = N::ADD_BLIP_FOR_COORD(st.x, st.y, st.z);
            N::SET_BLIP_SPRITE(gState.stationBlip, 60);
            N::SET_BLIP_COLOUR(gState.stationBlip, 3);
            N::SET_BLIP_ROUTE(gState.stationBlip, 1);

            char msg[128];
            std::snprintf(msg, sizeof(msg), "Dang len xe! Da ghim GPS ve don %s.", st.name);
            SetMsg(msg, "~b~[LSPD]~s~ Da ghim GPS ve don canh sat gan nhat!");
            break;
        }
        case CMD_TRANSPORT: {
            if (!gState.onDuty || !gState.suspectCuffed || gState.suspectPed == 0 || !N::DOES_ENTITY_EXIST(gState.suspectPed)) {
                SetMsg("Hay cong tay nghi pham (ARREST) truoc khi goi xe ap giai.");
                break;
            }
            gState.waitingTransport = true;
            gState.transportFinishTick = gState.tickCounter + 400;
            N::PLAY_SOUND_FRONTEND("5_SEC_WARNING", "HUD_MINI_GAME_SOUNDSET");
            SetMsg("Xe ap giai LSPD dang toi tiep nhan nghi pham...",
                   "~b~[TRANSPORT]~s~ Xe ap giai dang toi don nghi pham ve don...");
            break;
        }
        case CMD_SPIKE_STRIP: {
            if (!gState.onDuty) { SetMsg("Hay bat ON/OFF DUTY truoc!"); break; }
            N::REQUEST_MODEL(Joaat("p_ld_stinger_s"));
            gState.waitingSpikeSpawn = true;
            SetMsg("Dang rai dai dinh chong (Spike Strip)...");
            break;
        }
        case CMD_CALL_BACKUP: {
            if (!gState.onDuty) { SetMsg("Hay bat ON/OFF DUTY truoc!"); break; }
            N::REQUEST_MODEL(Joaat("police"));
            N::REQUEST_MODEL(Joaat("s_m_y_cop_01"));
            gState.waitingBackupSpawn = true;
            SetMsg("Dang dieu dong 2 canh sat chi vien...", "~b~[DISPATCH]~s~ Dang goi chi vien LSPD...");
            break;
        }
        case CMD_CALL_SWAT: {
            if (!gState.onDuty) { SetMsg("Hay bat ON/OFF DUTY truoc!"); break; }
            N::REQUEST_MODEL(Joaat("fbi2"));
            N::REQUEST_MODEL(Joaat("s_m_y_swat_01"));
            gState.waitingSwatSpawn = true;
            SetMsg("Dang dieu dong doi dac nhiem SWAT (4 nguoi)...", "~b~[DISPATCH]~s~ Dang goi doi dac nhiem SWAT!");
            break;
        }
        case CMD_CYCLE_CAR: {
            if (!gState.onDuty) { SetMsg("Hay bat ON/OFF DUTY truoc!"); break; }
            int curVeh = N::GET_VEHICLE_PED_IS_IN(ped, 0);
            if (curVeh != 0 && curVeh == gState.patrolCar) N::SET_VEHICLE_FIXED(curVeh);
            gState.carIdx = (gState.carIdx + 1) % 5;
            gState.pendingCarModel = Joaat(kPatrolCars[gState.carIdx]);
            N::REQUEST_MODEL(gState.pendingCarModel);
            char msg[96];
            std::snprintf(msg, sizeof(msg), "Dang goi xe tuan tra: %s", kPatrolCars[gState.carIdx]);
            SetMsg(msg);
            break;
        }
        case CMD_CYCLE_UNIFORM: {
            if (!gState.onDuty) { SetMsg("Hay bat ON/OFF DUTY truoc!"); break; }
            gState.uniformIdx = (gState.uniformIdx + 1) % 4;
            gState.pendingDutyModel = Joaat(kUniforms[gState.uniformIdx]);
            N::REQUEST_MODEL(gState.pendingDutyModel);
            char msg[96];
            std::snprintf(msg, sizeof(msg), "Dang doi quan phuc: %s", kUniformLabels[gState.uniformIdx]);
            SetMsg(msg);
            break;
        }
        case CMD_CLEAR_OR_TICKET: {
            if (gState.isTrafficStop && gState.suspectPed != 0) {
                gState.ticketsCount++;
                if (gState.suspectVeh != 0 && N::DOES_ENTITY_EXIST(gState.suspectVeh)) {
                    N::SET_VEHICLE_ENGINE_ON(gState.suspectVeh, 1, 1, 0);
                    N::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(gState.suspectPed, 0);
                    N::TASK_VEHICLE_DRIVE_WANDER(gState.suspectPed, gState.suspectVeh, 18.0f, 786603);
                }
                CleanupCallout(false);
                SetMsg("Da lap bien ban phat & cho xe di chuyen!", "~g~[LSPD]~s~ Da phat & ket thuc kiem tra xe.");
            } else {
                CleanupCallout(true);
            }
            break;
        }
    }
}

static void OnPoliceTick() {
    gState.tickCounter++;

    {
        std::lock_guard<std::mutex> lock(gCmdMutex);
        while (!gCmdQueue.empty()) {
            int cmd = gCmdQueue.front();
            gCmdQueue.pop();
            HandleCommand(cmd);
        }
    }

    if (NativeRegistry::Instance().Count() == 0) return;

    int player = N::PLAYER_ID();
    int ped = N::PLAYER_PED_ID();

    if (gState.onDuty && (gState.tickCounter % 30 == 0)) {
        N::CLEAR_PLAYER_WANTED_LEVEL(player);
    }

    // Auto Dispatch timer
    if (gState.onDuty && gState.autoDispatch &&
        !gState.waitingCalloutSpawn && gState.suspectPed == 0 &&
        gState.tickCounter >= gState.nextAutoCalloutTick) {
        StartNewCallout();
    }

    // Pending uniform
    if (gState.pendingDutyModel != 0 && N::HAS_MODEL_LOADED(gState.pendingDutyModel)) {
        N::SET_PLAYER_MODEL(player, gState.pendingDutyModel);
        N::SET_MODEL_AS_NO_LONGER_NEEDED(gState.pendingDutyModel);
        gState.pendingDutyModel = 0;
        ped = N::PLAYER_PED_ID();
        N::SET_PED_AS_COP(ped, 1);
        N::SET_PED_ARMOUR(ped, 100);
        N::GIVE_WEAPON_TO_PED(ped, Joaat("WEAPON_NIGHTSTICK"), 1, 0, 0);
        N::GIVE_WEAPON_TO_PED(ped, Joaat("WEAPON_STUNGUN"), 1, 0, 0);
        N::GIVE_WEAPON_TO_PED(ped, Joaat("WEAPON_COMBATPISTOL"), 180, 0, 1);
        N::GIVE_WEAPON_TO_PED(ped, Joaat("WEAPON_CARBINERIFLE"), 240, 0, 0);
        N::GIVE_WEAPON_TO_PED(ped, Joaat("WEAPON_PUMPSHOTGUN"), 48, 0, 0);
    }

    // Pending patrol car
    if (gState.pendingCarModel != 0 && N::HAS_MODEL_LOADED(gState.pendingCarModel)) {
        auto pos = N::GET_ENTITY_COORDS(ped);
        float h = N::GET_ENTITY_HEADING(ped);
        float rad = h * 3.14159265f / 180.0f;
        float sx = pos.x - std::sin(rad) * 5.0f;
        float sy = pos.y + std::cos(rad) * 5.0f;
        gState.patrolCar = N::CREATE_VEHICLE(gState.pendingCarModel, sx, sy, pos.z + 0.5f, h);
        N::SET_MODEL_AS_NO_LONGER_NEEDED(gState.pendingCarModel);
        gState.pendingCarModel = 0;
        SetMsg("Da vao ca truc! Xe tuan tra san sang.", "~g~[LSPD]~s~ Ca truc bat dau! Xe tuan tra san sang.");
    }

    // Pending Spike Strip
    if (gState.waitingSpikeSpawn && N::HAS_MODEL_LOADED(Joaat("p_ld_stinger_s"))) {
        if (gState.spikeObj != 0 && N::DOES_ENTITY_EXIST(gState.spikeObj)) {
            N::DELETE_OBJECT(&gState.spikeObj);
        }
        auto pos = N::GET_ENTITY_COORDS(ped);
        float h = N::GET_ENTITY_HEADING(ped);
        float rad = h * 3.14159265f / 180.0f;
        float sx = pos.x - std::sin(rad) * 4.0f;
        float sy = pos.y + std::cos(rad) * 4.0f;
        gState.spikeObj = N::CREATE_OBJECT(Joaat("p_ld_stinger_s"), sx, sy, pos.z - 0.9f);
        gState.spikePos = rage::Vector3(sx, sy, pos.z);
        gState.spikePopped = false;
        gState.waitingSpikeSpawn = false;
        N::SET_MODEL_AS_NO_LONGER_NEEDED(Joaat("p_ld_stinger_s"));
        SetMsg("Da rai dai dinh chong! Xe nghi pham can qua se no lop.", "~g~[LSPD]~s~ Da rai dai dinh chong!");
    }

    // Spike Strip tire-burst check
    if (gState.spikeObj != 0 && !gState.spikePopped &&
        gState.suspectVeh != 0 && N::DOES_ENTITY_EXIST(gState.suspectVeh) &&
        (gState.tickCounter % 5 == 0)) {
        auto vPos = N::GET_ENTITY_COORDS(gState.suspectVeh);
        if (Dist3D(vPos, gState.spikePos) < 5.0f) {
            N::SET_VEHICLE_TYRE_BURST(gState.suspectVeh, 0, 1, 1000.0f);
            N::SET_VEHICLE_TYRE_BURST(gState.suspectVeh, 1, 1, 1000.0f);
            N::SET_VEHICLE_TYRE_BURST(gState.suspectVeh, 4, 1, 1000.0f);
            N::SET_VEHICLE_TYRE_BURST(gState.suspectVeh, 5, 1, 1000.0f);
            gState.spikePopped = true;
            SetMsg("TRUNG DINH! Xe nghi pham da no ca 4 lop!", "~g~[SPIKE STRIP]~s~ Xe nghi pham da can dinh no 4 lop!");
        }
    }

    // Pending Callout spawn (6 types)
    if (gState.waitingCalloutSpawn) {
        bool pedOk = N::HAS_MODEL_LOADED(gState.pendingSuspectModel) != 0;
        bool vehOk = (gState.pendingSuspectVehModel == 0) || (N::HAS_MODEL_LOADED(gState.pendingSuspectVehModel) != 0);
        if (pedOk && vehOk) {
            auto pPos = N::GET_ENTITY_COORDS(ped);
            float angle = (std::rand() % 360) * 3.14159265f / 180.0f;
            float dist = 130.0f + (std::rand() % 110);
            rage::Vector3 nodePos(pPos.x + std::cos(angle) * dist, pPos.y + std::sin(angle) * dist, pPos.z);
            rage::Vector3 roadPos;
            if (N::GET_CLOSEST_VEHICLE_NODE(nodePos.x, nodePos.y, nodePos.z, &roadPos)) nodePos = roadPos;

            if (gState.pendingSuspectVehModel != 0) {
                gState.suspectVeh = N::CREATE_VEHICLE(gState.pendingSuspectVehModel, nodePos.x, nodePos.y, nodePos.z + 0.5f, 0.0f);
                gState.suspectPed = N::CREATE_PED(26, gState.pendingSuspectModel, nodePos.x + 2.0f, nodePos.y, nodePos.z + 0.5f, 0.0f);
                N::TASK_WARP_PED_INTO_VEHICLE(gState.suspectPed, gState.suspectVeh, -1);
                if (gState.calloutType == 2) {
                    gState.suspectPed2 = N::CREATE_PED(26, gState.pendingSuspectModel, nodePos.x - 2.0f, nodePos.y, nodePos.z + 0.5f, 0.0f);
                    N::TASK_WARP_PED_INTO_VEHICLE(gState.suspectPed2, gState.suspectVeh, 0);
                    N::GIVE_WEAPON_TO_PED(gState.suspectPed, Joaat("WEAPON_MICROSMG"), 120, 0, 1);
                    N::GIVE_WEAPON_TO_PED(gState.suspectPed2, Joaat("WEAPON_MICROSMG"), 120, 0, 1);
                    N::TASK_VEHICLE_DRIVE_WANDER(gState.suspectPed, gState.suspectVeh, 34.0f, 786468);
                    SetMsg("CALLOUT: Bang dang co sung (2 ten) dang bo chay!", "~r~[CALLOUT]~s~ Bang dang co vu khi bo chay! Goi SWAT ho tro!");
                } else if (gState.calloutType == 3) {
                    N::TASK_VEHICLE_DRIVE_WANDER(gState.suspectPed, gState.suspectVeh, 16.0f, 786468);
                    SetMsg("CALLOUT: Tai xe say xin lai xe nguy hiem!", "~y~[CALLOUT]~s~ Tai xe say xin! Lai gan bam PULL OVER.");
                } else if (gState.calloutType == 5) {
                    N::TASK_VEHICLE_DRIVE_WANDER(gState.suspectPed, gState.suspectVeh, 45.0f, 786468);
                    SetMsg("CALLOUT: Sieu xe bi danh cap dang phong toc do cao!", "~r~[CALLOUT]~s~ Sieu xe bi trom! Dung SPIKE STRIP chan lai!");
                } else {
                    N::TASK_VEHICLE_DRIVE_WANDER(gState.suspectPed, gState.suspectVeh, 32.0f, 786468);
                    SetMsg("CALLOUT: Xe bo chay toc do cao! Theo cham do GPS.", "~r~[CALLOUT]~s~ Xe bo chay! Truy duoi theo cham do.");
                }
            } else {
                gState.suspectPed = N::CREATE_PED(26, gState.pendingSuspectModel, nodePos.x, nodePos.y, nodePos.z + 0.5f, 0.0f);
                if (gState.calloutType == 4) {
                    N::TASK_SMART_FLEE_PED(gState.suspectPed, ped, 250.0f);
                    SetMsg("CALLOUT: Toi pham truy na chay bo! Dung Taser/ARREST.", "~y~[CALLOUT]~s~ Doi tuong truy na chay bo!");
                } else {
                    N::GIVE_WEAPON_TO_PED(gState.suspectPed, Joaat("WEAPON_PISTOL"), 80, 0, 1);
                    N::TASK_COMBAT_PED(gState.suspectPed, ped);
                    SetMsg("CALLOUT: Doi tuong co vu khi nguy hiem!", "~r~[CALLOUT]~s~ Doi tuong co vu khi! Can than tiep can.");
                }
            }

            gState.suspectBlip = N::ADD_BLIP_FOR_ENTITY(gState.suspectPed);
            N::SET_BLIP_COLOUR(gState.suspectBlip, 1);
            N::SET_BLIP_ROUTE(gState.suspectBlip, 1);

            N::SET_MODEL_AS_NO_LONGER_NEEDED(gState.pendingSuspectModel);
            if (gState.pendingSuspectVehModel != 0) N::SET_MODEL_AS_NO_LONGER_NEEDED(gState.pendingSuspectVehModel);
            gState.waitingCalloutSpawn = false;
        }
    }

    // Pending Local Backup
    if (gState.waitingBackupSpawn && N::HAS_MODEL_LOADED(Joaat("police")) && N::HAS_MODEL_LOADED(Joaat("s_m_y_cop_01"))) {
        auto pPos = N::GET_ENTITY_COORDS(ped);
        rage::Vector3 sp(pPos.x + 22.0f, pPos.y + 22.0f, pPos.z), rp;
        if (N::GET_CLOSEST_VEHICLE_NODE(sp.x, sp.y, sp.z, &rp)) sp = rp;
        int bv = N::CREATE_VEHICLE(Joaat("police"), sp.x, sp.y, sp.z + 0.5f, 0.0f);
        N::SET_VEHICLE_SIREN(bv, 1);
        for (int i = 0; i < 2; ++i) {
            int c = N::CREATE_PED(6, Joaat("s_m_y_cop_01"), sp.x + (i ? 1.5f : -1.5f), sp.y, sp.z + 0.5f, 0.0f);
            N::SET_PED_AS_COP(c, 1);
            N::SET_PED_ARMOUR(c, 100);
            N::GIVE_WEAPON_TO_PED(c, Joaat("WEAPON_COMBATPISTOL"), 120, 0, 1);
            if (gState.suspectPed != 0 && N::DOES_ENTITY_EXIST(gState.suspectPed)) N::TASK_COMBAT_PED(c, gState.suspectPed);
        }
        N::SET_MODEL_AS_NO_LONGER_NEEDED(Joaat("police"));
        N::SET_MODEL_AS_NO_LONGER_NEEDED(Joaat("s_m_y_cop_01"));
        gState.waitingBackupSpawn = false;
        SetMsg("Chi vien LSPD da toi hien truong!", "~b~[LSPD]~s~ 2 canh sat chi vien da toi!");
    }

    // Pending SWAT Backup
    if (gState.waitingSwatSpawn && N::HAS_MODEL_LOADED(Joaat("fbi2")) && N::HAS_MODEL_LOADED(Joaat("s_m_y_swat_01"))) {
        auto pPos = N::GET_ENTITY_COORDS(ped);
        rage::Vector3 sp(pPos.x - 24.0f, pPos.y + 24.0f, pPos.z), rp;
        if (N::GET_CLOSEST_VEHICLE_NODE(sp.x, sp.y, sp.z, &rp)) sp = rp;
        int sv = N::CREATE_VEHICLE(Joaat("fbi2"), sp.x, sp.y, sp.z + 0.5f, 0.0f);
        N::SET_VEHICLE_SIREN(sv, 1);
        for (int i = 0; i < 4; ++i) {
            int c = N::CREATE_PED(6, Joaat("s_m_y_swat_01"), sp.x + (i - 1.5f) * 1.4f, sp.y, sp.z + 0.5f, 0.0f);
            N::SET_PED_AS_COP(c, 1);
            N::SET_PED_ARMOUR(c, 100);
            N::GIVE_WEAPON_TO_PED(c, Joaat("WEAPON_CARBINERIFLE"), 240, 0, 1);
            int tgt = (i >= 2 && gState.suspectPed2 != 0 && N::DOES_ENTITY_EXIST(gState.suspectPed2)) ? gState.suspectPed2 : gState.suspectPed;
            if (tgt != 0 && N::DOES_ENTITY_EXIST(tgt)) N::TASK_COMBAT_PED(c, tgt);
        }
        N::SET_MODEL_AS_NO_LONGER_NEEDED(Joaat("fbi2"));
        N::SET_MODEL_AS_NO_LONGER_NEEDED(Joaat("s_m_y_swat_01"));
        gState.waitingSwatSpawn = false;
        SetMsg("Doi dac nhiem SWAT (4 nguoi) da trien khai!", "~b~[SWAT]~s~ Doi dac nhiem NOOSE da toi hien truong!");
    }

    // Complete Prisoner Transport
    if (gState.waitingTransport && gState.tickCounter >= gState.transportFinishTick) {
        if (gState.suspectPed != 0 && N::DOES_ENTITY_EXIST(gState.suspectPed)) {
            int s = gState.suspectPed;
            N::DELETE_PED(&s);
        }
        gState.arrestCount++;
        CleanupCallout(false);
        char msg[128];
        std::snprintf(msg, sizeof(msg), "Xe ap giai da dua nghi pham ve don! Tong bat: %d", gState.arrestCount);
        SetMsg(msg, "~g~[TRANSPORT]~s~ Da ban giao nghi pham thanh cong!");
    }

    // Drop-off at nearest Police Station
    if (gState.suspectInPatrolCar && gState.suspectPed != 0 && (gState.tickCounter % 20 == 0)) {
        auto pPos = N::GET_ENTITY_COORDS(ped);
        const auto& st = kStations[gState.targetStationIdx];
        if (Dist3D(pPos, rage::Vector3(st.x, st.y, st.z)) < 28.0f) {
            int s = gState.suspectPed;
            N::DELETE_PED(&s);
            gState.arrestCount++;
            CleanupCallout(false);
            char msg[128];
            std::snprintf(msg, sizeof(msg), "Da ban giao tai %s! Tong bat: %d", st.name, gState.arrestCount);
            SetMsg(msg, "~g~[LSPD]~s~ Da ban giao nghi pham tai don thanh cong!");
        }
    }
}

// ---- ELF64 .symtab + APK ZIP symbol resolver ----
static uint16_t Rd16(const uint8_t* p) { return uint16_t(p[0]) | (uint16_t(p[1]) << 8); }
static uint32_t Rd32(const uint8_t* p) {
    return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
}

static bool FindZipEntryOffset(FILE* f, const char* targetName, uint64_t& outOff) {
    if (fseeko(f, 0, SEEK_END) != 0) return false;
    off_t fsize = ftello(f);
    if (fsize < 22) return false;
    size_t tailLen = static_cast<size_t>(fsize < 65557 ? fsize : 65557);
    std::vector<uint8_t> tail(tailLen);
    if (fseeko(f, fsize - static_cast<off_t>(tailLen), SEEK_SET) != 0) return false;
    if (std::fread(tail.data(), 1, tailLen, f) != tailLen) return false;

    int eocd = -1;
    for (int i = static_cast<int>(tailLen) - 22; i >= 0; --i) {
        if (Rd32(&tail[i]) == 0x06054b50u) { eocd = i; break; }
    }
    if (eocd < 0) return false;

    uint32_t cdSize = Rd32(&tail[eocd + 12]);
    uint32_t cdOff  = Rd32(&tail[eocd + 16]);
    std::vector<uint8_t> cd(cdSize);
    if (fseeko(f, static_cast<off_t>(cdOff), SEEK_SET) != 0) return false;
    if (std::fread(cd.data(), 1, cdSize, f) != cdSize) return false;

    size_t tLen = std::strlen(targetName);
    size_t pos = 0;
    while (pos + 46 <= cd.size()) {
        if (Rd32(&cd[pos]) != 0x02014b50u) break;
        uint16_t method = Rd16(&cd[pos + 10]);
        uint16_t nLen   = Rd16(&cd[pos + 28]);
        uint16_t exLen  = Rd16(&cd[pos + 30]);
        uint16_t cmLen  = Rd16(&cd[pos + 32]);
        uint32_t locOff = Rd32(&cd[pos + 42]);
        if (pos + 46 + nLen <= cd.size() && method == 0 && nLen == tLen &&
            std::memcmp(&cd[pos + 46], targetName, tLen) == 0) {
            uint8_t lh[30];
            if (fseeko(f, static_cast<off_t>(locOff), SEEK_SET) != 0) return false;
            if (std::fread(lh, 1, 30, f) != 30 || Rd32(lh) != 0x04034b50u) return false;
            outOff = static_cast<uint64_t>(locOff) + 30 + Rd16(&lh[26]) + Rd16(&lh[28]);
            return true;
        }
        pos += 46 + nLen + exLen + cmLen;
    }
    return false;
}

static void ResolveElfSymbols(const std::string& dlpiPath, uintptr_t base, void*& outWait, void*& outUpdate) {
    std::string filePath = dlpiPath, zipEntry;
    size_t bang = dlpiPath.find("!/");
    if (bang != std::string::npos) {
        filePath = dlpiPath.substr(0, bang);
        zipEntry = dlpiPath.substr(bang + 2);
    }
    FILE* f = std::fopen(filePath.c_str(), "rb");
    if (!f) return;

    uint64_t elfOff = 0;
    if (!zipEntry.empty() && !FindZipEntryOffset(f, zipEntry.c_str(), elfOff)) { std::fclose(f); return; }

    Elf64_Ehdr ehdr{};
    if (fseeko(f, static_cast<off_t>(elfOff), SEEK_SET) != 0 ||
        std::fread(&ehdr, 1, sizeof(ehdr), f) != sizeof(ehdr) ||
        std::memcmp(ehdr.e_ident, ELFMAG, SELFMAG) != 0 || ehdr.e_shoff == 0) {
        std::fclose(f); return;
    }

    std::vector<Elf64_Shdr> shdrs(ehdr.e_shnum);
    if (fseeko(f, static_cast<off_t>(elfOff + ehdr.e_shoff), SEEK_SET) != 0 ||
        std::fread(shdrs.data(), sizeof(Elf64_Shdr), ehdr.e_shnum, f) != ehdr.e_shnum) {
        std::fclose(f); return;
    }

    for (const auto& sh : shdrs) {
        if ((sh.sh_type != SHT_SYMTAB && sh.sh_type != SHT_DYNSYM) ||
            sh.sh_link >= shdrs.size() || sh.sh_entsize == 0) continue;
        const auto& strSh = shdrs[sh.sh_link];
        std::vector<char> strtab(strSh.sh_size);
        if (fseeko(f, static_cast<off_t>(elfOff + strSh.sh_offset), SEEK_SET) != 0 ||
            std::fread(strtab.data(), 1, strSh.sh_size, f) != strSh.sh_size) continue;

        size_t count = sh.sh_size / sizeof(Elf64_Sym);
        std::vector<Elf64_Sym> syms(count);
        if (fseeko(f, static_cast<off_t>(elfOff + sh.sh_offset), SEEK_SET) != 0 ||
            std::fread(syms.data(), sizeof(Elf64_Sym), count, f) != count) continue;

        for (const auto& sym : syms) {
            if (sym.st_value == 0 || sym.st_name >= strtab.size()) continue;
            const char* name = &strtab[sym.st_name];
            const char* w = std::strstr(name, "scrWrapped_");
            if (w) {
                const char* end = std::strstr(w + 11, "4CallERN4rage9scrThread4InfoE");
                if (end && end > w + 11) {
                    std::string natName(w + 11, static_cast<size_t>(end - (w + 11)));
                    NativeRegistry::Instance().RegisterByName(
                        natName, reinterpret_cast<rage::NativeHandler>(base + static_cast<uintptr_t>(sym.st_value)));
                }
            }
            if (!outWait && std::strcmp(name, kSymScrThreadWait) == 0) {
                outWait = reinterpret_cast<void*>(base + static_cast<uintptr_t>(sym.st_value));
            } else if (!outUpdate && std::strcmp(name, kSymScrThreadUpdate) == 0) {
                outUpdate = reinterpret_cast<void*>(base + static_cast<uintptr_t>(sym.st_value));
            }
        }
    }
    std::fclose(f);
}

using WaitFn   = void (*)(rage::scrThreadInfo& info);
using UpdateFn = uint32_t (*)(void* self, int ops);
static WaitFn   gOrigWait   = nullptr;
static UpdateFn gOrigUpdate = nullptr;
static std::atomic<bool> gInPoliceTick{false};

static void RunTickSafe() {
    bool expected = false;
    if (gInPoliceTick.compare_exchange_strong(expected, true)) {
        OnPoliceTick();
        gInPoliceTick.store(false);
    }
}
static void HookedWait(rage::scrThreadInfo& info) { if (gOrigWait) gOrigWait(info); RunTickSafe(); }
static uint32_t HookedUpdate(void* self, int ops) { uint32_t r = gOrigUpdate ? gOrigUpdate(self, ops) : 0; RunTickSafe(); return r; }

struct DlFindCtx { uintptr_t base = 0; std::string path; };
static int FindLibGtavCb(struct dl_phdr_info* info, size_t, void* data) {
    if (info->dlpi_name && std::strstr(info->dlpi_name, "libgtav.so")) {
        auto* ctx = static_cast<DlFindCtx*>(data);
        ctx->base = static_cast<uintptr_t>(info->dlpi_addr);
        ctx->path = info->dlpi_name;
        return 1;
    }
    return 0;
}

static void* HookWatcherThread(void*) {
    DlFindCtx ctx;
    for (int i = 0; i < 60000; ++i) {
        dl_iterate_phdr(FindLibGtavCb, &ctx);
        if (!ctx.path.empty()) break;
        usleep(1000);
    }
    if (ctx.path.empty()) return nullptr;
    gState.libFound = true;

    void* symWait = nullptr;
    void* symUpdate = nullptr;
    ResolveElfSymbols(ctx.path, ctx.base, symWait, symUpdate);
    gState.coreMatched = (NativeRegistry::Instance().Find("PLAYER_ID") != nullptr &&
                          NativeRegistry::Instance().Find("CREATE_VEHICLE") != nullptr);

    if (symWait) {
        A64HookFunction(symWait, reinterpret_cast<void*>(HookedWait), reinterpret_cast<void**>(&gOrigWait));
        gState.waitHooked = (gOrigWait != nullptr);
    } else if (symUpdate) {
        A64HookFunction(symUpdate, reinterpret_cast<void*>(HookedUpdate), reinterpret_cast<void**>(&gOrigUpdate));
        gState.waitHooked = (gOrigUpdate != nullptr);
    }
    return nullptr;
}

__attribute__((constructor))
static void PoliceModInit() {
    pthread_t tid;
    pthread_create(&tid, nullptr, HookWatcherThread, nullptr);
    pthread_detach(tid);
}

extern "C" JNIEXPORT void JNICALL
Java_com_thegwchr_fuzzy_police_PoliceBridge_nativeCommand(JNIEnv*, jclass, jint cmd) {
    std::lock_guard<std::mutex> lock(gCmdMutex);
    gCmdQueue.push(static_cast<int>(cmd));
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_thegwchr_fuzzy_police_PoliceBridge_nativeGetStatus(JNIEnv* env, jclass) {
    std::string msg;
    {
        std::lock_guard<std::mutex> lk(gMsgMutex);
        msg = gState.lastMsg;
    }
    char buf[320];
    std::snprintf(buf, sizeof(buf),
                  "Duty:%s | Auto:%s | Bat:%d | Phat:%d\n%s",
                  gState.onDuty ? "ON" : "OFF",
                  gState.autoDispatch ? "ON" : "OFF",
                  gState.arrestCount,
                  gState.ticketsCount,
                  msg.c_str());
    return env->NewStringUTF(buf);
}