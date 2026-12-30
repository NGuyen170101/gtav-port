#include <stdint.h>
#include "btnicons.h"

extern "C" uint32_t rb_query_memory(void*, uint32_t* pageInfo, uint64_t) {
    if (pageInfo) *pageInfo = 0;
    return 1u;
}

void BtnIconsEnsureLoaded() {}
bool BtnIconsReady() { return false; }
void BtnIconsBeginSurface(int32_t) {}
void BtnDrawIcon(BtnIcon, float, float, float, float) {}
float BtnIconWidth(float height) { return height * (9.0f / 16.0f); }
bool BtnIconForInputToken(const char*, int32_t, BtnIcon&) { return false; }
int32_t BtnParseBind(const char*, BtnIcon*, int32_t) { return -1; }