//----------------------------------------------------------------------------------------------------------------------
// QB64-PE replacement for FreeType's pngshim.c
//
// FreeType needs a PNG decoder for fonts with embedded PNG bitmaps (CBDT/CBLC and sbix), and only supports libpng.
// We already ship stb_image, so this implements the one function that FreeType needs using that instead.
//----------------------------------------------------------------------------------------------------------------------

#include <cstdint>
#include <cstdlib>

// A private copy that only does PNG, so that programs using fonts do not have to link the whole image library
#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#define STBI_NO_FAILURE_STRINGS
#include "../../image/stb/stb_image.h"

extern "C" {
#include <ft2build.h>
#include <freetype/internal/ftdebug.h>
#include <freetype/internal/ftobjs.h>
#include <freetype/internal/ftstream.h>

#include "../freetype/pngshim.h"
#include "../freetype/sferrors.h"

FT_Error Load_SBit_Png(FT_GlyphSlot slot, FT_Int x_offset, FT_Int y_offset, FT_Int pix_bits, TT_SBit_Metrics metrics, FT_Memory memory, FT_Byte *data,
                       FT_UInt png_len, FT_Bool populate_map_and_metrics, FT_Bool metrics_only) {
    FT_UNUSED(memory);

    auto map = &slot->bitmap;
    int width = 0, height = 0, channels = 0;

    if (x_offset < 0 || y_offset < 0)
        return FT_THROW(Invalid_Argument);

    if (!populate_map_and_metrics && ((FT_UInt)x_offset + metrics->width > map->width || (FT_UInt)y_offset + metrics->height > map->rows || pix_bits != 32 ||
                                      map->pixel_mode != FT_PIXEL_MODE_BGRA))
        return FT_THROW(Invalid_Argument);

    if (!stbi_info_from_memory(data, (int)png_len, &width, &height, &channels))
        return FT_THROW(Invalid_File_Format);

    // Reject bitmaps that are too large, just like FreeType's own version
    if (width < 1 || height < 1 || width > 0x7FFF || height > 0x7FFF)
        return FT_THROW(Array_Too_Large);

    if (populate_map_and_metrics) {
        metrics->width = (FT_UShort)width;
        metrics->height = (FT_UShort)height;

        map->width = metrics->width;
        map->rows = metrics->height;
        map->pixel_mode = FT_PIXEL_MODE_BGRA;
        map->pitch = (int)(map->width * 4);
        map->num_grays = 256;
    } else if (width != metrics->width || height != metrics->height) {
        return FT_THROW(Invalid_File_Format);
    }

    if (metrics_only)
        return FT_Err_Ok;

    auto pixels = stbi_load_from_memory(data, (int)png_len, &width, &height, &channels, 4);
    if (!pixels)
        return FT_THROW(Invalid_File_Format);

    if (populate_map_and_metrics) {
        if (auto error = ft_glyphslot_alloc_bitmap(slot)) {
            stbi_image_free(pixels);
            return error;
        }
    }

    // Convert from RGBA to BGRA with pre-multiplied alpha
    auto src = pixels;
    for (int y = 0; y < height; y++) {
        auto dst = map->buffer + (y_offset + y) * map->pitch + x_offset * 4;
        for (int x = 0; x < width; x++, src += 4, dst += 4) {
            unsigned alpha = src[3];
            dst[0] = (FT_Byte)((src[2] * alpha + 127) / 255);
            dst[1] = (FT_Byte)((src[1] * alpha + 127) / 255);
            dst[2] = (FT_Byte)((src[0] * alpha + 127) / 255);
            dst[3] = (FT_Byte)alpha;
        }
    }

    stbi_image_free(pixels);
    return FT_Err_Ok;
}
}
