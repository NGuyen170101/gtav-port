#include <jni.h>
#include <android/log.h>
#include <link.h>
#include <elf.h>
#include <dlfcn.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/mman.h>
#include <time.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <stdio.h>
#include <string>
#include <vector>
#include <unordered_map>
#include <mutex>
#include <atomic>
#include <algorithm>

#include "And64InlineHook/And64InlineHook.hpp"
#include "plugin.h"
#include "extensions.h"
#include "nativeCaller.h"
#undef EV_NONE
#include "api.h"
#include "shvnx_hash_map.inc"

#define LOGI(...) __android_log_print(ANDROID_LOG_INFO,  "LSPDNX_AND", __VA_ARGS__)

extern "C" {
const ShvNxPlugin* shvPluginQuery();
void fiber_switch(uint64_t* from, uint64_t* to);
}

namespace {

using NativeFn = void (*)(void*);

uintptr_t gLibBase = 0;
std::string gLibPath;
std::unordered_map<std::string, NativeFn> gNameToFn;
std::unordered_map<uint64_t, NativeFn> gHashToFn;
std::unordered_map<uint64_t, NativeHandler> gCustomNatives;

void* gWaitAddr = nullptr;
void* gUpdateAddr = nullptr;
void (*gOrigWait)(void*) = nullptr;
void (*gOrigUpdate)(void*, int) = nullptr;

std::atomic<bool> gReady{false};
std::atomic<bool> gHookInstalled{false};
std::atomic<uint64_t> gTicks{0};
std::atomic<uint64_t> gPluginFrames{0};

NativeCallStatus gLastStatus = NativeCall_Ok;
uint64_t gLastHash = 0;
ScriptHook::NativeContext gRawCtx;
uint64_t gRawHash = 0;

constexpr size_t kFiberStackSize = 512 * 1024;
alignas(16) uint8_t gFiberStack[kFiberStackSize];
uint64_t gHostCtx[22]{};
uint64_t gPluginCtx[22]{};
bool gFiberStarted = false;
bool gFiberExited = false;
bool gInFiber = false;
double gWakeMs = 0.0;
int32_t gLastGameFrame = -1;
const ShvNxPlugin* gPlugin = nullptr;

std::mutex gInputMtx;
std::unordered_map<int32_t, int> gVirtHold;
std::unordered_map<int32_t, int> gVirtPulse;
std::atomic<int> gPendingDutyToggle{0};

// Live context for Smart Android Action Bar
std::mutex gHintMtx;
std::string gLastHint;
double gLastHintMs = 0.0;
std::atomic<bool> gInVehicle{false};

double NowMs() {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000.0 + ts.tv_nsec / 1e6;
}

float SlotToFloat(uint64_t slot) {
    float f = 0.0f;
    uint32_t u = uint32_t(slot);
    memcpy(&f, &u, sizeof(f));
    return f;
}

uint64_t FloatToSlot(float f) {
    uint32_t u = 0;
    memcpy(&u, &f, sizeof(u));
    return uint64_t(u);
}

uint16_t Rd16(const uint8_t* p) { return uint16_t(p[0]) | (uint16_t(p[1]) << 8); }
uint32_t Rd32(const uint8_t* p) { return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24); }

bool ParseElfSymtab(const uint8_t* buf, size_t len, uintptr_t loadBias) {
    if (len < sizeof(Elf64_Ehdr)) return false;
    const auto* eh = reinterpret_cast<const Elf64_Ehdr*>(buf);
    if (memcmp(eh->e_ident, ELFMAG, SELFMAG) != 0 || eh->e_ident[EI_CLASS] != ELFCLASS64) return false;
    if (eh->e_shoff == 0 || eh->e_shnum == 0) return false;
    if (eh->e_shoff + size_t(eh->e_shnum) * eh->e_shentsize > len) return false;

    const auto* sh = reinterpret_cast<const Elf64_Shdr*>(buf + eh->e_shoff);
    for (uint16_t i = 0; i < eh->e_shnum; ++i) {
        if (sh[i].sh_type != SHT_SYMTAB) continue;
        if (sh[i].sh_link >= eh->e_shnum) continue;
        const auto& strSh = sh[sh[i].sh_link];
        if (sh[i].sh_offset + sh[i].sh_size > len || strSh.sh_offset + strSh.sh_size > len) continue;
        const auto* syms = reinterpret_cast<const Elf64_Sym*>(buf + sh[i].sh_offset);
        size_t count = sh[i].sh_size / sizeof(Elf64_Sym);
        const char* strs = reinterpret_cast<const char*>(buf + strSh.sh_offset);
        size_t strSz = strSh.sh_size;
        for (size_t k = 0; k < count; ++k) {
            if (syms[k].st_value == 0 || syms[k].st_name >= strSz) continue;
            const char* nm = strs + syms[k].st_name;
            void* addr = reinterpret_cast<void*>(loadBias + syms[k].st_value);
            if (!gWaitAddr && strcmp(nm, "_ZN4rage9scrThread4WaitERNS0_4InfoE") == 0) gWaitAddr = addr;
            else if (!gUpdateAddr && strcmp(nm, "_ZN4rage9scrThread6UpdateEi") == 0) gUpdateAddr = addr;
            else {
                const char* tag = strstr(nm, "scrWrapped_");
                if (tag) {
                    const char* end = strstr(tag + 11, "4CallERN4rage9scrThread4InfoE");
                    if (end && end > tag + 11) {
                        std::string nName(tag + 11, size_t(end - (tag + 11)));
                        gNameToFn[nName] = reinterpret_cast<NativeFn>(addr);
                    }
                }
            }
        }
    }
    return !gNameToFn.empty();
}

bool LoadSymtabFromFileOrApk(const std::string& path, uintptr_t loadBias) {
    auto bang = path.find("!/");
    std::string filePath = (bang == std::string::npos) ? path : path.substr(0, bang);
    std::string entryName = (bang == std::string::npos) ? "" : path.substr(bang + 2);

    int fd = open(filePath.c_str(), O_RDONLY);
    if (fd < 0) return false;
    struct stat st{};
    if (fstat(fd, &st) != 0 || st.st_size <= 0) { close(fd); return false; }
    size_t sz = size_t(st.st_size);
    const uint8_t* map = reinterpret_cast<const uint8_t*>(mmap(nullptr, sz, PROT_READ, MAP_PRIVATE, fd, 0));
    close(fd);
    if (map == MAP_FAILED) return false;

    bool ok = false;
    if (entryName.empty()) {
        ok = ParseElfSymtab(map, sz, loadBias);
    } else {
        size_t searchStart = (sz > 65557) ? (sz - 65557) : 0;
        size_t eocd = sz;
        for (size_t i = sz - 22; i >= searchStart; --i) {
            if (Rd32(map + i) == 0x06054b50u) { eocd = i; break; }
            if (i == 0) break;
        }
        if (eocd < sz) {
            uint32_t cdSize = Rd32(map + eocd + 12);
            uint32_t cdOff  = Rd32(map + eocd + 16);
            size_t pos = cdOff;
            while (pos + 46 <= cdOff + cdSize && pos + 46 <= sz) {
                if (Rd32(map + pos) != 0x02014b50u) break;
                uint16_t comp = Rd16(map + pos + 10);
                uint32_t uncompSz = Rd32(map + pos + 24);
                uint16_t nameLen = Rd16(map + pos + 28);
                uint16_t extraLen = Rd16(map + pos + 30);
                uint16_t commLen = Rd16(map + pos + 32);
                uint32_t lfhOff = Rd32(map + pos + 42);
                if (pos + 46 + nameLen <= sz) {
                    std::string nm(reinterpret_cast<const char*>(map + pos + 46), nameLen);
                    if (nm == entryName && comp == 0 && lfhOff + 30 <= sz) {
                        uint16_t lfName = Rd16(map + lfhOff + 26);
                        uint16_t lfExtra = Rd16(map + lfhOff + 28);
                        size_t dataOff = lfhOff + 30 + lfName + lfExtra;
                        if (dataOff + uncompSz <= sz) {
                            ok = ParseElfSymtab(map + dataOff, uncompSz, loadBias);
                        }
                        break;
                    }
                }
                pos += 46 + nameLen + extraLen + commLen;
            }
        }
    }
    munmap(const_cast<uint8_t*>(map), sz);
    return ok;
}

int PhdrCb(struct dl_phdr_info* info, size_t, void*) {
    if (info->dlpi_name && strstr(info->dlpi_name, "libgtav.so")) {
        gLibBase = info->dlpi_addr;
        gLibPath = info->dlpi_name;
        return 1;
    }
    return 0;
}

const char* LookupNameByHash(uint64_t hash) {
    size_t lo = 0, hi = kShvNxHashCount;
    while (lo < hi) {
        size_t mid = lo + ((hi - lo) >> 1);
        if (kShvNxHashMap[mid].hash < hash) lo = mid + 1;
        else hi = mid;
    }
    if (lo < kShvNxHashCount && kShvNxHashMap[lo].hash == hash) return kShvNxHashMap[lo].name;
    return nullptr;
}

NativeFn ResolveByHash(uint64_t hash) {
    auto it = gHashToFn.find(hash);
    if (it != gHashToFn.end()) return it->second;
    const char* nm = LookupNameByHash(hash);
    NativeFn fn = nullptr;
    if (nm) {
        auto nit = gNameToFn.find(nm);
        if (nit != gNameToFn.end()) fn = nit->second;
    }
    gHashToFn[hash] = fn;
    return fn;
}

bool CheckVirtualControl(uint64_t hash, int32_t ctrl) {
    std::lock_guard<std::mutex> lk(gInputMtx);
    bool isJust = (hash == kHash_IS_CONTROL_JUST_PRESSED || hash == kHash_IS_DISABLED_CONTROL_JUST_PRESSED);
    if (isJust) {
        auto it = gVirtPulse.find(ctrl);
        return (it != gVirtPulse.end() && it->second > 0);
    } else {
        auto it = gVirtHold.find(ctrl);
        if (it != gVirtHold.end() && it->second > 0) return true;
        auto pit = gVirtPulse.find(ctrl);
        return (pit != gVirtPulse.end() && pit->second > 0);
    }
}

void DecayVirtualControls() {
    std::lock_guard<std::mutex> lk(gInputMtx);
    for (auto it = gVirtPulse.begin(); it != gVirtPulse.end(); ) {
        if (--it->second <= 0) it = gVirtPulse.erase(it); else ++it;
    }
    for (auto it = gVirtHold.begin(); it != gVirtHold.end(); ) {
        if (--it->second <= 0) it = gVirtHold.erase(it); else ++it;
    }
}

void CaptureHintIfRelevant(const char* txt) {
    if (!txt || !txt[0]) return;
    if (strstr(txt, "[TUONG TAC]") || strstr(txt, "Tu Do") || strstr(txt, "Bai Xe") ||
        strstr(txt, "Duty") || strstr(txt, "Garage") || strstr(txt, "Callout") ||
        strstr(txt, "Accept") || strstr(txt, "Traffic") || strstr(txt, "Pull over") ||
        strstr(txt, "DUNG XE") || strstr(txt, "TIN BAO") || strstr(txt, "NHIEM VU") ||
        strstr(txt, "CHI VIEN") || strstr(txt, "Custody") || strstr(txt, "Arrest")) {
        std::lock_guard<std::mutex> lk(gHintMtx);
        gLastHint = txt;
        gLastHintMs = NowMs();
    }
}

bool HostInvoke(uint64_t hash, void* rawCtx, uint32_t) {
    gLastHash = hash;
    auto* ctx = reinterpret_cast<ScriptHook::NativeContext*>(rawCtx);
    if (!ctx) { gLastStatus = NativeCall_InvalidContext; return false; }

    auto cit = gCustomNatives.find(hash);
    if (cit != gCustomNatives.end() && cit->second) {
        cit->second(rawCtx);
        gLastStatus = NativeCall_Ok;
        return true;
    }

    if (hash == kHash_IS_CONTROL_JUST_PRESSED || hash == kHash_IS_CONTROL_PRESSED ||
        hash == kHash_IS_DISABLED_CONTROL_JUST_PRESSED || hash == kHash_IS_DISABLED_CONTROL_PRESSED) {
        int32_t ctrl = int32_t(ctx->m_args[1]);
        if (CheckVirtualControl(hash, ctrl)) {
            ctx->m_returns[0] = 1;
            gLastStatus = NativeCall_Ok;
            return true;
        }
    }

    // Shift left-aligned LSPDNX menus/hints right (+0.068f) so V Trainer & badge never overlap text
    constexpr float kShiftX = 0.068f;
    if (hash == kHash_DRAW_RECT && ctx->m_nArgCount >= 4) {
        float x = SlotToFloat(ctx->m_args[0]);
        if (x < 0.30f) ctx->m_args[0] = FloatToSlot(x + kShiftX);
    } else if (hash == kHash_END_TEXT_COMMAND_DISPLAY_TEXT && ctx->m_nArgCount >= 2) {
        float x = SlotToFloat(ctx->m_args[0]);
        if (x < 0.30f) ctx->m_args[0] = FloatToSlot(x + kShiftX);
    } else if (hash == kHash_SET_TEXT_WRAP && ctx->m_nArgCount >= 2) {
        float x0 = SlotToFloat(ctx->m_args[0]);
        float x1 = SlotToFloat(ctx->m_args[1]);
        if (x1 > 0.01f && x1 < 0.35f) {
            ctx->m_args[0] = FloatToSlot(x0 + kShiftX);
            ctx->m_args[1] = FloatToSlot(x1 + kShiftX);
        }
    } else if (hash == kHash_ADD_TEXT_COMPONENT_SUBSTRING_PLAYER_NAME && ctx->m_nArgCount >= 1) {
        const char* str = reinterpret_cast<const char*>(ctx->m_args[0]);
        CaptureHintIfRelevant(str);
    }

    NativeFn fn = ResolveByHash(hash);
    if (!fn) {
        ctx->ClearResults();
        gLastStatus = NativeCall_NotInitialized;
        return false;
    }

    fn(rawCtx);

    for (uint32_t i = 0; i < ctx->m_nDataCount && i < ScriptHook::NativeContext::MaxVectors; ++i) {
        if (ctx->m_pVectors[i]) {
            ctx->m_pVectors[i]->x = ctx->m_vectorData[i].x;
            ctx->m_pVectors[i]->y = ctx->m_vectorData[i].y;
            ctx->m_pVectors[i]->z = ctx->m_vectorData[i].z;
        }
    }
    ctx->m_nDataCount = 0;
    gLastStatus = NativeCall_Ok;
    return true;
}

NativeCallStatus HostNativeStatus() { return gLastStatus; }
uint64_t HostNativeHash() { return gLastHash; }
bool HostNativeAvailable(uint64_t hash) {
    if (gCustomNatives.find(hash) != gCustomNatives.end()) return true;
    return ResolveByHash(hash) != nullptr;
}

void HostWait(uint32_t ms) {
    if (!gInFiber) return;
    gWakeMs = NowMs() + double(ms);
    fiber_switch(gPluginCtx, gHostCtx);
}

bool HostRegisterNative(void*, uint64_t hash, NativeHandler fn) {
    if (!fn) return false;
    gCustomNatives[hash] = fn;
    return true;
}

std::string MakeStoragePath(const char* rel) {
    std::string base = "/data/data/com.thegwchr.fuzzy/files/lspdnx";
    mkdir("/data/data/com.thegwchr.fuzzy/files", 0755);
    mkdir(base.c_str(), 0755);
    std::string s = rel ? rel : "data.bin";
    for (char& c : s) {
        if (c == '/' || c == '\\' || c == ':') c = '_';
    }
    return base + "/" + s;
}

bool HostWriteFile(void*, const char* path, const void* data, size_t bytes) {
    std::string p = MakeStoragePath(path);
    FILE* f = fopen(p.c_str(), "wb");
    if (!f) return false;
    size_t w = bytes ? fwrite(data, 1, bytes, f) : 0;
    fclose(f);
    return w == bytes;
}

bool HostReadFile(void*, const char* path, void* data, size_t bytes, size_t* got) {
    if (got) *got = 0;
    std::string p = MakeStoragePath(path);
    FILE* f = fopen(p.c_str(), "rb");
    if (!f) return false;
    size_t r = bytes ? fread(data, 1, bytes, f) : 0;
    fclose(f);
    if (got) *got = r;
    return true;
}

void HostRawInit(uint64_t h) { gRawHash = h; gRawCtx.Reset(); }
void HostRawPush(uint64_t v) { gRawCtx.PushRaw(v); }
uint64_t* HostRawCall() { HostInvoke(gRawHash, &gRawCtx, sizeof(gRawCtx)); return gRawCtx.m_returns; }
void* HostRawContext() { return &gRawCtx; }
uint64_t* HostRawChecked(uint64_t h) { HostInvoke(h, &gRawCtx, sizeof(gRawCtx)); return gRawCtx.m_returns; }
NativeHandler HostHandler(uint64_t h) {
    auto it = gCustomNatives.find(h);
    return (it != gCustomNatives.end()) ? it->second : nullptr;
}

int32_t CallInt0(const char* name) {
    auto it = gNameToFn.find(name);
    if (it == gNameToFn.end()) return 0;
    ScriptHook::NativeContext c;
    it->second(&c);
    return c.GetResult<int32_t>();
}

void UpdatePlayerVehicleFlag() {
    int32_t ped = CallInt0("PLAYER_PED_ID");
    if (ped == 0) { gInVehicle.store(false); return; }
    auto it = gNameToFn.find("IS_PED_IN_ANY_VEHICLE");
    if (it == gNameToFn.end()) return;
    ScriptHook::NativeContext c;
    c.Push(ped);
    c.Push(0);
    it->second(&c);
    gInVehicle.store(c.GetResult<int32_t>() != 0);
}

int HostEnumerate(void*, uint32_t kind, int32_t* out, uint32_t cap) {
    if (!out || cap == 0) return 0;
    int32_t playerPed = CallInt0("PLAYER_PED_ID");
    if (playerPed == 0) return 0;
    const char* fnName = (kind == 0) ? "GET_PED_NEARBY_PEDS" : (kind == 1) ? "GET_PED_NEARBY_VEHICLES" : nullptr;
    if (!fnName) return 0;
    auto it = gNameToFn.find(fnName);
    if (it == gNameToFn.end()) return 0;

    constexpr int32_t kMaxBuf = 64;
    int32_t n = int32_t(std::min<uint32_t>(cap, kMaxBuf));
    int64_t buf[kMaxBuf * 2 + 2]{};
    buf[0] = n;
    ScriptHook::NativeContext c;
    c.Push(playerPed);
    c.PushRaw(reinterpret_cast<uintptr_t>(buf));
    if (kind == 0) c.Push(int32_t(-1));
    it->second(&c);
    int32_t count = c.GetResult<int32_t>();
    if (count < 0) count = 0;
    if (count > n) count = n;
    for (int32_t i = 0; i < count; ++i) {
        out[i] = int32_t(buf[i * 2 + 2]);
    }
    return count;
}

bool HostRegScript(void*, ScriptFunction) { return true; }
bool HostUnregScript(void*, ScriptFunction) { return true; }
uint64_t* HostGlobal(void*, uint32_t) { return nullptr; }
uintptr_t HostEntity(void*, int32_t) { return 0; }
bool HostCallback(void*, uint32_t, uintptr_t, uint32_t, uint32_t, bool) { return false; }
int HostCreateTex(void*, const char*) { return 0; }
bool HostDrawTex(void*, const ShvNxTextureDraw*) { return false; }

ShvNxApi gAndroidApi{};
ShvNxExtensions gAndroidExt{};

void PluginFiberEntry() {
    if (gPlugin && gPlugin->run) gPlugin->run();
    gFiberExited = true;
    for (;;) fiber_switch(gPluginCtx, gHostCtx);
}

#include "ambient_events.h"
#include "realism_suite.h"

void StepLspdnxFrame() {
    if (gInFiber || gFiberExited) return;
    int32_t curFrame = CallInt0("GET_FRAME_COUNT");
    if (curFrame == gLastGameFrame) return;
    gLastGameFrame = curFrame;

    if ((curFrame & 15) == 0) UpdatePlayerVehicleFlag();
    AmbientEvents::gAmbient.Step(curFrame);
    RealismSuite::gRealism.Step(curFrame);

    if (gPendingDutyToggle.exchange(0) == 1 && gCustomNatives.count(LxApi::IS_ON_DUTY) && gCustomNatives.count(LxApi::SET_DUTY)) {
        ScriptHook::NativeContext c1;
        HostInvoke(LxApi::IS_ON_DUTY, &c1, sizeof(c1));
        bool cur = c1.GetResult<bool>();
        ScriptHook::NativeContext c2;
        c2.Push(!cur);
        HostInvoke(LxApi::SET_DUTY, &c2, sizeof(c2));
    }

    if (!gFiberStarted) {
        gAndroidExt.size = sizeof(ShvNxExtensions);
        gAndroidExt.abi = SHV_NX_EXTENSIONS_ABI_VERSION;
        gAndroidExt.capabilities = SHV_NX_CAP_ENTITY_ENUMERATION | SHV_NX_CAP_MULTIPLE_SCRIPTS;
        gAndroidExt.register_script = HostRegScript;
        gAndroidExt.unregister_script = HostUnregScript;
        gAndroidExt.enumerate = HostEnumerate;
        gAndroidExt.global = HostGlobal;
        gAndroidExt.entity = HostEntity;
        gAndroidExt.callback = HostCallback;
        gAndroidExt.create_texture = HostCreateTex;
        gAndroidExt.draw_texture = HostDrawTex;

        gAndroidApi.size = sizeof(ShvNxApi);
        gAndroidApi.abi = SHV_NX_PLUGIN_ABI_VERSION;
        gAndroidApi.caller_abi = SHV_NX_CALLER_ABI_VERSION;
        gAndroidApi.runtime_abi = SHV_NX_RUNTIME_ABI_VERSION;
        gAndroidApi.plugin = reinterpret_cast<void*>(1);
        gAndroidApi.invoke = HostInvoke;
        gAndroidApi.native_status = HostNativeStatus;
        gAndroidApi.native_hash = HostNativeHash;
        gAndroidApi.native_available = HostNativeAvailable;
        gAndroidApi.wait = HostWait;
        gAndroidApi.register_native = HostRegisterNative;
        gAndroidApi.write_file = HostWriteFile;
        gAndroidApi.read_file = HostReadFile;
        gAndroidApi.raw_init = HostRawInit;
        gAndroidApi.raw_push = HostRawPush;
        gAndroidApi.raw_call = HostRawCall;
        gAndroidApi.raw_context = HostRawContext;
        gAndroidApi.raw_checked = HostRawChecked;
        gAndroidApi.handler = HostHandler;

        shvPluginBindExtensions(&gAndroidExt);
        shvBindApi(&gAndroidApi);
        gPlugin = shvPluginQuery();
        if (gPlugin && gPlugin->initialize) gPlugin->initialize(&gAndroidApi);

        uintptr_t top = (reinterpret_cast<uintptr_t>(gFiberStack + kFiberStackSize) & ~15ULL);
        memset(gPluginCtx, 0, sizeof(gPluginCtx));
        gPluginCtx[11] = reinterpret_cast<uintptr_t>(&PluginFiberEntry);
        gPluginCtx[12] = top;
        gFiberStarted = true;
    }

    if (NowMs() < gWakeMs) {
        DecayVirtualControls();
        return;
    }

    gInFiber = true;
    fiber_switch(gHostCtx, gPluginCtx);
    gInFiber = false;
    gPluginFrames++;
    DecayVirtualControls();
}

void HookedWait(void* info) {
    gTicks++;
    if (gReady.load()) StepLspdnxFrame();
    if (gOrigWait) gOrigWait(info);
}

void HookedUpdate(void* thr, int ops) {
    if (gOrigUpdate) gOrigUpdate(thr, ops);
}

void InitEngine() {
    if (gReady.load()) return;
    dl_iterate_phdr(PhdrCb, nullptr);
    if (gLibBase == 0 || gLibPath.empty()) return;
    if (!LoadSymtabFromFileOrApk(gLibPath, gLibBase)) return;
    if (gWaitAddr && !gHookInstalled.exchange(true)) {
        A64HookFunction(gWaitAddr, reinterpret_cast<void*>(&HookedWait), reinterpret_cast<void**>(&gOrigWait));
        if (gUpdateAddr) {
            A64HookFunction(gUpdateAddr, reinterpret_cast<void*>(&HookedUpdate), reinterpret_cast<void**>(&gOrigUpdate));
        }
        gReady.store(true);
    }
}

void PulseCtrl(std::initializer_list<int32_t> ctrls, int frames = 1) {
    std::lock_guard<std::mutex> lk(gInputMtx);
    for (int32_t c : ctrls) gVirtPulse[c] = frames;
}

void HoldCtrl(std::initializer_list<int32_t> ctrls, int frames = 2) {
    std::lock_guard<std::mutex> lk(gInputMtx);
    for (int32_t c : ctrls) gVirtHold[c] = frames;
}

} // namespace

extern "C" {

JNIEXPORT void JNICALL Java_com_thegwchr_fuzzy_police_PoliceBridge_nativeCommand(JNIEnv*, jclass, jint cmd) {
    if (!gReady.load()) InitEngine();
    if (cmd == 41) {
        AmbientEvents::gAmbient.TriggerNow();
        return;
    }
    if (cmd >= 20 && cmd <= 40) {
        RealismSuite::gRealism.PushCmd(cmd);
        return;
    }
    static double lastCmdMs = 0.0;
    double now = NowMs();
    if (now - lastCmdMs < 140.0) return;
    lastCmdMs = now;
    switch (cmd) {
        case 1: // Open/Close Main Menu (LB + D-pad Up)
            HoldCtrl({37, 89, 205, 226}, 2);
            PulseCtrl({27, 172, 188}, 1);
            break;
        case 2: // Toggle Duty
            gPendingDutyToggle.store(1);
            break;
        case 3: PulseCtrl({188, 172}, 1); break;          // UP
        case 4: PulseCtrl({187, 173}, 1); break;          // DOWN
        case 5: PulseCtrl({189, 174}, 1); break;          // LEFT
        case 6: PulseCtrl({190, 175}, 1); break;          // RIGHT
        case 7: PulseCtrl({201, 176, 18}, 1); break;      // ACCEPT (A)
        case 8: PulseCtrl({202, 177}, 1); break;          // BACK (B)
        case 9: PulseCtrl({205, 37, 226}, 1); break;      // LB
        case 10: PulseCtrl({206, 44, 227}, 1); break;     // RB
        case 11: PulseCtrl({86, 351}, 1); break;          // PULLOVER / HORN
        case 12: PulseCtrl({51, 74, 190}, 1); break;      // INTERACT (D-Pad Right)
        case 13: PulseCtrl({85, 189}, 1); break;          // DLS LIGHTS / TRAFFIC STOP MENU (D-Pad Left)
        case 14: PulseCtrl({19, 187, 173}, 1); break;     // SIREN TONE / CALLOUT ACCEPT (D-Pad Down)
        case 15: // BACKUP MENU (LB + D-pad Right)
            HoldCtrl({37, 89, 205, 226}, 2);
            PulseCtrl({51, 74, 190, 175}, 1);
            break;
        case 16: // COMPULITE MDT (D-pad Up in vehicle)
            PulseCtrl({27, 172, 188}, 1);
            break;
        default: break;
    }
}

JNIEXPORT jstring JNICALL Java_com_thegwchr_fuzzy_police_PoliceBridge_nativeGetStatus(JNIEnv* env, jclass) {
    if (!gReady.load()) InitEngine();
    bool onDuty = false;
    if (gFiberStarted && gCustomNatives.count(LxApi::IS_ON_DUTY)) {
        ScriptHook::NativeContext c;
        HostInvoke(LxApi::IS_ON_DUTY, &c, sizeof(c));
        onDuty = c.GetResult<bool>();
    }
    std::string hint;
    {
        std::lock_guard<std::mutex> lk(gHintMtx);
        if (NowMs() - gLastHintMs < 1200.0) hint = gLastHint;
    }
    char buf[768];
    int n = snprintf(buf, sizeof(buf),
                     "LSPDNX|Duty:%s|Veh:%d|N:%zu|F:%llu|H:%s",
                     onDuty ? "ON" : "OFF",
                     gInVehicle.load() ? 1 : 0,
                     gNameToFn.size(),
                     static_cast<unsigned long long>(gPluginFrames.load()),
                     hint.c_str());
    if (n > 0 && static_cast<size_t>(n) < sizeof(buf)) {
        RealismSuite::gRealism.AppendStatus(buf + n, sizeof(buf) - static_cast<size_t>(n));
    }
    return env->NewStringUTF(buf);
}

JNIEXPORT jint JNICALL JNI_OnLoad(JavaVM*, void*) {
    InitEngine();
    return JNI_VERSION_1_6;
}

} // extern "C"