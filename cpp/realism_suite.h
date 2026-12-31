#pragma once
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>
#include <mutex>
#include <algorithm>

namespace RealismSuite {

inline uint32_t Joaat(const char* s) {
    uint32_t h = 0;
    while (*s) {
        char c = *s++;
        if (c >= 'A' && c <= 'Z') c = char(c + 32);
        h += static_cast<uint8_t>(c);
        h += (h << 10);
        h ^= (h >> 6);
    }
    h += (h << 3);
    h ^= (h >> 11);
    h += (h << 15);
    return h;
}

inline void PushStr(ScriptHook::NativeContext& c, const char* s) {
    c.PushRaw(reinterpret_cast<uintptr_t>(s));
}

inline void PushPtr(ScriptHook::NativeContext& c, void* p) {
    c.PushRaw(reinterpret_cast<uintptr_t>(p));
}

inline bool CallN(const char* name, ScriptHook::NativeContext& c) {
    auto it = gNameToFn.find(name);
    if (it == gNameToFn.end()) return false;
    it->second(&c);
    return true;
}

inline int32_t Int0(const char* name) {
    ScriptHook::NativeContext c;
    return CallN(name, c) ? c.GetResult<int32_t>() : 0;
}

inline int32_t Int1(const char* name, int32_t a) {
    ScriptHook::NativeContext c; c.Push(a);
    return CallN(name, c) ? c.GetResult<int32_t>() : 0;
}

inline int32_t Int2(const char* name, int32_t a, int32_t b) {
    ScriptHook::NativeContext c; c.Push(a); c.Push(b);
    return CallN(name, c) ? c.GetResult<int32_t>() : 0;
}

inline float Flt0(const char* name) {
    ScriptHook::NativeContext c;
    return CallN(name, c) ? c.GetResult<float>() : 0.0f;
}

inline float Flt1(const char* name, int32_t a) {
    ScriptHook::NativeContext c; c.Push(a);
    return CallN(name, c) ? c.GetResult<float>() : 0.0f;
}

inline Vector3 VecPos(int32_t ent) {
    ScriptHook::NativeContext c; c.Push(ent); c.Push(1);
    return CallN("GET_ENTITY_COORDS", c) ? c.GetResult<Vector3>() : Vector3();
}

inline float Dist2D(const Vector3& a, const Vector3& b) {
    float dx = a.x - b.x, dy = a.y - b.y;
    return sqrtf(dx * dx + dy * dy);
}

inline float AngleDiff(float a, float b) {
    return fmodf(a - b + 540.0f, 360.0f) - 180.0f;
}

inline void PlayBeep(const char* snd, const char* set) {
    ScriptHook::NativeContext c;
    c.Push(-1); PushStr(c, snd); PushStr(c, set); c.Push(1);
    CallN("PLAY_SOUND_FRONTEND", c);
}

inline void Notify(const char* msg) {
    ScriptHook::NativeContext c1; PushStr(c1, "STRING");
    CallN("BEGIN_TEXT_COMMAND_THEFEED_POST", c1);
    ScriptHook::NativeContext c2; PushStr(c2, msg);
    CallN("ADD_TEXT_COMPONENT_SUBSTRING_PLAYER_NAME", c2);
    ScriptHook::NativeContext c3; c3.Push(0); c3.Push(1);
    CallN("END_TEXT_COMMAND_THEFEED_POST_TICKER", c3);
}

inline void AddPlayerCash(int32_t delta) {
    int32_t ped = Int0("PLAYER_PED_ID");
    uint32_t mdl = uint32_t(Int1("GET_ENTITY_MODEL", ped));
    const char* statName = "SP0_TOTAL_CASH";
    if (mdl == Joaat("player_one")) statName = "SP1_TOTAL_CASH";
    else if (mdl == Joaat("player_two")) statName = "SP2_TOTAL_CASH";
    uint32_t h = Joaat(statName);
    int64_t curSlot = 0;
    ScriptHook::NativeContext cg; cg.Push(h); PushPtr(cg, &curSlot); cg.Push(-1);
    if (CallN("STAT_GET_INT", cg)) {
        int32_t nxt = int32_t(curSlot) + delta;
        if (nxt < 0) nxt = 0;
        ScriptHook::NativeContext cs; cs.Push(h); cs.Push(nxt); cs.Push(1);
        CallN("STAT_SET_INT", cs);
    }
}

struct Vec3f { float x, y, z; };

// 26 verified Los Santos & Blaine County gas stations
static constexpr Vec3f kGasStations[] = {
    {49.4f, 2778.8f, 58.0f},   {263.9f, 2606.5f, 45.0f},  {1039.9f, 2671.1f, 39.6f},
    {1207.3f, 2660.2f, 37.9f}, {2539.7f, 2594.2f, 37.9f}, {2679.9f, 3263.9f, 55.2f},
    {2005.1f, 3773.9f, 32.4f}, {1687.2f, 4929.4f, 42.1f}, {1701.3f, 6416.0f, 32.8f},
    {179.9f, 6602.8f, 31.9f},  {-94.5f, 6419.6f, 31.5f},  {-2554.9f, 2334.4f, 33.1f},
    {-1800.4f, 803.7f, 138.7f},{-1437.6f, -276.7f, 46.2f},{-2096.2f, -320.3f, 13.2f},
    {-724.6f, -935.2f, 19.2f}, {-526.0f, -1211.0f, 18.2f},{-70.2f, -1761.8f, 29.5f},
    {265.6f, -1261.3f, 29.3f}, {819.7f, -1028.8f, 26.4f}, {1208.9f, -1402.6f, 35.2f},
    {1181.4f, -330.8f, 69.3f}, {620.8f, 269.1f, 103.1f},  {2581.3f, 362.0f, 108.5f},
    {176.6f, -1562.0f, 29.3f}, {-319.3f, -1471.7f, 30.5f}
};

static constexpr Vec3f kJobSpots[] = {
    {-1037.5f, -2737.6f, 20.2f}, {-1392.4f, -589.6f, 30.3f},
    {296.8f, -584.2f, 43.3f},    {115.2f, -1290.1f, 29.3f},
    {-706.1f, -914.4f, 19.2f},   {372.4f, 326.8f, 103.6f},
    {-1520.2f, 849.4f, 181.6f},  {1152.9f, -326.6f, 69.2f},
    {-3038.6f, 585.5f, 7.9f},    {1854.1f, 3686.5f, 34.3f},
    {-447.3f, 6012.7f, 31.7f},   {1961.4f, 3741.8f, 32.3f}
};

static constexpr Vec3f kBountySpots[] = {
    {-558.2f, 5326.4f, 73.6f},   {-1580.4f, 4496.2f, 21.3f},
    {1436.2f, 6347.1f, 24.0f},   {-1121.6f, 2693.5f, 18.8f},
    {955.3f, -2146.8f, 30.6f},   {1535.8f, 1705.2f, 109.7f},
    {-2175.4f, 4285.1f, 49.0f}
};

struct SavedConfig {
    uint32_t magic = 0x5245414Cu; // "REAL"
    uint32_t version = 1;
    int32_t honor = 10;           // #83 (-100 .. +100)
    uint8_t camPitchLock = 0;     // #48
    float   camPitchDeg = -8.0f;  // -4, -8, -12
    uint8_t fuelEnabled = 1;      // #5
    uint8_t crashDmgEnabled = 1;  // #8
    uint8_t npcCrashEnabled = 1;  // #27
    uint8_t witnessEnabled = 1;   // #72
    uint8_t injuryEnabled = 1;    // #3
    uint8_t dirtEnabled = 1;      // #16
    uint8_t blackoutOn = 0;       // #88
    uint8_t reserved[3]{};
};

class Engine {
public:
    SavedConfig cfg;
    bool cfgLoaded = false;

    std::mutex uiMtx;
    int32_t uiSpeedKmh = 0;
    int32_t uiGear = 0;
    int32_t uiFuelPct = 100;
    int32_t uiIndMask = 0;        // bit0=left, bit1=right
    int32_t uiCruiseOn = 0;
    int32_t uiCheckEng = 0;
    int32_t uiNearGas = 0;
    int32_t uiInjured = 0;
    int32_t uiJobKind = 0;        // 0=none, 1=Grab, 2=Delivery, 3=Bounty
    std::string uiNews;
    double uiNewsMs = 0.0;

    std::unordered_map<int32_t, float> fuelMap;
    int32_t lastVeh = 0;
    float   lastVehSteer = 0.0f;
    bool    wasInVeh = false;
    float   prevSpeedKmh = 0.0f;
    double  prevSampleMs = 0.0;
    double  lastLowFuelBeepMs = 0.0;

    // #4, #54, #55 Turn signals & Emergency Brake Hazard
    int32_t indState = 0;         // 0=off, 1=left, 2=right, 3=hazard
    float   indStartHdg = 0.0f;
    bool    indTurned = false;
    double  indStableMs = 0.0;
    float   prevHdg = 0.0f;
    double  emerHazardEndMs = 0.0;

    // #7 Cruise Control
    bool    cruiseOn = false;
    float   cruiseSpeedMs = 0.0f;

    // #8 Engine Crash Stall
    double  stallEndMs = 0.0;

    // #3 Injury Limp
    bool    injuredActive = false;
    bool    clipRequested = false;

    // #72 Witness 911
    int32_t witnessPed = 0;
    double  witnessEndMs = 0.0;
    int32_t witnessTargetStars = 0;
    int32_t prevWanted = 0;

    // #79 Off-Duty Jobs & #84 Bounty Hunter
    int32_t jobKind = 0;
    int32_t jobStage = 0;
    int32_t jobPed = 0;
    int32_t jobBlip = 0;
    std::vector<int32_t> jobBlips;
    Vec3f   jobDest{0, 0, 0};

    // Physical Gas Stations & Drive-In Auto-Refuel
    bool    gasBlipsInit = false;
    bool    isRefueling = false;
    float   refuelCashAccum = 0.0f;
    double  lastPumpBeepMs = 0.0;

    // Smooth Relative-Screen Holo HUD & Real RPM/Gear state
    float   holoX = 0.705f;
    float   holoY = 0.705f;
    float   smoothRpm = 0.15f;
    int32_t prevGear = 1;
    double  camManualEndMs = 0.0;

    // #82 Citizen 115/114 Dispatch
    int32_t dispVeh = 0;
    int32_t dispPed = 0;
    int32_t dispBlip = 0;
    double  dispEndMs = 0.0;
    bool    dispArrived = false;
    Vec3f   dispTarget{0, 0, 0};

    std::mutex cmdMtx;
    std::vector<int32_t> pendingCmds;

    uint32_t rng = 0x71E2A9B3u;
    uint32_t Rand() {
        rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
        return rng;
    }

    void PushCmd(int32_t c) {
        std::lock_guard<std::mutex> lk(cmdMtx);
        if (pendingCmds.size() < 16) pendingCmds.push_back(c);
    }

    void PostNews(const std::string& msg) {
        std::lock_guard<std::mutex> lk(uiMtx);
        uiNews = msg;
        uiNewsMs = NowMs();
    }

    void AddHonor(int32_t delta) {
        cfg.honor = std::max(-100, std::min(100, cfg.honor + delta));
        SaveCfg();
    }

    void LoadCfg() {
        if (cfgLoaded) return;
        cfgLoaded = true;
        SavedConfig tmp{};
        size_t got = 0;
        if (HostReadFile(nullptr, "realism_cfg.bin", &tmp, sizeof(tmp), &got) &&
            got == sizeof(tmp) && tmp.magic == 0x5245414Cu && tmp.version == 1) {
            cfg = tmp;
        }
    }

    void SaveCfg() {
        HostWriteFile(nullptr, "realism_cfg.bin", &cfg, sizeof(cfg));
    }

    void SetIndicators(int32_t veh, int32_t st) {
        if (!veh) return;
        int left  = (st == 1 || st == 3) ? 1 : 0;
        int right = (st == 2 || st == 3) ? 1 : 0;
        ScriptHook::NativeContext c1; c1.Push(veh); c1.Push(1); c1.Push(left);
        CallN("SET_VEHICLE_INDICATOR_LIGHTS", c1);
        ScriptHook::NativeContext c2; c2.Push(veh); c2.Push(0); c2.Push(right);
        CallN("SET_VEHICLE_INDICATOR_LIGHTS", c2);
    }

    void RemoveBlipSafe(int32_t& b) {
        if (b) {
            { ScriptHook::NativeContext sr; sr.Push(b); sr.Push(0); CallN("SET_BLIP_ROUTE", sr); }
            { ScriptHook::NativeContext sd; sd.Push(b); sd.Push(0); CallN("SET_BLIP_DISPLAY", sd); }
            { ScriptHook::NativeContext sa; sa.Push(b); sa.Push(0); CallN("SET_BLIP_ALPHA", sa); }
            int64_t slot = int64_t(b);
            ScriptHook::NativeContext c; PushPtr(c, &slot);
            CallN("REMOVE_BLIP", c);
        }
        b = 0;
    }

    void TrackJobBlip(int32_t b) {
        if (b) jobBlips.push_back(b);
    }

    void ReleaseEntSafe(int32_t& e) {
        if (e && Int1("DOES_ENTITY_EXIST", e)) {
            int32_t eb = Int1("GET_BLIP_FROM_ENTITY", e);
            if (eb) RemoveBlipSafe(eb);
            int64_t slot = int64_t(e);
            ScriptHook::NativeContext c; PushPtr(c, &slot);
            CallN("SET_ENTITY_AS_NO_LONGER_NEEDED", c);
        }
        e = 0;
    }

    void CleanupJob() {
        RemoveBlipSafe(jobBlip);
        for (int32_t& b : jobBlips) RemoveBlipSafe(b);
        jobBlips.clear();
        ReleaseEntSafe(jobPed);
        jobKind = 0;
        jobStage = 0;
    }

    void EnsureGasStationBlips() {
        if (gasBlipsInit) return;
        gasBlipsInit = true;
        for (const auto& gs : kGasStations) {
            ScriptHook::NativeContext ab; ab.Push(gs.x); ab.Push(gs.y); ab.Push(gs.z);
            int32_t b = CallN("ADD_BLIP_FOR_COORD", ab) ? ab.GetResult<int32_t>() : 0;
            if (b) {
                { ScriptHook::NativeContext c; c.Push(b); c.Push(361); CallN("SET_BLIP_SPRITE", c); }
                { ScriptHook::NativeContext c; c.Push(b); c.Push(1); CallN("SET_BLIP_COLOUR", c); }
                { ScriptHook::NativeContext c; c.Push(b); c.Push(0.72f); CallN("SET_BLIP_SCALE", c); }
                { ScriptHook::NativeContext c; c.Push(b); c.Push(1); CallN("SET_BLIP_AS_SHORT_RANGE", c); }
            }
        }
    }

    void CleanupDispatch() {
        RemoveBlipSafe(dispBlip);
        ReleaseEntSafe(dispPed);
        ReleaseEntSafe(dispVeh);
        dispEndMs = 0.0;
        dispArrived = false;
    }

    void SpawnCitizenDispatch(bool isFire) {
        CleanupDispatch();
        int32_t player = Int0("PLAYER_PED_ID");
        if (!player) return;
        Vector3 pp = VecPos(player);
        dispTarget = {pp.x, pp.y, pp.z};

        uint32_t vm = isFire ? Joaat("firetruk") : Joaat("ambulance");
        uint32_t pm = isFire ? Joaat("s_m_y_fireman_01") : Joaat("s_m_m_paramedic_01");
        ScriptHook::NativeContext rm1; rm1.Push(vm); CallN("REQUEST_MODEL", rm1);
        ScriptHook::NativeContext rm2; rm2.Push(pm); CallN("REQUEST_MODEL", rm2);

        float ang = float(Rand() % 360) * 0.0174533f;
        Vector3 nodePos{};
        ScriptHook::NativeContext gn;
        gn.Push(pp.x + cosf(ang) * 95.0f); gn.Push(pp.y + sinf(ang) * 95.0f); gn.Push(pp.z);
        PushPtr(gn, &nodePos); gn.Push(1); gn.Push(3.0f); gn.Push(0.0f);
        if (!CallN("GET_CLOSEST_VEHICLE_NODE", gn) || (nodePos.x == 0.f && nodePos.y == 0.f)) {
            nodePos = Vector3(pp.x + 65.0f, pp.y + 65.0f, pp.z);
        }

        ScriptHook::NativeContext cv;
        cv.Push(vm); cv.Push(nodePos.x); cv.Push(nodePos.y); cv.Push(nodePos.z + 0.5f); cv.Push(0.0f);
        cv.Push(0); cv.Push(0); cv.Push(0);
        dispVeh = CallN("CREATE_VEHICLE", cv) ? cv.GetResult<int32_t>() : 0;
        if (!dispVeh) {
            Notify(isFire ? "~y~Dang tai xe cuu hoa, bam lai sau 2s!" : "~y~Dang tai xe cap cuu, bam lai sau 2s!");
            return;
        }
        ScriptHook::NativeContext sm; sm.Push(dispVeh); sm.Push(1); sm.Push(1);
        CallN("SET_ENTITY_AS_MISSION_ENTITY", sm);
        ScriptHook::NativeContext sr; sr.Push(dispVeh); sr.Push(1);
        CallN("SET_VEHICLE_SIREN", sr);

        ScriptHook::NativeContext cp;
        cp.Push(26); cp.Push(pm); cp.Push(nodePos.x); cp.Push(nodePos.y); cp.Push(nodePos.z + 1.0f); cp.Push(0.0f);
        cp.Push(0); cp.Push(0);
        dispPed = CallN("CREATE_PED", cp) ? cp.GetResult<int32_t>() : 0;
        if (dispPed) {
            ScriptHook::NativeContext wp; wp.Push(dispPed); wp.Push(dispVeh); wp.Push(-1);
            CallN("TASK_WARP_PED_INTO_VEHICLE", wp);
            ScriptHook::NativeContext dr;
            dr.Push(dispPed); dr.Push(dispVeh); dr.Push(pp.x); dr.Push(pp.y); dr.Push(pp.z);
            dr.Push(24.0f); dr.Push(0); dr.Push(vm); dr.Push(786996); dr.Push(10.0f); dr.Push(-1.0f);
            CallN("TASK_VEHICLE_DRIVE_TO_COORD", dr);
        }
        ScriptHook::NativeContext ab; ab.Push(dispVeh);
        dispBlip = CallN("ADD_BLIP_FOR_ENTITY", ab) ? ab.GetResult<int32_t>() : 0;
        if (dispBlip) {
            ScriptHook::NativeContext sc; sc.Push(dispBlip); sc.Push(isFire ? 1 : 2);
            CallN("SET_BLIP_COLOUR", sc);
        }
        dispEndMs = NowMs() + 90000.0;
        dispArrived = false;
        AddHonor(3);
        PostNews(isFire ? "114: Xe cuu hoa dang hu coi den hien truong!" : "115: Xe cap cuu dang tren duong den hien truong!");
        Notify(isFire ? "~o~Da goi 114 Cuu hoa (+3 Uy tin)" : "~g~Da goi 115 Cap cuu (+3 Uy tin)");
    }

    void StartJob(int32_t kind) {
        CleanupJob();
        int32_t player = Int0("PLAYER_PED_ID");
        if (!player) return;
        Vector3 pp = VecPos(player);
        int32_t inVeh = Int2("IS_PED_IN_ANY_VEHICLE", player, 0);

        if (kind == 1) { // Grab / Taxi
            if (!inVeh) { Notify("~y~Hay len xe truoc khi nhan cuoc Grab!"); return; }
            uint32_t pm = Joaat("a_m_y_business_01");
            ScriptHook::NativeContext rm; rm.Push(pm); CallN("REQUEST_MODEL", rm);
            float ang = float(Rand() % 360) * 0.0174533f;
            Vector3 pPos{};
            ScriptHook::NativeContext gn;
            gn.Push(pp.x + cosf(ang) * 55.0f); gn.Push(pp.y + sinf(ang) * 55.0f); gn.Push(pp.z);
            PushPtr(gn, &pPos); gn.Push(1); gn.Push(3.0f); gn.Push(0.0f);
            if (!CallN("GET_CLOSEST_VEHICLE_NODE", gn) || (pPos.x == 0.f && pPos.y == 0.f)) {
                pPos = Vector3(pp.x + 35.0f, pp.y + 20.0f, pp.z);
            }
            ScriptHook::NativeContext cp;
            cp.Push(26); cp.Push(pm); cp.Push(pPos.x + 3.0f); cp.Push(pPos.y); cp.Push(pPos.z + 0.5f); cp.Push(0.0f);
            cp.Push(0); cp.Push(0);
            jobPed = CallN("CREATE_PED", cp) ? cp.GetResult<int32_t>() : 0;
            if (!jobPed) { Notify("~y~Dang tai khach Grab, bam lai sau 1s!"); return; }
            ScriptHook::NativeContext sm; sm.Push(jobPed); sm.Push(1); sm.Push(1);
            CallN("SET_ENTITY_AS_MISSION_ENTITY", sm);
            ScriptHook::NativeContext ab; ab.Push(jobPed);
            jobBlip = CallN("ADD_BLIP_FOR_ENTITY", ab) ? ab.GetResult<int32_t>() : 0; TrackJobBlip(jobBlip);
            if (jobBlip) {
                ScriptHook::NativeContext sc; sc.Push(jobBlip); sc.Push(5); CallN("SET_BLIP_COLOUR", sc);
                ScriptHook::NativeContext sr; sr.Push(jobBlip); sr.Push(1); CallN("SET_BLIP_ROUTE", sr);
            }
            int idx = int(Rand() % (sizeof(kJobSpots) / sizeof(kJobSpots[0])));
            jobDest = kJobSpots[idx];
            jobKind = 1; jobStage = 1;
            Notify("~g~GRAB: Khach dang cho don (cham vang tren ban do)!");
        } else if (kind == 2) { // Delivery
            int idx = int(Rand() % (sizeof(kJobSpots) / sizeof(kJobSpots[0])));
            jobDest = kJobSpots[idx];
            ScriptHook::NativeContext ab; ab.Push(jobDest.x); ab.Push(jobDest.y); ab.Push(jobDest.z);
            jobBlip = CallN("ADD_BLIP_FOR_COORD", ab) ? ab.GetResult<int32_t>() : 0; TrackJobBlip(jobBlip);
            if (jobBlip) {
                ScriptHook::NativeContext sc; sc.Push(jobBlip); sc.Push(2); CallN("SET_BLIP_COLOUR", sc);
                ScriptHook::NativeContext sr; sr.Push(jobBlip); sr.Push(1); CallN("SET_BLIP_ROUTE", sr);
            }
            jobKind = 2; jobStage = 1;
            Notify("~g~GIAO HANG: Chay den diem xanh la de giao hang!");
        } else if (kind == 3) { // Bounty Hunter (#84)
            int idx = int(Rand() % (sizeof(kBountySpots) / sizeof(kBountySpots[0])));
            jobDest = kBountySpots[idx];
            ScriptHook::NativeContext ab; ab.Push(jobDest.x); ab.Push(jobDest.y); ab.Push(jobDest.z);
            jobBlip = CallN("ADD_BLIP_FOR_COORD", ab) ? ab.GetResult<int32_t>() : 0; TrackJobBlip(jobBlip);
            if (jobBlip) {
                ScriptHook::NativeContext sc; sc.Push(jobBlip); sc.Push(1); CallN("SET_BLIP_COLOUR", sc);
                ScriptHook::NativeContext sr; sr.Push(jobBlip); sr.Push(1); CallN("SET_BLIP_ROUTE", sr);
            }
            uint32_t pm = Joaat("g_m_y_lost_01");
            ScriptHook::NativeContext rm; rm.Push(pm); CallN("REQUEST_MODEL", rm);
            jobKind = 3; jobStage = 1;
            PostNews("TIN NONG: Hop dong san toi pham truy na - Bat song thuong gap doi!");
            Notify("~r~SAN TIEN THUONG: Den diem do truy bat muc tieu!");
        }
    }

    void HandleCommands(int32_t player, int32_t veh, bool inVeh) {
        std::vector<int32_t> cmds;
        {
            std::lock_guard<std::mutex> lk(cmdMtx);
            cmds.swap(pendingCmds);
        }
        for (int32_t cmd : cmds) {
            switch (cmd) {
                case 20: // Left signal
                    if (inVeh && veh) {
                        indState = (indState == 1) ? 0 : 1;
                        indStartHdg = Flt1("GET_ENTITY_HEADING", veh);
                        indTurned = false; indStableMs = 0.0;
                        SetIndicators(veh, indState);
                    }
                    break;
                case 21: // Right signal
                    if (inVeh && veh) {
                        indState = (indState == 2) ? 0 : 2;
                        indStartHdg = Flt1("GET_ENTITY_HEADING", veh);
                        indTurned = false; indStableMs = 0.0;
                        SetIndicators(veh, indState);
                    }
                    break;
                case 22: // Hazard
                    if (inVeh && veh) {
                        indState = (indState == 3) ? 0 : 3;
                        emerHazardEndMs = 0.0;
                        SetIndicators(veh, indState);
                    }
                    break;
                case 23: // Cruise Control (#7)
                    if (inVeh && veh) {
                        if (cruiseOn) {
                            cruiseOn = false;
                            Notify("~y~Da tat Ga tu dong (CC)");
                        } else {
                            float spd = Flt1("GET_ENTITY_SPEED", veh);
                            if (spd >= 5.5f) {
                                cruiseOn = true;
                                cruiseSpeedMs = spd;
                                char b[64]; snprintf(b, sizeof(b), "~b~Ga tu dong: %.0f km/h", spd * 3.6f);
                                Notify(b);
                            } else {
                                Notify("~y~Chay tren 20 km/h de bat Ga tu dong!");
                            }
                        }
                    }
                    break;
                case 24: // GPS to Nearest Gas Station / Quick Refuel at Pump (#5)
                    if (inVeh && veh) {
                        Vector3 vp = VecPos(veh);
                        float bestD = 1e9f;
                        Vec3f bestGs = kGasStations[0];
                        for (const auto& gs : kGasStations) {
                            float dx = vp.x - gs.x, dy = vp.y - gs.y;
                            float d = sqrtf(dx * dx + dy * dy);
                            if (d < bestD) { bestD = d; bestGs = gs; }
                        }
                        if (bestD < 18.0f) {
                            fuelMap[veh] = 100.0f;
                            AddPlayerCash(-60);
                            PlayBeep("PICK_UP", "HUD_FRONTEND_DEFAULT_SOUNDSET");
                            Notify("~g~Da do day binh xang (-$60)");
                        } else {
                            ScriptHook::NativeContext wp; wp.Push(bestGs.x); wp.Push(bestGs.y);
                            CallN("SET_NEW_WAYPOINT", wp);
                            Notify("~b~Da dat GPS den tram xang gan nhat! Dung xe tai tru bom de tu do.");
                        }
                    }
                    break;
                case 25: // Wash car (#16)
                    if (inVeh && veh) {
                        ScriptHook::NativeContext c; c.Push(veh); c.Push(0.0f);
                        CallN("SET_VEHICLE_DIRT_LEVEL", c);
                        AddPlayerCash(-30);
                        Notify("~b~Da rua sach xe (-$30)");
                    }
                    break;
                case 26: // Rescue Fuel (#11)
                    if (veh || lastVeh) {
                        int32_t tv = veh ? veh : lastVeh;
                        fuelMap[tv] = std::min(100.0f, (fuelMap.count(tv) ? fuelMap[tv] : 10.0f) + 40.0f);
                        ScriptHook::NativeContext ce; ce.Push(tv); ce.Push(1); ce.Push(1); ce.Push(0);
                        CallN("SET_VEHICLE_ENGINE_ON", ce);
                        AddPlayerCash(-120);
                        Notify("~g~Cuu ho: Da cham +40% binh xang du phong (-$120)");
                    }
                    break;
                case 27: // Rescue Repair (#11)
                    if (veh || lastVeh) {
                        int32_t tv = veh ? veh : lastVeh;
                        ScriptHook::NativeContext ch; ch.Push(tv); ch.Push(850.0f);
                        CallN("SET_VEHICLE_ENGINE_HEALTH", ch);
                        ScriptHook::NativeContext ce; ce.Push(tv); ce.Push(1); ce.Push(1); ce.Push(0);
                        CallN("SET_VEHICLE_ENGINE_ON", ce);
                        stallEndMs = 0.0;
                        AddPlayerCash(-250);
                        Notify("~g~Cuu ho: Da sua tam dong co (-$250)");
                    }
                    break;
                case 28: // Cam Vertical Pitch Lock (#48)
                    cfg.camPitchLock = cfg.camPitchLock ? 0 : 1;
                    SaveCfg();
                    Notify(cfg.camPitchLock ? "~b~Khoa truc doc Cam lai xe: BAT" : "~y~Khoa truc doc Cam lai xe: TAT");
                    break;
                case 29: // Cycle Cam Pitch Angle (-4 / -8 / -12) (#48)
                    if (cfg.camPitchDeg > -6.0f) cfg.camPitchDeg = -8.0f;
                    else if (cfg.camPitchDeg > -10.0f) cfg.camPitchDeg = -12.0f;
                    else cfg.camPitchDeg = -4.0f;
                    SaveCfg();
                    {
                        char b[64]; snprintf(b, sizeof(b), "~b~Goc cam lai xe: %.0f do", cfg.camPitchDeg);
                        Notify(b);
                    }
                    break;
                case 30: StartJob(1); break;
                case 31: StartJob(2); break;
                case 32: StartJob(3); break;
                case 33: if (jobKind != 0) { CleanupJob(); Notify("~y~Da huy cong viec hien tai"); } break;
                case 34: SpawnCitizenDispatch(false); break;
                case 35: SpawnCitizenDispatch(true); break;
                case 36: // Blackout (#88 + #92)
                    cfg.blackoutOn = cfg.blackoutOn ? 0 : 1;
                    SaveCfg();
                    {
                        ScriptHook::NativeContext c; c.Push(cfg.blackoutOn ? 1 : 0);
                        CallN("SET_ARTIFICIAL_LIGHTS_STATE", c);
                    }
                    if (cfg.blackoutOn) {
                        PostNews("TIN NONG: Su co mat dien dien rong tai Los Santos!");
                        Notify("~r~Thanh pho mat dien (Blackout: BAT)");
                    } else {
                        PostNews("TIN NONG: He thong dien Los Santos da khoi phuc.");
                        Notify("~g~Da khoi phuc dien thanh pho");
                    }
                    break;
                case 37: // Witness toggle (#72)
                    cfg.witnessEnabled = cfg.witnessEnabled ? 0 : 1;
                    SaveCfg();
                    Notify(cfg.witnessEnabled ? "~b~Nhan chung goi 911: BAT" : "~y~Nhan chung goi 911: TAT");
                    break;
                case 38: // Fuel toggle (#5)
                    cfg.fuelEnabled = cfg.fuelEnabled ? 0 : 1;
                    SaveCfg();
                    Notify(cfg.fuelEnabled ? "~b~He thong xang xe: BAT" : "~y~He thong xang xe: TAT");
                    break;
                case 39: // Crash Damage + NPC Reaction toggle (#8 + #27)
                    cfg.crashDmgEnabled = cfg.crashDmgEnabled ? 0 : 1;
                    cfg.npcCrashEnabled = cfg.crashDmgEnabled;
                    SaveCfg();
                    Notify(cfg.crashDmgEnabled ? "~b~Va cham & NPC phan ung that: BAT" : "~y~Va cham & NPC phan ung that: TAT");
                    break;
                default: break;
            }
        }
    }

    void TriggerNpcCrashReaction(int32_t playerVeh, const Vector3& pPos) {
        if (!cfg.npcCrashEnabled) return;
        int32_t vehs[32]{};
        int n = HostEnumerate(nullptr, 1, vehs, 32);
        int32_t closest = 0;
        float bestD = 15.0f;
        for (int i = 0; i < n; ++i) {
            int32_t v = vehs[i];
            if (!v || v == playerVeh || !Int1("DOES_ENTITY_EXIST", v)) continue;
            float d = Dist2D(pPos, VecPos(v));
            if (d < bestD) { bestD = d; closest = v; }
        }
        if (!closest) return;
        int32_t drv = Int2("GET_PED_IN_VEHICLE_SEAT", closest, -1);
        if (!drv || !Int1("DOES_ENTITY_EXIST", drv) || Int2("IS_ENTITY_DEAD", drv, 0)) return;
        SetIndicators(closest, 3);
        ScriptHook::NativeContext ct; ct.Push(drv); CallN("CLEAR_PED_TASKS", ct);
        ScriptHook::NativeContext blk; blk.Push(drv); blk.Push(1);
        CallN("SET_BLOCKING_OF_NON_TEMPORARY_EVENTS", blk);
        ScriptHook::NativeContext lv; lv.Push(drv); lv.Push(closest); lv.Push(0);
        CallN("TASK_LEAVE_VEHICLE", lv);
        ScriptHook::NativeContext sc; sc.Push(drv); PushStr(sc, "WORLD_HUMAN_STAND_MOBILE"); sc.Push(0); sc.Push(1);
        CallN("TASK_START_SCENARIO_IN_PLACE", sc);
    }


    void DrawRectN(float x, float y, float w, float h, int32_t r, int32_t g, int32_t b, int32_t a) {
        ScriptHook::NativeContext c;
        c.Push(x); c.Push(y); c.Push(w); c.Push(h);
        c.Push(r); c.Push(g); c.Push(b); c.Push(a); c.Push(0);
        CallN("DRAW_RECT", c);
    }

    void DrawTextN(const char* txt, float x, float y, float scale, int32_t font,
                   int32_t r, int32_t g, int32_t b, int32_t a, bool center = false) {
        { ScriptHook::NativeContext c; c.Push(font); CallN("SET_TEXT_FONT", c); }
        { ScriptHook::NativeContext c; c.Push(scale); c.Push(scale); CallN("SET_TEXT_SCALE", c); }
        { ScriptHook::NativeContext c; c.Push(r); c.Push(g); c.Push(b); c.Push(a); CallN("SET_TEXT_COLOUR", c); }
        { ScriptHook::NativeContext c; c.Push(center ? 1 : 0); CallN("SET_TEXT_CENTRE", c); }
        { ScriptHook::NativeContext c; CallN("SET_TEXT_OUTLINE", c); }
        { ScriptHook::NativeContext c; PushStr(c, "STRING"); CallN("BEGIN_TEXT_COMMAND_DISPLAY_TEXT", c); }
        { ScriptHook::NativeContext c; PushStr(c, txt); CallN("ADD_TEXT_COMPONENT_SUBSTRING_PLAYER_NAME", c); }
        { ScriptHook::NativeContext c; c.Push(x); c.Push(y); c.Push(0); CallN("END_TEXT_COMMAND_DISPLAY_TEXT", c); }
    }

    void Draw3DHoloHud(int32_t veh, float speedKmh, int32_t gear, float fuelPct,
                       int32_t indMask, bool cruise, bool checkEng, double now, float dt) {
        if (!veh || !Int1("DOES_ENTITY_EXIST", veh)) return;
        if (Int0("IS_PAUSE_MENU_ACTIVE") != 0 || Int0("IS_HUD_HIDDEN") != 0) return;

        // Subtle relative-screen parallax anchored beside rear-right of car (never whips wildly!)
        float targetX = 0.705f;
        float targetY = 0.705f;
        {
            ScriptHook::NativeContext off;
            off.Push(veh); off.Push(1.48f); off.Push(-2.25f); off.Push(0.28f);
            if (CallN("GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS", off)) {
                Vector3 wp = off.GetResult<Vector3>();
                uint64_t sxSlot = 0, sySlot = 0;
                ScriptHook::NativeContext sc;
                sc.Push(wp.x); sc.Push(wp.y); sc.Push(wp.z);
                PushPtr(sc, &sxSlot); PushPtr(sc, &sySlot);
                if (CallN("GET_SCREEN_COORD_FROM_WORLD_COORD", sc) && sc.GetResult<int32_t>() != 0) {
                    float sx = 0.705f, sy = 0.705f;
                    uint32_t ux = uint32_t(sxSlot), uy = uint32_t(sySlot);
                    std::memcpy(&sx, &ux, sizeof(float));
                    std::memcpy(&sy, &uy, sizeof(float));
                    if (sx > 0.25f && sx < 0.95f && sy > 0.25f && sy < 0.92f) {
                        targetX = std::clamp(0.705f + (sx - 0.66f) * 0.26f, 0.635f, 0.765f);
                        targetY = std::clamp(0.705f + (sy - 0.68f) * 0.22f, 0.640f, 0.755f);
                    }
                }
            }
        }
        float lerpA = std::clamp(dt * 8.0f, 0.08f, 0.25f);
        holoX += (targetX - holoX) * lerpA;
        holoY += (targetY - holoY) * lerpA;

        // Real Gear & Realistic RPM (native GET_VEHICLE_CURRENT_GEAR + throttle & shift drop)
        int32_t realGear = gear;
        {
            ScriptHook::NativeContext cg; cg.Push(veh);
            if (CallN("GET_VEHICLE_CURRENT_GEAR", cg)) {
                realGear = cg.GetResult<int32_t>();
            }
        }
        float throttle = 0.0f;
        {
            ScriptHook::NativeContext ct; ct.Push(0); ct.Push(71);
            if (CallN("GET_CONTROL_NORMAL", ct)) throttle = std::clamp(ct.GetResult<float>(), 0.0f, 1.0f);
        }
        float targetRpm = 0.14f;
        if (speedKmh < 1.5f) {
            targetRpm = 0.14f + throttle * 0.72f;
        } else {
            static constexpr float kGearTop[] = { 32.0f, 44.0f, 78.0f, 118.0f, 160.0f, 205.0f, 265.0f };
            int gIdx = std::clamp(realGear, 0, 6);
            float gLow = (gIdx <= 1) ? 0.0f : kGearTop[gIdx - 1] * 0.72f;
            float gHigh = kGearTop[gIdx];
            float ratio = std::clamp((speedKmh - gLow) / std::max(15.0f, gHigh - gLow), 0.0f, 1.0f);
            targetRpm = std::clamp(0.22f + ratio * 0.68f + throttle * 0.16f, 0.16f, 1.0f);
        }
        if (realGear > prevGear && speedKmh > 10.0f) {
            smoothRpm *= 0.64f;
        }
        prevGear = realGear;
        smoothRpm += (targetRpm - smoothRpm) * std::clamp(dt * 11.0f, 0.12f, 0.35f);

        bool blink = ((static_cast<uint64_t>(now) / 340ULL) & 1ULL) == 0ULL;
        int32_t spdInt = int32_t(speedKmh + 0.5f);
        int32_t fuelInt = std::clamp(int32_t(fuelPct + 0.5f), 0, 100);

        float cx = holoX;
        float cy = holoY;

        // 1) Frameless 14-Segment Sweeping Curved RPM Tachometer Bar (Cyan -> Blue -> Amber -> Redline)
        constexpr int kSegs = 14;
        float activeSegs = smoothRpm * float(kSegs);
        for (int i = 0; i < kSegs; ++i) {
            float t = float(i) / float(kSegs - 1);
            float segX = (cx - 0.064f) + t * 0.128f;
            float curveDrop = (t < 0.35f) ? ((0.35f - t) * (0.35f - t) * 0.145f) : (-(t - 0.35f) * 0.009f);
            float segY = (cy - 0.044f) + curveDrop;
            float segW = 0.0074f;
            float segH = 0.0085f + t * 0.0045f;

            bool lit = (float(i) + 0.35f) <= activeSegs;
            int32_t sr = 18, sg = 34, sb = 56, sa = 115;
            if (lit) {
                if (i < 6) { sr = 34; sg = 211; sb = 238; sa = 240; }
                else if (i < 9) { sr = 59; sg = 130; sb = 246; sa = 245; }
                else if (i < 12) { sr = 251; sg = 191; sb = 36; sa = 248; }
                else { sr = 239; sg = 68; sb = 68; sa = (smoothRpm > 0.90f && !blink) ? 160 : 255; }
            }
            DrawRectN(segX, segY, segW, segH, sr, sg, sb, sa);
        }

        // 2) Turn signal chevrons '<' '>' (blinking neon amber)
        if ((indMask & 1) != 0 && blink) {
            DrawTextN("<", cx - 0.056f, cy - 0.024f, 0.44f, 4, 251, 191, 36, 255, false);
        }
        if ((indMask & 2) != 0 && blink) {
            DrawTextN(">", cx + 0.047f, cy - 0.024f, 0.44f, 4, 251, 191, 36, 255, false);
        }

        // 3) Huge razor-sharp glowing Speed + KM/H (frameless!)
        char spdBuf[16];
        snprintf(spdBuf, sizeof(spdBuf), "%d", spdInt);
        DrawTextN(spdBuf, cx - 0.008f, cy - 0.036f, 0.68f, 4, 248, 250, 252, 255, true);
        DrawTextN("KM/H", cx + 0.028f, cy - 0.006f, 0.21f, 4, 125, 211, 252, 235, false);

        // 4) Real Gear Badge (P / R / D1..D6) in subtle glass cyan pill
        char gearBuf[8];
        if (spdInt == 0 && realGear <= 1) snprintf(gearBuf, sizeof(gearBuf), "P");
        else if (realGear == 0) snprintf(gearBuf, sizeof(gearBuf), "R");
        else snprintf(gearBuf, sizeof(gearBuf), "D%d", realGear);
        DrawRectN(cx + 0.035f, cy - 0.022f, 0.022f, 0.022f, 14, 116, 144, 155);
        DrawRectN(cx + 0.035f, cy - 0.033f, 0.022f, 0.0020f, 103, 232, 249, 235);
        DrawTextN(gearBuf, cx + 0.035f, cy - 0.033f, 0.31f, 4, 224, 242, 254, 255, true);

        // 5) Slim Glowing Fuel Bar + % directly underneath
        float trackW = 0.064f;
        float fillW = trackW * (float(fuelInt) / 100.0f);
        if (fillW < 0.002f && fuelInt > 0) fillW = 0.002f;
        float fuelY = cy + 0.020f;
        DrawRectN(cx - 0.008f, fuelY, trackW, 0.0068f, 15, 23, 42, 175);
        int32_t fr = 56, fg = 224, fb = 248;
        if (isRefueling) {
            fr = 74; fg = 222; fb = 128;
        } else if (fuelInt <= 15) {
            fr = blink ? 239 : 127; fg = blink ? 68 : 29; fb = blink ? 68 : 29;
        } else if (fuelInt <= 30) {
            fr = 251; fg = 191; fb = 36;
        }
        if (fillW > 0.0f) {
            float fillX = (cx - 0.008f - trackW * 0.5f) + fillW * 0.5f;
            DrawRectN(fillX, fuelY, fillW, 0.0068f, fr, fg, fb, 245);
        }
        char fuelBuf[12];
        snprintf(fuelBuf, sizeof(fuelBuf), "%d%%", fuelInt);
        DrawTextN(fuelBuf, cx + 0.028f, fuelY - 0.011f, 0.23f, 4,
                  isRefueling ? 74 : (fuelInt <= 15 ? 252 : 226),
                  isRefueling ? 222 : (fuelInt <= 15 ? 165 : 232),
                  isRefueling ? 128 : (fuelInt <= 15 ? 165 : 240), 250, false);

        // 6) Live Auto-Refueling prompt or compact CC / ENG / CAM status tags
        if (isRefueling) {
            char rfBuf[32];
            snprintf(rfBuf, sizeof(rfBuf), "DANG BOM XANG... %d%%", fuelInt);
            DrawTextN(rfBuf, cx, cy + 0.030f, 0.22f, 4, 74, 222, 128, 255, true);
        } else {
            char stBuf[36] = "";
            if (cruise) strcat(stBuf, "CC  ");
            if (checkEng) strcat(stBuf, "ENG  ");
            if (cfg.camPitchLock) {
                char cb[14]; snprintf(cb, sizeof(cb), "CAM %.0f", cfg.camPitchDeg);
                strcat(stBuf, cb);
            }
            if (stBuf[0] != '\0') {
                DrawTextN(stBuf, cx, cy + 0.029f, 0.20f, 4,
                          checkEng ? 248 : 103,
                          checkEng ? 113 : 232,
                          checkEng ? 113 : 249, 240, true);
            }
        }
    }

    void Step(int32_t curFrame) {
        LoadCfg();
        int32_t player = Int0("PLAYER_PED_ID");
        if (player) EnsureGasStationBlips();
        if (!player || !Int1("DOES_ENTITY_EXIST", player)) return;

        double now = NowMs();
        float dt = (prevSampleMs > 0.0) ? float((now - prevSampleMs) / 1000.0) : 0.033f;
        if (dt < 0.0f || dt > 0.5f) dt = 0.033f;
        prevSampleMs = now;

        bool inVeh = (Int2("IS_PED_IN_ANY_VEHICLE", player, 0) != 0);
        int32_t veh = inVeh ? Int2("GET_VEHICLE_PED_IS_IN", player, 0) : 0;
        bool isDriver = (inVeh && veh && Int2("GET_PED_IN_VEHICLE_SEAT", veh, -1) == player);

        HandleCommands(player, veh, inVeh);

        if (cfg.blackoutOn && (curFrame % 90) == 0) {
            ScriptHook::NativeContext c; c.Push(1);
            CallN("SET_ARTIFICIAL_LIGHTS_STATE", c);
        }

        // #48 Smooth Gimbal Camera Vertical Pitch Lock (zero jitter, respects manual look)
        if (inVeh && cfg.camPitchLock) {
            float lookY = 0.0f;
            { ScriptHook::NativeContext c; c.Push(0); c.Push(2); if (CallN("GET_CONTROL_NORMAL", c)) lookY = fabsf(c.GetResult<float>()); }
            { ScriptHook::NativeContext c; c.Push(0); c.Push(221); if (CallN("GET_CONTROL_NORMAL", c)) lookY = std::max(lookY, fabsf(c.GetResult<float>())); }
            if (lookY > 0.08f) {
                camManualEndMs = now + 1800.0;
            } else if (now >= camManualEndMs) {
                float curPitch = Flt0("GET_GAMEPLAY_CAM_RELATIVE_PITCH");
                float diff = cfg.camPitchDeg - curPitch;
                if (fabsf(diff) > 1.6f) {
                    float stepPitch = curPitch + diff * std::clamp(dt * 4.5f, 0.04f, 0.14f);
                    ScriptHook::NativeContext cp;
                    cp.Push(stepPitch); cp.Push(0.08f);
                    CallN("SET_GAMEPLAY_CAM_RELATIVE_PITCH", cp);
                }
            }
        }

        // #2 Keep steering & engine running on exit
        if (wasInVeh && !inVeh && lastVeh && Int1("DOES_ENTITY_EXIST", lastVeh)) {
            ScriptHook::NativeContext ce; ce.Push(lastVeh); ce.Push(1); ce.Push(1); ce.Push(1);
            CallN("SET_VEHICLE_ENGINE_ON", ce);
            if (fabsf(lastVehSteer) > 0.05f) {
                ScriptHook::NativeContext cs; cs.Push(lastVeh); cs.Push(lastVehSteer);
                CallN("SET_VEHICLE_STEER_BIAS", cs);
            }
            cruiseOn = false;
        }
        wasInVeh = inVeh;

        float speedKmh = 0.0f;
        int32_t gear = 0;
        float fuel = 100.0f;
        bool checkEng = false;
        bool nearGas = false;

        if (inVeh && veh) {
            lastVeh = veh;
            float spdMs = Flt1("GET_ENTITY_SPEED", veh);
            speedKmh = spdMs * 3.6f;
            gear = Int1("GET_VEHICLE_CURRENT_GEAR", veh);
            float hdg = Flt1("GET_ENTITY_HEADING", veh);
            Vector3 vPos = VecPos(veh);

            float dHdg = AngleDiff(hdg, prevHdg);
            if (speedKmh > 3.0f && fabsf(dHdg) > 0.4f) {
                lastVehSteer = std::max(-0.55f, std::min(0.55f, dHdg * 0.08f));
            }

            // #54 Auto-Cancel Turn Signal
            if (indState == 1 || indState == 2) {
                if (fabsf(AngleDiff(hdg, indStartHdg)) > 36.0f) indTurned = true;
                if (indTurned && fabsf(dHdg) < 1.2f) {
                    if (indStableMs == 0.0) indStableMs = now;
                    else if (now - indStableMs > 550.0) {
                        indState = 0; indTurned = false; indStableMs = 0.0;
                        SetIndicators(veh, 0);
                    }
                } else {
                    indStableMs = 0.0;
                }
            }
            prevHdg = hdg;

            // #55 Emergency Brake Hazard (>80 km/h)
            float spdDrop = prevSpeedKmh - speedKmh;
            bool braking = (Int2("IS_CONTROL_PRESSED", 0, 72) != 0);
            if (isDriver && prevSpeedKmh >= 80.0f && spdDrop >= 18.0f && braking && indState == 0) {
                emerHazardEndMs = now + 3200.0;
                SetIndicators(veh, 3);
            }
            if (emerHazardEndMs > 0.0 && now >= emerHazardEndMs) {
                emerHazardEndMs = 0.0;
                if (indState == 0) SetIndicators(veh, 0);
            }

            // #8 Realistic Engine Crash Damage + #27 NPC Crash Reaction
            if (isDriver && spdDrop >= 34.0f && !braking) {
                if (cfg.crashDmgEnabled) {
                    float eh = Flt1("GET_VEHICLE_ENGINE_HEALTH", veh);
                    float pen = std::min(320.0f, spdDrop * 4.5f);
                    float neh = std::max(120.0f, eh - pen);
                    ScriptHook::NativeContext ch; ch.Push(veh); ch.Push(neh);
                    CallN("SET_VEHICLE_ENGINE_HEALTH", ch);
                    if (spdDrop >= 46.0f) {
                        stallEndMs = now + 2600.0;
                        ScriptHook::NativeContext ce; ce.Push(veh); ce.Push(0); ce.Push(1); ce.Push(1);
                        CallN("SET_VEHICLE_ENGINE_ON", ce);
                        Notify("~r~Va cham manh! Dong co tat may tam thoi...");
                    }
                }
                TriggerNpcCrashReaction(veh, vPos);
                cruiseOn = false;
            }
            if (stallEndMs > 0.0) {
                if (now < stallEndMs) {
                    ScriptHook::NativeContext ce; ce.Push(veh); ce.Push(0); ce.Push(1); ce.Push(1);
                    CallN("SET_VEHICLE_ENGINE_ON", ce);
                } else {
                    stallEndMs = 0.0;
                    ScriptHook::NativeContext ce; ce.Push(veh); ce.Push(1); ce.Push(0); ce.Push(0);
                    CallN("SET_VEHICLE_ENGINE_ON", ce);
                }
            }
            prevSpeedKmh = speedKmh;

            checkEng = (Flt1("GET_VEHICLE_ENGINE_HEALTH", veh) < 580.0f);

            // #5 Fuel & #20 Low Fuel Beep
            auto fit = fuelMap.find(veh);
            if (fit == fuelMap.end()) {
                if (fuelMap.size() > 64) fuelMap.clear();
                fuel = 60.0f + float(Rand() % 36);
                fuelMap[veh] = fuel;
            } else {
                fuel = fit->second;
            }
            if (cfg.fuelEnabled && isDriver) {
                float burn = (speedKmh > 1.0f) ? (0.012f + speedKmh * 0.00038f) : 0.003f;
                fuel = std::max(0.0f, fuel - burn * dt);
                fuelMap[veh] = fuel;
                if (fuel <= 0.1f) {
                    ScriptHook::NativeContext ce; ce.Push(veh); ce.Push(0); ce.Push(1); ce.Push(1);
                    CallN("SET_VEHICLE_ENGINE_ON", ce);
                    cruiseOn = false;
                } else if (fuel < 15.0f && (now - lastLowFuelBeepMs > 12000.0)) {
                    lastLowFuelBeepMs = now;
                    PlayBeep("Beep_Red", "DLC_HEIST_HACKING_SNAKE_SOUNDS");
                }
            }

            // Physical 26 Gas Stations: glowing 3D pump zone marker + realistic drive-in auto-refuel!
            float bestGsD = 1e9f;
            Vec3f bestGs{0.f, 0.f, 0.f};
            for (const auto& gs : kGasStations) {
                float dx = vPos.x - gs.x, dy = vPos.y - gs.y;
                float d = sqrtf(dx * dx + dy * dy);
                if (d < bestGsD) { bestGsD = d; bestGs = gs; }
            }
            if (bestGsD < 42.0f) {
                ScriptHook::NativeContext mk;
                mk.Push(1);
                mk.Push(bestGs.x); mk.Push(bestGs.y); mk.Push(bestGs.z - 1.0f);
                mk.Push(0.0f); mk.Push(0.0f); mk.Push(0.0f);
                mk.Push(0.0f); mk.Push(0.0f); mk.Push(0.0f);
                mk.Push(5.2f); mk.Push(5.2f); mk.Push(0.95f);
                mk.Push(isRefueling ? 74 : 34);
                mk.Push(isRefueling ? 222 : 211);
                mk.Push(isRefueling ? 128 : 238);
                mk.Push(115);
                mk.Push(0); mk.Push(0); mk.Push(2); mk.Push(0);
                mk.Push(0); mk.Push(0); mk.Push(0);
                CallN("DRAW_MARKER", mk);
            }
            if ((curFrame & 15) == 0) {
                nearGas = (bestGsD < 16.0f);
                std::lock_guard<std::mutex> lk(uiMtx);
                uiNearGas = nearGas ? 1 : 0;
            }
            if (cfg.fuelEnabled && isDriver && bestGsD < 7.5f && speedKmh < 2.0f && fuel < 99.5f) {
                isRefueling = true;
                float addFuel = 14.0f * dt;
                fuel = std::min(100.0f, fuel + addFuel);
                fuelMap[veh] = fuel;
                refuelCashAccum += addFuel * 0.65f;
                if (refuelCashAccum >= 1.0f) {
                    int32_t charge = int32_t(refuelCashAccum);
                    refuelCashAccum -= float(charge);
                    AddPlayerCash(-charge);
                }
                if (now - lastPumpBeepMs > 550.0) {
                    lastPumpBeepMs = now;
                    PlayBeep("NAV_UP_DOWN", "HUD_FRONTEND_DEFAULT_SOUNDSET");
                }
                if (fuel >= 99.5f) {
                    fuel = 100.0f;
                    fuelMap[veh] = 100.0f;
                    isRefueling = false;
                    PlayBeep("PICK_UP", "HUD_FRONTEND_DEFAULT_SOUNDSET");
                    Notify("~g~Tram xang: Da bom day 100% binh xang!");
                }
            } else {
                isRefueling = false;
                refuelCashAccum = 0.0f;
            }

            // #16 Dynamic Dirt
            if (cfg.dirtEnabled && (curFrame % 30) == 0) {
                float dirt = Flt1("GET_VEHICLE_DIRT_LEVEL", veh);
                float rain = Flt0("GET_RAIN_LEVEL");
                if (rain > 0.25f && speedKmh > 35.0f) {
                    ScriptHook::NativeContext cd; cd.Push(veh); cd.Push(std::max(0.0f, dirt - 0.12f));
                    CallN("SET_VEHICLE_DIRT_LEVEL", cd);
                } else if (speedKmh > 25.0f && (vPos.y > 1200.0f || vPos.z > 85.0f)) {
                    ScriptHook::NativeContext cd; cd.Push(veh); cd.Push(std::min(15.0f, dirt + 0.06f));
                    CallN("SET_VEHICLE_DIRT_LEVEL", cd);
                }
            }

            // #7 Cruise Control
            if (cruiseOn && isDriver) {
                bool brakeOrHb = (Int2("IS_CONTROL_PRESSED", 0, 72) != 0) || (Int2("IS_CONTROL_PRESSED", 0, 76) != 0);
                if (brakeOrHb || fuel <= 0.1f || stallEndMs > 0.0) {
                    cruiseOn = false;
                } else if (spdMs < cruiseSpeedMs - 0.3f) {
                    ScriptHook::NativeContext cf; cf.Push(veh); cf.Push(std::min(cruiseSpeedMs, spdMs + 4.0f * dt));
                    CallN("SET_VEHICLE_FORWARD_SPEED", cf);
                }
            }
        } else {
            prevSpeedKmh = 0.0f;
            isRefueling = false;
            cruiseOn = false;
            indState = 0;
            emerHazardEndMs = 0.0;
        }

        // #3 Injury Limp
        if (cfg.injuryEnabled && (curFrame % 20) == 0) {
            int32_t hp = Int1("GET_ENTITY_HEALTH", player);
            bool needLimp = (hp > 100 && hp < 135);
            if (needLimp && !injuredActive) {
                if (!clipRequested) {
                    ScriptHook::NativeContext rc; PushStr(rc, "move_m@injured");
                    CallN("REQUEST_CLIP_SET", rc);
                    clipRequested = true;
                }
                ScriptHook::NativeContext hc; PushStr(hc, "move_m@injured");
                if (CallN("HAS_CLIP_SET_LOADED", hc) && hc.GetResult<int32_t>() != 0) {
                    ScriptHook::NativeContext sc; sc.Push(player); PushStr(sc, "move_m@injured"); sc.Push(0.35f);
                    CallN("SET_PED_MOVEMENT_CLIPSET", sc);
                    injuredActive = true;
                }
            } else if (!needLimp && injuredActive) {
                ScriptHook::NativeContext rs; rs.Push(player); rs.Push(0.35f);
                CallN("RESET_PED_MOVEMENT_CLIPSET", rs);
                injuredActive = false;
            }
        }

        // #72 Witness 911 + #92 News on 4+ stars
        if ((curFrame % 12) == 0) {
            int32_t pid = Int0("PLAYER_ID");
            int32_t wl = Int1("GET_PLAYER_WANTED_LEVEL", pid);
            if (wl >= 4 && prevWanted < 4) {
                PostNews("TIN NONG: Canh sat Los Santos ban bo truy na cap do cao!");
            }
            if (cfg.witnessEnabled && wl == 1 && prevWanted == 0 && witnessEndMs == 0.0) {
                int32_t peds[32]{};
                int pn = HostEnumerate(nullptr, 0, peds, 32);
                int32_t found = 0;
                Vector3 pp = VecPos(player);
                for (int i = 0; i < pn; ++i) {
                    int32_t p = peds[i];
                    if (!p || p == player || Int2("IS_ENTITY_DEAD", p, 0)) continue;
                    if (Dist2D(pp, VecPos(p)) < 42.0f) {
                        ScriptHook::NativeContext los; los.Push(p); los.Push(player); los.Push(17);
                        if (CallN("HAS_ENTITY_CLEAR_LOS_TO_ENTITY", los) && los.GetResult<int32_t>() != 0) {
                            found = p; break;
                        }
                    }
                }
                ScriptHook::NativeContext cl; cl.Push(pid);
                CallN("CLEAR_PLAYER_WANTED_LEVEL", cl);
                if (found) {
                    witnessPed = found;
                    witnessTargetStars = 1;
                    double grace = (cfg.honor > 20) ? 8000.0 : (cfg.honor < -20 ? 4500.0 : 6000.0);
                    witnessEndMs = now + grace;
                    ScriptHook::NativeContext sc; sc.Push(found); PushStr(sc, "WORLD_HUMAN_STAND_MOBILE"); sc.Push(0); sc.Push(1);
                    CallN("TASK_START_SCENARIO_IN_PLACE", sc);
                    PostNews("CANH BAO: Nhan chung dang goi 911 bao canh sat!");
                } else {
                    Notify("~g~Khong co nhan chung quanh day.");
                }
                wl = 0;
            }
            if (witnessEndMs > 0.0) {
                bool alive = witnessPed && Int1("DOES_ENTITY_EXIST", witnessPed) && !Int2("IS_ENTITY_DEAD", witnessPed, 0);
                if (!alive || Dist2D(VecPos(player), VecPos(witnessPed)) > 85.0f) {
                    witnessEndMs = 0.0; witnessPed = 0;
                    Notify("~g~Da cat duoc nhan chung!");
                } else if (now >= witnessEndMs) {
                    witnessEndMs = 0.0; witnessPed = 0;
                    ScriptHook::NativeContext sw; sw.Push(pid); sw.Push(witnessTargetStars); sw.Push(0);
                    CallN("SET_PLAYER_WANTED_LEVEL", sw);
                    ScriptHook::NativeContext sn; sn.Push(pid); sn.Push(0);
                    CallN("SET_PLAYER_WANTED_LEVEL_NOW", sn);
                    AddHonor(-3);
                }
            }
            prevWanted = wl;
        }

        // #79 Off-Duty Jobs & #84 Bounty Hunter
        if (jobKind != 0 && (curFrame % 15) == 0) {
            Vector3 pp = VecPos(player);
            float honorMult = 1.0f + float(cfg.honor) / 200.0f;
            if (jobKind == 1) {
                if (jobPed && (!Int1("DOES_ENTITY_EXIST", jobPed) || Int2("IS_ENTITY_DEAD", jobPed, 0))) {
                    Notify("~r~GRAB: Khach hang da gap su co, huy cuoc.");
                    CleanupJob();
                } else if (jobStage == 1 && jobPed && Int1("DOES_ENTITY_EXIST", jobPed)) {
                    if (Dist2D(pp, VecPos(jobPed)) < 12.0f && inVeh && veh) {
                        ScriptHook::NativeContext ent;
                        ent.Push(jobPed); ent.Push(veh); ent.Push(10000); ent.Push(0); ent.Push(1.5f); ent.Push(1); ent.Push(0);
                        CallN("TASK_ENTER_VEHICLE", ent);
                        jobStage = 2;
                    }
                } else if (jobStage == 2 && jobPed && veh && Int2("IS_PED_IN_ANY_VEHICLE", jobPed, 0)) {
                    RemoveBlipSafe(jobBlip);
                    ScriptHook::NativeContext ab; ab.Push(jobDest.x); ab.Push(jobDest.y); ab.Push(jobDest.z);
                    jobBlip = CallN("ADD_BLIP_FOR_COORD", ab) ? ab.GetResult<int32_t>() : 0; TrackJobBlip(jobBlip);
                    if (jobBlip) {
                        ScriptHook::NativeContext sc; sc.Push(jobBlip); sc.Push(5); CallN("SET_BLIP_COLOUR", sc);
                        ScriptHook::NativeContext sr; sr.Push(jobBlip); sr.Push(1); CallN("SET_BLIP_ROUTE", sr);
                    }
                    jobStage = 3;
                    Notify("~g~GRAB: Khach da len xe! Cho den diem vang.");
                } else if (jobStage == 3 && Dist2D(pp, Vector3(jobDest.x, jobDest.y, jobDest.z)) < 14.0f) {
                    if (jobPed && veh) {
                        ScriptHook::NativeContext lv; lv.Push(jobPed); lv.Push(veh); lv.Push(0);
                        CallN("TASK_LEAVE_VEHICLE", lv);
                    }
                    int32_t pay = int32_t(260.0f * honorMult);
                    AddPlayerCash(pay); AddHonor(4);
                    char b[80]; snprintf(b, sizeof(b), "~g~GRAB HOAN THANH: +$%d (+4 Uy tin)", pay);
                    Notify(b);
                    CleanupJob();
                }
            } else if (jobKind == 2) {
                if (Dist2D(pp, Vector3(jobDest.x, jobDest.y, jobDest.z)) < 12.0f) {
                    int32_t pay = int32_t(210.0f * honorMult);
                    AddPlayerCash(pay); AddHonor(3);
                    char b[80]; snprintf(b, sizeof(b), "~g~GIAO HANG THANH CONG: +$%d (+3 Uy tin)", pay);
                    Notify(b);
                    CleanupJob();
                }
            } else if (jobKind == 3) {
                if (jobStage == 1 && Dist2D(pp, Vector3(jobDest.x, jobDest.y, jobDest.z)) < 95.0f) {
                    uint32_t pm = Joaat("g_m_y_lost_01");
                    ScriptHook::NativeContext cp;
                    cp.Push(26); cp.Push(pm); cp.Push(jobDest.x); cp.Push(jobDest.y); cp.Push(jobDest.z + 0.5f); cp.Push(0.0f);
                    cp.Push(0); cp.Push(0);
                    jobPed = CallN("CREATE_PED", cp) ? cp.GetResult<int32_t>() : 0;
                    if (jobPed) {
                        ScriptHook::NativeContext sm; sm.Push(jobPed); sm.Push(1); sm.Push(1);
                        CallN("SET_ENTITY_AS_MISSION_ENTITY", sm);
                        ScriptHook::NativeContext gw;
                        gw.Push(jobPed); gw.Push(Joaat("WEAPON_PISTOL")); gw.Push(60); gw.Push(0); gw.Push(1);
                        CallN("GIVE_WEAPON_TO_PED", gw);
                        ScriptHook::NativeContext cb; cb.Push(jobPed); cb.Push(player); cb.Push(0); cb.Push(16);
                        CallN("TASK_COMBAT_PED", cb);
                        jobStage = 2;
                        Notify("~r~Muc tieu truy na da xuat hien! Ap sat < 4m de bat song (+$650).");
                    }
                } else if (jobStage == 2 && jobPed && Int1("DOES_ENTITY_EXIST", jobPed)) {
                    if (Int2("IS_ENTITY_DEAD", jobPed, 0)) {
                        int32_t pay = int32_t(350.0f * honorMult);
                        AddPlayerCash(pay); AddHonor(4);
                        PostNews("TIN NONG: Doi tuong truy na da bi tieu diet!");
                        char b[80]; snprintf(b, sizeof(b), "~g~BOUNTY: Da ha muc tieu +$%d (+4 Uy tin)", pay);
                        Notify(b);
                        CleanupJob();
                    } else if (!inVeh && Dist2D(pp, VecPos(jobPed)) < 3.8f) {
                        ScriptHook::NativeContext hu; hu.Push(jobPed); hu.Push(12000); hu.Push(player); hu.Push(-1); hu.Push(0);
                        CallN("TASK_HANDS_UP", hu);
                        int32_t pay = int32_t(650.0f * honorMult);
                        AddPlayerCash(pay); AddHonor(8);
                        PostNews("TIN NONG: Doi tuong truy na nguy hiem da bi bat song!");
                        char b[80]; snprintf(b, sizeof(b), "~g~BOUNTY BAT SONG: +$%d (+8 Uy tin)", pay);
                        Notify(b);
                        CleanupJob();
                    }
                }
            }
        }

        // #82 Citizen 115/114 Dispatch lifecycle
        if (dispEndMs > 0.0 && (curFrame % 25) == 0) {
            if (now > dispEndMs || !dispVeh || !Int1("DOES_ENTITY_EXIST", dispVeh)) {
                CleanupDispatch();
            } else if (!dispArrived && dispPed && Dist2D(VecPos(dispVeh), Vector3(dispTarget.x, dispTarget.y, dispTarget.z)) < 18.0f) {
                dispArrived = true;
                ScriptHook::NativeContext lv; lv.Push(dispPed); lv.Push(dispVeh); lv.Push(0);
                CallN("TASK_LEAVE_VEHICLE", lv);
                ScriptHook::NativeContext sc; sc.Push(dispPed); PushStr(sc, "CODE_HUMAN_MEDIC_TEND_TO_DEAD"); sc.Push(0); sc.Push(1);
                CallN("TASK_START_SCENARIO_IN_PLACE", sc);
            }
        }

        // #18 + #20 Native 3D World-Space Holo HUD attached to vehicle
        if (inVeh && veh) {
            int32_t activeInd = (emerHazardEndMs > now) ? 3 : indState;
            int32_t indMask = (activeInd == 1) ? 1 : (activeInd == 2) ? 2 : (activeInd == 3) ? 3 : 0;
            Draw3DHoloHud(veh, speedKmh, gear, fuel, indMask, cruiseOn, checkEng, now, dt);
        }

        // Publish telemetry snapshot to Java Holo HUD
        {
            std::lock_guard<std::mutex> lk(uiMtx);
            uiSpeedKmh = int32_t(speedKmh + 0.5f);
            uiGear = gear;
            uiFuelPct = int32_t(fuel + 0.5f);
            int32_t activeInd = (emerHazardEndMs > now) ? 3 : indState;
            uiIndMask = (activeInd == 1) ? 1 : (activeInd == 2) ? 2 : (activeInd == 3) ? 3 : 0;
            uiCruiseOn = cruiseOn ? 1 : 0;
            uiCheckEng = checkEng ? 1 : 0;
            uiInjured = injuredActive ? 1 : 0;
            uiJobKind = jobKind;
        }
    }

    void AppendStatus(char* out, size_t cap) {
        std::lock_guard<std::mutex> lk(uiMtx);
        std::string news;
        if (NowMs() - uiNewsMs < 4000.0) news = uiNews;
        snprintf(out, cap,
                 "|R:%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d|NEWS:%s",
                 uiSpeedKmh, uiGear, uiFuelPct, uiIndMask, uiCruiseOn, uiCheckEng,
                 cfg.honor, int(cfg.camPitchLock), int(cfg.camPitchDeg),
                 int(cfg.blackoutOn), uiNearGas, uiInjured, uiJobKind,
                 news.c_str());
    }
};

inline Engine gRealism;

} // namespace RealismSuite
