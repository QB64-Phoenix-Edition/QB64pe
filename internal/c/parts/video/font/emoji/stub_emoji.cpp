//----------------------------------------------------------------------------------------------------------------------
// QB64-PE $EMOJI support stub, for programs that do not use $EMOJI
//----------------------------------------------------------------------------------------------------------------------

#include "emoji.h"

bool EmojiIsEnabled() {
    return false;
}

void EmojiSetDefaultStyle(int32_t) {}

bool EmojiMatchUTF8(const uint8_t *, size_t, EmojiMatch &) {
    return false;
}

bool EmojiMatchUTF32(const char32_t *, size_t, EmojiMatch &) {
    return false;
}

bool EmojiFindUTF8(const uint8_t *, size_t) {
    return false;
}

int32_t EmojiCellCount(int32_t, int32_t) {
    return 1;
}

int32_t EmojiPixelWidth(int32_t fontWidth, int32_t) {
    return fontWidth;
}

bool EmojiRender(uint32_t, int32_t, int32_t, uint32_t, bool, std::vector<uint32_t> &) {
    return false;
}

void EmojiDraw(uint32_t, int32_t, int32_t, int32_t, int32_t, bool) {}

void EmojiCellsPut(const void *, size_t, size_t, uint32_t, int32_t) {}

void EmojiCellsRemove(const void *, size_t) {}

void EmojiCellsMove(const void *, size_t, size_t, size_t) {}

void EmojiCellsCopy(const void *, size_t, size_t, const void *, size_t, size_t) {}

void EmojiCellsForget(const void *) {}

void EmojiCellsGet(const uint8_t *, int32_t, int32_t, std::vector<uint32_t> &cells) {
    cells.clear();
}

bool EmojiCellRender(uint32_t, int32_t, int32_t, uint32_t, std::vector<uint32_t> &) {
    return false;
}
