#include <dlfcn.h>
#include <elf.h>
#include <jni.h>
#include <link.h>
#include <pthread.h>
#include <time.h>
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
    CMD_CYCLE_UNIFORM    = 15,
    CMD_K9_TOGGLE        = 16,
    CMD_K9_ATTACK        = 17,
    CMD_K9_SNIFF         = 18,
    CMD_AIR1_HELI        = 19,
    CMD_ROADBLOCK        = 20,
    CMD_EMS_TOW          = 21,
    CMD_FIX_CAR          = 22,
    CMD_CLEAN_SCENE      = 23,
    CMD_SET_DUTY_LSPD_M  = 24,
    CMD_SET_DUTY_LSPD_F  = 25,
    CMD_SET_DUTY_SHER_M  = 26,
    CMD_SET_DUTY_SHER_F  = 27,
    CMD_SET_DUTY_HWAY    = 28,
    CMD_SET_DUTY_SWAT    = 29,
    CMD_OFF_DUTY         = 30,
    CMD_STEP_OUT         = 31,
    CMD_KNEEL_SURRENDER  = 32,
    CMD_CODE2_SIREN      = 33, CMD_AIRHORN = 34
};

static const char* kPatrolCars[] = { "police3", "policeb", "fbi", "riot", "sheriff2" };
static const char* kUniforms[]   = { "s_m_y_cop_01", "s_m_y_hwaycop_01", "s_m_y_sheriff_01", "s_m_y_swat_01" };
static const char* kUniformLabels[] = { "LSPD", "HIGHWAY", "SHERIFF", "SWAT" };
static const char* kRanks[] = { "Cadet", "Officer", "Sergeant", "Captain", "Commander" };

struct Station { const char* name; float x, y, z; };
static const Station kStations[] = {
    { "Mission Row LSPD", 441.0f,  -981.0f, 30.6f },
    { "Vinewood LSPD",    638.0f,     1.7f, 82.7f },
    { "Vespucci LSPD",  -1108.0f,  -845.0f, 19.3f },
    { "Sandy Sheriff",   1853.0f,  3686.0f, 34.2f }
};

static double NowSec() {
    struct timespec ts{};
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return static_cast<double>(ts.tv_sec) + static_cast<double>(ts.tv_nsec) * 1e-9;
}

struct PoliceState {
    bool onDuty = false;
    bool autoDispatch = false; // Default OFF so cases never surprise/overlap
    int  arrestCount = 0;
    int  ticketsCount = 0;
    int  xp = 0;
    int  carIdx = 0;
    int  uniformIdx = 0;

    uint32_t pendingDutyModel = 0;
    uint32_t pendingCarModel = 0;
    bool     waitingCalloutSpawn = false;
    int      calloutType = 0; // 0..8
    uint32_t pendingSuspectModel = 0;
    uint32_t pendingSuspectVehModel = 0;
    uint32_t pendingExtraModel = 0;

    bool waitingBackupSpawn = false;
    bool waitingSwatSpawn = false;
    bool waitingSpikeSpawn = false;
    bool waitingK9Spawn = false;
    bool waitingAir1Spawn = false;
    bool waitingRoadblockSpawn = false;
    bool waitingEmsTowSpawn = false;

    bool   waitingTransport = false;
    double transportFinishSec = 0.0;
    bool   waitingTowFinish = false;
    double towFinishSec = 0.0;

    // Active single-case entities
    int patrolCar = 0;
    int suspectPed = 0;
    int suspectPed2 = 0;
    int suspectPed3 = 0;
    int hostagePed = 0;
    int suspectVeh = 0;
    int suspectVeh2 = 0;
    int suspectBlip = 0;
    int hostageBlip = 0;
    int stationBlip = 0;
    int targetStationIdx = 0;

    // Persistent support entities
    int k9Ped = 0;
    int k9Blip = 0;
    int air1Heli = 0;
    int air1Pilot = 0;
    int air1Gunner = 0;
    int air1Blip = 0;
    int spikeObj = 0;
    rage::Vector3 spikePos{};
    bool spikePopped = false;
    std::vector<int> supportEntities;

    bool isTrafficStop = false;
    bool suspectCuffed = false;
    bool code2Silent = false;
    int    sirenMode = 0;
    int    sirenSoundId = -1;
    int    airhornSoundId = -1;
    double airhornStopSec = 0.0;
    int  suspectBac = 0;
    int  suspectNameIdx = 0;
    bool suspectInPatrolCar = false;
    int  suspectRecord = 0;

    double lastWantedClearSec = 0.0;
    double lastCheckSec = 0.0;
    double nextAutoCalloutSec = 0.0;
    std::string lastMsg = "San sang v3.0. Bam ON/OFF DUTY.";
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

static const char* CurrentRank() {
    int idx = gState.xp / 3;
    if (idx < 0) idx = 0;
    if (idx > 4) idx = 4;
    return kRanks[idx];
}

static void AwardCashAndXp(int cash, int xpGain) {
    gState.xp += xpGain;
    // Add cash to SP0/SP1/SP2 (Story Mode characters)
    const char* stats[] = { "SP0_TOTAL_CASH", "SP1_TOTAL_CASH", "SP2_TOTAL_CASH" };
    for (int i = 0; i < 3; ++i) {
        uint32_t h = Joaat(stats[i]);
        int cur = 0;
        if (N::STAT_GET_INT(h, &cur)) {
            N::STAT_SET_INT(h, cur + cash, 1);
        }
    }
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

static void ReleaseEntity(int& e) {
    if (e != 0) {
        if (N::DOES_ENTITY_EXIST(e)) N::SET_ENTITY_AS_NO_LONGER_NEEDED(&e);
        e = 0;
    }
}

static bool HasActiveCase() {
    return gState.waitingCalloutSpawn || gState.isTrafficStop ||
           (gState.suspectPed != 0 && N::DOES_ENTITY_EXIST(gState.suspectPed));
}

static void SafeRemoveBlip(int& b) {
    if (b != 0) {
        N::SET_BLIP_ROUTE(b, 0);
        if (N::DOES_BLIP_EXIST(b)) N::REMOVE_BLIP(&b);
        b = 0;
    }
}

static void ForceDeletePed(int& p) {
    if (p != 0) {
        if (N::DOES_ENTITY_EXIST(p)) {
            int eb = N::GET_BLIP_FROM_ENTITY(p);
            if (eb != 0) { N::SET_BLIP_ROUTE(eb, 0); N::REMOVE_BLIP(&eb); }
            N::SET_ENTITY_AS_MISSION_ENTITY(p, 1, 1);
            N::CLEAR_PED_TASKS_IMMEDIATELY(p);
            N::DELETE_PED(&p);
        }
        p = 0;
    }
}

static void CleanupCallout(bool notify, bool keepPrimaryInTransport = false) {
    SafeRemoveBlip(gState.suspectBlip);
    SafeRemoveBlip(gState.hostageBlip);
    SafeRemoveBlip(gState.stationBlip);

    if (keepPrimaryInTransport) {
        if (gState.suspectPed != 0 && N::DOES_ENTITY_EXIST(gState.suspectPed)) {
            int eb = N::GET_BLIP_FROM_ENTITY(gState.suspectPed);
            if (eb != 0) { N::SET_BLIP_ROUTE(eb, 0); N::REMOVE_BLIP(&eb); }
        }
        ReleaseEntity(gState.suspectPed);
    } else {
        ForceDeletePed(gState.suspectPed);
    }
    ForceDeletePed(gState.suspectPed2);
    ForceDeletePed(gState.suspectPed3);
    ForceDeletePed(gState.hostagePed);

    if (gState.suspectVeh != 0 && N::DOES_ENTITY_EXIST(gState.suspectVeh)) {
        int eb = N::GET_BLIP_FROM_ENTITY(gState.suspectVeh);
        if (eb != 0) { N::SET_BLIP_ROUTE(eb, 0); N::REMOVE_BLIP(&eb); }
    }
    ReleaseEntity(gState.suspectVeh);
    ReleaseEntity(gState.suspectVeh2);

    gState.isTrafficStop = false;
    gState.suspectCuffed = false;
    gState.suspectInPatrolCar = false;
    gState.waitingCalloutSpawn = false;
    gState.waitingTransport = false;
    gState.waitingTowFinish = false;
    gState.nextAutoCalloutSec = NowSec() + 90.0;
    if (notify) {
        SetMsg("Da dong vu an & don hien truong.", "~b~[LSPD]~s~ Da dong vu an hien tai.");
    }
}

static void CleanupSupportUnits() {
    if (gState.air1Blip != 0) { N::REMOVE_BLIP(&gState.air1Blip); gState.air1Blip = 0; }
    ReleaseEntity(gState.air1Pilot);
    ReleaseEntity(gState.air1Gunner);
    ReleaseEntity(gState.air1Heli);
    if (gState.spikeObj != 0) {
        if (N::DOES_ENTITY_EXIST(gState.spikeObj)) N::DELETE_OBJECT(&gState.spikeObj);
        gState.spikeObj = 0;
    }
    for (int e : gState.supportEntities) {
        int tmp = e;
        if (tmp != 0 && N::DOES_ENTITY_EXIST(tmp)) N::SET_ENTITY_AS_NO_LONGER_NEEDED(&tmp);
    }
    gState.supportEntities.clear();
}

static void StartNewCallout() {
    CleanupCallout(false);
    gState.calloutType = std::rand() % 9;
    gState.pendingExtraModel = 0;
    gState.pendingSuspectModel = (gState.calloutType == 2 || gState.calloutType == 6)
        ? Joaat("g_m_y_ballaorig_01") : Joaat("g_m_y_mexgoon_01");

    switch (gState.calloutType) {
        case 0: gState.pendingSuspectVehModel = Joaat("sultan"); break;
        case 2: gState.pendingSuspectVehModel = Joaat("kuruma"); break;
        case 3: gState.pendingSuspectVehModel = Joaat("asea"); break;
        case 5: gState.pendingSuspectVehModel = Joaat("zentorno"); break;
        case 6: gState.pendingSuspectVehModel = Joaat("stockade"); break; // Bank truck heist
        case 7: // Hostage rescue
            gState.pendingSuspectVehModel = 0;
            gState.pendingExtraModel = Joaat("a_f_y_business_01");
            break;
        case 8: // Street race (2 supercars)
            gState.pendingSuspectVehModel = Joaat("adder");
            gState.pendingExtraModel = Joaat("t20");
            break;
        default: gState.pendingSuspectVehModel = 0; break;
    }

    N::REQUEST_MODEL(gState.pendingSuspectModel);
    if (gState.pendingSuspectVehModel != 0) N::REQUEST_MODEL(gState.pendingSuspectVehModel);
    if (gState.pendingExtraModel != 0) N::REQUEST_MODEL(gState.pendingExtraModel);
    gState.waitingCalloutSpawn = true;
    N::PLAY_SOUND_FRONTEND("5_SEC_WARNING", "HUD_MINI_GAME_SOUNDSET");
    SetMsg("Tong dai dang phat 1 vu an moi...", "~b~[DISPATCH]~s~ Dang nhan tin bao su co moi...");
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
        case CMD_SET_DUTY_LSPD_M:
        case CMD_SET_DUTY_LSPD_F:
        case CMD_SET_DUTY_SHER_M:
        case CMD_SET_DUTY_SHER_F:
        case CMD_SET_DUTY_HWAY:
        case CMD_SET_DUTY_SWAT: {
            const char* models[] = {
                "s_m_y_cop_01", "s_f_y_cop_01",
                "s_m_y_sheriff_01", "s_f_y_sheriff_01",
                "s_m_y_hwaycop_01", "s_m_y_swat_01"
            };
            const char* names[] = {
                "LSPD Nam", "LSPD Nu", "Canh truong Nam", "Canh truong Nu", "Cao toc", "SWAT"
            };
            int idx = cmd - CMD_SET_DUTY_LSPD_M;
            bool wasOff = !gState.onDuty;
            gState.onDuty = true;
            gState.pendingDutyModel = Joaat(models[idx]);
            N::REQUEST_MODEL(gState.pendingDutyModel);
            if (wasOff) {
                gState.pendingCarModel = Joaat(kPatrolCars[gState.carIdx]);
                N::REQUEST_MODEL(gState.pendingCarModel);
                gState.nextAutoCalloutSec = NowSec() + 60.0;
            }
            N::SET_MAX_WANTED_LEVEL(0);
            N::CLEAR_PLAYER_WANTED_LEVEL(player);
            N::SET_POLICE_IGNORE_PLAYER(player, 1);
            char msg[128];
            std::snprintf(msg, sizeof(msg), "10-8 Vao ca truc: %s", names[idx]);
            SetMsg(msg, "~b~[LSPD 10-8]~s~ Da vao ca truc & trang bi!");
            break;
        }
        case CMD_OFF_DUTY: {
            gState.onDuty = false;
            CleanupCallout(false);
            CleanupSupportUnits();
            if (gState.k9Blip != 0) { N::REMOVE_BLIP(&gState.k9Blip); gState.k9Blip = 0; }
            ReleaseEntity(gState.k9Ped);
            N::SET_MAX_WANTED_LEVEL(5);
            N::SET_POLICE_IGNORE_PLAYER(player, 0);
            SetMsg("10-7 Da ket thuc ca truc.", "~y~[LSPD 10-7]~s~ Da nghi ca truc.");
            break;
        }
        case CMD_STEP_OUT: {
            if (!gState.onDuty || gState.suspectPed == 0 || !N::DOES_ENTITY_EXIST(gState.suspectPed)) {
                SetMsg("Chua co tai xe nao de yeu cau xuong xe."); break;
            }
            if (gState.suspectVeh != 0 && N::DOES_ENTITY_EXIST(gState.suspectVeh)) {
                N::TASK_LEAVE_VEHICLE(gState.suspectPed, gState.suspectVeh, 0);
            }
            if (gState.suspectRecord >= 2 && (std::rand() % 3 == 0)) {
                N::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(gState.suspectPed, 0);
                if (gState.suspectRecord == 3) {
                    N::GIVE_WEAPON_TO_PED(gState.suspectPed, Joaat("WEAPON_PISTOL"), 40, 0, 1);
                    N::TASK_COMBAT_PED(gState.suspectPed, ped);
                    N::PLAY_SOUND_FRONTEND("5_SEC_WARNING", "HUD_MINI_GAME_SOUNDSET");
                    SetMsg("CANH BAO 10-32! Doi tuong RUT SUNG chong tra!", "~r~[10-32 KHAN CAP]~s~ Doi tuong rut sung chong tra!");
                } else {
                    N::TASK_SMART_FLEE_PED(gState.suspectPed, ped, 250.0f);
                    SetMsg("10-80! Doi tuong bo chay bo! Dung Taser hoac K9!", "~r~[10-80]~s~ Nghi pham bo chay bo!");
                }
            } else {
                SetMsg("Tai xe da buoc ra khoi xe. Co the KHAM NGUOI hoac CONG TAY.", "~b~[10-11]~s~ Tai xe da buoc ra le duong.");
            }
            break;
        }
        case CMD_KNEEL_SURRENDER: {
            if (!gState.onDuty || gState.suspectPed == 0 || !N::DOES_ENTITY_EXIST(gState.suspectPed)) {
                SetMsg("Chua co nghi pham de yeu cau quy goi."); break;
            }
            N::REQUEST_ANIM_DICT("random@arrests");
            N::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(gState.suspectPed, 1);
            N::REMOVE_ALL_PED_WEAPONS(gState.suspectPed);
            N::CLEAR_PED_TASKS_IMMEDIATELY(gState.suspectPed);
            if (N::HAS_ANIM_DICT_LOADED("random@arrests")) {
                N::TASK_PLAY_ANIM(gState.suspectPed, "random@arrests", "kneeling_arrest_idle", 4.0f, -4.0f, -1, 1, 0.0f);
            } else {
                N::TASK_HANDS_UP(gState.suspectPed, 60000, ped);
            }
            SetMsg("Nghi pham da quy goi dau hang! Lai gan bam CONG TAY.", "~g~[10-15]~s~ Nghi pham da quy goi chap tay sau gay!");
            break;
        }
        case CMD_CODE2_SIREN: {
            int cv = N::GET_VEHICLE_PED_IS_IN(ped, 0);
            if (cv == 0) cv = gState.patrolCar;
            if (cv == 0 || !N::DOES_ENTITY_EXIST(cv)) { SetMsg("Ban can o gan hoac trong xe tuan tra."); break; }
            if (gState.sirenSoundId != -1) {
                N::STOP_SOUND(gState.sirenSoundId);
                N::RELEASE_SOUND_ID(gState.sirenSoundId);
                gState.sirenSoundId = -1;
            }
            gState.sirenMode = (gState.sirenMode + 1) % 5;
            if (gState.sirenMode == 0) {
                N::SET_VEHICLE_SIREN(cv, 0);
                N::SET_VEHICLE_HAS_MUTED_SIRENS(cv, 0);
                SetMsg("COI ELS: TAT DEN & COI", "~w~[ELS]~s~ Da tat den & coi.");
            } else if (gState.sirenMode == 1) {
                N::SET_VEHICLE_SIREN(cv, 1);
                N::SET_VEHICLE_HAS_MUTED_SIRENS(cv, 1);
                SetMsg("COI ELS: CODE 2 (Chi nhay den)", "~b~[ELS CODE 2]~s~ Chi nhay den, tat tieng coi.");
            } else {
                N::SET_VEHICLE_SIREN(cv, 1);
                N::SET_VEHICLE_HAS_MUTED_SIRENS(cv, 1);
                gState.sirenSoundId = N::GET_SOUND_ID();
                const char* snd = (gState.sirenMode == 2) ? "VEHICLES_HORNS_SIREN_1"
                                : (gState.sirenMode == 3) ? "VEHICLES_HORNS_SIREN_2"
                                : "VEHICLES_HORNS_POLICE_WARNING";
                N::PLAY_SOUND_FROM_ENTITY(gState.sirenSoundId, snd, cv, nullptr);
                const char* lbl = (gState.sirenMode == 2) ? "CODE 3 - WAIL (Hu dai)"
                                : (gState.sirenMode == 3) ? "CODE 3 - YELP (Hu nhanh)"
                                : "CODE 3 - PRIORITY (Vuot nga tu)";
                char msg[96];
                std::snprintf(msg, sizeof(msg), "COI ELS: %s", lbl);
                SetMsg(msg, msg);
            }
            break;
        }
        case CMD_AIRHORN: {
            int cv = N::GET_VEHICLE_PED_IS_IN(ped, 0);
            if (cv == 0) cv = gState.patrolCar;
            if (cv == 0 || !N::DOES_ENTITY_EXIST(cv)) { SetMsg("Ban can o gan hoac trong xe tuan tra."); break; }
            if (gState.airhornSoundId != -1) {
                N::STOP_SOUND(gState.airhornSoundId);
                N::RELEASE_SOUND_ID(gState.airhornSoundId);
                gState.airhornSoundId = -1;
            }
            gState.airhornSoundId = N::GET_SOUND_ID();
            N::PLAY_SOUND_FROM_ENTITY(gState.airhornSoundId, "SIRENS_AIRHORN", cv, nullptr);
            gState.airhornStopSec = NowSec() + 1.2;
            SetMsg("COI HOI (AIRHORN)!", "~y~[AIRHORN]~s~ Coi hoi mo duong!");
            break;
        }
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
                gState.nextAutoCalloutSec = NowSec() + 60.0;
                SetMsg("Dang vao ca truc LSPD...", "~b~[LSPD]~s~ Dang vao ca truc & goi xe tuan tra...");
            } else {
                CleanupCallout(false);
                CleanupSupportUnits();
                if (gState.k9Blip != 0) { N::REMOVE_BLIP(&gState.k9Blip); gState.k9Blip = 0; }
                ReleaseEntity(gState.k9Ped);
                N::SET_MAX_WANTED_LEVEL(5);
                N::SET_POLICE_IGNORE_PLAYER(player, 0);
                SetMsg("Da ket thuc ca truc.", "~y~[LSPD]~s~ Da ket thuc ca truc.");
            }
            break;
        }
        case CMD_TOGGLE_AUTO: {
            gState.autoDispatch = !gState.autoDispatch;
            gState.nextAutoCalloutSec = NowSec() + 90.0;
            SetMsg(gState.autoDispatch ? "Auto Dispatch: BAT (nghi 90s sau moi vu)" : "Auto Dispatch: TAT (chi nhan khi bam CALLOUT)");
            break;
        }
        case CMD_DISPATCH_CALLOUT: {
            if (!gState.onDuty) { SetMsg("Hay bat ON/OFF DUTY truoc!"); break; }
            StartNewCallout();
            break;
        }
        case CMD_RADAR_ALPR: {
            int v = FindTargetVehicleAhead(ped);
            if (v == 0 || !N::DOES_ENTITY_EXIST(v)) { SetMsg("ALPR: Khong co xe nao trong tam 25m."); break; }
            const char* plate = N::GET_VEHICLE_NUMBER_PLATE_TEXT(v);
            if (!plate || !plate[0]) plate = "N/A";
            int kmh = static_cast<int>(N::GET_ENTITY_SPEED(v) * 3.6f);
            char buf[160], nbuf[180];
            std::snprintf(buf, sizeof(buf), "ALPR [%s] %d km/h%s", plate, kmh, kmh >= 85 ? " - VUOT TOC DO!" : " - OK");
            std::snprintf(nbuf, sizeof(nbuf), "~b~[RADAR]~s~ Bien so ~y~%s~s~ | %d km/h %s", plate, kmh, kmh >= 85 ? "~r~(VI PHAM)" : "~g~(OK)");
            SetMsg(buf, nbuf);
            break;
        }
        case CMD_TRAFFIC_STOP: {
            if (!gState.onDuty) { SetMsg("Hay bat ON/OFF DUTY truoc!"); break; }
            int targetVeh = 0;
            if (gState.suspectVeh != 0 && N::DOES_ENTITY_EXIST(gState.suspectVeh)) {
                auto pPos = N::GET_ENTITY_COORDS(ped);
                auto vPos = N::GET_ENTITY_COORDS(gState.suspectVeh);
                if (Dist3D(pPos, vPos) <= 45.0f) targetVeh = gState.suspectVeh;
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
                N::SET_VEHICLE_INDICATOR_LIGHTS(targetVeh, 0, 1);
                N::SET_VEHICLE_INDICATOR_LIGHTS(targetVeh, 1, 1);
                gState.suspectNameIdx = std::rand() % 8;
                gState.suspectBac = (gState.suspectRecord == 1 || gState.calloutType == 3) ? (9 + std::rand() % 11) : 0;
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
                std::snprintf(msg, sizeof(msg), "Da chan xe [%s]. Bam ID/FRISK, K9 SNIFF hoac ARREST.", plate);
                SetMsg(msg, "~b~[TRAFFIC STOP]~s~ Xe da dung! Kiem tra ID/FRISK hoac ARREST.");
            } else {
                SetMsg("Khong thay xe nao gan (< 30m) de chan.");
            }
            break;
        }
        case CMD_ID_FRISK: {
            if (!gState.onDuty || gState.suspectPed == 0 || !N::DOES_ENTITY_EXIST(gState.suspectPed)) {
                SetMsg("Chua co doi tuong nao de kiem tra ID."); break;
            }
            int r = gState.isTrafficStop ? gState.suspectRecord : 2;
            const char* citizens[] = {"Carlos Ramirez","Emily Brooks","Marcus Vance","David Tran","Sofia Reyes","Trevor Brooks","Jason Cole","Hannah Ortiz"};
            const char* cname = citizens[gState.suspectNameIdx % 8];
            char ibuf[180];
            if (r == 0) {
                std::snprintf(ibuf, sizeof(ibuf), "MDT %s | Bang lai: HOP LE | Con: 0.00%% | Sach se", cname);
                SetMsg(ibuf, "~g~[MDT]~s~ Giay to hop le, nong do con 0.00%, khong tang vat.");
            } else if (r == 1) {
                std::snprintf(ibuf, sizeof(ibuf), "MDT %s | Bang lai HET HAN | Con: 0.%02d%% -> Phat hoac Bat!", cname, gState.suspectBac);
                SetMsg(ibuf, "~y~[MDT]~s~ Vi pham bang lai / nong do con!");
            }
            else if (r == 2) {
                N::PLAY_SOUND_FRONTEND("5_SEC_WARNING", "HUD_MINI_GAME_SOUNDSET");
                SetMsg("MDT: DANG BI TRUY NA -> Bam ARREST ngay!", "~r~[MDT]~s~ Doi tuong DANG BI TRUY NA!");
            } else {
                SetMsg("FRISK: Phat hien MA TUY / SUNG LAU -> Bam ARREST!", "~r~[FRISK]~s~ Phat hien hang cam! Bat giu ngay!");
            }
            break;
        }
        case CMD_ARREST_CUFF: {
            if (!gState.onDuty) { SetMsg("Hay bat ON/OFF DUTY truoc!"); break; }
            if (gState.suspectPed == 0 || !N::DOES_ENTITY_EXIST(gState.suspectPed)) { SetMsg("Chua co nghi pham de cong tay."); break; }
            if (N::IS_ENTITY_DEAD(gState.suspectPed)) {
                AwardCashAndXp(800, 1);
                CleanupCallout(false);
                SetMsg("Nghi pham da tu vong. Hoan thanh vu an (+$800).", "~y~[LSPD]~s~ Vu an ket thuc (+$800).");
                break;
            }
            auto pPos = N::GET_ENTITY_COORDS(ped);
            auto sPos = N::GET_ENTITY_COORDS(gState.suspectPed);
            if (Dist3D(pPos, sPos) > 12.0f) { SetMsg("Lai gan nghi pham (< 12m) de cong tay!"); break; }
            if (N::IS_PED_IN_ANY_VEHICLE(gState.suspectPed, 0)) {
                int sv = N::GET_VEHICLE_PED_IS_IN(gState.suspectPed, 0);
                N::TASK_LEAVE_VEHICLE(gState.suspectPed, sv, 0);
            }
            N::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(gState.suspectPed, 1);
            N::REMOVE_ALL_PED_WEAPONS(gState.suspectPed);
            N::CLEAR_PED_TASKS_IMMEDIATELY(gState.suspectPed);
            N::REQUEST_ANIM_DICT("mp_arresting");
            N::SET_ENABLE_HANDCUFFS(gState.suspectPed, 1);
            if (N::HAS_ANIM_DICT_LOADED("mp_arresting")) {
                N::TASK_PLAY_ANIM(gState.suspectPed, "mp_arresting", "idle", 4.0f, -4.0f, -1, 49, 0.0f);
            }
            N::TASK_FOLLOW_TO_OFFSET_OF_ENTITY(gState.suspectPed, ped, 0.0f, -1.6f, 0.0f, 1.5f, -1, 1.5f, 1);
            gState.suspectCuffed = true;
            SetMsg("Da cong tay! Nghi pham dang di theo -> Bam ESCORT hoac TRANSPORT.",
                   "~g~[LSPD]~s~ Da cong tay! Bam ESCORT hoac TRANSPORT.");
            break;
        }
        case CMD_ESCORT_VEHICLE: {
            if (!gState.onDuty || !gState.suspectCuffed || gState.suspectPed == 0 || !N::DOES_ENTITY_EXIST(gState.suspectPed)) {
                SetMsg("Hay cong tay nghi pham (ARREST) truoc."); break;
            }
            int targetVeh = N::GET_VEHICLE_PED_IS_IN(ped, 1);
            if (targetVeh == 0 || !N::DOES_ENTITY_EXIST(targetVeh)) targetVeh = gState.patrolCar;
            if (targetVeh == 0 || !N::DOES_ENTITY_EXIST(targetVeh)) { SetMsg("Khong tim thay xe tuan tra gan day."); break; }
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
                SetMsg("Hay cong tay (ARREST) truoc khi goi xe ap giai."); break;
            }
            gState.waitingTransport = true;
            gState.transportFinishSec = NowSec() + 8.0;
            N::REQUEST_MODEL(Joaat("police"));
            N::REQUEST_MODEL(Joaat("s_m_y_cop_01"));
            N::PLAY_SOUND_FRONTEND("5_SEC_WARNING", "HUD_MINI_GAME_SOUNDSET");
            SetMsg("Xe ap giai LSPD dang toi (6s)...", "~b~[TRANSPORT]~s~ Xe ap giai dang toi don nghi pham...");
            break;
        }
        case CMD_K9_TOGGLE: {
            if (!gState.onDuty) { SetMsg("Hay bat ON/OFF DUTY truoc!"); break; }
            if (gState.k9Ped != 0 && N::DOES_ENTITY_EXIST(gState.k9Ped)) {
                if (gState.k9Blip != 0) { N::REMOVE_BLIP(&gState.k9Blip); gState.k9Blip = 0; }
                N::DELETE_PED(&gState.k9Ped);
                gState.k9Ped = 0;
                SetMsg("Da cho cho nghiep vu K9 ve tram.");
            } else {
                N::REQUEST_MODEL(Joaat("a_c_rottweiler"));
                gState.waitingK9Spawn = true;
                SetMsg("Dang goi cho nghiep vu K9...");
            }
            break;
        }
        case CMD_K9_ATTACK: {
            if (gState.k9Ped == 0 || !N::DOES_ENTITY_EXIST(gState.k9Ped)) { SetMsg("Hay goi K9 PARTNER truoc!"); break; }
            if (gState.suspectPed == 0 || !N::DOES_ENTITY_EXIST(gState.suspectPed)) { SetMsg("Chua co nghi pham de K9 tan cong."); break; }
            N::CLEAR_PED_TASKS_IMMEDIATELY(gState.k9Ped);
            N::TASK_COMBAT_PED(gState.k9Ped, gState.suspectPed);
            SetMsg("K9 dang lao toi khong che nghi pham!", "~b~[K9]~s~ Cho nghiep vu dang truy duoi nghi pham!");
            break;
        }
        case CMD_K9_SNIFF: {
            if (gState.k9Ped == 0 || !N::DOES_ENTITY_EXIST(gState.k9Ped)) { SetMsg("Hay goi K9 PARTNER truoc!"); break; }
            if (gState.suspectPed == 0 && gState.suspectVeh == 0) { SetMsg("Chua co xe/doi tuong de K9 danh hoi."); break; }
            bool hasDrugs = (gState.suspectRecord >= 2 || !gState.isTrafficStop);
            if (hasDrugs) {
                N::PLAY_SOUND_FRONTEND("5_SEC_WARNING", "HUD_MINI_GAME_SOUNDSET");
                SetMsg("K9 SUA CANH BAO! Phat hien MA TUY trong xe -> ARREST!",
                       "~r~[K9 SNIFF]~s~ Cho K9 phat hien hang cam trong xe!");
            } else {
                SetMsg("K9 danh hoi: Khong phat hien chat cam.", "~g~[K9 SNIFF]~s~ Xe sach se, khong co chat cam.");
            }
            break;
        }
        case CMD_AIR1_HELI: {
            if (!gState.onDuty) { SetMsg("Hay bat ON/OFF DUTY truoc!"); break; }
            N::REQUEST_MODEL(Joaat("polmav"));
            N::REQUEST_MODEL(Joaat("s_m_y_cop_01"));
            gState.waitingAir1Spawn = true;
            SetMsg("Dang dieu dong truc thang Air-1...", "~b~[AIR-1]~s~ Truc thang tuan tra dang cat canh!");
            break;
        }
        case CMD_ROADBLOCK: {
            if (!gState.onDuty) { SetMsg("Hay bat ON/OFF DUTY truoc!"); break; }
            N::REQUEST_MODEL(Joaat("police3"));
            N::REQUEST_MODEL(Joaat("s_m_y_cop_01"));
            N::REQUEST_MODEL(Joaat("p_ld_stinger_s"));
            gState.waitingRoadblockSpawn = true;
            SetMsg("Dang lap chot chan duong (2 xe + dinh chong)...", "~b~[ROADBLOCK]~s~ Dang lap chot chan phia truoc!");
            break;
        }
        case CMD_EMS_TOW: {
            if (!gState.onDuty) { SetMsg("Hay bat ON/OFF DUTY truoc!"); break; }
            if (gState.suspectVeh != 0 && N::DOES_ENTITY_EXIST(gState.suspectVeh)) {
                gState.waitingTowFinish = true;
                gState.towFinishSec = NowSec() + 4.0;
                SetMsg("Xe cau TOW dang toi don xe vi pham (4s)...", "~b~[TOW]~s~ Xe cuu ho dang cau xe vi pham di...");
            } else {
                N::REQUEST_MODEL(Joaat("ambulance"));
                N::REQUEST_MODEL(Joaat("s_m_m_paramedic_01"));
                gState.waitingEmsTowSpawn = true;
                SetMsg("Dang goi xe cap cuu EMS toi hien truong...", "~b~[EMS]~s~ Xe cuu thuong dang toi!");
            }
            break;
        }
        case CMD_SPIKE_STRIP: {
            if (!gState.onDuty) { SetMsg("Hay bat ON/OFF DUTY truoc!"); break; }
            N::REQUEST_MODEL(Joaat("p_ld_stinger_s"));
            gState.waitingSpikeSpawn = true;
            SetMsg("Dang rai dai dinh chong...");
            break;
        }
        case CMD_CALL_BACKUP: {
            if (!gState.onDuty) { SetMsg("Hay bat ON/OFF DUTY truoc!"); break; }
            N::REQUEST_MODEL(Joaat("police"));
            N::REQUEST_MODEL(Joaat("s_m_y_cop_01"));
            gState.waitingBackupSpawn = true;
            SetMsg("Dang goi 2 canh sat chi vien...", "~b~[DISPATCH]~s~ Chi vien LSPD dang toi!");
            break;
        }
        case CMD_CALL_SWAT: {
            if (!gState.onDuty) { SetMsg("Hay bat ON/OFF DUTY truoc!"); break; }
            N::REQUEST_MODEL(Joaat("fbi2"));
            N::REQUEST_MODEL(Joaat("s_m_y_swat_01"));
            gState.waitingSwatSpawn = true;
            SetMsg("Dang goi doi dac nhiem SWAT (4 nguoi)...", "~b~[SWAT]~s~ Dac nhiem NOOSE dang trien khai!");
            break;
        }
        case CMD_CYCLE_CAR: {
            if (!gState.onDuty) { SetMsg("Hay bat ON/OFF DUTY truoc!"); break; }
            gState.carIdx = (gState.carIdx + 1) % 5;
            gState.pendingCarModel = Joaat(kPatrolCars[gState.carIdx]);
            N::REQUEST_MODEL(gState.pendingCarModel);
            char msg[96];
            std::snprintf(msg, sizeof(msg), "Dang goi xe: %s", kPatrolCars[gState.carIdx]);
            SetMsg(msg);
            break;
        }
        case CMD_FIX_CAR: {
            int curVeh = N::GET_VEHICLE_PED_IS_IN(ped, 0);
            if (curVeh == 0) curVeh = gState.patrolCar;
            if (curVeh != 0 && N::DOES_ENTITY_EXIST(curVeh)) N::SET_VEHICLE_FIXED(curVeh);
            N::SET_PED_ARMOUR(ped, 100);
            SetMsg("Da sua xe tuan tra & nap day giap 100%!", "~g~[LSPD]~s~ Xe da sua & giap 100%!");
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
        case CMD_CLEAN_SCENE: {
            CleanupSupportUnits();
            SetMsg("Da don sach chot chan, truc thang & xe chi vien cu.");
            break;
        }
        case CMD_CLEAR_OR_TICKET: {
            if (gState.isTrafficStop && gState.suspectPed != 0) {
                gState.ticketsCount++;
                AwardCashAndXp(300, 1);
                if (gState.suspectVeh != 0 && N::DOES_ENTITY_EXIST(gState.suspectVeh)) {
                    N::SET_VEHICLE_ENGINE_ON(gState.suspectVeh, 1, 1, 0);
                    N::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(gState.suspectPed, 0);
                    N::TASK_VEHICLE_DRIVE_WANDER(gState.suspectPed, gState.suspectVeh, 18.0f, 786603);
                }
                CleanupCallout(false);
                SetMsg("Da phat nguoi (+$300) & cho xe di chuyen!", "~g~[LSPD]~s~ Da phat +$300!");
            } else {
                CleanupCallout(true);
            }
            break;
        }
    }
}

static void OnPoliceTick() {
    {
        std::lock_guard<std::mutex> lock(gCmdMutex);
        while (!gCmdQueue.empty()) {
            int cmd = gCmdQueue.front();
            gCmdQueue.pop();
            HandleCommand(cmd);
        }
    }

    if (NativeRegistry::Instance().Count() == 0) return;

    double now = NowSec();
    int player = N::PLAYER_ID();
    int ped = N::PLAYER_PED_ID();

    // Never wanted every 1s real time
    if (gState.onDuty && (now - gState.lastWantedClearSec >= 1.0)) {
        gState.lastWantedClearSec = now;
        N::CLEAR_PLAYER_WANTED_LEVEL(player);
    }

    // Strict Single-Case Auto Dispatch (real 90s cooldown, never overlaps)
    if (gState.onDuty && gState.autoDispatch && !HasActiveCase() && now >= gState.nextAutoCalloutSec) {
        StartNewCallout();
    }

    // Pending uniform
    if (gState.pendingDutyModel != 0 && N::HAS_MODEL_LOADED(gState.pendingDutyModel)) {
        N::SET_PLAYER_MODEL(player, gState.pendingDutyModel);
        N::SET_MODEL_AS_NO_LONGER_NEEDED(gState.pendingDutyModel);
        gState.pendingDutyModel = 0;
        ped = N::PLAYER_PED_ID();
        N::SET_PED_AS_COP(ped, 1);
        N::REQUEST_ANIM_DICT("mp_arresting");
        N::REQUEST_ANIM_DICT("random@arrests");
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
        gState.patrolCar = N::CREATE_VEHICLE(gState.pendingCarModel,
            pos.x - std::sin(rad) * 5.0f, pos.y + std::cos(rad) * 5.0f, pos.z + 0.5f, h);
        N::SET_MODEL_AS_NO_LONGER_NEEDED(gState.pendingCarModel);
        gState.pendingCarModel = 0;
        SetMsg("Xe tuan tra san sang! Bam CALLOUT hoac PULL OVER.", "~g~[LSPD]~s~ Xe tuan tra san sang!");
    }

    // Pending K9
    if (gState.waitingK9Spawn && N::HAS_MODEL_LOADED(Joaat("a_c_rottweiler"))) {
        auto pos = N::GET_ENTITY_COORDS(ped);
        gState.k9Ped = N::CREATE_PED(28, Joaat("a_c_rottweiler"), pos.x + 1.5f, pos.y + 1.5f, pos.z, 0.0f);
        N::SET_ENTITY_INVINCIBLE(gState.k9Ped, 1);
        N::SET_PED_AS_COP(gState.k9Ped, 1);
        N::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(gState.k9Ped, 1);
        N::TASK_FOLLOW_TO_OFFSET_OF_ENTITY(gState.k9Ped, ped, 1.2f, -1.2f, 0.0f, 3.0f, -1, 1.5f, 1);
        gState.k9Blip = N::ADD_BLIP_FOR_ENTITY(gState.k9Ped);
        N::SET_BLIP_COLOUR(gState.k9Blip, 3);
        N::SET_MODEL_AS_NO_LONGER_NEEDED(Joaat("a_c_rottweiler"));
        gState.waitingK9Spawn = false;
        SetMsg("Cho nghiep vu K9 da san sang ben canh ban!", "~g~[K9]~s~ Cho nghiep vu da vao doi hinh!");
    }

    // Pending Air-1 Helicopter
    if (gState.waitingAir1Spawn && N::HAS_MODEL_LOADED(Joaat("polmav")) && N::HAS_MODEL_LOADED(Joaat("s_m_y_cop_01"))) {
        if (gState.air1Blip != 0) { N::REMOVE_BLIP(&gState.air1Blip); gState.air1Blip = 0; }
        ReleaseEntity(gState.air1Pilot); ReleaseEntity(gState.air1Gunner); ReleaseEntity(gState.air1Heli);
        int target = (gState.suspectPed != 0 && N::DOES_ENTITY_EXIST(gState.suspectPed)) ? gState.suspectPed : ped;
        auto tPos = N::GET_ENTITY_COORDS(target);
        gState.air1Heli = N::CREATE_VEHICLE(Joaat("polmav"), tPos.x + 20.0f, tPos.y + 20.0f, tPos.z + 65.0f, 0.0f);
        N::SET_VEHICLE_ENGINE_ON(gState.air1Heli, 1, 1, 0);
        N::SET_VEHICLE_SEARCHLIGHT(gState.air1Heli, 1, 1);
        gState.air1Pilot = N::CREATE_PED(6, Joaat("s_m_y_cop_01"), tPos.x, tPos.y, tPos.z + 65.0f, 0.0f);
        gState.air1Gunner = N::CREATE_PED(6, Joaat("s_m_y_cop_01"), tPos.x, tPos.y, tPos.z + 65.0f, 0.0f);
        N::SET_PED_AS_COP(gState.air1Pilot, 1);
        N::SET_PED_AS_COP(gState.air1Gunner, 1);
        N::GIVE_WEAPON_TO_PED(gState.air1Gunner, Joaat("WEAPON_CARBINERIFLE"), 500, 0, 1);
        N::TASK_WARP_PED_INTO_VEHICLE(gState.air1Pilot, gState.air1Heli, -1);
        N::TASK_WARP_PED_INTO_VEHICLE(gState.air1Gunner, gState.air1Heli, 1);
        N::TASK_HELI_CHASE(gState.air1Pilot, target, 0.0f, 0.0f, 45.0f);
        if (target != ped) N::TASK_COMBAT_PED(gState.air1Gunner, target);
        gState.air1Blip = N::ADD_BLIP_FOR_ENTITY(gState.air1Heli);
        N::SET_BLIP_SPRITE(gState.air1Blip, 43);
        N::SET_BLIP_COLOUR(gState.air1Blip, 3);
        N::SET_MODEL_AS_NO_LONGER_NEEDED(Joaat("polmav"));
        N::SET_MODEL_AS_NO_LONGER_NEEDED(Joaat("s_m_y_cop_01"));
        gState.waitingAir1Spawn = false;
        SetMsg("Truc thang Air-1 dang bam sat muc tieu tren khong!", "~b~[AIR-1]~s~ Truc thang da bat den pha bam duoi!");
    }

    // Pending Roadblock (2 cruisers + 2 cops + spike strip ahead)
    if (gState.waitingRoadblockSpawn && N::HAS_MODEL_LOADED(Joaat("police3")) &&
        N::HAS_MODEL_LOADED(Joaat("s_m_y_cop_01")) && N::HAS_MODEL_LOADED(Joaat("p_ld_stinger_s"))) {
        int ref = (gState.suspectVeh != 0 && N::DOES_ENTITY_EXIST(gState.suspectVeh)) ? gState.suspectVeh : ped;
        auto rPos = N::GET_ENTITY_COORDS(ref);
        float h = N::GET_ENTITY_HEADING(ref);
        float rad = h * 3.14159265f / 180.0f;
        rage::Vector3 target(rPos.x - std::sin(rad) * 85.0f, rPos.y + std::cos(rad) * 85.0f, rPos.z), rp;
        if (N::GET_CLOSEST_VEHICLE_NODE(target.x, target.y, target.z, &rp)) target = rp;

        int v1 = N::CREATE_VEHICLE(Joaat("police3"), target.x - 3.5f, target.y, target.z + 0.4f, h + 75.0f);
        int v2 = N::CREATE_VEHICLE(Joaat("police3"), target.x + 3.5f, target.y, target.z + 0.4f, h - 75.0f);
        N::SET_VEHICLE_SIREN(v1, 1); N::SET_VEHICLE_SIREN(v2, 1);
        gState.supportEntities.push_back(v1);
        gState.supportEntities.push_back(v2);

        for (int i = 0; i < 2; ++i) {
            int c = N::CREATE_PED(6, Joaat("s_m_y_cop_01"), target.x + (i ? 4.5f : -4.5f), target.y - 2.0f, target.z + 0.4f, h);
            N::SET_PED_AS_COP(c, 1); N::SET_PED_ARMOUR(c, 100);
            N::GIVE_WEAPON_TO_PED(c, Joaat("WEAPON_CARBINERIFLE"), 180, 0, 1);
            if (gState.suspectPed != 0 && N::DOES_ENTITY_EXIST(gState.suspectPed)) N::TASK_COMBAT_PED(c, gState.suspectPed);
            gState.supportEntities.push_back(c);
        }
        if (gState.spikeObj != 0 && N::DOES_ENTITY_EXIST(gState.spikeObj)) N::DELETE_OBJECT(&gState.spikeObj);
        gState.spikeObj = N::CREATE_OBJECT(Joaat("p_ld_stinger_s"), target.x, target.y, target.z - 0.5f);
        gState.spikePos = target;
        gState.spikePopped = false;

        N::SET_MODEL_AS_NO_LONGER_NEEDED(Joaat("police3"));
        N::SET_MODEL_AS_NO_LONGER_NEEDED(Joaat("s_m_y_cop_01"));
        N::SET_MODEL_AS_NO_LONGER_NEEDED(Joaat("p_ld_stinger_s"));
        gState.waitingRoadblockSpawn = false;
        SetMsg("Da lap chot chan duong + dinh chong phia truoc 85m!", "~b~[ROADBLOCK]~s~ Chot chan da san sang!");
    }

    // Pending EMS Ambulance
    if (gState.waitingEmsTowSpawn && N::HAS_MODEL_LOADED(Joaat("ambulance")) && N::HAS_MODEL_LOADED(Joaat("s_m_m_paramedic_01"))) {
        auto pPos = N::GET_ENTITY_COORDS(ped);
        rage::Vector3 sp(pPos.x + 18.0f, pPos.y + 18.0f, pPos.z), rp;
        if (N::GET_CLOSEST_VEHICLE_NODE(sp.x, sp.y, sp.z, &rp)) sp = rp;
        int amb = N::CREATE_VEHICLE(Joaat("ambulance"), sp.x, sp.y, sp.z + 0.5f, 0.0f);
        N::SET_VEHICLE_SIREN(amb, 1);
        int doc = N::CREATE_PED(6, Joaat("s_m_m_paramedic_01"), sp.x + 2.0f, sp.y, sp.z + 0.5f, 0.0f);
        gState.supportEntities.push_back(amb);
        gState.supportEntities.push_back(doc);
        N::SET_MODEL_AS_NO_LONGER_NEEDED(Joaat("ambulance"));
        N::SET_MODEL_AS_NO_LONGER_NEEDED(Joaat("s_m_m_paramedic_01"));
        gState.waitingEmsTowSpawn = false;
        SetMsg("Xe cuu thuong EMS & bac si da toi hien truong!", "~g~[EMS]~s~ Doi cuu thuong da co mat!");
    }

    // Pending Spike Strip
    if (gState.waitingSpikeSpawn && N::HAS_MODEL_LOADED(Joaat("p_ld_stinger_s"))) {
        if (gState.spikeObj != 0 && N::DOES_ENTITY_EXIST(gState.spikeObj)) N::DELETE_OBJECT(&gState.spikeObj);
        auto pos = N::GET_ENTITY_COORDS(ped);
        float h = N::GET_ENTITY_HEADING(ped);
        float rad = h * 3.14159265f / 180.0f;
        float sx = pos.x - std::sin(rad) * 4.0f, sy = pos.y + std::cos(rad) * 4.0f;
        gState.spikeObj = N::CREATE_OBJECT(Joaat("p_ld_stinger_s"), sx, sy, pos.z - 0.9f);
        gState.spikePos = rage::Vector3(sx, sy, pos.z);
        gState.spikePopped = false;
        gState.waitingSpikeSpawn = false;
        N::SET_MODEL_AS_NO_LONGER_NEEDED(Joaat("p_ld_stinger_s"));
        SetMsg("Da rai dai dinh chong!", "~g~[LSPD]~s~ Da rai dai dinh chong!");
    }

    // Pending Callout spawn (9 types)
    if (gState.waitingCalloutSpawn) {
        bool pedOk = N::HAS_MODEL_LOADED(gState.pendingSuspectModel) != 0;
        bool vehOk = (gState.pendingSuspectVehModel == 0) || (N::HAS_MODEL_LOADED(gState.pendingSuspectVehModel) != 0);
        bool extOk = (gState.pendingExtraModel == 0) || (N::HAS_MODEL_LOADED(gState.pendingExtraModel) != 0);
        if (pedOk && vehOk && extOk) {
            auto pPos = N::GET_ENTITY_COORDS(ped);
            float angle = (std::rand() % 360) * 3.14159265f / 180.0f;
            float dist = 130.0f + (std::rand() % 90);
            rage::Vector3 nodePos(pPos.x + std::cos(angle) * dist, pPos.y + std::sin(angle) * dist, pPos.z), rp;
            if (N::GET_CLOSEST_VEHICLE_NODE(nodePos.x, nodePos.y, nodePos.z, &rp)) nodePos = rp;

            if (gState.calloutType == 6) { // Bank truck heist
                gState.suspectVeh = N::CREATE_VEHICLE(gState.pendingSuspectVehModel, nodePos.x, nodePos.y, nodePos.z + 0.5f, 0.0f);
                gState.suspectPed = N::CREATE_PED(26, gState.pendingSuspectModel, nodePos.x + 2.0f, nodePos.y, nodePos.z + 0.5f, 0.0f);
                gState.suspectPed2 = N::CREATE_PED(26, gState.pendingSuspectModel, nodePos.x - 2.0f, nodePos.y, nodePos.z + 0.5f, 0.0f);
                gState.suspectPed3 = N::CREATE_PED(26, gState.pendingSuspectModel, nodePos.x, nodePos.y + 2.0f, nodePos.z + 0.5f, 0.0f);
                N::TASK_WARP_PED_INTO_VEHICLE(gState.suspectPed, gState.suspectVeh, -1);
                N::TASK_WARP_PED_INTO_VEHICLE(gState.suspectPed2, gState.suspectVeh, 0);
                N::TASK_WARP_PED_INTO_VEHICLE(gState.suspectPed3, gState.suspectVeh, 1);
                N::GIVE_WEAPON_TO_PED(gState.suspectPed, Joaat("WEAPON_CARBINERIFLE"), 180, 0, 1);
                N::GIVE_WEAPON_TO_PED(gState.suspectPed2, Joaat("WEAPON_CARBINERIFLE"), 180, 0, 1);
                N::GIVE_WEAPON_TO_PED(gState.suspectPed3, Joaat("WEAPON_PUMPSHOTGUN"), 60, 0, 1);
                N::TASK_VEHICLE_DRIVE_WANDER(gState.suspectPed, gState.suspectVeh, 28.0f, 786468);
                SetMsg("CALLOUT: Cuop xe cho tien boc thep (3 ten co sung)! Goi SWAT + Air-1!",
                       "~r~[HEIST]~s~ Cuop xe cho tien Stockade! Goi SWAT & Air-1!");
            } else if (gState.calloutType == 7) { // Hostage rescue
                gState.suspectPed = N::CREATE_PED(26, gState.pendingSuspectModel, nodePos.x, nodePos.y, nodePos.z + 0.5f, 0.0f);
                gState.hostagePed = N::CREATE_PED(5, gState.pendingExtraModel, nodePos.x + 2.2f, nodePos.y, nodePos.z + 0.5f, 0.0f);
                N::GIVE_WEAPON_TO_PED(gState.suspectPed, Joaat("WEAPON_PISTOL"), 80, 0, 1);
                N::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(gState.hostagePed, 1);
                N::TASK_HANDS_UP(gState.hostagePed, 120000, gState.suspectPed);
                N::TASK_COMBAT_PED(gState.suspectPed, ped);
                gState.hostageBlip = N::ADD_BLIP_FOR_ENTITY(gState.hostagePed);
                N::SET_BLIP_COLOUR(gState.hostageBlip, 2);
                SetMsg("CALLOUT: Giai cuu con tin (cham XANH)! Ha ten bat coc, bao ve con tin!",
                       "~r~[HOSTAGE]~s~ Giai cuu con tin! Bao ve cham xanh!");
            } else if (gState.calloutType == 8) { // Illegal street race
                gState.suspectVeh = N::CREATE_VEHICLE(gState.pendingSuspectVehModel, nodePos.x, nodePos.y, nodePos.z + 0.5f, 0.0f);
                gState.suspectVeh2 = N::CREATE_VEHICLE(gState.pendingExtraModel, nodePos.x + 4.5f, nodePos.y + 4.5f, nodePos.z + 0.5f, 0.0f);
                gState.suspectPed = N::CREATE_PED(26, gState.pendingSuspectModel, nodePos.x, nodePos.y, nodePos.z + 0.5f, 0.0f);
                gState.suspectPed2 = N::CREATE_PED(26, gState.pendingSuspectModel, nodePos.x + 4.5f, nodePos.y, nodePos.z + 0.5f, 0.0f);
                N::TASK_WARP_PED_INTO_VEHICLE(gState.suspectPed, gState.suspectVeh, -1);
                N::TASK_WARP_PED_INTO_VEHICLE(gState.suspectPed2, gState.suspectVeh2, -1);
                N::TASK_VEHICLE_DRIVE_WANDER(gState.suspectPed, gState.suspectVeh, 46.0f, 786468);
                N::TASK_VEHICLE_DRIVE_WANDER(gState.suspectPed2, gState.suspectVeh2, 46.0f, 786468);
                SetMsg("CALLOUT: Dua xe trai phep (2 sieu xe)! Dung ROADBLOCK / SPIKE STRIP!",
                       "~r~[STREET RACE]~s~ 2 sieu xe dang dua trai phep!");
            } else if (gState.pendingSuspectVehModel != 0) {
                gState.suspectVeh = N::CREATE_VEHICLE(gState.pendingSuspectVehModel, nodePos.x, nodePos.y, nodePos.z + 0.5f, 0.0f);
                gState.suspectPed = N::CREATE_PED(26, gState.pendingSuspectModel, nodePos.x + 2.0f, nodePos.y, nodePos.z + 0.5f, 0.0f);
                N::TASK_WARP_PED_INTO_VEHICLE(gState.suspectPed, gState.suspectVeh, -1);
                if (gState.calloutType == 2) {
                    gState.suspectPed2 = N::CREATE_PED(26, gState.pendingSuspectModel, nodePos.x - 2.0f, nodePos.y, nodePos.z + 0.5f, 0.0f);
                    N::TASK_WARP_PED_INTO_VEHICLE(gState.suspectPed2, gState.suspectVeh, 0);
                    N::GIVE_WEAPON_TO_PED(gState.suspectPed, Joaat("WEAPON_MICROSMG"), 120, 0, 1);
                    N::GIVE_WEAPON_TO_PED(gState.suspectPed2, Joaat("WEAPON_MICROSMG"), 120, 0, 1);
                    N::TASK_VEHICLE_DRIVE_WANDER(gState.suspectPed, gState.suspectVeh, 34.0f, 786468);
                    SetMsg("CALLOUT: Bang dang co sung (2 ten) bo chay!", "~r~[CALLOUT]~s~ Bang dang co vu khi bo chay!");
                } else if (gState.calloutType == 3) {
                    N::TASK_VEHICLE_DRIVE_WANDER(gState.suspectPed, gState.suspectVeh, 16.0f, 786468);
                    SetMsg("CALLOUT: Tai xe say xin! Lai gan bam PULL OVER.", "~y~[CALLOUT]~s~ Tai xe say xin nguy hiem!");
                } else {
                    N::TASK_VEHICLE_DRIVE_WANDER(gState.suspectPed, gState.suspectVeh, gState.calloutType == 5 ? 44.0f : 32.0f, 786468);
                    SetMsg(gState.calloutType == 5 ? "CALLOUT: Sieu xe bi danh cap! Dung ROADBLOCK/SPIKE." : "CALLOUT: Xe bo chay toc do cao!",
                           "~r~[CALLOUT]~s~ Xe bo chay! Theo cham do GPS.");
                }
            } else {
                gState.suspectPed = N::CREATE_PED(26, gState.pendingSuspectModel, nodePos.x, nodePos.y, nodePos.z + 0.5f, 0.0f);
                if (gState.calloutType == 4) {
                    N::TASK_SMART_FLEE_PED(gState.suspectPed, ped, 250.0f);
                    SetMsg("CALLOUT: Toi pham truy na chay bo! Dung K9 ATTACK hoac Taser.", "~y~[CALLOUT]~s~ Toi pham chay bo!");
                } else {
                    N::GIVE_WEAPON_TO_PED(gState.suspectPed, Joaat("WEAPON_PISTOL"), 80, 0, 1);
                    N::TASK_COMBAT_PED(gState.suspectPed, ped);
                    SetMsg("CALLOUT: Doi tuong co vu khi nguy hiem!", "~r~[CALLOUT]~s~ Doi tuong co vu khi!");
                }
            }

            auto MarkMission = [](int e) {
                if (e != 0 && N::DOES_ENTITY_EXIST(e)) N::SET_ENTITY_AS_MISSION_ENTITY(e, 1, 1);
            };
            MarkMission(gState.suspectPed);
            MarkMission(gState.suspectPed2);
            MarkMission(gState.suspectPed3);
            MarkMission(gState.hostagePed);
            MarkMission(gState.suspectVeh);
            MarkMission(gState.suspectVeh2);
            SafeRemoveBlip(gState.suspectBlip);
            gState.suspectBlip = N::ADD_BLIP_FOR_ENTITY(gState.suspectPed);
            N::SET_BLIP_COLOUR(gState.suspectBlip, 1);
            N::SET_BLIP_ROUTE(gState.suspectBlip, 1);

            N::SET_MODEL_AS_NO_LONGER_NEEDED(gState.pendingSuspectModel);
            if (gState.pendingSuspectVehModel != 0) N::SET_MODEL_AS_NO_LONGER_NEEDED(gState.pendingSuspectVehModel);
            if (gState.pendingExtraModel != 0) N::SET_MODEL_AS_NO_LONGER_NEEDED(gState.pendingExtraModel);
            gState.waitingCalloutSpawn = false;
        }
    }

    // Pending Backup & SWAT
    if (gState.waitingBackupSpawn && N::HAS_MODEL_LOADED(Joaat("police")) && N::HAS_MODEL_LOADED(Joaat("s_m_y_cop_01"))) {
        auto pPos = N::GET_ENTITY_COORDS(ped);
        rage::Vector3 sp(pPos.x + 22.0f, pPos.y + 22.0f, pPos.z), rp;
        if (N::GET_CLOSEST_VEHICLE_NODE(sp.x, sp.y, sp.z, &rp)) sp = rp;
        int bv = N::CREATE_VEHICLE(Joaat("police"), sp.x, sp.y, sp.z + 0.5f, 0.0f);
        N::SET_VEHICLE_SIREN(bv, 1);
        gState.supportEntities.push_back(bv);
        for (int i = 0; i < 2; ++i) {
            int c = N::CREATE_PED(6, Joaat("s_m_y_cop_01"), sp.x + (i ? 1.5f : -1.5f), sp.y, sp.z + 0.5f, 0.0f);
            N::SET_PED_AS_COP(c, 1); N::SET_PED_ARMOUR(c, 100);
            N::GIVE_WEAPON_TO_PED(c, Joaat("WEAPON_COMBATPISTOL"), 120, 0, 1);
            if (gState.suspectPed != 0 && N::DOES_ENTITY_EXIST(gState.suspectPed)) N::TASK_COMBAT_PED(c, gState.suspectPed);
            gState.supportEntities.push_back(c);
        }
        N::SET_MODEL_AS_NO_LONGER_NEEDED(Joaat("police"));
        N::SET_MODEL_AS_NO_LONGER_NEEDED(Joaat("s_m_y_cop_01"));
        gState.waitingBackupSpawn = false;
        SetMsg("2 canh sat chi vien da toi hien truong!", "~b~[LSPD]~s~ Chi vien da co mat!");
    }

    if (gState.waitingSwatSpawn && N::HAS_MODEL_LOADED(Joaat("fbi2")) && N::HAS_MODEL_LOADED(Joaat("s_m_y_swat_01"))) {
        auto pPos = N::GET_ENTITY_COORDS(ped);
        rage::Vector3 sp(pPos.x - 24.0f, pPos.y + 24.0f, pPos.z), rp;
        if (N::GET_CLOSEST_VEHICLE_NODE(sp.x, sp.y, sp.z, &rp)) sp = rp;
        int sv = N::CREATE_VEHICLE(Joaat("fbi2"), sp.x, sp.y, sp.z + 0.5f, 0.0f);
        N::SET_VEHICLE_SIREN(sv, 1);
        gState.supportEntities.push_back(sv);
        for (int i = 0; i < 4; ++i) {
            int c = N::CREATE_PED(6, Joaat("s_m_y_swat_01"), sp.x + (i - 1.5f) * 1.4f, sp.y, sp.z + 0.5f, 0.0f);
            N::SET_PED_AS_COP(c, 1); N::SET_PED_ARMOUR(c, 100);
            N::GIVE_WEAPON_TO_PED(c, Joaat("WEAPON_CARBINERIFLE"), 240, 0, 1);
            int tgt = (i >= 2 && gState.suspectPed2 != 0 && N::DOES_ENTITY_EXIST(gState.suspectPed2)) ? gState.suspectPed2 : gState.suspectPed;
            if (tgt != 0 && N::DOES_ENTITY_EXIST(tgt)) N::TASK_COMBAT_PED(c, tgt);
            gState.supportEntities.push_back(c);
        }
        N::SET_MODEL_AS_NO_LONGER_NEEDED(Joaat("fbi2"));
        N::SET_MODEL_AS_NO_LONGER_NEEDED(Joaat("s_m_y_swat_01"));
        gState.waitingSwatSpawn = false;
        SetMsg("Doi dac nhiem SWAT (4 nguoi) da trien khai!", "~b~[SWAT]~s~ NOOSE da toi hien truong!");
    }

    // Periodic 0.35s real-time checks (spike strip, auto-close dead suspect, transport, tow, drop-off)
    if (now - gState.lastCheckSec >= 0.35) {
        gState.lastCheckSec = now;

        if (gState.airhornSoundId != -1 && now >= gState.airhornStopSec) {
            N::STOP_SOUND(gState.airhornSoundId);
            N::RELEASE_SOUND_ID(gState.airhornSoundId);
            gState.airhornSoundId = -1;
        }

        // Spike Strip check
        if (gState.spikeObj != 0 && !gState.spikePopped &&
            gState.suspectVeh != 0 && N::DOES_ENTITY_EXIST(gState.suspectVeh)) {
            auto vPos = N::GET_ENTITY_COORDS(gState.suspectVeh);
            if (Dist3D(vPos, gState.spikePos) < 5.5f) {
                N::SET_VEHICLE_TYRE_BURST(gState.suspectVeh, 0, 1, 1000.0f);
                N::SET_VEHICLE_TYRE_BURST(gState.suspectVeh, 1, 1, 1000.0f);
                N::SET_VEHICLE_TYRE_BURST(gState.suspectVeh, 4, 1, 1000.0f);
                N::SET_VEHICLE_TYRE_BURST(gState.suspectVeh, 5, 1, 1000.0f);
                gState.spikePopped = true;
                SetMsg("TRUNG DINH! Xe nghi pham da no 4 lop!", "~g~[SPIKE]~s~ Xe nghi pham da can dinh no 4 lop!");
            }
        }

        // Auto-complete callout if primary suspect is dead (prevents stuck cases)
        if (!gState.isTrafficStop && !gState.waitingCalloutSpawn &&
            gState.suspectPed != 0 && N::DOES_ENTITY_EXIST(gState.suspectPed) &&
            N::IS_ENTITY_DEAD(gState.suspectPed)) {
            bool hostageAlive = (gState.hostagePed != 0 && N::DOES_ENTITY_EXIST(gState.hostagePed) && !N::IS_ENTITY_DEAD(gState.hostagePed));
            int bonus = hostageAlive ? 2500 : 1200;
            AwardCashAndXp(bonus, hostageAlive ? 2 : 1);
            CleanupCallout(false);
            char msg[128];
            std::snprintf(msg, sizeof(msg), hostageAlive
                ? "Giai cuu con tin thanh cong! Thuong +$%d"
                : "Nghi pham da bi ha guc! Dong vu an (+$%d).", bonus);
            SetMsg(msg, "~g~[LSPD]~s~ Hoan thanh vu an! Da cong tien thuong.");
        }

        // Transport completion
        if (gState.waitingTransport && now >= gState.transportFinishSec) {
            if (N::HAS_MODEL_LOADED(Joaat("police")) && N::HAS_MODEL_LOADED(Joaat("s_m_y_cop_01"))) {
                auto pPos = N::GET_ENTITY_COORDS(ped);
                rage::Vector3 sp(pPos.x + 12.0f, pPos.y + 12.0f, pPos.z), rp;
                if (N::GET_CLOSEST_VEHICLE_NODE(sp.x, sp.y, sp.z, &rp)) sp = rp;
                int tv = N::CREATE_VEHICLE(Joaat("police"), sp.x, sp.y, sp.z + 0.5f, 0.0f);
                int tc = N::CREATE_PED(6, Joaat("s_m_y_cop_01"), sp.x, sp.y, sp.z + 0.5f, 0.0f);
                N::SET_PED_AS_COP(tc, 1); N::SET_VEHICLE_SIREN(tv, 1);
                N::TASK_WARP_PED_INTO_VEHICLE(tc, tv, -1);
                if (gState.suspectPed != 0 && N::DOES_ENTITY_EXIST(gState.suspectPed)) {
                    N::TASK_WARP_PED_INTO_VEHICLE(gState.suspectPed, tv, 1);
                }
                N::TASK_VEHICLE_DRIVE_WANDER(tc, tv, 22.0f, 786603);
                gState.supportEntities.push_back(tv);
                gState.supportEntities.push_back(tc);
                N::SET_MODEL_AS_NO_LONGER_NEEDED(Joaat("police"));
                N::SET_MODEL_AS_NO_LONGER_NEEDED(Joaat("s_m_y_cop_01"));
            } else if (gState.suspectPed != 0 && N::DOES_ENTITY_EXIST(gState.suspectPed)) {
                N::DELETE_PED(&gState.suspectPed);
            }
            gState.arrestCount++;
            AwardCashAndXp(1500, 1);
            CleanupCallout(false, true);
            SetMsg("Xe ap giai da dua nghi pham ve don! (+$1,500)", "~g~[TRANSPORT]~s~ Ban giao thanh cong (+$1,500)!");
        }

        // Tow completion
        if (gState.waitingTowFinish && now >= gState.towFinishSec) {
            if (gState.suspectVeh != 0 && N::DOES_ENTITY_EXIST(gState.suspectVeh)) {
                N::DELETE_VEHICLE(&gState.suspectVeh);
                gState.suspectVeh = 0;
            }
            gState.waitingTowFinish = false;
            SetMsg("Xe cuu ho TOW da cau xe vi pham khoi hien truong!", "~g~[TOW]~s~ Da don xe vi pham!");
        }

        // Station drop-off
        if (gState.suspectInPatrolCar && gState.suspectPed != 0) {
            auto pPos = N::GET_ENTITY_COORDS(ped);
            const auto& st = kStations[gState.targetStationIdx];
            if (Dist3D(pPos, rage::Vector3(st.x, st.y, st.z)) < 28.0f) {
                N::DELETE_PED(&gState.suspectPed);
                gState.arrestCount++;
                AwardCashAndXp(2000, 2);
                CleanupCallout(false);
                char msg[128];
                std::snprintf(msg, sizeof(msg), "Ban giao thanh cong tai %s! (+$2,000)", st.name);
                SetMsg(msg, "~g~[LSPD]~s~ Da ban giao nghi pham tai don (+$2,000)!");
            }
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

    void* symWait = nullptr;
    void* symUpdate = nullptr;
    ResolveElfSymbols(ctx.path, ctx.base, symWait, symUpdate);

    if (symWait) {
        A64HookFunction(symWait, reinterpret_cast<void*>(HookedWait), reinterpret_cast<void**>(&gOrigWait));
    } else if (symUpdate) {
        A64HookFunction(symUpdate, reinterpret_cast<void*>(HookedUpdate), reinterpret_cast<void**>(&gOrigUpdate));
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
    char buf[360];
    std::snprintf(buf, sizeof(buf),
                  "[%s] Duty:%s | Auto:%s | Bat:%d | Phat:%d\n%s",
                  CurrentRank(),
                  gState.onDuty ? "ON" : "OFF",
                  gState.autoDispatch ? "ON" : "OFF",
                  gState.arrestCount,
                  gState.ticketsCount,
                  msg.c_str());
    return env->NewStringUTF(buf);
}