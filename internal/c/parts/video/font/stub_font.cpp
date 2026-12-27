// Font stubs

#include "emoji.h"
#include "font.h"

uint8_t *FontLoadFileToMemory(const char *file_path_name, int32_t *out_bytes) {
    (void)file_path_name;
    (void)out_bytes;
    return nullptr;
}

int32_t FontLoad(const uint8_t *content_original, int32_t content_bytes, int32_t default_pixel_height, int32_t which_font, int32_t &options) {
    (void)content_original;
    (void)content_bytes;
    (void)default_pixel_height;
    (void)which_font;
    (void)options;
    return 0;
}

void FontFree(int32_t fh) {
    (void)fh;
}

int32_t FontWidth(int32_t fh) {
    (void)fh;
    return 0;
}

bool FontRenderTextUTF32(int32_t fh, const char32_t *codepoint, int32_t codepoints, int32_t options, uint8_t **out_data, int32_t *out_x, int32_t *out_y) {
    (void)fh;
    (void)codepoint;
    (void)codepoints;
    (void)options;
    (void)out_data;
    (void)out_x;
    (void)out_y;
    return 0;
}

bool FontRenderTextASCII(int32_t fh, const uint8_t *codepoint, int32_t codepoints, int32_t options, uint8_t **out_data, int32_t *out_x, int32_t *out_y) {
    (void)fh;
    (void)codepoint;
    (void)codepoints;
    (void)options;
    (void)out_data;
    (void)out_x;
    (void)out_y;
    return 0;
}

bool FontCanDrawColor(const img_struct *im) {
    (void)im;
    return false;
}

uint32_t FontClosestColor(const img_struct *im, uint32_t color) {
    (void)im;
    (void)color;
    return 0;
}

bool FontUsesColor(int32_t qb64_fh, const img_struct *im) {
    (void)qb64_fh;
    (void)im;
    return false;
}

void FontDrawTextColorASCII(int32_t qb64_fh, int32_t x, int32_t y, const uint8_t *text, int32_t length, bool clip) {
    (void)qb64_fh;
    (void)x;
    (void)y;
    (void)text;
    (void)length;
    (void)clip;
}

void FontDrawBGRA(int32_t x, int32_t y, int32_t width, int32_t height, const uint32_t *pixels, bool clip) {
    (void)x;
    (void)y;
    (void)width;
    (void)height;
    (void)pixels;
    (void)clip;
}

int32_t FontPrintWidthUTF32(int32_t fh, const char32_t *codepoint, int32_t codepoints) {
    (void)fh;
    (void)codepoint;
    (void)codepoints;
    return 0;
}

int32_t FontPrintWidthASCII(int32_t fh, const uint8_t *codepoint, int32_t codepoints) {
    (void)fh;
    (void)codepoint;
    (void)codepoints;
    return 0;
}

int32_t FontLoadSystemEmoji(int32_t default_pixel_height, int32_t which_font, int32_t &options) {
    (void)default_pixel_height;
    (void)which_font;
    (void)options;
    return 0;
}

bool FontHasFallbacks(int32_t qb64_fh) {
    (void)qb64_fh;
    return false;
}

void FontForgetFallbacks(int32_t qb64_fh) {
    (void)qb64_fh;
}

// Only fonts with a fallback list can draw emoji

bool EmojiIsEnabled(const img_struct *im) {
    (void)im;
    return false;
}

bool EmojiMatchUTF8(const uint8_t *text, size_t length, EmojiMatch &match) {
    (void)text;
    (void)length;
    (void)match;
    return false;
}

bool EmojiMatchUTF32(const char32_t *text, size_t length, EmojiMatch &match) {
    (void)text;
    (void)length;
    (void)match;
    return false;
}

bool EmojiFindUTF8(const uint8_t *text, size_t length) {
    (void)text;
    (void)length;
    return false;
}

int32_t EmojiCellCount(int32_t fontWidth, int32_t fontHeight) {
    (void)fontWidth;
    (void)fontHeight;
    return 1;
}

int32_t EmojiPixelWidth(int32_t fontWidth, int32_t fontHeight) {
    (void)fontHeight;
    return fontWidth;
}

void EmojiDraw(int32_t qb64_fh, uint32_t id, int32_t x, int32_t y, int32_t width, int32_t height, bool clip) {
    (void)qb64_fh;
    (void)id;
    (void)x;
    (void)y;
    (void)width;
    (void)height;
    (void)clip;
}
