#pragma once
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace AmbientEvents {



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

inline uint32_t gRng = 0x5A17C3E1u;
inline uint32_t NextRand() {
    gRng ^= gRng << 13;
    gRng ^= gRng >> 17;
    gRng ^= gRng << 5;
    return gRng;
}

inline bool InvokeName(const char* name, ScriptHook::NativeContext& c) {
    auto it = gNameToFn.find(name);
    if (it == gNameToFn.end()) return false;
    it->second(&c);
    return true;
}

inline int32_t GetInt0(const char* name) {
    ScriptHook::NativeContext c;
    return InvokeName(name, c) ? c.GetResult<int32_t>() : 0;
}

inline int32_t GetInt1(const char* name, int32_t a) {
    ScriptHook::NativeContext c;
    c.Push(a);
    return InvokeName(name, c) ? c.GetResult<int32_t>() : 0;
}

inline Vector3 GetCoords(int32_t ent) {
    ScriptHook::NativeContext c;
    c.Push(ent);
    c.Push(1);
    if (!InvokeName("GET_ENTITY_COORDS", c)) return Vector3();
    return c.GetResult<Vector3>();
}

inline Vector3 GetForward(int32_t ent) {
    ScriptHook::NativeContext c;
    c.Push(ent);
    if (!InvokeName("GET_ENTITY_FORWARD_VECTOR", c)) { Vector3 v{}; v.x = 1.f; return v; }
    return c.GetResult<Vector3>();
}

inline void ReqModel(uint32_t h) {
    ScriptHook::NativeContext c; c.Push(h);
    InvokeName("REQUEST_MODEL", c);
}

inline bool ModelLoaded(uint32_t h) {
    ScriptHook::NativeContext c; c.Push(h);
    return InvokeName("HAS_MODEL_LOADED", c) && (c.GetResult<int32_t>() != 0);
}

inline void ReleaseModel(uint32_t h) {
    ScriptHook::NativeContext c; c.Push(h);
    InvokeName("SET_MODEL_AS_NO_LONGER_NEEDED", c);
}

inline int32_t SpawnVeh(uint32_t h, float x, float y, float z, float hdg) {
    ScriptHook::NativeContext c;
    c.Push(h); c.Push(x); c.Push(y); c.Push(z); c.Push(hdg);
    c.Push(0); c.Push(0); c.Push(0);
    return InvokeName("CREATE_VEHICLE", c) ? c.GetResult<int32_t>() : 0;
}

inline int32_t SpawnPed(int32_t ptype, uint32_t h, float x, float y, float z, float hdg) {
    ScriptHook::NativeContext c;
    c.Push(ptype); c.Push(h); c.Push(x); c.Push(y); c.Push(z); c.Push(hdg);
    c.Push(0); c.Push(0);
    return InvokeName("CREATE_PED", c) ? c.GetResult<int32_t>() : 0;
}

inline int32_t SpawnPedInVeh(int32_t veh, int32_t ptype, uint32_t h, int32_t seat) {
    ScriptHook::NativeContext c;
    c.Push(veh); c.Push(ptype); c.Push(h); c.Push(seat); c.Push(0); c.Push(0);
    return InvokeName("CREATE_PED_INSIDE_VEHICLE", c) ? c.GetResult<int32_t>() : 0;
}

inline int32_t SpawnProp(uint32_t h, float x, float y, float z, float hdg) {
    ScriptHook::NativeContext c;
    c.Push(h); c.Push(x); c.Push(y); c.Push(z); c.Push(0); c.Push(0); c.Push(1);
    int32_t obj = InvokeName("CREATE_OBJECT", c) ? c.GetResult<int32_t>() : 0;
    if (obj) {
        ScriptHook::NativeContext ch; ch.Push(obj); ch.Push(hdg); InvokeName("SET_ENTITY_HEADING", ch);
        ScriptHook::NativeContext cg; cg.Push(obj); InvokeName("PLACE_OBJECT_ON_GROUND_PROPERLY", cg);
    }
    return obj;
}

inline void StartScenario(int32_t ped, const char* scen) {
    if (!ped) return;
    ScriptHook::NativeContext c;
    c.Push(ped);
    c.PushRaw(reinterpret_cast<uintptr_t>(scen));
    c.Push(0);
    c.Push(1);
    InvokeName("TASK_START_SCENARIO_IN_PLACE", c);
}

inline void SetHazards(int32_t veh) {
    if (!veh) return;
    ScriptHook::NativeContext c0; c0.Push(veh); c0.Push(0); c0.Push(1); InvokeName("SET_VEHICLE_INDICATOR_LIGHTS", c0);
    ScriptHook::NativeContext c1; c1.Push(veh); c1.Push(1); c1.Push(1); InvokeName("SET_VEHICLE_INDICATOR_LIGHTS", c1);
}

inline int32_t AddBlip(int32_t ent, int32_t sprite, int32_t colour) {
    ScriptHook::NativeContext c; c.Push(ent);
    if (!InvokeName("ADD_BLIP_FOR_ENTITY", c)) return 0;
    int32_t b = c.GetResult<int32_t>();
    if (b) {
        ScriptHook::NativeContext c1; c1.Push(b); c1.Push(sprite); InvokeName("SET_BLIP_SPRITE", c1);
        ScriptHook::NativeContext c2; c2.Push(b); c2.Push(colour); InvokeName("SET_BLIP_COLOUR", c2);
        ScriptHook::NativeContext c3; c3.Push(b); c3.Push(0.95f); InvokeName("SET_BLIP_SCALE", c3);
        ScriptHook::NativeContext c4; c4.Push(b); c4.Push(1); InvokeName("SET_BLIP_FLASHES", c4);
    }
    return b;
}

inline void GiveWeapon(int32_t ped, uint32_t weap, int32_t ammo) {
    ScriptHook::NativeContext c;
    c.Push(ped); c.Push(weap); c.Push(ammo); c.Push(0); c.Push(1);
    InvokeName("GIVE_WEAPON_TO_PED", c);
}

inline void SetAlert(const char* msg) {
    {
        std::lock_guard<std::mutex> lk(gHintMtx);
        gLastHint = std::string("Tin bao: ") + msg;
        gLastHintMs = NowMs() + 4500.0;
    }
    ScriptHook::NativeContext c1; c1.PushRaw(reinterpret_cast<uintptr_t>("STRING"));
    InvokeName("BEGIN_TEXT_COMMAND_THEFEED_POST", c1);
    ScriptHook::NativeContext c2; c2.PushRaw(reinterpret_cast<uintptr_t>(msg));
    InvokeName("ADD_TEXT_COMPONENT_SUBSTRING_PLAYER_NAME", c2);
    ScriptHook::NativeContext c3; c3.Push(0); c3.Push(1);
    InvokeName("END_TEXT_COMMAND_THEFEED_POST_TICKER", c3);
}

inline void MarkNoLongerNeeded(int32_t ent) {
    if (!ent) return;
    int64_t slot = static_cast<int64_t>(ent);
    ScriptHook::NativeContext c;
    c.PushRaw(reinterpret_cast<uintptr_t>(&slot));
    InvokeName("SET_ENTITY_AS_NO_LONGER_NEEDED", c);
}

inline void DeleteOrReleaseEntity(int32_t ent, const Vector3& pPos) {
    if (!ent || !GetInt1("DOES_ENTITY_EXIST", ent)) return;
    Vector3 ep = GetCoords(ent);
    float dx = ep.x - pPos.x, dy = ep.y - pPos.y;
    if (dx * dx + dy * dy > 65.0f * 65.0f) {
        ScriptHook::NativeContext sm; sm.Push(ent); sm.Push(1); sm.Push(1);
        InvokeName("SET_ENTITY_AS_MISSION_ENTITY", sm);
        int64_t slot = static_cast<int64_t>(ent);
        ScriptHook::NativeContext d;
        d.PushRaw(reinterpret_cast<uintptr_t>(&slot));
        InvokeName("DELETE_ENTITY", d);
    } else {
        MarkNoLongerNeeded(ent);
    }
}

inline void DelBlip(int32_t b) {
    if (!b) return;
    { ScriptHook::NativeContext r; r.Push(b); r.Push(0); InvokeName("SET_BLIP_ROUTE", r); }
    { ScriptHook::NativeContext d; d.Push(b); d.Push(0); InvokeName("SET_BLIP_DISPLAY", d); }
    { ScriptHook::NativeContext a; a.Push(b); a.Push(0); InvokeName("SET_BLIP_ALPHA", a); }
    int64_t slot = static_cast<int64_t>(b);
    ScriptHook::NativeContext c;
    c.PushRaw(reinterpret_cast<uintptr_t>(&slot));
    InvokeName("REMOVE_BLIP", c);
}

enum State { ST_IDLE = 0, ST_LOADING = 1, ST_ACTIVE = 2 };

struct Engine {
    State st = ST_IDLE;
    std::atomic<int> forceTrigger{0};
    void TriggerNow() { forceTrigger.store(1); }
    int eventType = 0;
    int lastEventType = -1;
    double nextSpawnMs = 0.0;
    double stateStartMs = 0.0;
    Vector3 origin{};
    float heading = 0.0f;
    std::vector<uint32_t> models;
    std::vector<int32_t> entities;
    std::vector<int32_t> blips;
    uint32_t relGrpA = 0;
    uint32_t relGrpB = 0;
    bool relReady = false;

    void EnsureRelGroups() {
        if (relReady) return;
        uint64_t a = 0, b = 0;
        {
            ScriptHook::NativeContext c;
            c.PushRaw(reinterpret_cast<uintptr_t>("AMBIENT_EVT_A"));
            c.PushRaw(reinterpret_cast<uintptr_t>(&a));
            InvokeName("ADD_RELATIONSHIP_GROUP", c);
        }
        {
            ScriptHook::NativeContext c;
            c.PushRaw(reinterpret_cast<uintptr_t>("AMBIENT_EVT_B"));
            c.PushRaw(reinterpret_cast<uintptr_t>(&b));
            InvokeName("ADD_RELATIONSHIP_GROUP", c);
        }
        relGrpA = static_cast<uint32_t>(a);
        relGrpB = static_cast<uint32_t>(b);
        if (relGrpA && relGrpB) {
            auto setRel = [](int32_t rel, uint32_t g1, uint32_t g2) {
                ScriptHook::NativeContext c; c.Push(rel); c.Push(g1); c.Push(g2);
                InvokeName("SET_RELATIONSHIP_BETWEEN_GROUPS", c);
            };
            setRel(5, relGrpA, relGrpB);
            setRel(5, relGrpB, relGrpA);
            uint32_t playerGrp = Joaat("PLAYER");
            setRel(3, relGrpA, playerGrp);
            setRel(3, relGrpB, playerGrp);
            relReady = true;
        }
    }

    void Cleanup(double now) {
        int32_t pl = GetInt0("PLAYER_PED_ID");
        Vector3 pPos = pl ? GetCoords(pl) : Vector3();
        for (int32_t b : blips) DelBlip(b);
        blips.clear();
        for (int32_t e : entities) DeleteOrReleaseEntity(e, pPos);
        entities.clear();
        for (uint32_t m : models) ReleaseModel(m);
        models.clear();
        st = ST_IDLE;
        nextSpawnMs = now + 75000.0 + double(NextRand() % 40000u); // 75-115s
    }

    void SpawnEvent(double now) {
        EnsureRelGroups();
        float x = origin.x, y = origin.y, z = origin.z, h = heading;
        float rad = h * 0.01745329f;
        float fx = -std::sin(rad), fy = std::cos(rad);
        float rx = std::cos(rad),  ry = std::sin(rad);

        if (eventType == 0) {
            // 1. Tai nan giao thong / Xe boc khoi
            int32_t v1 = SpawnVeh(models[0], x, y, z + 0.3f, h);
            int32_t v2 = SpawnVeh(models[1], x + fx * 3.8f, y + fy * 3.8f, z + 0.3f, h + 75.0f);
            int32_t p1 = SpawnPed(4, models[2], x + rx * 3.2f, y + ry * 3.2f, z + 0.2f, h);
            if (v1) {
                entities.push_back(v1);
                SetHazards(v1);
                ScriptHook::NativeContext c1; c1.Push(v1); c1.Push(120.0f); InvokeName("SET_VEHICLE_ENGINE_HEALTH", c1);
                ScriptHook::NativeContext c2; c2.Push(v1); c2.Push(1); c2.Push(1); c2.Push(0); InvokeName("SET_VEHICLE_ENGINE_ON", c2);
                if ((NextRand() & 1) == 0) {
                    ScriptHook::NativeContext cf; cf.Push(v1); InvokeName("START_ENTITY_FIRE", cf);
                }
                blips.push_back(AddBlip(v1, 225, 5));
            }
            if (v2) entities.push_back(v2);
            if (p1) {
                entities.push_back(p1);
                ScriptHook::NativeContext ct; ct.Push(p1); ct.Push(x); ct.Push(y); ct.Push(z); ct.Push(80.0f); ct.Push(-1);
                InvokeName("TASK_SMART_FLEE_COORD", ct);
            }
            SetAlert("[Su kien] Tai nan giao thong phia truoc!");
        } else if (eventType == 1) {
            // 2. Bang dang dau sung
            int32_t vA = SpawnVeh(models[0], x - rx * 4.5f, y - ry * 4.5f, z + 0.3f, h + 25.0f);
            int32_t vB = SpawnVeh(models[1], x + rx * 4.5f, y + ry * 4.5f, z + 0.3f, h - 155.0f);
            if (vA) entities.push_back(vA);
            if (vB) entities.push_back(vB);
            int32_t a1 = SpawnPed(26, models[2], x - rx * 3.0f, y - ry * 3.0f, z + 0.2f, h);
            int32_t a2 = SpawnPed(26, models[2], x - rx * 3.5f + fx * 2.0f, y - ry * 3.5f + fy * 2.0f, z + 0.2f, h);
            int32_t b1 = SpawnPed(26, models[3], x + rx * 3.0f, y + ry * 3.0f, z + 0.2f, h + 180.0f);
            int32_t b2 = SpawnPed(26, models[3], x + rx * 3.5f + fx * 2.0f, y + ry * 3.5f + fy * 2.0f, z + 0.2f, h + 180.0f);
            int32_t grpA[2] = {a1, a2}, grpB[2] = {b1, b2};
            uint32_t pistol = Joaat("WEAPON_PISTOL");
            uint32_t smg = Joaat("WEAPON_MICROSMG");
            for (int i = 0; i < 2; ++i) {
                if (grpA[i]) {
                    entities.push_back(grpA[i]);
                    GiveWeapon(grpA[i], i == 0 ? smg : pistol, 120);
                    ScriptHook::NativeContext cr; cr.Push(grpA[i]); cr.Push(relGrpA); InvokeName("SET_PED_RELATIONSHIP_GROUP_HASH", cr);
                    if (grpB[i]) {
                        ScriptHook::NativeContext cc; cc.Push(grpA[i]); cc.Push(grpB[i]); cc.Push(0); cc.Push(16);
                        InvokeName("TASK_COMBAT_PED", cc);
                    }
                }
                if (grpB[i]) {
                    entities.push_back(grpB[i]);
                    GiveWeapon(grpB[i], i == 0 ? pistol : smg, 120);
                    ScriptHook::NativeContext cr; cr.Push(grpB[i]); cr.Push(relGrpB); InvokeName("SET_PED_RELATIONSHIP_GROUP_HASH", cr);
                    if (grpA[i]) {
                        ScriptHook::NativeContext cc; cc.Push(grpB[i]); cc.Push(grpA[i]); cc.Push(0); cc.Push(16);
                        InvokeName("TASK_COMBAT_PED", cc);
                    }
                }
            }
            if (a1) blips.push_back(AddBlip(a1, 310, 1));
            SetAlert("[Su kien] Bang dang dang dau sung gan day!");
        } else if (eventType == 2) {
            // 3. Cuop giat duong pho
            int32_t victim = SpawnPed(4, models[0], x + fx * 4.0f, y + fy * 4.0f, z + 0.2f, h);
            int32_t mugger = SpawnPed(26, models[1], x, y, z + 0.2f, h);
            if (victim && mugger) {
                entities.push_back(victim);
                entities.push_back(mugger);
                GiveWeapon(mugger, Joaat("WEAPON_PISTOL"), 60);
                ScriptHook::NativeContext cr1; cr1.Push(mugger); cr1.Push(relGrpA); InvokeName("SET_PED_RELATIONSHIP_GROUP_HASH", cr1);
                ScriptHook::NativeContext cr2; cr2.Push(victim); cr2.Push(relGrpB); InvokeName("SET_PED_RELATIONSHIP_GROUP_HASH", cr2);
                ScriptHook::NativeContext cf; cf.Push(victim); cf.Push(mugger); cf.Push(150.0f); cf.Push(-1); cf.Push(0); cf.Push(0);
                InvokeName("TASK_SMART_FLEE_PED", cf);
                ScriptHook::NativeContext cc; cc.Push(mugger); cc.Push(victim); cc.Push(0); cc.Push(16);
                InvokeName("TASK_COMBAT_PED", cc);
                blips.push_back(AddBlip(mugger, 303, 47));
                SetAlert("[Su kien] Co vu cuop giat ngay phia truoc!");
            }
        } else if (eventType == 3) {
            // 4. Canh sat AI truy duoi xe bo chay
            int32_t suspVeh = SpawnVeh(models[0], x + fx * 14.0f, y + fy * 14.0f, z + 0.3f, h);
            int32_t copVeh  = SpawnVeh(models[1], x, y, z + 0.3f, h);
            int32_t susp = suspVeh ? SpawnPedInVeh(suspVeh, 26, models[2], -1) : 0;
            int32_t cop  = copVeh  ? SpawnPedInVeh(copVeh,  6,  models[3], -1) : 0;
            if (suspVeh) entities.push_back(suspVeh);
            if (copVeh) {
                entities.push_back(copVeh);
                ScriptHook::NativeContext cs; cs.Push(copVeh); cs.Push(1); InvokeName("SET_VEHICLE_SIREN", cs);
                blips.push_back(AddBlip(copVeh, 56, 3));
            }
            if (susp) {
                entities.push_back(susp);
                ScriptHook::NativeContext cd; cd.Push(susp); cd.Push(suspVeh); cd.Push(42.0f); cd.Push(786468);
                InvokeName("TASK_VEHICLE_DRIVE_WANDER", cd);
            }
            if (cop && susp) {
                entities.push_back(cop);
                ScriptHook::NativeContext ch; ch.Push(cop); ch.Push(susp);
                InvokeName("TASK_VEHICLE_CHASE", ch);
            }
            SetAlert("[Su kien] Canh sat AI dang truy duoi xe bo chay!");
        } else if (eventType == 4) {
            // 5. Au da duong pho
            int32_t p1 = SpawnPed(4, models[0], x - rx * 1.5f, y - ry * 1.5f, z + 0.2f, h + 90.0f);
            int32_t p2 = SpawnPed(4, models[1], x + rx * 1.5f, y + ry * 1.5f, z + 0.2f, h - 90.0f);
            if (p1 && p2) {
                entities.push_back(p1);
                entities.push_back(p2);
                ScriptHook::NativeContext cr1; cr1.Push(p1); cr1.Push(relGrpA); InvokeName("SET_PED_RELATIONSHIP_GROUP_HASH", cr1);
                ScriptHook::NativeContext cr2; cr2.Push(p2); cr2.Push(relGrpB); InvokeName("SET_PED_RELATIONSHIP_GROUP_HASH", cr2);
                ScriptHook::NativeContext c1; c1.Push(p1); c1.Push(p2); c1.Push(0); c1.Push(16); InvokeName("TASK_COMBAT_PED", c1);
                ScriptHook::NativeContext c2; c2.Push(p2); c2.Push(p1); c2.Push(0); c2.Push(16); InvokeName("TASK_COMBAT_PED", c2);
                blips.push_back(AddBlip(p1, 311, 5));
                SetAlert("[Su kien] Xay ra au da tren pho gan day!");
            }
        } else if (eventType == 5) {
            // 6. Cong nhan sua duong / Cong truong
            int32_t truck = SpawnVeh(models[0], x + rx * 2.2f, y + ry * 2.2f, z + 0.3f, h);
            if (truck) {
                entities.push_back(truck);
                SetHazards(truck);
                ScriptHook::NativeContext ce; ce.Push(truck); ce.Push(1); ce.Push(1); ce.Push(0); InvokeName("SET_VEHICLE_ENGINE_ON", ce);
                blips.push_back(AddBlip(truck, 402, 47));
            }
            int32_t w1 = SpawnPed(4, models[1], x + rx * 1.6f + fx * 5.0f, y + ry * 1.6f + fy * 5.0f, z + 0.2f, h + 180.0f);
            int32_t w2 = SpawnPed(4, models[2], x + rx * 3.0f + fx * 3.5f, y + ry * 3.0f + fy * 3.5f, z + 0.2f, h + 120.0f);
            if (w1) { entities.push_back(w1); StartScenario(w1, "WORLD_HUMAN_CONST_DRILL"); }
            if (w2) { entities.push_back(w2); StartScenario(w2, "WORLD_HUMAN_CLIPBOARD"); }
            int32_t bar = SpawnProp(models[4], x + rx * 1.8f - fx * 4.5f, y + ry * 1.8f - fy * 4.5f, z + 0.2f, h);
            if (bar) entities.push_back(bar);
            for (int k = -1; k <= 1; ++k) {
                int32_t cone = SpawnProp(models[3], x + rx * 0.4f + fx * (k * 3.5f + 2.0f), y + ry * 0.4f + fy * (k * 3.5f + 2.0f), z + 0.2f, h);
                if (cone) entities.push_back(cone);
            }
            SetAlert("[Su kien] Cong truong dang sua duong phia truoc!");
        } else if (eventType == 6) {
            // 7. Xe chet may mo nap capo ven duong
            int32_t car = SpawnVeh(models[0], x + rx * 2.5f, y + ry * 2.5f, z + 0.3f, h);
            if (car) {
                entities.push_back(car);
                SetHazards(car);
                ScriptHook::NativeContext ch; ch.Push(car); ch.Push(220.0f); InvokeName("SET_VEHICLE_ENGINE_HEALTH", ch);
                ScriptHook::NativeContext cd; cd.Push(car); cd.Push(4); cd.Push(0); cd.Push(1); InvokeName("SET_VEHICLE_DOOR_OPEN", cd);
                blips.push_back(AddBlip(car, 225, 5));
            }
            int32_t owner = SpawnPed(4, models[1], x + rx * 2.5f + fx * 3.2f, y + ry * 2.5f + fy * 3.2f, z + 0.2f, h + 180.0f);
            if (owner) {
                entities.push_back(owner);
                StartScenario(owner, "WORLD_HUMAN_STAND_MOBILE");
            }
            SetAlert("[Su kien] Co xe bi hu dang do sua ven duong!");
        } else if (eventType == 7) {
            // 8. Xe cuu thuong cap cuu nan nhan
            int32_t amb = SpawnVeh(models[0], x + rx * 2.0f, y + ry * 2.0f, z + 0.3f, h + 15.0f);
            if (amb) {
                entities.push_back(amb);
                ScriptHook::NativeContext cs; cs.Push(amb); cs.Push(1); InvokeName("SET_VEHICLE_SIREN", cs);
                blips.push_back(AddBlip(amb, 61, 2));
            }
            int32_t vic = SpawnPed(4, models[2], x + rx * 3.8f + fx * 4.5f, y + ry * 3.8f + fy * 4.5f, z + 0.2f, h);
            int32_t m1  = SpawnPed(4, models[1], x + rx * 2.6f + fx * 4.5f, y + ry * 2.6f + fy * 4.5f, z + 0.2f, h - 90.0f);
            int32_t m2  = SpawnPed(4, models[1], x + rx * 3.0f + fx * 2.8f, y + ry * 3.0f + fy * 2.8f, z + 0.2f, h);
            if (vic) {
                entities.push_back(vic);
                ScriptHook::NativeContext cr; cr.Push(vic); cr.Push(120000); cr.Push(120000); cr.Push(0); cr.Push(0); cr.Push(0); cr.Push(0);
                InvokeName("SET_PED_TO_RAGDOLL", cr);
            }
            if (m1) { entities.push_back(m1); StartScenario(m1, "CODE_HUMAN_MEDIC_TEND_TO_DEAD"); }
            if (m2) { entities.push_back(m2); StartScenario(m2, "WORLD_HUMAN_CLIPBOARD"); }
            SetAlert("[Su kien] Xe cuu thuong dang cap cuu gan day!");
        } else if (eventType == 8) {
            // 9. Dua xe trai phep
            int32_t c1 = SpawnVeh(models[0], x - rx * 1.8f, y - ry * 1.8f, z + 0.3f, h);
            int32_t c2 = SpawnVeh(models[1], x + rx * 1.8f + fx * 2.5f, y + ry * 1.8f + fy * 2.5f, z + 0.3f, h);
            int32_t d1 = c1 ? SpawnPedInVeh(c1, 4, models[2], -1) : 0;
            int32_t d2 = c2 ? SpawnPedInVeh(c2, 4, models[3], -1) : 0;
            if (c1) { entities.push_back(c1); blips.push_back(AddBlip(c1, 315, 27)); }
            if (c2) entities.push_back(c2);
            if (d1 && c1) {
                entities.push_back(d1);
                ScriptHook::NativeContext cd; cd.Push(d1); cd.Push(c1); cd.Push(55.0f); cd.Push(786468);
                InvokeName("TASK_VEHICLE_DRIVE_WANDER", cd);
            }
            if (d2 && c2) {
                entities.push_back(d2);
                ScriptHook::NativeContext cd; cd.Push(d2); cd.Push(c2); cd.Push(58.0f); cd.Push(786468);
                InvokeName("TASK_VEHICLE_DRIVE_WANDER", cd);
            }
            SetAlert("[Su kien] Phat hien nhom dua xe trai phep!");
        } else if (eventType == 9) {
            // 10. Xe boc thep cho tien
            int32_t van = SpawnVeh(models[0], x, y, z + 0.3f, h);
            int32_t g1 = van ? SpawnPedInVeh(van, 6, models[1], -1) : 0;
            int32_t g2 = van ? SpawnPedInVeh(van, 6, models[1],  0) : 0;
            if (van) { entities.push_back(van); blips.push_back(AddBlip(van, 67, 3)); }
            if (g1 && van) {
                entities.push_back(g1);
                GiveWeapon(g1, Joaat("WEAPON_PISTOL"), 90);
                ScriptHook::NativeContext cd; cd.Push(g1); cd.Push(van); cd.Push(18.0f); cd.Push(786603);
                InvokeName("TASK_VEHICLE_DRIVE_WANDER", cd);
            }
            if (g2) {
                entities.push_back(g2);
                GiveWeapon(g2, Joaat("WEAPON_PUMPSHOTGUN"), 40);
            }
            SetAlert("[Su kien] Xe boc thep cho tien dang di ngang qua!");
        } else if (eventType == 10) {
            // 11. Xe chay + Xe cuu hoa 114 (#81)
            int32_t car = SpawnVeh(models[0], x, y, z + 0.25f, h);
            int32_t ftrk = SpawnVeh(models[1], x - fx * 8.5f, y - fy * 8.5f, z + 0.3f, h);
            int32_t fm = SpawnPed(6, models[2], x - fx * 3.5f + rx * 2.5f, y - fy * 3.5f + ry * 2.5f, z, h);
            if (car) {
                entities.push_back(car);
                blips.push_back(AddBlip(car, 436, 1));
                ScriptHook::NativeContext fi; fi.Push(car); InvokeName("START_ENTITY_FIRE", fi);
                ScriptHook::NativeContext eh; eh.Push(car); eh.Push(120.0f); InvokeName("SET_VEHICLE_ENGINE_HEALTH", eh);
            }
            if (ftrk) {
                entities.push_back(ftrk);
                ScriptHook::NativeContext sr; sr.Push(ftrk); sr.Push(1); InvokeName("SET_VEHICLE_SIREN", sr);
            }
            if (fm) {
                entities.push_back(fm);
                GiveWeapon(fm, Joaat("WEAPON_FIREEXTINGUISHER"), 1000);
                ScriptHook::NativeContext sc; sc.Push(fm); sc.PushRaw(reinterpret_cast<uintptr_t>("WORLD_HUMAN_CLIPBOARD")); sc.Push(0); sc.Push(1);
                InvokeName("TASK_START_SCENARIO_IN_PLACE", sc);
            }
            SetAlert("[Su kien] Xe boc chay ben duong - Luc luong 114 dang xu ly!");
        } else if (eventType == 11) {
            // 12. Nguoi dan ngat xiu can cap cuu 115 (#81)
            int32_t vic = SpawnPed(4, models[0], x + rx * 3.2f, y + ry * 3.2f, z, h);
            int32_t bys = SpawnPed(5, models[1], x + rx * 4.5f, y + ry * 4.5f, z, h + 160.0f);
            if (vic) {
                entities.push_back(vic);
                blips.push_back(AddBlip(vic, 153, 1));
                ScriptHook::NativeContext hp; hp.Push(vic); hp.Push(115); InvokeName("SET_ENTITY_HEALTH", hp);
                ScriptHook::NativeContext rg; rg.Push(vic); rg.Push(20000); rg.Push(20000); rg.Push(0); rg.Push(1); rg.Push(1); rg.Push(0);
                InvokeName("SET_PED_TO_RAGDOLL", rg);
            }
            if (bys) {
                entities.push_back(bys);
                ScriptHook::NativeContext sc; sc.Push(bys); sc.PushRaw(reinterpret_cast<uintptr_t>("WORLD_HUMAN_STAND_MOBILE")); sc.Push(0); sc.Push(1);
                InvokeName("TASK_START_SCENARIO_IN_PLACE", sc);
            }
            SetAlert("[Su kien] Nguoi dan bi ngat ben le duong - Can ho tro 115!");
        } else if (eventType == 12) {
            // 13. Cuop giat tren via he (#81)
            int32_t vic = SpawnPed(5, models[0], x + rx * 3.5f, y + ry * 3.5f, z, h);
            int32_t thf = SpawnPed(26, models[1], x + rx * 4.5f + fx * 2.0f, y + ry * 4.5f + fy * 2.0f, z, h);
            if (vic) {
                entities.push_back(vic);
                ScriptHook::NativeContext hu; hu.Push(vic); hu.Push(10000); hu.Push(thf ? thf : GetInt0("PLAYER_PED_ID")); hu.Push(-1); hu.Push(0);
                InvokeName("TASK_HANDS_UP", hu);
            }
            if (thf) {
                entities.push_back(thf);
                blips.push_back(AddBlip(thf, 1, 1));
                ScriptHook::NativeContext fl; fl.Push(thf); fl.Push(vic ? vic : GetInt0("PLAYER_PED_ID")); fl.Push(180.0f); fl.Push(-1); fl.Push(0); fl.Push(0);
                InvokeName("TASK_SMART_FLEE_PED", fl);
            }
            SetAlert("[Su kien] Phat hien ten cuop giat dang bo chay tren via he!");
        } else {
            // 14. Chot kiem tra giao thong CSGT (#81)
            int32_t c1 = SpawnVeh(models[0], x + rx * 2.2f, y + ry * 2.2f, z + 0.25f, h + 25.0f);
            int32_t c2 = SpawnVeh(models[1], x - rx * 2.2f, y - ry * 2.2f, z + 0.25f, h - 25.0f);
            int32_t o1 = SpawnPed(6, models[2], x + rx * 3.8f + fx * 2.0f, y + ry * 3.8f + fy * 2.0f, z, h + 180.0f);
            int32_t o2 = SpawnPed(6, models[2], x - rx * 3.8f + fx * 2.0f, y - ry * 3.8f + fy * 2.0f, z, h + 180.0f);
            if (c1) {
                entities.push_back(c1);
                blips.push_back(AddBlip(c1, 60, 3));
                ScriptHook::NativeContext sr; sr.Push(c1); sr.Push(1); InvokeName("SET_VEHICLE_SIREN", sr);
            }
            if (c2) {
                entities.push_back(c2);
                ScriptHook::NativeContext sr; sr.Push(c2); sr.Push(1); InvokeName("SET_VEHICLE_SIREN", sr);
            }
            for (int k = -1; k <= 1; ++k) {
                ScriptHook::NativeContext co;
                co.Push(models[3]); co.Push(x + rx * (k * 2.0f) + fx * 4.5f); co.Push(y + ry * (k * 2.0f) + fy * 4.5f); co.Push(z);
                co.Push(0); co.Push(0); co.Push(0);
                if (InvokeName("CREATE_OBJECT", co)) {
                    int32_t obj = co.GetResult<int32_t>();
                    if (obj) entities.push_back(obj);
                }
            }
            if (o1) {
                entities.push_back(o1);
                ScriptHook::NativeContext sc; sc.Push(o1); sc.PushRaw(reinterpret_cast<uintptr_t>("WORLD_HUMAN_COP_IDLES")); sc.Push(0); sc.Push(1);
                InvokeName("TASK_START_SCENARIO_IN_PLACE", sc);
            }
            if (o2) {
                entities.push_back(o2);
                ScriptHook::NativeContext sc; sc.Push(o2); sc.PushRaw(reinterpret_cast<uintptr_t>("WORLD_HUMAN_COP_IDLES")); sc.Push(0); sc.Push(1);
                InvokeName("TASK_START_SCENARIO_IN_PLACE", sc);
            }
            SetAlert("[Su kien] Chot kiem tra giao thong CSGT phia truoc!");
        }

        for (uint32_t m : models) ReleaseModel(m);
        models.clear();
        st = ST_ACTIVE;
        stateStartMs = now;
    }

    void Step(int32_t curFrame) {
        if ((curFrame % 30) != 0) return;
        double now = NowMs();
        if (nextSpawnMs == 0.0) {
            gRng ^= static_cast<uint32_t>(curFrame) * 2654435761u;
            nextSpawnMs = now + 18000.0 + double(NextRand() % 12000u); // su kien dau sau 18-30s
            return;
        }
        int32_t player = GetInt0("PLAYER_PED_ID");
        if (!player) return;

        if (forceTrigger.exchange(0) == 1) {
            if (st != ST_IDLE) Cleanup(now);
            nextSpawnMs = 0.0;
        }
        if (st == ST_IDLE) {
            if (now < nextSpawnMs) return;
            if (GetInt0("GET_MISSION_FLAG") != 0 || GetInt0("IS_CUTSCENE_ACTIVE") != 0) {
                nextSpawnMs = now + 20000.0;
                return;
            }
            if (GetInt1("IS_ENTITY_DEAD", player) != 0 || GetInt1("GET_INTERIOR_FROM_ENTITY", player) != 0) {
                nextSpawnMs = now + 15000.0;
                return;
            }
            Vector3 pPos = GetCoords(player);
            Vector3 fwd = GetForward(player);
            float dist = 75.0f + float(NextRand() % 40u);
            float tx = pPos.x + fwd.x * dist;
            float ty = pPos.y + fwd.y * dist;
            float tz = pPos.z;

            Vector3 nodePos{};
            uint64_t hdgSlot = 0;
            ScriptHook::NativeContext nc;
            nc.Push(tx); nc.Push(ty); nc.Push(tz);
            nc.PushRaw(reinterpret_cast<uintptr_t>(&nodePos));
            nc.PushRaw(reinterpret_cast<uintptr_t>(&hdgSlot));
            nc.Push(1); nc.Push(3.0f); nc.Push(0);
            if (!InvokeName("GET_CLOSEST_VEHICLE_NODE_WITH_HEADING", nc) || nc.GetResult<int32_t>() == 0) {
                ScriptHook::NativeContext nf;
                nf.Push(tx); nf.Push(ty); nf.Push(tz);
                nf.PushRaw(reinterpret_cast<uintptr_t>(&nodePos));
                nf.Push(1); nf.Push(3.0f); nf.Push(0.0f);
                if (!InvokeName("GET_CLOSEST_VEHICLE_NODE", nf) || (nodePos.x == 0.f && nodePos.y == 0.f)) {
                    nextSpawnMs = now + 8000.0;
                    return;
                }
            }
            float dx = nodePos.x - pPos.x, dy = nodePos.y - pPos.y;
            float d2 = dx * dx + dy * dy;
            if (d2 < 30.0f * 30.0f || d2 > 240.0f * 240.0f) {
                nextSpawnMs = now + 10000.0;
                return;
            }
            origin = nodePos;
            uint32_t hu = static_cast<uint32_t>(hdgSlot);
            std::memcpy(&heading, &hu, sizeof(float));

            eventType = static_cast<int>(NextRand() % 14u);
            if (eventType == lastEventType) eventType = (eventType + 1) % 14;
            lastEventType = eventType;

            models.clear();
            switch (eventType) {
                case 0: models = { Joaat("premier"), Joaat("asea"), Joaat("a_m_m_business_01") }; break;
                case 1: models = { Joaat("tornado"), Joaat("primo"), Joaat("g_m_y_mexgoon_01"), Joaat("g_m_y_ballaeast_01") }; break;
                case 2: models = { Joaat("a_m_y_hipster_01"), Joaat("g_m_y_salvagoon_01") }; break;
                case 3: models = { Joaat("buffalo"), Joaat("police"), Joaat("g_m_y_salvagoon_01"), Joaat("s_m_y_cop_01") }; break;
                case 4: models = { Joaat("a_m_y_hipster_01"), Joaat("g_m_y_mexgoon_01") }; break;
                case 5: models = { Joaat("utillitruck3"), Joaat("s_m_y_construct_01"), Joaat("s_m_y_construct_02"), Joaat("prop_roadcone02a"), Joaat("prop_barrier_work05") }; break;
                case 6: models = { Joaat("blista"), Joaat("a_m_m_business_01") }; break;
                case 7: models = { Joaat("ambulance"), Joaat("s_m_m_paramedic_01"), Joaat("a_m_y_hipster_01") }; break;
                case 8: models = { Joaat("comet2"), Joaat("elegy2"), Joaat("a_m_y_stbla_01"), Joaat("a_m_y_stwhi_01") }; break;
                case 9: models = { Joaat("stockade"), Joaat("s_m_m_armoured_01") }; break;
                case 10: models = { Joaat("primo"), Joaat("firetruk"), Joaat("s_m_y_fireman_01") }; break;
                case 11: models = { Joaat("a_m_y_hipster_01"), Joaat("a_f_y_hipster_01") }; break;
                case 12: models = { Joaat("a_f_y_business_01"), Joaat("g_m_y_mexgoon_01") }; break;
                default: models = { Joaat("police"), Joaat("police3"), Joaat("s_m_y_cop_01"), Joaat("prop_roadcone02a") }; break;
            }
            for (uint32_t m : models) ReqModel(m);
            st = ST_LOADING;
            stateStartMs = now;
        } else if (st == ST_LOADING) {
            if (now - stateStartMs > 6000.0) {
                Cleanup(now);
                return;
            }
            for (uint32_t m : models) {
                if (!ModelLoaded(m)) return;
            }
            SpawnEvent(now);
        } else if (st == ST_ACTIVE) {
            Vector3 pPos = GetCoords(player);
            float dx = origin.x - pPos.x, dy = origin.y - pPos.y;
            bool tooFar = (dx * dx + dy * dy) > (200.0f * 200.0f);
            bool expired = (now - stateStartMs) > 75000.0;
            if (tooFar || expired) {
                Cleanup(now);
            }
        }
    }
};

inline Engine gAmbient;

} // namespace AmbientEvents