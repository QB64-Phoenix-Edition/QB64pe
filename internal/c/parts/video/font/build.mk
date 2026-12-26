
# We use the flat-directory compilation for FreeType as explained in:
# https://github.com/freetype/freetype/blob/master/docs/INSTALL.ANY
#
# When updating the library:
# 1. Flatten all directories inside "src" except "tools". Omit contents of "tools" entirely.
# 2. Then only copy all .c & .h files except:
#       autofit.c, bdf.c, cff.c, ftbase.c, ftcache.c, gxvalid.c, gxvfgen.c, hvf.c
#       otvalid.c, pcf.c, pfr.c, psaux.c, pshinter.c, psnames.c, raster.c, sdf.c,
#       sfnt.c, smooth.c, svg.c, truetype.c, type1.c, type1cid.c, type42.c
# 3. Copy the FreeType "include" directory *without* flattening!
# 4. Include <freetype/internal/compiler-macros.h> in "ftzopen.h".
# 5. Include <freetype/config/ftstdlib.h> in "zutil.h".
#
# FreeType's pngshim.c is not compiled because it needs libpng. color/png_shim.cpp
# replaces it using stb_image, which gives us fonts with embedded PNG bitmaps.

FREETYPE_SRCS := $(filter-out %/pngshim.c,$(wildcard $(PATH_INTERNAL_C)/parts/video/font/freetype/*.c))

FREETYPE_FLAGS := -DFT2_BUILD_LIBRARY -DFT_CONFIG_OPTION_USE_PNG

FREETYPE_INCLUDE := -I$(PATH_INTERNAL_C)/parts/video/font/freetype/include

FREETYPE_OBJS := $(FREETYPE_SRCS:.c=.o)

FREETYPE_LIB := $(PATH_INTERNAL_C)/parts/video/font/freetype/freetype.a

FONT_SRCS := \
	font.cpp \
	hashing.cpp

FONT_OBJS := $(patsubst %.cpp,$(PATH_INTERNAL_C)/parts/video/font/%.o,$(FONT_SRCS))

FONT_LIB := $(PATH_INTERNAL_C)/parts/video/font/font.a

FONT_COLOR_SRCS := \
	color_glyph.cpp \
	ligatures.cpp

FONT_COLOR_OBJS := $(patsubst %.cpp,$(PATH_INTERNAL_C)/parts/video/font/color/%.o,$(FONT_COLOR_SRCS))

# This one is a part of FreeType as far as linking is concerned
FREETYPE_OBJS += $(PATH_INTERNAL_C)/parts/video/font/color/png_shim.o

FONT_PSF_OBJS := $(PATH_INTERNAL_C)/parts/video/font/sg_psf/sg_psf.o

FONT_STUB_SRCS := stub_font.cpp

FONT_STUB_OBJS := $(patsubst %.cpp,$(PATH_INTERNAL_C)/parts/video/font/%.o,$(FONT_STUB_SRCS))

$(PATH_INTERNAL_C)/parts/video/font/freetype/%.o: $(PATH_INTERNAL_C)/parts/video/font/freetype/%.c
	$(CC) -O3 $(CFLAGS) $(FREETYPE_INCLUDE) $(FREETYPE_FLAGS) -w $< -c -o $@

$(PATH_INTERNAL_C)/parts/video/font/%.o: $(PATH_INTERNAL_C)/parts/video/font/%.cpp
	$(CXX) -O3 $(CXXFLAGS) $(FREETYPE_INCLUDE) -DDEPENDENCY_CONSOLE_ONLY -w $< -c -o $@

# $EMOJI support. The fonts are a part of emoji_fonts.o, so only programs using $EMOJI link these
EMOJI_SRCS := \
	emoji.cpp \
	emoji_fonts.cpp \
	emoji_parser.cpp

EMOJI_OBJS := $(patsubst %.cpp,$(PATH_INTERNAL_C)/parts/video/font/emoji/%.o,$(EMOJI_SRCS))

EMOJI_STUB_OBJS := $(PATH_INTERNAL_C)/parts/video/font/emoji/stub_emoji.o

EMOJI_FONTS := $(wildcard $(PATH_INTERNAL)/support/emoji/*.ttf)

$(PATH_INTERNAL_C)/parts/video/font/emoji/emoji_fonts.o: $(EMOJI_FONTS)

$(PATH_INTERNAL_C)/parts/video/font/emoji/%.o: $(PATH_INTERNAL_C)/parts/video/font/emoji/%.cpp
	$(CXX) -O3 $(CXXFLAGS) $(FREETYPE_INCLUDE) -Wall $< -c -o $@

$(PATH_INTERNAL_C)/parts/video/font/color/png_shim.o: $(PATH_INTERNAL_C)/parts/video/font/color/png_shim.cpp
	$(CXX) -O3 $(CXXFLAGS) $(FREETYPE_INCLUDE) $(FREETYPE_FLAGS) -w $< -c -o $@

$(PATH_INTERNAL_C)/parts/video/font/color/%.o: $(PATH_INTERNAL_C)/parts/video/font/color/%.cpp
	$(CXX) -O3 $(CXXFLAGS) $(FREETYPE_INCLUDE) -Wall $< -c -o $@

$(PATH_INTERNAL_C)/parts/video/font/sg_psf/%.o: $(PATH_INTERNAL_C)/parts/video/font/sg_psf/%.cpp
	$(CXX) -O3 $(CXXFLAGS) $(FREETYPE_INCLUDE) -DFT2_BUILD_LIBRARY -w $< -c -o $@

$(FREETYPE_LIB): $(FREETYPE_OBJS)
	$(AR) rcs $@ $(FREETYPE_OBJS)

$(FONT_LIB): $(FONT_OBJS) $(FONT_COLOR_OBJS) $(FONT_PSF_OBJS)
	$(AR) rcs $@ $(FONT_OBJS) $(FONT_COLOR_OBJS) $(FONT_PSF_OBJS)

FREETYPE_EXE_LIBS := $(FONT_LIB) $(FREETYPE_LIB)

CLEAN_LIST += $(FREETYPE_LIB) $(FONT_LIB) $(FREETYPE_OBJS) $(FONT_OBJS) $(FONT_COLOR_OBJS) $(FONT_PSF_OBJS) $(FONT_STUB_OBJS) $(EMOJI_OBJS) $(EMOJI_STUB_OBJS)
