#include "core.h"
#include "dls_mem.h"
#include "btnicons.h"

int32_t DlsMemActiveRate() { return 0; }
void DlsMemTick() {
    g_dlsMem.phase = 3;
    g_dlsMem.finished = true;
    g_dlsMem.found = false;
}
int32_t DlsBindLogCount() { return 0; }
const char* DlsBindLogLine(int32_t) { return ""; }
void ReplayPromptSuppress() {}
uint64_t DlsMemBlockFor(int32_t) { return 0; }
void DlsMemSync(bool, const DlsCfg*, int32_t, int32_t, Vehicle) {}

void BtnIconsEnsureLoaded() {}
bool BtnIconsReady() { return false; }
void BtnIconsBeginSurface(int32_t) {}
void BtnDrawIcon(BtnIcon, float, float, float, float) {}
float BtnIconWidth(float height) { return height * (9.0f / 16.0f); }
bool BtnIconForInputToken(const char*, int32_t, BtnIcon&) { return false; }
int32_t BtnParseBind(const char*, BtnIcon*, int32_t) { return -1; }