#pragma once

#include <cstdint>
#include <cstring>
#include <mutex>
#include <string>
#include <type_traits>
#include <unordered_map>

namespace rage {

struct Vector3 {
    float x;
    uint32_t _padX;
    float y;
    uint32_t _padY;
    float z;
    uint32_t _padZ;

    Vector3() : x(0), _padX(0), y(0), _padY(0), z(0), _padZ(0) {}
    Vector3(float vx, float vy, float vz)
        : x(vx), _padX(0), y(vy), _padY(0), z(vz), _padZ(0) {}
};

struct scrThreadInfo {
    void*     ResultPtr;
    int32_t   ArgCount;
    int32_t   _pad0;
    uint64_t* ArgPtr;
    int32_t   BufferCount;
    int32_t   _pad1;
    void*     OrigPtr[4];
    float     Buffer[4][4];
};

using NativeHandler = void (*)(scrThreadInfo&);

} // namespace rage

class NativeRegistry {
public:
    static NativeRegistry& Instance() {
        static NativeRegistry inst;
        return inst;
    }

    void RegisterByName(const std::string& name, rage::NativeHandler fn) {
        std::lock_guard<std::mutex> lock(mu_);
        byName_[name] = fn;
    }

    rage::NativeHandler Find(const char* name) const {
        if (!name) return nullptr;
        std::lock_guard<std::mutex> lock(mu_);
        auto it = byName_.find(name);
        return (it != byName_.end()) ? it->second : nullptr;
    }

    size_t Count() const {
        std::lock_guard<std::mutex> lock(mu_);
        return byName_.size();
    }

private:
    mutable std::mutex mu_;
    std::unordered_map<std::string, rage::NativeHandler> byName_;
};

struct NativeCallCtx {
    rage::scrThreadInfo info{};
    uint64_t args[32]{};
    uint64_t results[4]{};

    NativeCallCtx() {
        info.ResultPtr = results;
        info.ArgPtr = args;
        info.ArgCount = 0;
        info.BufferCount = 0;
    }

    template <typename T>
    void Push(T val) {
        uint64_t slot = 0;
        static_assert(sizeof(T) <= sizeof(uint64_t), "Arg too large");
        std::memcpy(&slot, &val, sizeof(T));
        args[info.ArgCount++] = slot;
    }

    void FixVectors() {
        for (int i = 0; i < info.BufferCount; ++i) {
            auto* dst = reinterpret_cast<float*>(info.OrigPtr[i]);
            if (dst) {
                dst[0] = info.Buffer[i][0];
                dst[1] = info.Buffer[i][1];
                dst[2] = info.Buffer[i][2];
            }
        }
        info.BufferCount = 0;
    }

    template <typename R>
    R GetResult() const {
        R out{};
        std::memcpy(&out, results, sizeof(R));
        return out;
    }
};

template <typename R, typename... Args>
inline R Invoke(const char* name, Args... a) {
    auto fn = NativeRegistry::Instance().Find(name);
    if (!fn) {
        if constexpr (!std::is_void_v<R>) return R{};
        else return;
    }
    NativeCallCtx ctx;
    (ctx.Push(a), ...);
    fn(ctx.info);
    ctx.FixVectors();
    if constexpr (!std::is_void_v<R>) {
        return ctx.GetResult<R>();
    }
}

inline uint32_t Joaat(const char* str) {
    uint32_t hash = 0;
    while (*str) {
        char c = *str++;
        if (c >= 'A' && c <= 'Z') c += ('a' - 'A');
        hash += static_cast<uint8_t>(c);
        hash += (hash << 10);
        hash ^= (hash >> 6);
    }
    hash += (hash << 3);
    hash ^= (hash >> 11);
    hash += (hash << 15);
    return hash;
}

namespace N {
inline int PLAYER_ID() { return Invoke<int>("PLAYER_ID"); }
inline int PLAYER_PED_ID() { return Invoke<int>("PLAYER_PED_ID"); }
inline void SET_PLAYER_MODEL(int p, uint32_t m) { Invoke<void>("SET_PLAYER_MODEL", p, m); }
inline void SET_MAX_WANTED_LEVEL(int w) { Invoke<void>("SET_MAX_WANTED_LEVEL", w); }
inline void CLEAR_PLAYER_WANTED_LEVEL(int p) { Invoke<void>("CLEAR_PLAYER_WANTED_LEVEL", p); }
inline void SET_POLICE_IGNORE_PLAYER(int p, int t) { Invoke<void>("SET_POLICE_IGNORE_PLAYER", p, t); }

inline void REQUEST_MODEL(uint32_t m) { Invoke<void>("REQUEST_MODEL", m); }
inline int HAS_MODEL_LOADED(uint32_t m) { return Invoke<int>("HAS_MODEL_LOADED", m); }
inline void SET_MODEL_AS_NO_LONGER_NEEDED(uint32_t m) { Invoke<void>("SET_MODEL_AS_NO_LONGER_NEEDED", m); }

inline rage::Vector3 GET_ENTITY_COORDS(int e, int alive = 1) { return Invoke<rage::Vector3>("GET_ENTITY_COORDS", e, alive); }
inline float GET_ENTITY_HEADING(int e) { return Invoke<float>("GET_ENTITY_HEADING", e); }
inline void SET_ENTITY_HEADING(int e, float h) { Invoke<void>("SET_ENTITY_HEADING", e, h); }
inline float GET_ENTITY_SPEED(int e) { return Invoke<float>("GET_ENTITY_SPEED", e); }
inline int DOES_ENTITY_EXIST(int e) { return Invoke<int>("DOES_ENTITY_EXIST", e); }
inline int IS_ENTITY_DEAD(int e) { return Invoke<int>("IS_ENTITY_DEAD", e, 0); }
inline void SET_ENTITY_INVINCIBLE(int e, int t) { Invoke<void>("SET_ENTITY_INVINCIBLE", e, t); }
inline void SET_ENTITY_AS_MISSION_ENTITY(int e, int p1 = 1, int p2 = 1) { Invoke<void>("SET_ENTITY_AS_MISSION_ENTITY", e, p1, p2); }
inline void SET_ENTITY_AS_NO_LONGER_NEEDED(int* e) { Invoke<void>("SET_ENTITY_AS_NO_LONGER_NEEDED", e); }

inline int CREATE_PED(int t, uint32_t m, float x, float y, float z, float h) { return Invoke<int>("CREATE_PED", t, m, x, y, z, h, 0, 1); }
inline void DELETE_PED(int* p) { Invoke<void>("DELETE_PED", p); }
inline void SET_PED_AS_COP(int p, int t) { Invoke<void>("SET_PED_AS_COP", p, t); }
inline void SET_ENABLE_HANDCUFFS(int p, int t) { Invoke<void>("SET_ENABLE_HANDCUFFS", p, t); }
inline void SET_PED_ARMOUR(int p, int a) { Invoke<void>("SET_PED_ARMOUR", p, a); }
inline void SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(int p, int t) { Invoke<void>("SET_BLOCKING_OF_NON_TEMPORARY_EVENTS", p, t); }
inline int IS_PED_IN_ANY_VEHICLE(int p, int atGetIn = 0) { return Invoke<int>("IS_PED_IN_ANY_VEHICLE", p, atGetIn); }
inline int GET_VEHICLE_PED_IS_IN(int p, int last = 0) { return Invoke<int>("GET_VEHICLE_PED_IS_IN", p, last); }
inline void GIVE_WEAPON_TO_PED(int p, uint32_t w, int ammo, int hid, int eq) { Invoke<void>("GIVE_WEAPON_TO_PED", p, w, ammo, hid, eq); }
inline void REMOVE_ALL_PED_WEAPONS(int p) { Invoke<void>("REMOVE_ALL_PED_WEAPONS", p, 1); }

inline int CREATE_VEHICLE(uint32_t m, float x, float y, float z, float h) { return Invoke<int>("CREATE_VEHICLE", m, x, y, z, h, 0, 1, 0); }
inline void DELETE_VEHICLE(int* v) { Invoke<void>("DELETE_VEHICLE", v); }
inline int GET_CLOSEST_VEHICLE(float x, float y, float z, float r) { return Invoke<int>("GET_CLOSEST_VEHICLE", x, y, z, r, 0, 70); }
inline int GET_PED_IN_VEHICLE_SEAT(int v, int seat) { return Invoke<int>("GET_PED_IN_VEHICLE_SEAT", v, seat, 0); }
inline void SET_VEHICLE_SIREN(int v, int t) { Invoke<void>("SET_VEHICLE_SIREN", v, t); }
inline void SET_VEHICLE_SEARCHLIGHT(int v, int t, int ai) { Invoke<void>("SET_VEHICLE_SEARCHLIGHT", v, t, ai); }
inline void SET_VEHICLE_FORWARD_SPEED(int v, float s) { Invoke<void>("SET_VEHICLE_FORWARD_SPEED", v, s); }
inline void SET_VEHICLE_ENGINE_ON(int v, int val, int inst, int noAuto) { Invoke<void>("SET_VEHICLE_ENGINE_ON", v, val, inst, noAuto); }
inline void SET_VEHICLE_FIXED(int v) { Invoke<void>("SET_VEHICLE_FIXED", v); }
inline void SET_VEHICLE_TYRE_BURST(int v, int idx, int onRim, float dmg) { Invoke<void>("SET_VEHICLE_TYRE_BURST", v, idx, onRim, dmg); }
inline const char* GET_VEHICLE_NUMBER_PLATE_TEXT(int v) { return Invoke<const char*>("GET_VEHICLE_NUMBER_PLATE_TEXT", v); }

inline int CREATE_OBJECT(uint32_t m, float x, float y, float z) { return Invoke<int>("CREATE_OBJECT", m, x, y, z, 0, 1, 0); }
inline void DELETE_OBJECT(int* o) { Invoke<void>("DELETE_OBJECT", o); }

inline void CLEAR_PED_TASKS_IMMEDIATELY(int p) { Invoke<void>("CLEAR_PED_TASKS_IMMEDIATELY", p); }
inline void TASK_HANDS_UP(int p, int dur, int face) { Invoke<void>("TASK_HANDS_UP", p, dur, face, -1, 0); }
inline void TASK_COMBAT_PED(int p, int t) { Invoke<void>("TASK_COMBAT_PED", p, t, 0, 16); }
inline void TASK_SMART_FLEE_PED(int p, int t, float d) { Invoke<void>("TASK_SMART_FLEE_PED", p, t, d, -1, 0, 0); }
inline void TASK_LEAVE_VEHICLE(int p, int v, int flags = 0) { Invoke<void>("TASK_LEAVE_VEHICLE", p, v, flags); }
inline void TASK_ENTER_VEHICLE(int p, int v, int t, int seat, float spd, int flg) { Invoke<void>("TASK_ENTER_VEHICLE", p, v, t, seat, spd, flg, 0); }
inline void TASK_WARP_PED_INTO_VEHICLE(int p, int v, int seat) { Invoke<void>("TASK_WARP_PED_INTO_VEHICLE", p, v, seat); }
inline void TASK_VEHICLE_DRIVE_WANDER(int p, int v, float spd, int style) { Invoke<void>("TASK_VEHICLE_DRIVE_WANDER", p, v, spd, style); }
inline void TASK_HELI_CHASE(int pilot, int target, float ox, float oy, float oz) { Invoke<void>("TASK_HELI_CHASE", pilot, target, ox, oy, oz); }
inline void TASK_FOLLOW_TO_OFFSET_OF_ENTITY(int p, int t, float ox, float oy, float oz, float spd, int dur, float stopR, int persist) {
    Invoke<void>("TASK_FOLLOW_TO_OFFSET_OF_ENTITY", p, t, ox, oy, oz, spd, dur, stopR, persist);
}
inline int GET_CLOSEST_VEHICLE_NODE(float x, float y, float z, rage::Vector3* outPos) {
    return Invoke<int>("GET_CLOSEST_VEHICLE_NODE", x, y, z, outPos, 1, 3.0f, 0.0f);
}

inline int ADD_BLIP_FOR_ENTITY(int e) { return Invoke<int>("ADD_BLIP_FOR_ENTITY", e); }
inline int ADD_BLIP_FOR_COORD(float x, float y, float z) { return Invoke<int>("ADD_BLIP_FOR_COORD", x, y, z); }
inline void SET_BLIP_SPRITE(int b, int s) { Invoke<void>("SET_BLIP_SPRITE", b, s); }
inline void SET_BLIP_COLOUR(int b, int c) { Invoke<void>("SET_BLIP_COLOUR", b, c); }
inline void SET_BLIP_ROUTE(int b, int e) { Invoke<void>("SET_BLIP_ROUTE", b, e); }
inline void REMOVE_BLIP(int* b) { Invoke<void>("REMOVE_BLIP", b); }
inline void PLAY_SOUND_FRONTEND(const char* name, const char* set) { Invoke<void>("PLAY_SOUND_FRONTEND", -1, name, set, 1); }

inline int STAT_GET_INT(uint32_t h, int* outVal) { return Invoke<int>("STAT_GET_INT", h, outVal, -1); }
inline int STAT_SET_INT(uint32_t h, int val, int save = 1) { return Invoke<int>("STAT_SET_INT", h, val, save); }

inline void REQUEST_ANIM_DICT(const char* d) { Invoke<void>("REQUEST_ANIM_DICT", d); }
inline int HAS_ANIM_DICT_LOADED(const char* d) { return Invoke<int>("HAS_ANIM_DICT_LOADED", d); }
inline void TASK_PLAY_ANIM(int p, const char* d, const char* n, float bi, float bo, int dur, int flg, float rate) {
    Invoke<void>("TASK_PLAY_ANIM", p, d, n, bi, bo, dur, flg, rate, 0, 0, 0);
}
inline void SET_VEHICLE_HAS_MUTED_SIRENS(int v, int t) { Invoke<void>("SET_VEHICLE_HAS_MUTED_SIRENS", v, t); }
inline void SET_VEHICLE_INDICATOR_LIGHTS(int v, int side, int t) { Invoke<void>("SET_VEHICLE_INDICATOR_LIGHTS", v, side, t); }
inline void TASK_VEHICLE_DRIVE_TO_COORD(int p, int v, float x, float y, float z, float spd, uint32_t m, int style, float stopR) {
    Invoke<void>("TASK_VEHICLE_DRIVE_TO_COORD", p, v, x, y, z, spd, 0, m, style, stopR, -1.0f);
}
inline void SHOW_NOTIFICATION(const char* text) {
    Invoke<void>("BEGIN_TEXT_COMMAND_THEFEED_POST", "STRING");
    Invoke<void>("ADD_TEXT_COMPONENT_SUBSTRING_PLAYER_NAME", text);
    Invoke<int>("END_TEXT_COMMAND_THEFEED_POST_TICKER", 0, 1);
}
inline int DOES_BLIP_EXIST(int b) { return Invoke<int>("DOES_BLIP_EXIST", b); }
inline int GET_BLIP_FROM_ENTITY(int e) { return Invoke<int>("GET_BLIP_FROM_ENTITY", e); }
inline int GET_SOUND_ID() { return Invoke<int>("GET_SOUND_ID"); }
inline void STOP_SOUND(int id) { Invoke<void>("STOP_SOUND", id); }
inline void RELEASE_SOUND_ID(int id) { Invoke<void>("RELEASE_SOUND_ID", id); }
inline void PLAY_SOUND_FROM_ENTITY(int id, const char* name, int ent, const char* set) { Invoke<void>("PLAY_SOUND_FROM_ENTITY", id, name, ent, set, 0, 0); }
} // namespace N