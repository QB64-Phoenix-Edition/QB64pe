
TESTS :=

TEST_CFLAGS-y := -I'./tests/c/include' \
			   -I$(PATH_LIBQB)/include \
			   -g -std=gnu++11

TEST_CFLAGS-$(win) += -mconsole -static-libgcc -static-libstdc++

TEST_DEF_OBJS := tests/c/test.o

# Defines the list of test sets
TESTS += buffer
TESTS += http
TESTS += color_glyph
TESTS += emoji

# Describe how to build each test
buffer.src-y := ./tests/c/buffer.cpp \
				$(PATH_LIBQB)/src/buffer.cpp

http.src-y := ./tests/c/http.cpp \
				$(PATH_LIBQB)/src/qb_http.cpp \
				$(PATH_LIBQB)/src/buffer.cpp \
				$(PATH_LIBQB)/src/threading-$(PLATFORM).cpp \
				$(PATH_LIBQB)/src/threading.cpp

http.cflags-y := $(CURL_CXXFLAGS)
http.libs-y := $(CURL_CXXLIBS)
http.exe-libs-y := $(CURL_EXE_LIBS)

http.libs-$(lnx) += -lpthread
http.libs-$(win) += -lws2_32

PATH_FONT := $(PATH_INTERNAL_C)/parts/video/font

# These come after the default flags, so this replaces the older standard
FONT_TEST_CFLAGS := -std=gnu++20 $(FREETYPE_INCLUDE) -I$(PATH_FONT)/color -I$(PATH_FONT)/emoji

color_glyph.src-y := ./tests/c/color_glyph.cpp \
				$(PATH_FONT)/color/color_glyph.cpp \
				$(PATH_FONT)/color/ligatures.cpp

color_glyph.cflags-y := $(FONT_TEST_CFLAGS)
color_glyph.exe-libs-y := $(FREETYPE_LIB)

emoji.src-y := ./tests/c/emoji.cpp \
				$(PATH_FONT)/color/color_glyph.cpp \
				$(PATH_FONT)/color/ligatures.cpp \
				$(PATH_FONT)/emoji/emoji_parser.cpp \
				$(PATH_FONT)/emoji/emoji_renderer.cpp

emoji.cflags-y := $(FONT_TEST_CFLAGS)
emoji.exe-libs-y := $(FREETYPE_LIB)


TEST_OBJS := $(TEST_DEF_OBJS)
TEST_OBJS += $(foreach test,$(TESTS),$(filter ./tests/c/%,$($(test)).objs-y))

TEST_TESTS :=

define TEST_template
TEST_TESTS += ./tests/exes/cpp/$(1)_test$(EXTENSION)
tests/exes/cpp/$(1)_test$(EXTENSION): $$(TEST_DEF_OBJS) $$($(1).src-y) $$($(1).exe-libs-y) | tests/exes/cpp
	$$(CXX) $$(CXXFLAGS) $$(TEST_CFLAGS-y) $$($(1).cflags-y) $$^ -o $$@ $$($(1).exe-libs-y) $$($(1).libs-y)
endef

$(foreach test,$(TESTS),$(eval $(call TEST_template,$(test))))

CLEAN_LIST += $(TEST_OBJS)

tests/exes:
	$(MKDIR) $(call FIXPATH,$@)

tests/exes/cpp: | tests/exes
	$(MKDIR) $(call FIXPATH,$@)

PHONY += build-tests
build-tests: $(TEST_DEF_OBJS) $(TEST_TESTS)
