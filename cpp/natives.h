#pragma once

#include <cstdint>
#include <cstring>
#include <fstream>
#include <mutex>
#include <sstream>
#include <string>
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

// Standard 64-bit RAGE scrThread::Info (scrNativeCallContext) layout
struct scrThreadInfo {
    void*     ResultPtr;      // 0x00
    int32_t   ArgCount;       // 0x08
    int32_t   _pad0;          // 0x0C
    uint64_t* ArgPtr;         // 0x10
    int32_t   BufferCount;    // 0x18
    int32_t   _pad1;          // 0x1C
    void*     OrigPtr[4];     // 0x20
    float     Buffer[4][4];   // 0x40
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

    void Register(uint64_t hash, rage::NativeHandler fn) {
        std::lock_guard<std::mutex> lock(mu_);
        byHash_[hash] = fn;
    }

    void LoadShvNativesFile(const char* path) {
        std::ifstream f(path);
        if (!f.is_open()) return;
        std::lock_guard<std::mutex> lock(mu_);
        std::string line;
        while (std::getline(f, line)) {
            // Expected format from libshv.so:
            // NATIVE_NAME                    0x0123456789abcdef -> vaddr 0x...
            std::istringstream iss(line);
            std::string name, hashStr;
            if (iss >> name >> hashStr) {
                if (hashStr.rfind("0x", 0) == 0 || hashStr.rfind("0X", 0) == 0) {
                    uint64_t h = std::strtoull(hashStr.c_str(), nullptr, 16);
                    if (h != 0) {
                        nameToHash_[name] = h;
                    }
                }
            }
        }
        shvLoaded_ = true;
    }

    rage::NativeHandler Find(const char* name, uint64_t fallbackHash) {
        std::lock_guard<std::mutex> lock(mu_);
        if (name) {
            auto bn = byName_.find(name);
            if (bn != byName_.end()) return bn->second;
            auto nit = nameToHash_.find(name);
            if (nit != nameToHash_.end()) {
                auto hit = byHash_.find(nit->second);
                if (hit != byHash_.end()) return hit->second;
            }
        }
        auto it = byHash_.find(fallbackHash);
        if (it != byHash_.end()) return it->second;
        return nullptr;
    }

    size_t Count() const {
        std::lock_guard<std::mutex> lock(mu_);
        return byName_.empty() ? byHash_.size() : byName_.size();
    }

    bool ShvLoaded() const { return shvLoaded_; }

private:
    mutable std::mutex mu_;
    std::unordered_map<uint64_t, rage::NativeHandler> byHash_;
    std::unordered_map<std::string, rage::NativeHandler> byName_;
    std::unordered_map<std::string, uint64_t> nameToHash_;
    bool shvLoaded_ = false;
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
inline R InvokeNative(const char* name, uint64_t hash, Args... a) {
    auto fn = NativeRegistry::Instance().Find(name, hash);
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

// JOAAT hash helper for model/weapon names (e.g. "s_m_y_cop_01", "police3")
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

// ---- GTA V NativeDB 64-bit hashes (with shv_natives.txt name resolution) ----
namespace N {

inline int PLAYER_ID() {
    return InvokeNative<int>("PLAYER_ID", 0x4F8644AF03D0E0D6ULL);
}
inline int PLAYER_PED_ID() {
    return InvokeNative<int>("PLAYER_PED_ID", 0xD80958FC74E988A6ULL);
}
inline void SET_PLAYER_MODEL(int player, uint32_t model) {
    InvokeNative<void>("SET_PLAYER_MODEL", 0x00A1CADD00108836ULL, player, model);
}
inline void SET_MAX_WANTED_LEVEL(int maxWanted) {
    InvokeNative<void>("SET_MAX_WANTED_LEVEL", 0xAA5F02DB48D704B9ULL, maxWanted);
}
inline void CLEAR_PLAYER_WANTED_LEVEL(int player) {
    InvokeNative<void>("CLEAR_PLAYER_WANTED_LEVEL", 0xB302540597885499ULL, player);
}
inline void SET_POLICE_IGNORE_PLAYER(int player, int toggle) {
    InvokeNative<void>("SET_POLICE_IGNORE_PLAYER", 0x32C62AA929C2DA6AULL, player, toggle);
}

inline void REQUEST_MODEL(uint32_t model) {
    InvokeNative<void>("REQUEST_MODEL", 0x963D27A58DF860ACULL, model);
}
inline int HAS_MODEL_LOADED(uint32_t model) {
    return InvokeNative<int>("HAS_MODEL_LOADED", 0x98A4EB5D89A0C952ULL, model);
}
inline void SET_MODEL_AS_NO_LONGER_NEEDED(uint32_t model) {
    InvokeNative<void>("SET_MODEL_AS_NO_LONGER_NEEDED", 0xE532F5D78798DAABULL, model);
}

inline rage::Vector3 GET_ENTITY_COORDS(int entity, int alive = 1) {
    return InvokeNative<rage::Vector3>("GET_ENTITY_COORDS", 0x3FEF770D40960D5AULL, entity, alive);
}
inline float GET_ENTITY_HEADING(int entity) {
    return InvokeNative<float>("GET_ENTITY_HEADING", 0xE83D4F9BA2A38914ULL, entity);
}
inline int DOES_ENTITY_EXIST(int entity) {
    return InvokeNative<int>("DOES_ENTITY_EXIST", 0x7239B21A38F536BAULL, entity);
}
inline int IS_ENTITY_DEAD(int entity) {
    return InvokeNative<int>("IS_ENTITY_DEAD", 0x5F9532F3B5CC2551ULL, entity, 0);
}

inline int CREATE_PED(int pedType, uint32_t model, float x, float y, float z, float heading) {
    return InvokeNative<int>("CREATE_PED", 0xD49F9B0955C367DEULL, pedType, model, x, y, z, heading, 0, 1);
}
inline void DELETE_PED(int* ped) {
    InvokeNative<void>("DELETE_PED", 0x9614299DCB53E54BULL, ped);
}
inline void SET_PED_AS_COP(int ped, int toggle) {
    InvokeNative<void>("SET_PED_AS_COP", 0xBB03C38DD3FB7FD5ULL, ped, toggle);
}
inline void SET_ENABLE_HANDCUFFS(int ped, int toggle) {
    InvokeNative<void>("SET_ENABLE_HANDCUFFS", 0xDF1AF8B5D56542FAULL, ped, toggle);
}
inline void SET_PED_ARMOUR(int ped, int amount) {
    InvokeNative<void>("SET_PED_ARMOUR", 0xCEA04D83135264CCULL, ped, amount);
}
inline int IS_PED_IN_ANY_VEHICLE(int ped, int atGetIn = 0) {
    return InvokeNative<int>("IS_PED_IN_ANY_VEHICLE", 0x997ABD671D25CA0BULL, ped, atGetIn);
}
inline int GET_VEHICLE_PED_IS_IN(int ped, int lastVehicle = 0) {
    return InvokeNative<int>("GET_VEHICLE_PED_IS_IN", 0x9A9112A0FE9A4713ULL, ped, lastVehicle);
}
inline void GIVE_WEAPON_TO_PED(int ped, uint32_t weaponHash, int ammo, int isHidden, int equipNow) {
    InvokeNative<void>("GIVE_WEAPON_TO_PED", 0xBF0FD6E56C964FCBULL, ped, weaponHash, ammo, isHidden, equipNow);
}
inline void REMOVE_ALL_PED_WEAPONS(int ped) {
    InvokeNative<void>("REMOVE_ALL_PED_WEAPONS", 0xF25DF915FA38C5F3ULL, ped, 1);
}

inline int CREATE_VEHICLE(uint32_t model, float x, float y, float z, float heading) {
    return InvokeNative<int>("CREATE_VEHICLE", 0xAF35D0D2583051B0ULL, model, x, y, z, heading, 0, 1, 0);
}
inline void SET_VEHICLE_SIREN(int veh, int toggle) {
    InvokeNative<void>("SET_VEHICLE_SIREN", 0xF4924635A19EB37DULL, veh, toggle);
}
inline int IS_VEHICLE_SIREN_ON(int veh) {
    return InvokeNative<int>("IS_VEHICLE_SIREN_ON", 0x4C9BF537BE2634B2ULL, veh);
}
inline void SET_VEHICLE_FORWARD_SPEED(int veh, float speed) {
    InvokeNative<void>("SET_VEHICLE_FORWARD_SPEED", 0xAB54A438726D25D5ULL, veh, speed);
}
inline void SET_VEHICLE_ENGINE_ON(int veh, int value, int instantly, int disableAutoStart) {
    InvokeNative<void>("SET_VEHICLE_ENGINE_ON", 0x2497C4717C8B881EULL, veh, value, instantly, disableAutoStart);
}

inline void CLEAR_PED_TASKS_IMMEDIATELY(int ped) {
    InvokeNative<void>("CLEAR_PED_TASKS_IMMEDIATELY", 0xAAA34F8A7CB32098ULL, ped);
}
inline void TASK_HANDS_UP(int ped, int duration, int facingPed) {
    InvokeNative<void>("TASK_HANDS_UP", 0xF2EAB31979A7F910ULL, ped, duration, facingPed, -1, 0);
}
inline void TASK_COMBAT_PED(int ped, int target) {
    InvokeNative<void>("TASK_COMBAT_PED", 0xF166E48407BAC484ULL, ped, target, 0, 16);
}
inline void TASK_SMART_FLEE_PED(int ped, int fleeTarget, float distance) {
    InvokeNative<void>("TASK_SMART_FLEE_PED", 0x22B0D0E37CCB840DULL, ped, fleeTarget, distance, -1, 0, 0);
}
inline void TASK_ENTER_VEHICLE(int ped, int veh, int timeout, int seatIndex, float speed, int flag) {
    InvokeNative<void>("TASK_ENTER_VEHICLE", 0xC20E50AA46D09CA8ULL, ped, veh, timeout, seatIndex, speed, flag, 0);
}
inline void TASK_VEHICLE_DRIVE_WANDER(int ped, int veh, float speed, int drivingStyle) {
    InvokeNative<void>("TASK_VEHICLE_DRIVE_WANDER", 0x480142959D337D00ULL, ped, veh, speed, drivingStyle);
}
inline void TASK_WARP_PED_INTO_VEHICLE(int ped, int veh, int seatIndex) {
    InvokeNative<void>("TASK_WARP_PED_INTO_VEHICLE", 0x9A7D091411C5F684ULL, ped, veh, seatIndex);
}

inline int GET_CLOSEST_VEHICLE_NODE(float x, float y, float z, rage::Vector3* outPos) {
    return InvokeNative<int>("GET_CLOSEST_VEHICLE_NODE", 0x240A18690AE96513ULL, x, y, z, outPos, 1, 3.0f, 0.0f);
}

inline int ADD_BLIP_FOR_ENTITY(int entity) {
    return InvokeNative<int>("ADD_BLIP_FOR_ENTITY", 0x5CDE92C702A8FCE7ULL, entity);
}
inline void SET_BLIP_COLOUR(int blip, int color) {
    InvokeNative<void>("SET_BLIP_COLOUR", 0x03D7FB09E75D6B7EULL, blip, color);
}
inline void SET_BLIP_ROUTE(int blip, int enabled) {
    InvokeNative<void>("SET_BLIP_ROUTE", 0x4F7D8A9BFB0B43E9ULL, blip, enabled);
}
inline void REMOVE_BLIP(int* blip) {
    InvokeNative<void>("REMOVE_BLIP", 0x86A652570E5F25DDULL, blip);
}

inline void SHOW_NOTIFICATION(const char* text) {
    InvokeNative<void>("BEGIN_TEXT_COMMAND_THEFEED_POST", 0x202709F4C58A0424ULL, "STRING");
    InvokeNative<void>("ADD_TEXT_COMPONENT_SUBSTRING_PLAYER_NAME", 0x6C188BE134E074AAULL, text);
    InvokeNative<int>("END_TEXT_COMMAND_THEFEED_POST_TICKER", 0x2ED7843F8F801023ULL, 0, 1);
}

} // namespace N
