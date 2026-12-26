//----------------------------------------------------------------------------------------------------------------------
// The fonts for $EMOJI
//
// These are included by the assembler. Everything that we build for uses either GCC or Clang, and both support this.
// The paths are relative to the QB64-PE folder, which is where make is always run from.
//----------------------------------------------------------------------------------------------------------------------

#include "emoji_fonts.h"

#if defined(__APPLE__)
#    define FONT_SECTION ".section __TEXT,__const\n"
#elif defined(_WIN32)
#    define FONT_SECTION ".section .rdata,\"dr\"\n"
#else
#    define FONT_SECTION ".section .rodata\n"
#endif

// The symbols have an explicit assembler name, because some platforms add an underscore to the name otherwise
#define EMBED_FONT(_name_, _path_)                                                                                                                             \
    __asm__(FONT_SECTION ".balign 16\n"                                                                                                                        \
                         ".globl qb64pe_" #_name_ "_begin\n"                                                                                                   \
                         "qb64pe_" #_name_ "_begin:\n"                                                                                                         \
                         ".incbin \"" _path_ "\"\n"                                                                                                            \
                         ".globl qb64pe_" #_name_ "_end\n"                                                                                                     \
                         "qb64pe_" #_name_ "_end:\n"                                                                                                           \
                         ".byte 0\n"                                                                                                                           \
                         ".text\n");                                                                                                                           \
    extern "C" const uint8_t _name_##_begin[] __asm__("qb64pe_" #_name_ "_begin");                                                                             \
    extern "C" const uint8_t _name_##_end[] __asm__("qb64pe_" #_name_ "_end")

EMBED_FONT(emoji_font_color, "internal/support/emoji/NotoColorEmoji-COLRv1.ttf");
EMBED_FONT(emoji_font_text, "internal/support/emoji/NotoEmoji-Mono.ttf");

namespace Emoji {
    std::span<const uint8_t> GetColorFont() {
        return {emoji_font_color_begin, emoji_font_color_end};
    }

    std::span<const uint8_t> GetTextFont() {
        return {emoji_font_text_begin, emoji_font_text_end};
    }
} // namespace Emoji
