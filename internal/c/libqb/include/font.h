//----------------------------------------------------------------------------------------------------------------------
// QB64-PE Font Library
// Powered by FreeType (https://freetype.org/)
//----------------------------------------------------------------------------------------------------------------------

#pragma once

#include "qbs.h"
#include <cstdint>
#include <cstdio>

struct img_struct;

#define INVALID_FONT_HANDLE 0

// Font load options
#define FONT_LOAD_DONTBLEND 8
#define FONT_LOAD_MONOSPACE 16
#define FONT_LOAD_UNICODE 32
#define FONT_LOAD_AUTOMONO 64
#define FONT_LOAD_COLOR 128
// Font render options
#define FONT_RENDER_MONOCHROME 1

uint8_t *FontLoadFileToMemory(const char *file_path_name, int32_t *out_bytes);
int32_t FontLoad(const uint8_t *content_original, int32_t content_bytes, int32_t default_pixel_height, int32_t which_font, int32_t &options);
void FontFree(int32_t fh);
int32_t FontWidth(int32_t fh);
bool FontRenderTextUTF32(int32_t fh, const char32_t *codepoint, int32_t codepoints, int32_t options, uint8_t **out_data, int32_t *out_x, int32_t *out_y);
bool FontRenderTextASCII(int32_t fh, const uint8_t *codepoint, int32_t codepoints, int32_t options, uint8_t **out_data, int32_t *out_x, int32_t *out_y);
int32_t FontPrintWidthUTF32(int32_t fh, const char32_t *codepoint, int32_t codepoints);
int32_t FontPrintWidthASCII(int32_t fh, const uint8_t *codepoint, int32_t codepoints);

/// @brief Loads the emoji font that comes with the operating system
int32_t FontLoadSystemEmoji(int32_t default_pixel_height, int32_t which_font, int32_t &options);

/// @brief Returns true if a QB64 font handle has a fallback list
bool FontHasFallbacks(int32_t qb64_fh);

/// @brief Removes the fallback list of a QB64 font handle, and the font from all other lists. Has to be called before freeing it
void FontForgetFallbacks(int32_t qb64_fh);

/// @brief Returns true if an image has enough colors to draw color glyphs. Those use the text color otherwise
bool FontCanDrawColor(const img_struct *im);

/// @brief Returns the index of the palette entry that is closest to a color
uint32_t FontClosestColor(const img_struct *im, uint32_t color);

/// @brief Returns true if text with this QB64 font handle should be drawn using FontDrawTextColorASCII()
bool FontUsesColor(int32_t qb64_fh, const img_struct *im);

/// @brief Draws text including color glyphs to the current write page (graphics modes only)
void FontDrawTextColorASCII(int32_t qb64_fh, int32_t x, int32_t y, const uint8_t *text, int32_t length, bool clip);

/// @brief Draws BGRA pixels with straight alpha to the current write page (graphics modes only) in the same way as text, i.e. this honors _PRINTMODE and
/// the background color. For images that use a palette this picks the closest colors.
void FontDrawBGRA(int32_t x, int32_t y, int32_t width, int32_t height, const uint32_t *pixels, bool clip);

void sub__FontFallback(int32_t qb64_fh, int32_t fallback_fh);
int32_t func__UFontHeight(int32_t qb64_fh, int32_t passed);
int32_t func__UPrintWidth(const qbs *text, int32_t utf_encoding, int32_t qb64_fh, int32_t passed);
int32_t func__ULineSpacing(int32_t qb64_fh, int32_t passed);
void sub__UPrintString(int32_t start_x, int32_t start_y, const qbs *text, int32_t max_width, int32_t utf_encoding, int32_t qb64_fh, int32_t dst_img,
                       int32_t passed);
int32_t func__UCharPos(const qbs *text, void *arr, int32_t utf_encoding, int32_t qb64_fh, int32_t passed);

// REFACTOR_TODO: The following functions should be eventually moved inside font.cpp
int32_t func__printwidth(qbs *text, int32_t screenhandle, int32_t passed);
void qbs_print(qbs *str, int32_t finish_on_new_line);
int32_t func_pos(int32_t ignore);
void makefit(qbs *text);
