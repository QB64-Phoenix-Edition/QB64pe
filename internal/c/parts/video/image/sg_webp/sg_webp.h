/*
    sg_webp.h - Single-header WebP reader and lossless writer.
    Copyright (c) 2026 Samuel Gomes

    Define SG_WEBP_IMPLEMENTATION in one C99 or C++ source file before
    including this header. Include it normally in other source files.

    The readers accept still WebP images and return malloc-allocated pixels.
    Call free() on the result. Pixels are tightly packed, top-down, straight
    RGBA with one byte per channel. Width and height are optional outputs and
    are written on success. The readers return NULL on failure.

    The writer takes the same pixel layout, emits a lossless WebP, and returns
    1 on success or 0 on failure. It preserves RGB even where alpha is zero.

    The MIT license and notices for adapted code appear at the end.
*/
#ifndef SG_WEBP_H_INCLUDED
#define SG_WEBP_H_INCLUDED

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

unsigned char *sg_webp_read(const char *path, int *width, int *height);
unsigned char *sg_webp_read_from_memory(const void *data, size_t size, int *width, int *height);
int sg_webp_write(const char *path, const unsigned char *rgba, int width, int height);

#ifdef __cplusplus
}
#endif

#endif /* SG_WEBP_H_INCLUDED */

#if defined(SG_WEBP_IMPLEMENTATION) && !defined(SG_WEBP_IMPLEMENTED)
#define SG_WEBP_IMPLEMENTED

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { SG_WEBP_VP8L_MAX_DIMENSION = 1 << 14 };

/* The RIFF size excludes the first eight bytes and includes chunk padding. */
#define SG_WEBP_MAX_RIFF_SIZE (UINT32_MAX - 9u)

typedef struct {
    uint8_t r, g, b, a;
} sg_webp_pixel;

typedef char sg_webp_pixel_must_be_four_bytes[sizeof(sg_webp_pixel) == 4 ? 1 : -1];

typedef struct {
    const uint8_t *data;
    size_t size;
    uint8_t *allocation;
} sg_webp_chunk;

typedef struct {
    const uint8_t *memory;
    FILE *file;
    size_t remaining;
} sg_webp_input;

typedef struct {
    sg_webp_chunk image;
    sg_webp_chunk alpha;
    int lossless;
    int canvas_width;
    int canvas_height;
} sg_webp_container;

static uint32_t sg_webp_le24(const uint8_t *data) {
    return (uint32_t)data[0] | ((uint32_t)data[1] << 8) | ((uint32_t)data[2] << 16);
}

static uint32_t sg_webp_le32(const uint8_t *data) {
    return sg_webp_le24(data) | ((uint32_t)data[3] << 24);
}

static int sg_webp_multiply(size_t a, size_t b, size_t *result) {
    if (b && a > SIZE_MAX / b)
        return 0;
    *result = a * b;
    return 1;
}

static int sg_webp_pixel_bytes(int width, int height, size_t *bytes) {
    size_t count;
    return width > 0 && height > 0 && sg_webp_multiply((size_t)width, (size_t)height, &count) && sg_webp_multiply(count, sizeof(sg_webp_pixel), bytes);
}

static int sg_webp_clamp(int value, int low, int high) {
    return value < low ? low : (value > high ? high : value);
}

/* Floor division by a power of two, including on C implementations where
   right-shifting a negative integer is a logical shift. */
static int sg_webp_floor_shift(int value, unsigned shift) {
    return value >= 0 ? value >> shift : -1 - ((-1 - value) >> shift);
}

static int sg_webp_input_read(sg_webp_input *input, void *output, size_t count) {
    if (count > input->remaining)
        return 0;
    if (input->file) {
        if (fread(output, 1, count, input->file) != count)
            return 0;
    } else {
        memcpy(output, input->memory, count);
        input->memory += count;
    }
    input->remaining -= count;
    return 1;
}

static int sg_webp_input_skip(sg_webp_input *input, size_t count) {
    if (count > input->remaining)
        return 0;
    if (input->file) {
        uint8_t buffer[4096];
        /* Consume skipped bytes so truncated chunks also fail on file input. */
        while (count) {
            size_t step = count < sizeof(buffer) ? count : sizeof(buffer);
            if (!sg_webp_input_read(input, buffer, step))
                return 0;
            count -= step;
        }
    } else {
        input->memory += count;
        input->remaining -= count;
    }
    return 1;
}

static int sg_webp_input_chunk(sg_webp_input *input, sg_webp_chunk *chunk, size_t size) {
    chunk->size = size;
    if (input->file) {
        chunk->allocation = (uint8_t *)malloc(size);
        if (!chunk->allocation)
            return 0;
        chunk->data = chunk->allocation;
        return sg_webp_input_read(input, chunk->allocation, size);
    }
    chunk->data = input->memory;
    return sg_webp_input_skip(input, size);
}

static int sg_webp_parse_container(sg_webp_input *input, sg_webp_container *container) {
    uint8_t header[12];
    uint32_t riff_size;
    int first_chunk = 1;
    if (!sg_webp_input_read(input, header, sizeof(header)) || memcmp(header, "RIFF", 4) || memcmp(header + 8, "WEBP", 4))
        return 0;
    riff_size = sg_webp_le32(header + 4);
    if (riff_size < 4 || riff_size > SG_WEBP_MAX_RIFF_SIZE || (riff_size & 1) || riff_size - 4 > input->remaining)
        return 0;
    input->remaining = (size_t)(riff_size - 4);

    while (input->remaining) {
        uint32_t length;
        if (!sg_webp_input_read(input, header, 8))
            return 0;
        length = sg_webp_le32(header + 4);
        if (length > input->remaining || (length & 1) > input->remaining - length)
            return 0;
        if (!memcmp(header, "VP8X", 4)) {
            uint8_t extended[10];
            if (!first_chunk || length < sizeof(extended) || !sg_webp_input_read(input, extended, sizeof(extended)) || (extended[0] & 2) ||
                !sg_webp_input_skip(input, length - sizeof(extended)))
                return 0;
            container->canvas_width = (int)sg_webp_le24(extended + 4) + 1;
            container->canvas_height = (int)sg_webp_le24(extended + 7) + 1;
        } else if (!memcmp(header, "VP8 ", 4) || !memcmp(header, "VP8L", 4)) {
            container->lossless = header[3] == 'L';
            if (container->image.data || length < (container->lossless ? 5u : 10u) || (container->lossless && container->alpha.data) ||
                !sg_webp_input_chunk(input, &container->image, length))
                return 0;
        } else if (!memcmp(header, "ALPH", 4)) {
            if (!container->canvas_width || container->alpha.data || container->image.data || !length || !sg_webp_input_chunk(input, &container->alpha, length))
                return 0;
        } else if (!memcmp(header, "ANIM", 4) || !memcmp(header, "ANMF", 4) || !sg_webp_input_skip(input, length)) {
            return 0;
        }
        if ((length & 1) && !sg_webp_input_skip(input, 1))
            return 0;
        first_chunk = 0;
    }
    return container->image.data != NULL;
}

/* VP8L decoder */

typedef struct {
    const uint8_t *next;
    size_t remaining;
    uint64_t value;
    unsigned available;
    int failed;
} sg_webp_bits;

static uint32_t sg_webp_bits_read(sg_webp_bits *bits, unsigned count) {
    uint32_t value;
    while (bits->available < count) {
        if (!bits->remaining) {
            bits->failed = 1;
            return 0;
        }
        bits->value |= (uint64_t)*bits->next++ << bits->available;
        --bits->remaining;
        bits->available += 8;
    }
    value = (uint32_t)(bits->value & ((UINT64_C(1) << count) - 1));
    bits->value >>= count;
    bits->available -= count;
    return value;
}

enum {
    SG_WEBP_CODE_BITS = 15,
    SG_WEBP_CODE_LENGTH_SYMBOLS = 19,
    SG_WEBP_VP8L_LITERALS = 256,
    SG_WEBP_VP8L_LENGTHS = 24,
    SG_WEBP_VP8L_DISTANCES = 40,
    SG_WEBP_VP8L_CACHE_BITS = 11,
    SG_WEBP_VP8L_CACHE_START = SG_WEBP_VP8L_LITERALS + SG_WEBP_VP8L_LENGTHS,
    SG_WEBP_VP8L_MAX_ALPHABET = SG_WEBP_VP8L_CACHE_START + (1 << SG_WEBP_VP8L_CACHE_BITS),
    SG_WEBP_VP8L_TREES = 5
};

static const uint8_t sg_webp_code_length_order[SG_WEBP_CODE_LENGTH_SYMBOLS] = {17, 18, 0, 1, 2, 3, 4, 5, 16, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15};

typedef struct {
    uint16_t counts[SG_WEBP_CODE_BITS + 1];
    uint16_t singleton;
    uint16_t *symbols;
} sg_webp_huffman;

typedef struct {
    sg_webp_huffman trees[SG_WEBP_VP8L_TREES];
} sg_webp_huffman_group;

/* A canonical tree needs just the count per bit length and the symbols in
   canonical order. A single-symbol tree consumes zero bits when decoded. */
static int sg_webp_huffman_build(const uint8_t *lengths, unsigned alphabet, sg_webp_huffman *tree, uint16_t *scratch) {
    uint16_t counts[SG_WEBP_CODE_BITS + 1] = {0};
    uint16_t offsets[SG_WEBP_CODE_BITS + 1];
    unsigned length, symbol, total = 0, last = 0, slots = 1;
    for (symbol = 0; symbol < alphabet; ++symbol) {
        length = lengths[symbol];
        if (length) {
            ++counts[length];
            last = symbol;
            ++total;
        }
    }
    if (total == 0)
        return 0;
    if (total == 1) {
        if (tree)
            tree->singleton = (uint16_t)last;
        return 1;
    }
    for (length = 1; length <= SG_WEBP_CODE_BITS; ++length) {
        slots *= 2;
        if (counts[length] > slots)
            return 0;
        slots -= counts[length];
    }
    if (slots)
        return 0;
    if (!tree)
        return 1; /* A group absent from the entropy image only needs validation. */

    tree->symbols = scratch ? scratch : (uint16_t *)malloc(total * sizeof(uint16_t));
    if (!tree->symbols)
        return 0;
    memcpy(tree->counts, counts, sizeof(counts));
    offsets[1] = 0;
    for (length = 2; length <= SG_WEBP_CODE_BITS; ++length)
        offsets[length] = (uint16_t)(offsets[length - 1] + counts[length - 1]);
    for (symbol = 0; symbol < alphabet; ++symbol) {
        length = lengths[symbol];
        if (length)
            tree->symbols[offsets[length]++] = (uint16_t)symbol;
    }
    return 1;
}

static unsigned sg_webp_huffman_read(sg_webp_bits *bits, const sg_webp_huffman *tree) {
    unsigned code = 0, first = 0, base = 0, length;
    if (!tree->symbols)
        return tree->singleton;
    for (length = 1; length <= SG_WEBP_CODE_BITS; ++length) {
        unsigned count = tree->counts[length];
        code = (code << 1) | sg_webp_bits_read(bits, 1);
        if (code - first < count)
            return tree->symbols[base + code - first];
        first = (first + count) << 1;
        base += count;
    }
    bits->failed = 1;
    return 0;
}

static int sg_webp_vp8l_read_tree(sg_webp_bits *bits, unsigned alphabet, sg_webp_huffman *tree) {
    uint8_t lengths[SG_WEBP_VP8L_MAX_ALPHABET];
    memset(lengths, 0, alphabet);
    if (sg_webp_bits_read(bits, 1)) {
        unsigned num_symbols = sg_webp_bits_read(bits, 1) + 1;
        unsigned first_bits = sg_webp_bits_read(bits, 1) ? 8 : 1;
        unsigned first = sg_webp_bits_read(bits, first_bits);
        if (first >= alphabet)
            return 0;
        lengths[first] = 1;
        if (num_symbols == 2) {
            unsigned second = sg_webp_bits_read(bits, 8);
            if (second >= alphabet)
                return 0;
            lengths[second] = 1;
        }
    } else {
        uint8_t length_code_lengths[SG_WEBP_CODE_LENGTH_SYMBOLS] = {0};
        uint16_t length_symbols[SG_WEBP_CODE_LENGTH_SYMBOLS];
        sg_webp_huffman length_tree = {{0}, 0, NULL};
        unsigned num_lengths = sg_webp_bits_read(bits, 4) + 4;
        unsigned i, index = 0, remaining_codes = alphabet;
        uint8_t previous = 8;
        for (i = 0; i < num_lengths; ++i)
            length_code_lengths[sg_webp_code_length_order[i]] = (uint8_t)sg_webp_bits_read(bits, 3);
        if (sg_webp_bits_read(bits, 1)) {
            unsigned limit_bits = 2 + 2 * sg_webp_bits_read(bits, 3);
            remaining_codes = sg_webp_bits_read(bits, limit_bits) + 2;
            if (remaining_codes > alphabet)
                return 0;
        }
        if (bits->failed || !sg_webp_huffman_build(length_code_lengths, SG_WEBP_CODE_LENGTH_SYMBOLS, &length_tree, length_symbols))
            return 0;

        while (index < alphabet && remaining_codes != 0) {
            unsigned symbol = sg_webp_huffman_read(bits, &length_tree);
            --remaining_codes;
            if (symbol <= SG_WEBP_CODE_BITS) {
                lengths[index++] = (uint8_t)symbol;
                if (symbol)
                    previous = (uint8_t)symbol;
            } else {
                unsigned repeat;
                if (symbol == 16)
                    repeat = 3 + sg_webp_bits_read(bits, 2);
                else if (symbol == 17)
                    repeat = 3 + sg_webp_bits_read(bits, 3);
                else
                    repeat = 11 + sg_webp_bits_read(bits, 7);
                if (repeat > alphabet - index)
                    return 0;
                memset(lengths + index, symbol == 16 ? previous : 0, repeat);
                index += repeat;
            }
            if (bits->failed)
                return 0;
        }
    }
    return !bits->failed && sg_webp_huffman_build(lengths, alphabet, tree, NULL);
}

static void sg_webp_vp8l_free_groups(sg_webp_huffman_group *groups, size_t count) {
    size_t i;
    unsigned j;
    if (!groups)
        return;
    for (i = 0; i < count; ++i) {
        for (j = 0; j < SG_WEBP_VP8L_TREES; ++j)
            free(groups[i].trees[j].symbols);
    }
    free(groups);
}

static int sg_webp_div_ceil(int value, int divisor) {
    return (value + divisor - 1) / divisor;
}

static unsigned sg_webp_vp8l_group_id(sg_webp_pixel pixel) {
    return ((unsigned)pixel.r << 8) | pixel.g;
}

/* Nearby distances are encoded as offsets from the current pixel. */
static const int8_t sg_webp_vp8l_distances[120][2] = {
    {0, 1},  {1, 0},  {1, 1},  {-1, 1}, {0, 2},  {2, 0},  {1, 2},  {-1, 2}, {2, 1},  {-2, 1}, {2, 2},  {-2, 2}, {0, 3},  {3, 0},  {1, 3},
    {-1, 3}, {3, 1},  {-3, 1}, {2, 3},  {-2, 3}, {3, 2},  {-3, 2}, {0, 4},  {4, 0},  {1, 4},  {-1, 4}, {4, 1},  {-4, 1}, {3, 3},  {-3, 3},
    {2, 4},  {-2, 4}, {4, 2},  {-4, 2}, {0, 5},  {3, 4},  {-3, 4}, {4, 3},  {-4, 3}, {5, 0},  {1, 5},  {-1, 5}, {5, 1},  {-5, 1}, {2, 5},
    {-2, 5}, {5, 2},  {-5, 2}, {4, 4},  {-4, 4}, {3, 5},  {-3, 5}, {5, 3},  {-5, 3}, {0, 6},  {6, 0},  {1, 6},  {-1, 6}, {6, 1},  {-6, 1},
    {2, 6},  {-2, 6}, {6, 2},  {-6, 2}, {4, 5},  {-4, 5}, {5, 4},  {-5, 4}, {3, 6},  {-3, 6}, {6, 3},  {-6, 3}, {0, 7},  {7, 0},  {1, 7},
    {-1, 7}, {5, 5},  {-5, 5}, {7, 1},  {-7, 1}, {4, 6},  {-4, 6}, {6, 4},  {-6, 4}, {2, 7},  {-2, 7}, {7, 2},  {-7, 2}, {3, 7},  {-3, 7},
    {7, 3},  {-7, 3}, {5, 6},  {-5, 6}, {6, 5},  {-6, 5}, {8, 0},  {4, 7},  {-4, 7}, {7, 4},  {-7, 4}, {8, 1},  {8, 2},  {6, 6},  {-6, 6},
    {8, 3},  {5, 7},  {-5, 7}, {7, 5},  {-7, 5}, {8, 4},  {6, 7},  {-6, 7}, {7, 6},  {-7, 6}, {8, 5},  {7, 7},  {-7, 7}, {8, 6},  {8, 7}};

static unsigned sg_webp_vp8l_read_prefix(sg_webp_bits *bits, unsigned code) {
    unsigned extra;
    if (code < 4)
        return code + 1;
    extra = (code - 2) >> 1;
    return ((2u + (code & 1)) << extra) + sg_webp_bits_read(bits, extra) + 1;
}

static size_t sg_webp_vp8l_distance(unsigned code, int width) {
    const unsigned nearby = (unsigned)(sizeof(sg_webp_vp8l_distances) / sizeof(sg_webp_vp8l_distances[0]));
    int distance;
    if (code > nearby)
        return code - nearby;
    distance = sg_webp_vp8l_distances[code - 1][0] + sg_webp_vp8l_distances[code - 1][1] * width;
    return (size_t)(distance > 0 ? distance : 1);
}

static void sg_webp_vp8l_cache_insert(sg_webp_pixel *cache, unsigned bits, sg_webp_pixel pixel) {
    uint32_t argb = ((uint32_t)pixel.a << 24) | ((uint32_t)pixel.r << 16) | ((uint32_t)pixel.g << 8) | pixel.b;
    uint32_t hash = UINT32_C(0x1e35a7bd) * argb;
    cache[hash >> (32 - bits)] = pixel;
}

static sg_webp_pixel *sg_webp_vp8l_pixels(sg_webp_bits *bits, int width, int height, int storage_width, int main_image) {
    sg_webp_pixel *pixels = NULL, *cache = NULL, *entropy = NULL;
    sg_webp_huffman_group *groups = NULL;
    uint32_t *mapping = NULL;
    size_t group_count = 1, used_groups = 1, map_pixels = 0;
    size_t size, count, i;
    unsigned cache_bits = 0, cache_size = 0, entropy_bits = 0;
    int entropy_width = 0, ok = 0;
    if (!sg_webp_pixel_bytes(storage_width, height, &size))
        return NULL;
    count = (size_t)width * (size_t)height;

    if (sg_webp_bits_read(bits, 1)) {
        cache_bits = sg_webp_bits_read(bits, 4);
        if (cache_bits < 1 || cache_bits > SG_WEBP_VP8L_CACHE_BITS)
            goto done;
        cache_size = 1u << cache_bits;
        cache = (sg_webp_pixel *)calloc(cache_size, sizeof(*cache));
        if (!cache)
            goto done;
    }
    if (main_image && sg_webp_bits_read(bits, 1)) {
        int entropy_height;
        entropy_bits = sg_webp_bits_read(bits, 3) + 2;
        entropy_width = sg_webp_div_ceil(width, 1 << entropy_bits);
        entropy_height = sg_webp_div_ceil(height, 1 << entropy_bits);
        if (bits->failed)
            goto done;
        entropy = sg_webp_vp8l_pixels(bits, entropy_width, entropy_height, entropy_width, 0);
        if (!entropy)
            goto done;
        map_pixels = (size_t)entropy_width * (size_t)entropy_height;
        for (i = 0; i < map_pixels; ++i) {
            size_t id = sg_webp_vp8l_group_id(entropy[i]);
            if (group_count <= id)
                group_count = id + 1;
        }
    }
    /* Even a singleton uses at least four bits to describe each of the five trees. */
    if (bits->failed || bits->remaining < (group_count * SG_WEBP_VP8L_TREES * 4 - bits->available + 7) / 8)
        goto done;
    if (group_count > 1) {
        size_t bytes;
        if (!sg_webp_multiply(group_count, sizeof(*mapping), &bytes))
            goto done;
        mapping = (uint32_t *)malloc(bytes);
        if (!mapping)
            goto done;
        for (i = 0; i < group_count; ++i)
            mapping[i] = UINT32_MAX;
        used_groups = 0;
        for (i = 0; i < map_pixels; ++i) {
            unsigned id = sg_webp_vp8l_group_id(entropy[i]);
            if (mapping[id] == UINT32_MAX)
                mapping[id] = (uint32_t)used_groups++;
        }
    }
    groups = (sg_webp_huffman_group *)calloc(used_groups, sizeof(*groups));
    if (!groups)
        goto done;
    for (i = 0; i < group_count; ++i) {
        unsigned j;
        uint32_t index = mapping ? mapping[i] : 0;
        sg_webp_huffman_group *group = index == UINT32_MAX ? NULL : groups + index;
        unsigned alphabets[SG_WEBP_VP8L_TREES] = {SG_WEBP_VP8L_CACHE_START + cache_size, SG_WEBP_VP8L_LITERALS, SG_WEBP_VP8L_LITERALS, SG_WEBP_VP8L_LITERALS,
                                                  SG_WEBP_VP8L_DISTANCES};
        for (j = 0; j < SG_WEBP_VP8L_TREES; ++j) {
            if (!sg_webp_vp8l_read_tree(bits, alphabets[j], group ? &group->trees[j] : NULL))
                goto done;
        }
    }

    pixels = (sg_webp_pixel *)malloc(size);
    if (!pixels)
        goto done;
    for (i = 0; i < count;) {
        const sg_webp_huffman *trees = groups[0].trees;
        unsigned symbol;
        if (mapping) {
            size_t x = (i % (size_t)width) >> entropy_bits;
            size_t y = (i / (size_t)width) >> entropy_bits;
            trees = groups[mapping[sg_webp_vp8l_group_id(entropy[y * (size_t)entropy_width + x])]].trees;
        }
        symbol = sg_webp_huffman_read(bits, &trees[0]);
        if (bits->failed)
            goto done;
        if (symbol < SG_WEBP_VP8L_LITERALS) {
            sg_webp_pixel pixel;
            pixel.g = (uint8_t)symbol;
            pixel.r = (uint8_t)sg_webp_huffman_read(bits, &trees[1]);
            pixel.b = (uint8_t)sg_webp_huffman_read(bits, &trees[2]);
            pixel.a = (uint8_t)sg_webp_huffman_read(bits, &trees[3]);
            if (bits->failed)
                goto done;
            pixels[i++] = pixel;
            if (cache)
                sg_webp_vp8l_cache_insert(cache, cache_bits, pixel);
        } else if (symbol < SG_WEBP_VP8L_CACHE_START) {
            size_t length = sg_webp_vp8l_read_prefix(bits, symbol - SG_WEBP_VP8L_LITERALS);
            unsigned distance_symbol = sg_webp_huffman_read(bits, &trees[4]);
            size_t distance = sg_webp_vp8l_distance(sg_webp_vp8l_read_prefix(bits, distance_symbol), width);
            size_t end;
            if (bits->failed || length > count - i || distance > i)
                goto done;
            end = i + length;
            /* Copy forwards because a reference can extend into its own output. */
            for (; i < end; ++i) {
                sg_webp_pixel pixel = pixels[i - distance];
                pixels[i] = pixel;
                if (cache)
                    sg_webp_vp8l_cache_insert(cache, cache_bits, pixel);
            }
        } else {
            sg_webp_pixel pixel = cache[symbol - SG_WEBP_VP8L_CACHE_START];
            pixels[i++] = pixel;
            sg_webp_vp8l_cache_insert(cache, cache_bits, pixel);
        }
    }
    ok = 1;

done:
    free(entropy);
    free(mapping);
    free(cache);
    sg_webp_vp8l_free_groups(groups, used_groups);
    if (!ok) {
        free(pixels);
        return NULL;
    }
    return pixels;
}

typedef enum { SG_WEBP_PREDICTOR, SG_WEBP_COLOR, SG_WEBP_SUBTRACT_GREEN, SG_WEBP_PALETTE, SG_WEBP_TRANSFORMS } sg_webp_transform_type;

typedef struct {
    sg_webp_transform_type type;
    int width;
    unsigned bits;
    unsigned colors;
    sg_webp_pixel *data;
} sg_webp_transform;

static sg_webp_pixel sg_webp_pixel_add(sg_webp_pixel a, sg_webp_pixel b) {
    sg_webp_pixel result = {(uint8_t)(a.r + b.r), (uint8_t)(a.g + b.g), (uint8_t)(a.b + b.b), (uint8_t)(a.a + b.a)};
    return result;
}

static sg_webp_pixel sg_webp_pixel_average(sg_webp_pixel a, sg_webp_pixel b) {
    sg_webp_pixel result = {(uint8_t)((a.r + b.r) / 2), (uint8_t)((a.g + b.g) / 2), (uint8_t)((a.b + b.b) / 2), (uint8_t)((a.a + b.a) / 2)};
    return result;
}

static int sg_webp_pixel_distance(sg_webp_pixel a, sg_webp_pixel b) {
    return abs(a.r - b.r) + abs(a.g - b.g) + abs(a.b - b.b) + abs(a.a - b.a);
}

static sg_webp_pixel sg_webp_predict(unsigned mode, sg_webp_pixel left, sg_webp_pixel top, sg_webp_pixel top_left, sg_webp_pixel top_right) {
    switch (mode) {
    case 1:
        return left;
    case 2:
        return top;
    case 3:
        return top_right;
    case 4:
        return top_left;
    case 5:
        return sg_webp_pixel_average(sg_webp_pixel_average(left, top_right), top);
    case 6:
        return sg_webp_pixel_average(left, top_left);
    case 7:
        return sg_webp_pixel_average(left, top);
    case 8:
        return sg_webp_pixel_average(top_left, top);
    case 9:
        return sg_webp_pixel_average(top, top_right);
    case 10:
        return sg_webp_pixel_average(sg_webp_pixel_average(left, top_left), sg_webp_pixel_average(top, top_right));
    case 11:
        return sg_webp_pixel_distance(top, top_left) < sg_webp_pixel_distance(left, top_left) ? left : top;
    case 12: {
        sg_webp_pixel result = {(uint8_t)sg_webp_clamp(left.r + top.r - top_left.r, 0, 255), (uint8_t)sg_webp_clamp(left.g + top.g - top_left.g, 0, 255),
                                (uint8_t)sg_webp_clamp(left.b + top.b - top_left.b, 0, 255), (uint8_t)sg_webp_clamp(left.a + top.a - top_left.a, 0, 255)};
        return result;
    }
    case 13: {
        sg_webp_pixel avg = sg_webp_pixel_average(left, top);
        sg_webp_pixel result = {
            (uint8_t)sg_webp_clamp(avg.r + (avg.r - top_left.r) / 2, 0, 255), (uint8_t)sg_webp_clamp(avg.g + (avg.g - top_left.g) / 2, 0, 255),
            (uint8_t)sg_webp_clamp(avg.b + (avg.b - top_left.b) / 2, 0, 255), (uint8_t)sg_webp_clamp(avg.a + (avg.a - top_left.a) / 2, 0, 255)};
        return result;
    }
    default: {
        const sg_webp_pixel black = {0, 0, 0, 255};
        return black;
    }
    }
}

static void sg_webp_inverse_prediction(sg_webp_pixel *image, int width, int height, const sg_webp_transform *transform) {
    const sg_webp_pixel black = {0, 0, 0, 255};
    const size_t blocks_per_row = (size_t)sg_webp_div_ceil(width, 1 << transform->bits);
    int x, y;
    image[0] = sg_webp_pixel_add(image[0], black);
    for (x = 1; x < width; ++x)
        image[x] = sg_webp_pixel_add(image[x], image[x - 1]);
    for (y = 1; y < height; ++y) {
        sg_webp_pixel *row = image + (size_t)y * (size_t)width;
        const sg_webp_pixel *top = row - width;
        const sg_webp_pixel *modes = transform->data + ((unsigned)y >> transform->bits) * blocks_per_row;
        row[0] = sg_webp_pixel_add(row[0], top[0]);
        for (x = 1; x < width; ++x) {
            /* At the right edge, top[x + 1] is the first pixel of this row. */
            unsigned mode = modes[(unsigned)x >> transform->bits].g;
            sg_webp_pixel prediction = sg_webp_predict(mode, row[x - 1], top[x], top[x - 1], top[x + 1]);
            row[x] = sg_webp_pixel_add(row[x], prediction);
        }
    }
}

static int sg_webp_color_delta(uint8_t multiplier, uint8_t channel) {
    int a = multiplier < 128 ? multiplier : (int)multiplier - 256;
    int b = channel < 128 ? channel : (int)channel - 256;
    return sg_webp_floor_shift(a * b, 5);
}

static void sg_webp_inverse_color(sg_webp_pixel *image, int width, int height, const sg_webp_transform *transform) {
    const size_t blocks_per_row = (size_t)sg_webp_div_ceil(width, 1 << transform->bits);
    int x, y;
    for (y = 0; y < height; ++y) {
        sg_webp_pixel *row = image + (size_t)y * (size_t)width;
        const sg_webp_pixel *multipliers = transform->data + ((unsigned)y >> transform->bits) * blocks_per_row;
        for (x = 0; x < width; ++x) {
            sg_webp_pixel color = multipliers[(unsigned)x >> transform->bits];
            row[x].r = (uint8_t)(row[x].r + sg_webp_color_delta(color.b, row[x].g));
            row[x].b = (uint8_t)(row[x].b + sg_webp_color_delta(color.g, row[x].g) + sg_webp_color_delta(color.r, row[x].r));
        }
    }
}

static void sg_webp_inverse_palette(sg_webp_pixel *image, int packed_width, int height, const sg_webp_transform *transform) {
    const sg_webp_pixel transparent = {0, 0, 0, 0};
    const unsigned pixels_per_byte = 1u << transform->bits;
    const unsigned bits_per_index = 8u / pixels_per_byte;
    const unsigned mask = (1u << bits_per_index) - 1;
    int x, y;
    /* Expanding backwards keeps the yet-unread packed pixels intact. */
    for (y = height - 1; y >= 0; --y) {
        sg_webp_pixel *row = image + (size_t)y * (size_t)transform->width;
        const sg_webp_pixel *packed = image + (size_t)y * (size_t)packed_width;
        for (x = transform->width - 1; x >= 0; --x) {
            unsigned value = packed[(unsigned)x >> transform->bits].g;
            unsigned index = (value >> (((unsigned)x & (pixels_per_byte - 1)) * bits_per_index)) & mask;
            row[x] = index < transform->colors ? transform->data[index] : transparent;
        }
    }
}

static sg_webp_pixel *sg_webp_decode_vp8l(const uint8_t *data, size_t size, int width, int height) {
    sg_webp_bits bits = {data, size, 0, 0, 0};
    sg_webp_transform transforms[SG_WEBP_TRANSFORMS];
    sg_webp_pixel *image = NULL;
    unsigned seen = 0;
    int count = 0, coded_width = width, i;

    while (sg_webp_bits_read(&bits, 1)) {
        sg_webp_transform_type type = (sg_webp_transform_type)sg_webp_bits_read(&bits, 2);
        sg_webp_transform *transform;
        if (bits.failed || (seen & (1u << type)))
            goto done;
        seen |= 1u << type;
        transform = &transforms[count++];
        transform->type = type;
        transform->width = coded_width;
        transform->data = NULL;
        if (type == SG_WEBP_PALETTE) {
            unsigned colors = sg_webp_bits_read(&bits, 8) + 1;
            transform->colors = colors;
            transform->bits = colors <= 2 ? 3 : (colors <= 4 ? 2 : (colors <= 16 ? 1 : 0));
            transform->data = sg_webp_vp8l_pixels(&bits, (int)colors, 1, (int)colors, 0);
            if (!transform->data)
                goto done;
            for (i = 1; i < (int)colors; ++i)
                transform->data[i] = sg_webp_pixel_add(transform->data[i], transform->data[i - 1]);
            coded_width = sg_webp_div_ceil(coded_width, 1 << transform->bits);
        } else if (type != SG_WEBP_SUBTRACT_GREEN) {
            int map_width, map_height;
            transform->bits = sg_webp_bits_read(&bits, 3) + 2;
            map_width = sg_webp_div_ceil(coded_width, 1 << transform->bits);
            map_height = sg_webp_div_ceil(height, 1 << transform->bits);
            transform->data = sg_webp_vp8l_pixels(&bits, map_width, map_height, map_width, 0);
            if (!transform->data)
                goto done;
            if (type == SG_WEBP_PREDICTOR) {
                for (i = 0; i < map_width * map_height; ++i) {
                    if (transform->data[i].g > 13)
                        goto done;
                }
            }
        }
    }
    if (bits.failed)
        goto done;
    image = sg_webp_vp8l_pixels(&bits, coded_width, height, width, 1);
    if (!image)
        goto done;
    for (i = count - 1; i >= 0; --i) {
        const sg_webp_transform *transform = &transforms[i];
        switch (transform->type) {
        case SG_WEBP_PREDICTOR:
            sg_webp_inverse_prediction(image, coded_width, height, transform);
            break;
        case SG_WEBP_COLOR:
            sg_webp_inverse_color(image, coded_width, height, transform);
            break;
        case SG_WEBP_SUBTRACT_GREEN: {
            size_t j, pixels = (size_t)coded_width * (size_t)height;
            for (j = 0; j < pixels; ++j) {
                image[j].r = (uint8_t)(image[j].r + image[j].g);
                image[j].b = (uint8_t)(image[j].b + image[j].g);
            }
            break;
        }
        case SG_WEBP_PALETTE:
            sg_webp_inverse_palette(image, coded_width, height, transform);
            coded_width = transform->width;
            break;
        default:
            break;
        }
    }

done:
    for (i = 0; i < count; ++i)
        free(transforms[i].data);
    return image;
}

/* VP8 decoder */

/* Scalar VP8 decoding follows tiny-webp's macroblock pipeline. */
#define SG_WEBP_COUNT_OF(array) (sizeof(array) / sizeof((array)[0]))

typedef struct {
    const uint8_t *next;
    size_t remaining;
    unsigned range, value;
    int bits, err;
} sg_webp_vp8_bool;

static void sg_webp_vp8_bool_init(sg_webp_vp8_bool *dec, const uint8_t *next, size_t size) {
    dec->next = next;
    dec->remaining = size;
    dec->range = 255;
    dec->value = 0;
    dec->bits = -8;
    dec->err = 0;
}

static inline int sg_webp_vp8_read_arith_bit(sg_webp_vp8_bool *dec, int probability) {
    unsigned split;
    if (dec->err)
        return 0;
    while (dec->range < 128) {
        dec->range <<= 1;
        dec->value <<= 1;
        --dec->bits;
    }
    if (dec->bits < 0) {
        if (!dec->remaining) {
            dec->err = 1;
            return 0;
        }
        dec->value |= (unsigned)*dec->next++ << -dec->bits;
        --dec->remaining;
        dec->bits += 8;
    }

    split = 1 + (((dec->range - 1) * (unsigned)probability) >> 8);
    if (dec->value < (split << 8)) {
        dec->range = split;
        return 0;
    }
    dec->range -= split;
    dec->value -= split << 8;
    return 1;
}

static int sg_webp_vp8_signed16(int value) {
    unsigned low = (unsigned)value & 0xffffu;
    return low < 0x8000u ? (int)low : (int)low - 0x10000;
}

typedef enum {
    SG_WEBP_VP8_DCT_VAL_0,
    SG_WEBP_VP8_DCT_VAL_1,
    SG_WEBP_VP8_DCT_VAL_2,
    SG_WEBP_VP8_DCT_VAL_3,
    SG_WEBP_VP8_DCT_VAL_4,
    SG_WEBP_VP8_DCT_RANGE_0,
    SG_WEBP_VP8_DCT_RANGE_1,
    SG_WEBP_VP8_DCT_RANGE_2,
    SG_WEBP_VP8_DCT_RANGE_3,
    SG_WEBP_VP8_DCT_RANGE_4,
    SG_WEBP_VP8_DCT_RANGE_5,
    SG_WEBP_VP8_DCT_EOB,
    SG_WEBP_VP8_NUM_DCT_TOKENS
} sg_webp_vp8_dct_token;

static const int sg_webp_vp8_dct_token_tree[] = {
    -SG_WEBP_VP8_DCT_EOB,
    2,
    -SG_WEBP_VP8_DCT_VAL_0,
    4,
    -SG_WEBP_VP8_DCT_VAL_1,
    6,
    8,
    12,
    -SG_WEBP_VP8_DCT_VAL_2,
    10,
    -SG_WEBP_VP8_DCT_VAL_3,
    -SG_WEBP_VP8_DCT_VAL_4,
    14,
    16,
    -SG_WEBP_VP8_DCT_RANGE_0,
    -SG_WEBP_VP8_DCT_RANGE_1,
    18,
    20,
    -SG_WEBP_VP8_DCT_RANGE_2,
    -SG_WEBP_VP8_DCT_RANGE_3,
    -SG_WEBP_VP8_DCT_RANGE_4,
    -SG_WEBP_VP8_DCT_RANGE_5,
};
static const int sg_webp_vp8_dct_range_probs[][12] = {
    // index with enum_val - SG_WEBP_VP8_DCT_RANGE_0
    {159, 0},
    {165, 145, 0},
    {173, 148, 140, 0},
    {176, 155, 140, 135, 0},
    {180, 157, 141, 134, 130, 0},
    {254, 254, 243, 230, 196, 177, 153, 140, 133, 130, 129, 0},
};
static const int sg_webp_vp8_dct_range_base[] = {5, 7, 11, 19, 35, 67};

typedef enum {
    SG_WEBP_VP8_DCT_TYPE_Y_WITHOUT_DC,
    SG_WEBP_VP8_DCT_TYPE_Y2,
    SG_WEBP_VP8_DCT_TYPE_UV,
    SG_WEBP_VP8_DCT_TYPE_Y_WITH_DC,
    SG_WEBP_VP8_NUM_DCT_TYPES
} sg_webp_vp8_dct_type;

typedef enum {
    SG_WEBP_VP8_DCT_PLANE_Y,
    SG_WEBP_VP8_DCT_PLANE_Y2,
    SG_WEBP_VP8_DCT_PLANE_U,
    SG_WEBP_VP8_DCT_PLANE_V,
    SG_WEBP_VP8_NUM_DCT_PLANES
} sg_webp_vp8_dct_plane;

typedef enum { SG_WEBP_VP8_DC, SG_WEBP_VP8_AC, SG_WEBP_VP8_NUM_DCT_COEFF_TYPES } sg_webp_vp8_dct_coeff_type;

#define SG_WEBP_VP8_COEFF_BAND_MAX 7
static const int sg_webp_vp8_coeff_bands[16] = {
    0, 1, 2, 3, 6, 4, 5, 6, 6, 6, 6, 6, 6, 6, 6, 7,
};

#define SG_WEBP_VP8_NUM_DCT_CTXS 3
typedef int sg_webp_vp8_coeff_prob_type[SG_WEBP_VP8_NUM_DCT_TYPES][SG_WEBP_VP8_COEFF_BAND_MAX + 1][SG_WEBP_VP8_NUM_DCT_CTXS][SG_WEBP_VP8_NUM_DCT_TOKENS - 1];

static const sg_webp_vp8_coeff_prob_type sg_webp_vp8_coeff_update_probs = {{{
                                                                                {255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255},
                                                                                {255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255},
                                                                                {255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255},
                                                                            },
                                                                            {
                                                                                {176, 246, 255, 255, 255, 255, 255, 255, 255, 255, 255},
                                                                                {223, 241, 252, 255, 255, 255, 255, 255, 255, 255, 255},
                                                                                {249, 253, 253, 255, 255, 255, 255, 255, 255, 255, 255},
                                                                            },
                                                                            {
                                                                                {255, 244, 252, 255, 255, 255, 255, 255, 255, 255, 255},
                                                                                {234, 254, 254, 255, 255, 255, 255, 255, 255, 255, 255},
                                                                                {253, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255},
                                                                            },
                                                                            {
                                                                                {255, 246, 254, 255, 255, 255, 255, 255, 255, 255, 255},
                                                                                {239, 253, 254, 255, 255, 255, 255, 255, 255, 255, 255},
                                                                                {254, 255, 254, 255, 255, 255, 255, 255, 255, 255, 255},
                                                                            },
                                                                            {
                                                                                {255, 248, 254, 255, 255, 255, 255, 255, 255, 255, 255},
                                                                                {251, 255, 254, 255, 255, 255, 255, 255, 255, 255, 255},
                                                                                {255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255},
                                                                            },
                                                                            {
                                                                                {255, 253, 254, 255, 255, 255, 255, 255, 255, 255, 255},
                                                                                {251, 254, 254, 255, 255, 255, 255, 255, 255, 255, 255},
                                                                                {254, 255, 254, 255, 255, 255, 255, 255, 255, 255, 255},
                                                                            },
                                                                            {
                                                                                {255, 254, 253, 255, 254, 255, 255, 255, 255, 255, 255},
                                                                                {250, 255, 254, 255, 254, 255, 255, 255, 255, 255, 255},
                                                                                {254, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255},
                                                                            },
                                                                            {
                                                                                {255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255},
                                                                                {255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255},
                                                                                {255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255},
                                                                            }},
                                                                           {{
                                                                                {217, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255},
                                                                                {225, 252, 241, 253, 255, 255, 254, 255, 255, 255, 255},
                                                                                {234, 250, 241, 250, 253, 255, 253, 254, 255, 255, 255},
                                                                            },
                                                                            {
                                                                                {255, 254, 255, 255, 255, 255, 255, 255, 255, 255, 255},
                                                                                {223, 254, 254, 255, 255, 255, 255, 255, 255, 255, 255},
                                                                                {238, 253, 254, 254, 255, 255, 255, 255, 255, 255, 255},
                                                                            },
                                                                            {
                                                                                {255, 248, 254, 255, 255, 255, 255, 255, 255, 255, 255},
                                                                                {249, 254, 255, 255, 255, 255, 255, 255, 255, 255, 255},
                                                                                {255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255},
                                                                            },
                                                                            {
                                                                                {255, 253, 255, 255, 255, 255, 255, 255, 255, 255, 255},
                                                                                {247, 254, 255, 255, 255, 255, 255, 255, 255, 255, 255},
                                                                                {255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255},
                                                                            },
                                                                            {
                                                                                {255, 253, 254, 255, 255, 255, 255, 255, 255, 255, 255},
                                                                                {252, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255},
                                                                                {255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255},
                                                                            },
                                                                            {
                                                                                {255, 254, 254, 255, 255, 255, 255, 255, 255, 255, 255},
                                                                                {253, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255},
                                                                                {255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255},
                                                                            },
                                                                            {
                                                                                {255, 254, 253, 255, 255, 255, 255, 255, 255, 255, 255},
                                                                                {250, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255},
                                                                                {254, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255},
                                                                            },
                                                                            {
                                                                                {255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255},
                                                                                {255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255},
                                                                                {255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255},
                                                                            }},
                                                                           {{
                                                                                {186, 251, 250, 255, 255, 255, 255, 255, 255, 255, 255},
                                                                                {234, 251, 244, 254, 255, 255, 255, 255, 255, 255, 255},
                                                                                {251, 251, 243, 253, 254, 255, 254, 255, 255, 255, 255},
                                                                            },
                                                                            {
                                                                                {255, 253, 254, 255, 255, 255, 255, 255, 255, 255, 255},
                                                                                {236, 253, 254, 255, 255, 255, 255, 255, 255, 255, 255},
                                                                                {251, 253, 253, 254, 254, 255, 255, 255, 255, 255, 255},
                                                                            },
                                                                            {
                                                                                {255, 254, 254, 255, 255, 255, 255, 255, 255, 255, 255},
                                                                                {254, 254, 254, 255, 255, 255, 255, 255, 255, 255, 255},
                                                                                {255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255},
                                                                            },
                                                                            {
                                                                                {255, 254, 255, 255, 255, 255, 255, 255, 255, 255, 255},
                                                                                {254, 254, 255, 255, 255, 255, 255, 255, 255, 255, 255},
                                                                                {254, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255},
                                                                            },
                                                                            {
                                                                                {255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255},
                                                                                {254, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255},
                                                                                {255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255},
                                                                            },
                                                                            {
                                                                                {255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255},
                                                                                {255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255},
                                                                                {255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255},
                                                                            },
                                                                            {
                                                                                {255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255},
                                                                                {255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255},
                                                                                {255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255},
                                                                            },
                                                                            {
                                                                                {255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255},
                                                                                {255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255},
                                                                                {255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255},
                                                                            }},
                                                                           {{
                                                                                {248, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255},
                                                                                {250, 254, 252, 254, 255, 255, 255, 255, 255, 255, 255},
                                                                                {248, 254, 249, 253, 255, 255, 255, 255, 255, 255, 255},
                                                                            },
                                                                            {
                                                                                {255, 253, 253, 255, 255, 255, 255, 255, 255, 255, 255},
                                                                                {246, 253, 253, 255, 255, 255, 255, 255, 255, 255, 255},
                                                                                {252, 254, 251, 254, 254, 255, 255, 255, 255, 255, 255},
                                                                            },
                                                                            {
                                                                                {255, 254, 252, 255, 255, 255, 255, 255, 255, 255, 255},
                                                                                {248, 254, 253, 255, 255, 255, 255, 255, 255, 255, 255},
                                                                                {253, 255, 254, 254, 255, 255, 255, 255, 255, 255, 255},
                                                                            },
                                                                            {
                                                                                {255, 251, 254, 255, 255, 255, 255, 255, 255, 255, 255},
                                                                                {245, 251, 254, 255, 255, 255, 255, 255, 255, 255, 255},
                                                                                {253, 253, 254, 255, 255, 255, 255, 255, 255, 255, 255},
                                                                            },
                                                                            {
                                                                                {255, 251, 253, 255, 255, 255, 255, 255, 255, 255, 255},
                                                                                {252, 253, 254, 255, 255, 255, 255, 255, 255, 255, 255},
                                                                                {255, 254, 255, 255, 255, 255, 255, 255, 255, 255, 255},
                                                                            },
                                                                            {
                                                                                {255, 252, 255, 255, 255, 255, 255, 255, 255, 255, 255},
                                                                                {249, 255, 254, 255, 255, 255, 255, 255, 255, 255, 255},
                                                                                {255, 255, 254, 255, 255, 255, 255, 255, 255, 255, 255},
                                                                            },
                                                                            {
                                                                                {255, 255, 253, 255, 255, 255, 255, 255, 255, 255, 255},
                                                                                {250, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255},
                                                                                {255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255},
                                                                            },
                                                                            {
                                                                                {255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255},
                                                                                {254, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255},
                                                                                {255, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255},
                                                                            }}};

static const sg_webp_vp8_coeff_prob_type sg_webp_vp8_default_coeff_probs = {
    {{
         {128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128},
         {128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128},
         {128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128},
     },
     {
         {253, 136, 254, 255, 228, 219, 128, 128, 128, 128, 128},
         {189, 129, 242, 255, 227, 213, 255, 219, 128, 128, 128},
         {106, 126, 227, 252, 214, 209, 255, 255, 128, 128, 128},
     },
     {
         {1, 98, 248, 255, 236, 226, 255, 255, 128, 128, 128},
         {181, 133, 238, 254, 221, 234, 255, 154, 128, 128, 128},
         {78, 134, 202, 247, 198, 180, 255, 219, 128, 128, 128},
     },
     {
         {1, 185, 249, 255, 243, 255, 128, 128, 128, 128, 128},
         {184, 150, 247, 255, 236, 224, 128, 128, 128, 128, 128},
         {77, 110, 216, 255, 236, 230, 128, 128, 128, 128, 128},
     },
     {
         {1, 101, 251, 255, 241, 255, 128, 128, 128, 128, 128},
         {170, 139, 241, 252, 236, 209, 255, 255, 128, 128, 128},
         {37, 116, 196, 243, 228, 255, 255, 255, 128, 128, 128},
     },
     {
         {1, 204, 254, 255, 245, 255, 128, 128, 128, 128, 128},
         {207, 160, 250, 255, 238, 128, 128, 128, 128, 128, 128},
         {102, 103, 231, 255, 211, 171, 128, 128, 128, 128, 128},
     },
     {
         {1, 152, 252, 255, 240, 255, 128, 128, 128, 128, 128},
         {177, 135, 243, 255, 234, 225, 128, 128, 128, 128, 128},
         {80, 129, 211, 255, 194, 224, 128, 128, 128, 128, 128},
     },
     {
         {1, 1, 255, 128, 128, 128, 128, 128, 128, 128, 128},
         {246, 1, 255, 128, 128, 128, 128, 128, 128, 128, 128},
         {255, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128},
     }},
    {{
         {198, 35, 237, 223, 193, 187, 162, 160, 145, 155, 62},
         {131, 45, 198, 221, 172, 176, 220, 157, 252, 221, 1},
         {68, 47, 146, 208, 149, 167, 221, 162, 255, 223, 128},
     },
     {
         {1, 149, 241, 255, 221, 224, 255, 255, 128, 128, 128},
         {184, 141, 234, 253, 222, 220, 255, 199, 128, 128, 128},
         {81, 99, 181, 242, 176, 190, 249, 202, 255, 255, 128},
     },
     {
         {1, 129, 232, 253, 214, 197, 242, 196, 255, 255, 128},
         {99, 121, 210, 250, 201, 198, 255, 202, 128, 128, 128},
         {23, 91, 163, 242, 170, 187, 247, 210, 255, 255, 128},
     },
     {
         {1, 200, 246, 255, 234, 255, 128, 128, 128, 128, 128},
         {109, 178, 241, 255, 231, 245, 255, 255, 128, 128, 128},
         {44, 130, 201, 253, 205, 192, 255, 255, 128, 128, 128},
     },
     {
         {1, 132, 239, 251, 219, 209, 255, 165, 128, 128, 128},
         {94, 136, 225, 251, 218, 190, 255, 255, 128, 128, 128},
         {22, 100, 174, 245, 186, 161, 255, 199, 128, 128, 128},
     },
     {
         {1, 182, 249, 255, 232, 235, 128, 128, 128, 128, 128},
         {124, 143, 241, 255, 227, 234, 128, 128, 128, 128, 128},
         {35, 77, 181, 251, 193, 211, 255, 205, 128, 128, 128},
     },
     {
         {1, 157, 247, 255, 236, 231, 255, 255, 128, 128, 128},
         {121, 141, 235, 255, 225, 227, 255, 255, 128, 128, 128},
         {45, 99, 188, 251, 195, 217, 255, 224, 128, 128, 128},
     },
     {
         {1, 1, 251, 255, 213, 255, 128, 128, 128, 128, 128},
         {203, 1, 248, 255, 255, 128, 128, 128, 128, 128, 128},
         {137, 1, 177, 255, 224, 255, 128, 128, 128, 128, 128},
     }},
    {{
         {253, 9, 248, 251, 207, 208, 255, 192, 128, 128, 128},
         {175, 13, 224, 243, 193, 185, 249, 198, 255, 255, 128},
         {73, 17, 171, 221, 161, 179, 236, 167, 255, 234, 128},
     },
     {
         {1, 95, 247, 253, 212, 183, 255, 255, 128, 128, 128},
         {239, 90, 244, 250, 211, 209, 255, 255, 128, 128, 128},
         {155, 77, 195, 248, 188, 195, 255, 255, 128, 128, 128},
     },
     {
         {1, 24, 239, 251, 218, 219, 255, 205, 128, 128, 128},
         {201, 51, 219, 255, 196, 186, 128, 128, 128, 128, 128},
         {69, 46, 190, 239, 201, 218, 255, 228, 128, 128, 128},
     },
     {
         {1, 191, 251, 255, 255, 128, 128, 128, 128, 128, 128},
         {223, 165, 249, 255, 213, 255, 128, 128, 128, 128, 128},
         {141, 124, 248, 255, 255, 128, 128, 128, 128, 128, 128},
     },
     {
         {1, 16, 248, 255, 255, 128, 128, 128, 128, 128, 128},
         {190, 36, 230, 255, 236, 255, 128, 128, 128, 128, 128},
         {149, 1, 255, 128, 128, 128, 128, 128, 128, 128, 128},
     },
     {
         {1, 226, 255, 128, 128, 128, 128, 128, 128, 128, 128},
         {247, 192, 255, 128, 128, 128, 128, 128, 128, 128, 128},
         {240, 128, 255, 128, 128, 128, 128, 128, 128, 128, 128},
     },
     {
         {1, 134, 252, 255, 255, 128, 128, 128, 128, 128, 128},
         {213, 62, 250, 255, 255, 128, 128, 128, 128, 128, 128},
         {55, 93, 255, 128, 128, 128, 128, 128, 128, 128, 128},
     },
     {
         {128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128},
         {128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128},
         {128, 128, 128, 128, 128, 128, 128, 128, 128, 128, 128},
     }},
    {
        {
            {202, 24, 213, 235, 186, 191, 220, 160, 240, 175, 255},
            {126, 38, 182, 232, 169, 184, 228, 174, 255, 187, 128},
            {61, 46, 138, 219, 151, 178, 240, 170, 255, 216, 128},
        },
        {
            {1, 112, 230, 250, 199, 191, 247, 159, 255, 255, 128},
            {166, 109, 228, 252, 211, 215, 255, 174, 128, 128, 128},
            {39, 77, 162, 232, 172, 180, 245, 178, 255, 255, 128},
        },
        {
            {1, 52, 220, 246, 198, 199, 249, 220, 255, 255, 128},
            {124, 74, 191, 243, 183, 193, 250, 221, 255, 255, 128},
            {24, 71, 130, 219, 154, 170, 243, 182, 255, 255, 128},
        },
        {
            {1, 182, 225, 249, 219, 240, 255, 224, 128, 128, 128},
            {149, 150, 226, 252, 216, 205, 255, 171, 128, 128, 128},
            {28, 108, 170, 242, 183, 194, 254, 223, 255, 255, 128},
        },
        {
            {1, 81, 230, 252, 204, 203, 255, 192, 128, 128, 128},
            {123, 102, 209, 247, 188, 196, 255, 233, 128, 128, 128},
            {20, 95, 153, 243, 164, 173, 255, 203, 128, 128, 128},
        },
        {
            {1, 222, 248, 255, 216, 213, 128, 128, 128, 128, 128},
            {168, 175, 246, 252, 235, 205, 255, 255, 128, 128, 128},
            {47, 116, 215, 255, 211, 212, 255, 255, 128, 128, 128},
        },
        {
            {1, 121, 236, 253, 212, 214, 255, 255, 128, 128, 128},
            {141, 84, 213, 252, 201, 202, 255, 219, 128, 128, 128},
            {42, 80, 160, 240, 162, 185, 255, 205, 128, 128, 128},
        },
        {
            {1, 1, 255, 128, 128, 128, 128, 128, 128, 128, 128},
            {244, 1, 255, 128, 128, 128, 128, 128, 128, 128, 128},
            {238, 1, 255, 128, 128, 128, 128, 128, 128, 128, 128},
        },
    },
};

typedef enum {
    SG_WEBP_VP8_MB_MODE_DC_PRED,
    SG_WEBP_VP8_MB_MODE_V_PRED,
    SG_WEBP_VP8_MB_MODE_H_PRED,
    SG_WEBP_VP8_MB_MODE_TM_PRED,
    SG_WEBP_VP8_MB_MODE_B_PRED,

    SG_WEBP_VP8_NUM_UV_MB_MODES = SG_WEBP_VP8_MB_MODE_B_PRED,
    SG_WEBP_VP8_NUM_Y_MB_MODES
} sg_webp_vp8_mb_mode;

static const int sg_webp_vp8_mb_y_mode_tree[] = {
    -SG_WEBP_VP8_MB_MODE_B_PRED, 2, 4, 6, -SG_WEBP_VP8_MB_MODE_DC_PRED, -SG_WEBP_VP8_MB_MODE_V_PRED, -SG_WEBP_VP8_MB_MODE_H_PRED, -SG_WEBP_VP8_MB_MODE_TM_PRED,
};
static const int sg_webp_vp8_mb_y_mode_tree_probs[] = {145, 156, 163, 128};
static const int sg_webp_vp8_mb_uv_mode_tree[] = {
    -SG_WEBP_VP8_MB_MODE_DC_PRED, 2, -SG_WEBP_VP8_MB_MODE_V_PRED, 4, -SG_WEBP_VP8_MB_MODE_H_PRED, -SG_WEBP_VP8_MB_MODE_TM_PRED,
};
static const int sg_webp_vp8_mb_uv_mode_tree_probs[] = {142, 114, 183};

typedef enum {
    SG_WEBP_VP8_SB_MODE_DC_PRED,
    SG_WEBP_VP8_SB_MODE_TM_PRED,

    SG_WEBP_VP8_SB_MODE_VE_PRED,
    SG_WEBP_VP8_SB_MODE_HE_PRED,

    SG_WEBP_VP8_SB_MODE_LD_PRED,
    SG_WEBP_VP8_SB_MODE_RD_PRED,

    SG_WEBP_VP8_SB_MODE_VR_PRED,
    SG_WEBP_VP8_SB_MODE_VL_PRED,
    SG_WEBP_VP8_SB_MODE_HD_PRED,
    SG_WEBP_VP8_SB_MODE_HU_PRED,

    SG_WEBP_VP8_NUM_SUBBLOCK_MODES
} sg_webp_vp8_sb_mode;

static const int sg_webp_vp8_sb_mode_tree[] = {
    -SG_WEBP_VP8_SB_MODE_DC_PRED,
    2,
    -SG_WEBP_VP8_SB_MODE_TM_PRED,
    4,
    -SG_WEBP_VP8_SB_MODE_VE_PRED,
    6,
    8,
    12,
    -SG_WEBP_VP8_SB_MODE_HE_PRED,
    10,
    -SG_WEBP_VP8_SB_MODE_RD_PRED,
    -SG_WEBP_VP8_SB_MODE_VR_PRED,
    -SG_WEBP_VP8_SB_MODE_LD_PRED,
    14,
    -SG_WEBP_VP8_SB_MODE_VL_PRED,
    16,
    -SG_WEBP_VP8_SB_MODE_HD_PRED,
    -SG_WEBP_VP8_SB_MODE_HU_PRED,
};
static const int sg_webp_vp8_sb_mode_tree_probs[SG_WEBP_VP8_NUM_SUBBLOCK_MODES][SG_WEBP_VP8_NUM_SUBBLOCK_MODES][SG_WEBP_VP8_NUM_SUBBLOCK_MODES - 1] = {
    {
        {231, 120, 48, 89, 115, 113, 120, 152, 112},
        {152, 179, 64, 126, 170, 118, 46, 70, 95},
        {175, 69, 143, 80, 85, 82, 72, 155, 103},
        {56, 58, 10, 171, 218, 189, 17, 13, 152},
        {144, 71, 10, 38, 171, 213, 144, 34, 26},
        {114, 26, 17, 163, 44, 195, 21, 10, 173},
        {121, 24, 80, 195, 26, 62, 44, 64, 85},
        {170, 46, 55, 19, 136, 160, 33, 206, 71},
        {63, 20, 8, 114, 114, 208, 12, 9, 226},
        {81, 40, 11, 96, 182, 84, 29, 16, 36},
    },
    {
        {134, 183, 89, 137, 98, 101, 106, 165, 148},
        {72, 187, 100, 130, 157, 111, 32, 75, 80},
        {66, 102, 167, 99, 74, 62, 40, 234, 128},
        {41, 53, 9, 178, 241, 141, 26, 8, 107},
        {104, 79, 12, 27, 217, 255, 87, 17, 7},
        {74, 43, 26, 146, 73, 166, 49, 23, 157},
        {65, 38, 105, 160, 51, 52, 31, 115, 128},
        {87, 68, 71, 44, 114, 51, 15, 186, 23},
        {47, 41, 14, 110, 182, 183, 21, 17, 194},
        {66, 45, 25, 102, 197, 189, 23, 18, 22},
    },
    {
        {88, 88, 147, 150, 42, 46, 45, 196, 205},
        {43, 97, 183, 117, 85, 38, 35, 179, 61},
        {39, 53, 200, 87, 26, 21, 43, 232, 171},
        {56, 34, 51, 104, 114, 102, 29, 93, 77},
        {107, 54, 32, 26, 51, 1, 81, 43, 31},
        {39, 28, 85, 171, 58, 165, 90, 98, 64},
        {34, 22, 116, 206, 23, 34, 43, 166, 73},
        {68, 25, 106, 22, 64, 171, 36, 225, 114},
        {34, 19, 21, 102, 132, 188, 16, 76, 124},
        {62, 18, 78, 95, 85, 57, 50, 48, 51},
    },
    {
        {193, 101, 35, 159, 215, 111, 89, 46, 111},
        {60, 148, 31, 172, 219, 228, 21, 18, 111},
        {112, 113, 77, 85, 179, 255, 38, 120, 114},
        {40, 42, 1, 196, 245, 209, 10, 25, 109},
        {100, 80, 8, 43, 154, 1, 51, 26, 71},
        {88, 43, 29, 140, 166, 213, 37, 43, 154},
        {61, 63, 30, 155, 67, 45, 68, 1, 209},
        {142, 78, 78, 16, 255, 128, 34, 197, 171},
        {41, 40, 5, 102, 211, 183, 4, 1, 221},
        {51, 50, 17, 168, 209, 192, 23, 25, 82},
    },
    {
        {125, 98, 42, 88, 104, 85, 117, 175, 82},
        {95, 84, 53, 89, 128, 100, 113, 101, 45},
        {75, 79, 123, 47, 51, 128, 81, 171, 1},
        {57, 17, 5, 71, 102, 57, 53, 41, 49},
        {115, 21, 2, 10, 102, 255, 166, 23, 6},
        {38, 33, 13, 121, 57, 73, 26, 1, 85},
        {41, 10, 67, 138, 77, 110, 90, 47, 114},
        {101, 29, 16, 10, 85, 128, 101, 196, 26},
        {57, 18, 10, 102, 102, 213, 34, 20, 43},
        {117, 20, 15, 36, 163, 128, 68, 1, 26},
    },
    {
        {138, 31, 36, 171, 27, 166, 38, 44, 229},
        {67, 87, 58, 169, 82, 115, 26, 59, 179},
        {63, 59, 90, 180, 59, 166, 93, 73, 154},
        {40, 40, 21, 116, 143, 209, 34, 39, 175},
        {57, 46, 22, 24, 128, 1, 54, 17, 37},
        {47, 15, 16, 183, 34, 223, 49, 45, 183},
        {46, 17, 33, 183, 6, 98, 15, 32, 183},
        {65, 32, 73, 115, 28, 128, 23, 128, 205},
        {40, 3, 9, 115, 51, 192, 18, 6, 223},
        {87, 37, 9, 115, 59, 77, 64, 21, 47},
    },
    {
        {104, 55, 44, 218, 9, 54, 53, 130, 226},
        {64, 90, 70, 205, 40, 41, 23, 26, 57},
        {54, 57, 112, 184, 5, 41, 38, 166, 213},
        {30, 34, 26, 133, 152, 116, 10, 32, 134},
        {75, 32, 12, 51, 192, 255, 160, 43, 51},
        {39, 19, 53, 221, 26, 114, 32, 73, 255},
        {31, 9, 65, 234, 2, 15, 1, 118, 73},
        {88, 31, 35, 67, 102, 85, 55, 186, 85},
        {56, 21, 23, 111, 59, 205, 45, 37, 192},
        {55, 38, 70, 124, 73, 102, 1, 34, 98},
    },
    {
        {102, 61, 71, 37, 34, 53, 31, 243, 192},
        {69, 60, 71, 38, 73, 119, 28, 222, 37},
        {68, 45, 128, 34, 1, 47, 11, 245, 171},
        {62, 17, 19, 70, 146, 85, 55, 62, 70},
        {75, 15, 9, 9, 64, 255, 184, 119, 16},
        {37, 43, 37, 154, 100, 163, 85, 160, 1},
        {63, 9, 92, 136, 28, 64, 32, 201, 85},
        {86, 6, 28, 5, 64, 255, 25, 248, 1},
        {56, 8, 17, 132, 137, 255, 55, 116, 128},
        {58, 15, 20, 82, 135, 57, 26, 121, 40},
    },
    {
        {164, 50, 31, 137, 154, 133, 25, 35, 218},
        {51, 103, 44, 131, 131, 123, 31, 6, 158},
        {86, 40, 64, 135, 148, 224, 45, 183, 128},
        {22, 26, 17, 131, 240, 154, 14, 1, 209},
        {83, 12, 13, 54, 192, 255, 68, 47, 28},
        {45, 16, 21, 91, 64, 222, 7, 1, 197},
        {56, 21, 39, 155, 60, 138, 23, 102, 213},
        {85, 26, 85, 85, 128, 128, 32, 146, 171},
        {18, 11, 7, 63, 144, 171, 4, 4, 246},
        {35, 27, 10, 146, 174, 171, 12, 26, 128},
    },
    {
        {190, 80, 35, 99, 180, 80, 126, 54, 45},
        {85, 126, 47, 87, 176, 51, 41, 20, 32},
        {101, 75, 128, 139, 118, 146, 116, 128, 85},
        {56, 41, 15, 176, 236, 85, 37, 9, 62},
        {146, 36, 19, 30, 171, 255, 97, 27, 20},
        {71, 30, 17, 119, 118, 255, 17, 18, 138},
        {101, 38, 60, 138, 55, 70, 43, 26, 142},
        {138, 45, 61, 62, 219, 1, 81, 188, 64},
        {32, 41, 20, 117, 151, 142, 20, 21, 163},
        {112, 19, 12, 61, 195, 128, 48, 4, 24},
    },
};

static const int sg_webp_vp8_segment_id_tree[] = {
    2, 4, -0, -1, -2, -3,
};

#define SG_WEBP_VP8_QUANT_TABLE_SIZE 128

static const int sg_webp_vp8_quant_tables[SG_WEBP_VP8_NUM_DCT_COEFF_TYPES][SG_WEBP_VP8_QUANT_TABLE_SIZE] = {
    {
        // dc
        4,   5,   6,   7,   8,   9,   10,  10,  11,  12,  13,  14,  15,  16,  17,  17,  18,  19,  20,  20,  21,  21,  22,  22,  23,  23,
        24,  25,  25,  26,  27,  28,  29,  30,  31,  32,  33,  34,  35,  36,  37,  37,  38,  39,  40,  41,  42,  43,  44,  45,  46,  46,
        47,  48,  49,  50,  51,  52,  53,  54,  55,  56,  57,  58,  59,  60,  61,  62,  63,  64,  65,  66,  67,  68,  69,  70,  71,  72,
        73,  74,  75,  76,  76,  77,  78,  79,  80,  81,  82,  83,  84,  85,  86,  87,  88,  89,  91,  93,  95,  96,  98,  100, 101, 102,
        104, 106, 108, 110, 112, 114, 116, 118, 122, 124, 126, 128, 130, 132, 134, 136, 138, 140, 143, 145, 148, 151, 154, 157,
    },
    {
        // ac
        4,   5,   6,   7,   8,   9,   10,  11,  12,  13,  14,  15,  16,  17,  18,  19,  20,  21,  22,  23,  24,  25,  26,  27,  28,  29,
        30,  31,  32,  33,  34,  35,  36,  37,  38,  39,  40,  41,  42,  43,  44,  45,  46,  47,  48,  49,  50,  51,  52,  53,  54,  55,
        56,  57,  58,  60,  62,  64,  66,  68,  70,  72,  74,  76,  78,  80,  82,  84,  86,  88,  90,  92,  94,  96,  98,  100, 102, 104,
        106, 108, 110, 112, 114, 116, 119, 122, 125, 128, 131, 134, 137, 140, 143, 146, 149, 152, 155, 158, 161, 164, 167, 170, 173, 177,
        181, 185, 189, 193, 197, 201, 205, 209, 213, 217, 221, 225, 229, 234, 239, 245, 249, 254, 259, 264, 269, 274, 279, 284,
    },
};

static const int sg_webp_vp8_zigzag[] = {
    0, 1, 4, 8, 5, 2, 3, 6, 9, 12, 13, 10, 7, 11, 14, 15,
};

#define SG_WEBP_VP8_MAX_SEGMENTS 4

typedef enum { SG_WEBP_VP8_SEGMENT_MODE_DELTA, SG_WEBP_VP8_SEGMENT_MODE_ABSOLUTE } sg_webp_vp8_segment_mode;

typedef struct {
    int quant_update;
    int lf_update;
} sg_webp_vp8_segment;

typedef struct {
    uint8_t skip;
    uint8_t segment_id;
    uint8_t y_mode;         // sg_webp_vp8_mb_mode
    uint8_t y_sb_modes[16]; // sg_webp_vp8_sb_mode
    uint8_t uv_mode;        // sg_webp_vp8_mb_mode
    uint8_t skip_sb_filtering;
    int x;
    int y;
} sg_webp_vp8_mb_info;

typedef enum { SG_WEBP_VP8_FILTER_NORMAL, SG_WEBP_VP8_FILTER_SIMPLE } sg_webp_vp8_filter_type;

typedef struct {
    int width, height;
    int luma_width, luma_height, luma_stride;
    int chroma_width, chroma_height, chroma_stride;
    int mbs_per_row, mbs_per_col;
    sg_webp_vp8_mb_info *mb_infos;
    sg_webp_vp8_filter_type loop_filter_type;
    int loop_filter_level, loop_filter_sharpness;
    int intra_filter_delta, subblock_filter_delta;
    int frame_quant_idx_base;
    int quant_idx_deltas[SG_WEBP_VP8_NUM_DCT_PLANES][SG_WEBP_VP8_NUM_DCT_COEFF_TYPES];
    int segmentation_enabled;
    int update_segment_map;
    sg_webp_vp8_segment_mode segment_mode;
    sg_webp_vp8_segment segments[SG_WEBP_VP8_MAX_SEGMENTS];
    int segment_id_tree_probs[3];
    int num_dct_partitions;
    sg_webp_vp8_bool dct_partitions[8];
    sg_webp_vp8_coeff_prob_type coeff_probs;
    uint8_t *plane_y, *plane_u, *plane_v;
} sg_webp_vp8_data;

static inline int sg_webp_vp8_read_arith_literal(sg_webp_vp8_bool *dec, int n) {
    int result = 0;
    for (int i = 0; i < n; ++i) {
        int bit = sg_webp_vp8_read_arith_bit(dec, 128);
        result <<= 1;
        result |= bit;
    }
    return result;
}

static inline int sg_webp_vp8_read_arith_signed_literal(sg_webp_vp8_bool *dec, int n) {
    int lit = sg_webp_vp8_read_arith_literal(dec, n);
    int sign = sg_webp_vp8_read_arith_literal(dec, 1);
    return sign ? -lit : lit;
}

static inline int sg_webp_vp8_read_arith_flagged_signed_literal(sg_webp_vp8_bool *dec, int n, int value_if_flag_is_zero) {
    int flag = sg_webp_vp8_read_arith_literal(dec, 1);
    if (flag)
        return sg_webp_vp8_read_arith_signed_literal(dec, n);
    else
        return value_if_flag_is_zero;
}

static inline int sg_webp_vp8_read_arith_tree(sg_webp_vp8_bool *dec, const int *tree, const int *prob, int init) {
    int i = init;
    do {
        int p = prob[i >> 1];
        int b = sg_webp_vp8_read_arith_bit(dec, p);
        i = tree[i + b];
    } while (i > 0);
    return -i;
}

static inline int sg_webp_vp8_get_quant(sg_webp_vp8_dct_coeff_type type, int idx) {
    if (idx < 0)
        idx = 0;
    else if (idx >= SG_WEBP_VP8_QUANT_TABLE_SIZE)
        idx = SG_WEBP_VP8_QUANT_TABLE_SIZE - 1;
    return sg_webp_vp8_quant_tables[type][idx];
}

static int sg_webp_vp8_read_residual_block(sg_webp_vp8_bool *dec, sg_webp_vp8_dct_type dct_type, int *coeffs, sg_webp_vp8_coeff_prob_type coeff_probs,
                                           uint8_t *nz_left, uint8_t *nz_above, int dc_quant, int ac_quant) {
    memset(coeffs, 0, sizeof(*coeffs) * 16);

    int all_zero = 1;

    int ctx = 0;
    if (*nz_left)
        ++ctx;
    if (*nz_above)
        ++ctx;
    *nz_left = 0;
    *nz_above = 0;

    for (int i = (dct_type == SG_WEBP_VP8_DCT_TYPE_Y_WITHOUT_DC); i < 16; ++i) {
        int *prob = coeff_probs[dct_type][sg_webp_vp8_coeff_bands[i]][ctx];

        if (sg_webp_vp8_read_arith_bit(dec, prob[0]) == 0)
            break; // eob

        /* A zero coefficient skips the end-of-block branch at the next position. */
        while (sg_webp_vp8_read_arith_bit(dec, prob[1]) == 0) {
            ctx = 0;
            ++i;
            if (i == 16)
                return all_zero;
            prob = coeff_probs[dct_type][sg_webp_vp8_coeff_bands[i]][ctx];
        }

        int coeff = sg_webp_vp8_read_arith_tree(dec, sg_webp_vp8_dct_token_tree, prob, 4);

        if (coeff >= SG_WEBP_VP8_DCT_RANGE_0) {
            const int *range_prob = sg_webp_vp8_dct_range_probs[coeff - SG_WEBP_VP8_DCT_RANGE_0];
            int base = sg_webp_vp8_dct_range_base[coeff - SG_WEBP_VP8_DCT_RANGE_0];
            coeff = 0;
            int j = 0;
            for (;;) {
                int p = range_prob[j++];
                if (p == 0)
                    break;
                int bit = sg_webp_vp8_read_arith_bit(dec, p);
                coeff += coeff + bit;
            }
            coeff += base;
        }

        int sign = sg_webp_vp8_read_arith_literal(dec, 1);
        if (sign)
            coeff = -coeff;

        *nz_left = 1;
        *nz_above = 1;
        all_zero = 0;

        coeffs[sg_webp_vp8_zigzag[i]] = sg_webp_vp8_signed16(coeff * (i == 0 ? dc_quant : ac_quant));

        ctx = coeff;
        if (ctx < 0)
            ctx = -ctx;
        if (ctx > 2)
            ctx = 2;
    }

    return all_zero;
}

/* Inverse transforms use wide intermediates even for extreme token values. */
static inline int sg_webp_vp8_fixed_product(int value, int coefficient) {
    int64_t product = (int64_t)value * coefficient;
    return product >= 0 ? (int)(product >> 16) : -1 - (int)((-1 - product) >> 16);
}

static void sg_webp_vp8_idct_step(const int *in, int step, int out[4]) {
    int a = in[0] + in[2 * step];
    int b = in[0] - in[2 * step];
    int c = sg_webp_vp8_fixed_product(in[step], 35468) - (in[3 * step] + sg_webp_vp8_fixed_product(in[3 * step], 20091));
    int d = in[step] + sg_webp_vp8_fixed_product(in[step], 20091) + sg_webp_vp8_fixed_product(in[3 * step], 35468);
    out[0] = a + d;
    out[1] = b + c;
    out[2] = b - c;
    out[3] = a - d;
}

static void sg_webp_vp8_idct(const int *coefficients, uint8_t *plane, int offset, int x, int y, int stride) {
    int columns[4][4];
    int i, j;
    uint8_t *block = plane + offset + 4 * y * stride + 4 * x;
    for (i = 0; i < 4; ++i)
        sg_webp_vp8_idct_step(coefficients + i, 4, columns[i]);
    for (i = 0; i < 4; ++i) {
        int row[4] = {columns[0][i], columns[1][i], columns[2][i], columns[3][i]};
        int values[4];
        sg_webp_vp8_idct_step(row, 1, values);
        for (j = 0; j < 4; ++j)
            block[i * stride + j] = (uint8_t)sg_webp_clamp(block[i * stride + j] + sg_webp_floor_shift(values[j] + 4, 3), 0, 255);
    }
}

static void sg_webp_vp8_iwht_step(const int *in, int step, int out[4]) {
    int a = in[0] + in[3 * step];
    int b = in[step] + in[2 * step];
    int c = in[step] - in[2 * step];
    int d = in[0] - in[3 * step];
    out[0] = a + b;
    out[1] = c + d;
    out[2] = a - b;
    out[3] = d - c;
}

static void sg_webp_vp8_iwht(int *coefficients) {
    int columns[4][4];
    int i, j;
    for (i = 0; i < 4; ++i)
        sg_webp_vp8_iwht_step(coefficients + i, 4, columns[i]);
    for (i = 0; i < 4; ++i) {
        int row[4] = {columns[0][i], columns[1][i], columns[2][i], columns[3][i]};
        int values[4];
        sg_webp_vp8_iwht_step(row, 1, values);
        for (j = 0; j < 4; ++j)
            coefficients[4 * i + j] = sg_webp_vp8_signed16(sg_webp_floor_shift(values[j] + 3, 3));
    }
}

static inline uint8_t sg_webp_vp8_avg2_vp8(uint8_t a, uint8_t b) {
    return (uint8_t)((a + b + 1) >> 1);
}

static inline uint8_t sg_webp_vp8_weighted_avg3(uint8_t a, uint8_t b, uint8_t c) {
    return (uint8_t)((a + b + b + c + 2) >> 2);
}

static void sg_webp_vp8_predict_luma_subblock(uint8_t *buf, const sg_webp_vp8_mb_info *mb_info, int sx, int sy, int mb_offset, int stride) {
    int sb_mode = mb_info->y_sb_modes[sy * 4 + sx];
    int sb_offset = mb_offset + sy * 4 * stride + sx * 4;

    uint8_t left[4];
    for (int i = 0; i < 4; ++i)
        left[i] = buf[sb_offset + i * stride - 1];
    const uint8_t *above = buf + sb_offset - stride;
    uint8_t p = above[-1];

    uint8_t *dst = buf + sb_offset;

    switch (sb_mode) {
    case SG_WEBP_VP8_SB_MODE_DC_PRED: {
        int avg = 0;
        for (int i = 0; i < 4; ++i) {
            avg += left[i];
            avg += above[i];
        }
        avg = (avg + 4) >> 3;

        uint8_t avg8 = (uint8_t)avg;
        memset(dst, avg8, 4);
        dst += stride;
        memset(dst, avg8, 4);
        dst += stride;
        memset(dst, avg8, 4);
        dst += stride;
        memset(dst, avg8, 4);
        dst += stride;
    } break;

    case SG_WEBP_VP8_SB_MODE_TM_PRED: {
        for (int y = 0; y < 4; ++y) {
            for (int x = 0; x < 4; ++x) {
                int val = left[y] + above[x] - p;
                if (val < 0)
                    val = 0;
                if (val > 255)
                    val = 255;
                dst[x] = (uint8_t)val;
            }
            dst += stride;
        }
    } break;

    case SG_WEBP_VP8_SB_MODE_VE_PRED: {
        uint8_t row[4];
        for (int x = 0; x < 4; ++x) {
            uint8_t avg = sg_webp_vp8_weighted_avg3(above[x - 1], above[x], above[x + 1]);
            row[x] = avg;
        }
        memcpy(dst, row, 4);
        dst += stride;
        memcpy(dst, row, 4);
        dst += stride;
        memcpy(dst, row, 4);
        dst += stride;
        memcpy(dst, row, 4);
        dst += stride;
    } break;

    case SG_WEBP_VP8_SB_MODE_HE_PRED: {
        memset(dst, sg_webp_vp8_weighted_avg3(p, left[0], left[1]), 4);
        dst += stride;
        memset(dst, sg_webp_vp8_weighted_avg3(left[0], left[1], left[2]), 4);
        dst += stride;
        memset(dst, sg_webp_vp8_weighted_avg3(left[1], left[2], left[3]), 4);
        dst += stride;
        memset(dst, sg_webp_vp8_weighted_avg3(left[2], left[3], left[3]), 4);
        dst += stride;
    } break;

    case SG_WEBP_VP8_SB_MODE_LD_PRED: {
        dst[0 * stride + 0] = sg_webp_vp8_weighted_avg3(above[0], above[1], above[2]);
        dst[0 * stride + 1] = sg_webp_vp8_weighted_avg3(above[1], above[2], above[3]);
        dst[1 * stride + 0] = dst[0 * stride + 1];
        dst[0 * stride + 2] = sg_webp_vp8_weighted_avg3(above[2], above[3], above[4]);
        dst[1 * stride + 1] = dst[0 * stride + 2];
        dst[2 * stride + 0] = dst[0 * stride + 2];
        dst[0 * stride + 3] = sg_webp_vp8_weighted_avg3(above[3], above[4], above[5]);
        dst[1 * stride + 2] = dst[0 * stride + 3];
        dst[2 * stride + 1] = dst[0 * stride + 3];
        dst[3 * stride + 0] = dst[0 * stride + 3];
        dst[1 * stride + 3] = sg_webp_vp8_weighted_avg3(above[4], above[5], above[6]);
        dst[2 * stride + 2] = dst[1 * stride + 3];
        dst[3 * stride + 1] = dst[1 * stride + 3];
        dst[2 * stride + 3] = sg_webp_vp8_weighted_avg3(above[5], above[6], above[7]);
        dst[3 * stride + 2] = dst[2 * stride + 3];
        dst[3 * stride + 3] = sg_webp_vp8_weighted_avg3(above[6], above[7], above[7]);
    } break;

    case SG_WEBP_VP8_SB_MODE_RD_PRED: {
        dst[stride * 3 + 0] = sg_webp_vp8_weighted_avg3(left[3], left[2], left[1]);
        dst[stride * 3 + 1] = sg_webp_vp8_weighted_avg3(left[2], left[1], left[0]);
        dst[stride * 2 + 0] = dst[stride * 3 + 1];
        dst[stride * 3 + 2] = sg_webp_vp8_weighted_avg3(left[1], left[0], p);
        dst[stride * 2 + 1] = dst[stride * 3 + 2];
        dst[stride * 1 + 0] = dst[stride * 3 + 2];
        dst[stride * 3 + 3] = sg_webp_vp8_weighted_avg3(left[0], p, above[0]);
        dst[stride * 2 + 2] = dst[stride * 3 + 3];
        dst[stride * 1 + 1] = dst[stride * 3 + 3];
        dst[stride * 0 + 0] = dst[stride * 3 + 3];
        dst[stride * 2 + 3] = sg_webp_vp8_weighted_avg3(p, above[0], above[1]);
        dst[stride * 1 + 2] = dst[stride * 2 + 3];
        dst[stride * 0 + 1] = dst[stride * 2 + 3];
        dst[stride * 1 + 3] = sg_webp_vp8_weighted_avg3(above[0], above[1], above[2]);
        dst[stride * 0 + 2] = dst[stride * 1 + 3];
        dst[stride * 0 + 3] = sg_webp_vp8_weighted_avg3(above[1], above[2], above[3]);
    } break;

    case SG_WEBP_VP8_SB_MODE_VR_PRED: {
        dst[stride * 3 + 0] = sg_webp_vp8_weighted_avg3(left[2], left[1], left[0]);
        dst[stride * 2 + 0] = sg_webp_vp8_weighted_avg3(left[1], left[0], p);
        dst[stride * 3 + 1] = sg_webp_vp8_weighted_avg3(left[0], p, above[0]);
        dst[stride * 1 + 0] = dst[stride * 3 + 1];
        dst[stride * 2 + 1] = sg_webp_vp8_avg2_vp8(p, above[0]);
        dst[stride * 0 + 0] = dst[stride * 2 + 1];
        dst[stride * 3 + 2] = sg_webp_vp8_weighted_avg3(p, above[0], above[1]);
        dst[stride * 1 + 1] = dst[stride * 3 + 2];
        dst[stride * 2 + 2] = sg_webp_vp8_avg2_vp8(above[0], above[1]);
        dst[stride * 0 + 1] = dst[stride * 2 + 2];
        dst[stride * 3 + 3] = sg_webp_vp8_weighted_avg3(above[0], above[1], above[2]);
        dst[stride * 1 + 2] = dst[stride * 3 + 3];
        dst[stride * 2 + 3] = sg_webp_vp8_avg2_vp8(above[1], above[2]);
        dst[stride * 0 + 2] = dst[stride * 2 + 3];
        dst[stride * 1 + 3] = sg_webp_vp8_weighted_avg3(above[1], above[2], above[3]);
        dst[stride * 0 + 3] = sg_webp_vp8_avg2_vp8(above[2], above[3]);
    } break;

    case SG_WEBP_VP8_SB_MODE_VL_PRED: {
        dst[stride * 0 + 0] = sg_webp_vp8_avg2_vp8(above[0], above[1]);
        dst[stride * 1 + 0] = sg_webp_vp8_weighted_avg3(above[0], above[1], above[2]);
        dst[stride * 2 + 0] = sg_webp_vp8_avg2_vp8(above[1], above[2]);
        dst[stride * 0 + 1] = dst[stride * 2 + 0];
        dst[stride * 1 + 1] = sg_webp_vp8_weighted_avg3(above[1], above[2], above[3]);
        dst[stride * 3 + 0] = dst[stride * 1 + 1];
        dst[stride * 2 + 1] = sg_webp_vp8_avg2_vp8(above[2], above[3]);
        dst[stride * 0 + 2] = dst[stride * 2 + 1];
        dst[stride * 3 + 1] = sg_webp_vp8_weighted_avg3(above[2], above[3], above[4]);
        dst[stride * 1 + 2] = dst[stride * 3 + 1];
        dst[stride * 2 + 2] = sg_webp_vp8_avg2_vp8(above[3], above[4]);
        dst[stride * 0 + 3] = dst[stride * 2 + 2];
        dst[stride * 3 + 2] = sg_webp_vp8_weighted_avg3(above[3], above[4], above[5]);
        dst[stride * 1 + 3] = dst[stride * 3 + 2];
        dst[stride * 2 + 3] = sg_webp_vp8_weighted_avg3(above[4], above[5], above[6]);
        dst[stride * 3 + 3] = sg_webp_vp8_weighted_avg3(above[5], above[6], above[7]);
    } break;

    case SG_WEBP_VP8_SB_MODE_HD_PRED: {
        dst[stride * 3 + 0] = sg_webp_vp8_avg2_vp8(left[3], left[2]);
        dst[stride * 3 + 1] = sg_webp_vp8_weighted_avg3(left[3], left[2], left[1]);
        dst[stride * 2 + 0] = sg_webp_vp8_avg2_vp8(left[2], left[1]);
        dst[stride * 3 + 2] = dst[stride * 2 + 0];
        dst[stride * 2 + 1] = sg_webp_vp8_weighted_avg3(left[2], left[1], left[0]);
        dst[stride * 3 + 3] = dst[stride * 2 + 1];
        dst[stride * 2 + 2] = sg_webp_vp8_avg2_vp8(left[1], left[0]);
        dst[stride * 1 + 0] = dst[stride * 2 + 2];
        dst[stride * 2 + 3] = sg_webp_vp8_weighted_avg3(left[1], left[0], p);
        dst[stride * 1 + 1] = dst[stride * 2 + 3];
        dst[stride * 1 + 2] = sg_webp_vp8_avg2_vp8(left[0], p);
        dst[stride * 0 + 0] = dst[stride * 1 + 2];
        dst[stride * 1 + 3] = sg_webp_vp8_weighted_avg3(left[0], p, above[0]);
        dst[stride * 0 + 1] = dst[stride * 1 + 3];
        dst[stride * 0 + 2] = sg_webp_vp8_weighted_avg3(p, above[0], above[1]);
        dst[stride * 0 + 3] = sg_webp_vp8_weighted_avg3(above[0], above[1], above[2]);
    } break;

    case SG_WEBP_VP8_SB_MODE_HU_PRED: {
        dst[stride * 0 + 0] = sg_webp_vp8_avg2_vp8(left[0], left[1]);
        dst[stride * 0 + 1] = sg_webp_vp8_weighted_avg3(left[0], left[1], left[2]);
        dst[stride * 0 + 2] = sg_webp_vp8_avg2_vp8(left[1], left[2]);
        dst[stride * 1 + 0] = dst[stride * 0 + 2];
        dst[stride * 0 + 3] = sg_webp_vp8_weighted_avg3(left[1], left[2], left[3]);
        dst[stride * 1 + 1] = dst[stride * 0 + 3];
        dst[stride * 1 + 2] = sg_webp_vp8_avg2_vp8(left[2], left[3]);
        dst[stride * 2 + 0] = dst[stride * 1 + 2];
        dst[stride * 1 + 3] = sg_webp_vp8_weighted_avg3(left[2], left[3], left[3]);
        dst[stride * 2 + 1] = dst[stride * 1 + 3];
        dst[stride * 2 + 2] = left[3];
        dst[stride * 2 + 3] = left[3];
        dst[stride * 3 + 0] = left[3];
        dst[stride * 3 + 1] = left[3];
        dst[stride * 3 + 2] = left[3];
        dst[stride * 3 + 3] = left[3];
    } break;

    default:
        break;
    }
}

static void sg_webp_vp8_predict_macroblock(uint8_t *buf, const sg_webp_vp8_mb_info *mb_info, int chroma, int mb_offset, int stride) {
    int block_size = chroma ? 8 : 16;
    int mode = chroma ? mb_info->uv_mode : mb_info->y_mode;

    uint8_t left[16];
    for (int i = 0; i < block_size; ++i)
        left[i] = buf[mb_offset + i * stride - 1];
    const uint8_t *above = buf + mb_offset - stride;
    uint8_t p = above[-1];

    uint8_t *dst = buf + mb_offset;

    switch (mode) {
    case SG_WEBP_VP8_MB_MODE_DC_PRED: {
        int avg = 0;
        if (mb_info->x == 0 && mb_info->y == 0) {
            avg = 128;
        } else if (mb_info->y == 0) {
            for (int i = 0; i < block_size; ++i) {
                avg += left[i];
            }
            avg = (avg + (block_size / 2)) / block_size;
        } else if (mb_info->x == 0) {
            for (int i = 0; i < block_size; ++i) {
                avg += above[i];
            }
            avg = (avg + (block_size / 2)) / block_size;
        } else {
            for (int i = 0; i < block_size; ++i) {
                avg += above[i];
                avg += left[i];
            }
            avg = (avg + block_size) / (block_size * 2);
        }

        uint8_t avg8 = (uint8_t)avg;
        for (int i = 0; i < block_size; ++i) {
            memset(dst, avg8, block_size);
            dst += stride;
        }
    } break;

    case SG_WEBP_VP8_MB_MODE_V_PRED: {
        for (int i = 0; i < block_size; ++i) {
            memcpy(dst, above, block_size);
            dst += stride;
        }
    } break;

    case SG_WEBP_VP8_MB_MODE_H_PRED: {
        for (int i = 0; i < block_size; ++i) {
            memset(dst, left[i], block_size);
            dst += stride;
        }
    } break;

    case SG_WEBP_VP8_MB_MODE_TM_PRED: {
        for (int y = 0; y < block_size; ++y) {
            for (int x = 0; x < block_size; ++x) {
                int val = left[y] + above[x] - p;
                val = sg_webp_clamp(val, 0, 255);
                dst[x] = (uint8_t)val;
            }
            dst += stride;
        }
    } break;

    default:
        break;
    }
}

static int sg_webp_vp8_read_partitions(sg_webp_vp8_data *data, const uint8_t *tables, size_t remaining) {
    const size_t table_size = (size_t)(data->num_dct_partitions - 1) * 3;
    const uint8_t *next;
    int i;
    if (table_size > remaining)
        return 0;
    next = tables + table_size;
    remaining -= table_size;
    for (i = 0; i < data->num_dct_partitions - 1; ++i) {
        uint32_t length = sg_webp_le24(tables + i * 3);
        if (length > remaining)
            return 0;
        sg_webp_vp8_bool_init(&data->dct_partitions[i], next, length);
        next += length;
        remaining -= length;
    }
    sg_webp_vp8_bool_init(&data->dct_partitions[i], next, remaining);
    return 1;
}

static int sg_webp_vp8_read_header(sg_webp_vp8_data *data, const uint8_t *bytes, size_t size) {
    sg_webp_vp8_bool mode_bits, *dec = &mode_bits;
    size_t partition_size = sg_webp_le24(bytes) >> 5;
    int enable_mb_skipping, skip_mb_flag_prob = 0;
    if (!partition_size || partition_size > size - 10)
        return 0;
    sg_webp_vp8_bool_init(dec, bytes + 10, partition_size);
    /* The color-space and clamping bits do not change byte RGBA output. */
    sg_webp_vp8_read_arith_literal(dec, 2);
    data->segmentation_enabled = sg_webp_vp8_read_arith_literal(dec, 1);
    data->segment_mode = SG_WEBP_VP8_SEGMENT_MODE_ABSOLUTE;
    for (size_t i = 0; i < SG_WEBP_COUNT_OF(data->segment_id_tree_probs); ++i)
        data->segment_id_tree_probs[i] = 255;
    if (data->segmentation_enabled) {
        data->update_segment_map = sg_webp_vp8_read_arith_literal(dec, 1);
        if (sg_webp_vp8_read_arith_literal(dec, 1)) {
            data->segment_mode = (sg_webp_vp8_segment_mode)sg_webp_vp8_read_arith_literal(dec, 1);
            for (int i = 0; i < SG_WEBP_VP8_MAX_SEGMENTS; ++i)
                data->segments[i].quant_update = sg_webp_vp8_read_arith_flagged_signed_literal(dec, 7, 0);
            for (int i = 0; i < SG_WEBP_VP8_MAX_SEGMENTS; ++i)
                data->segments[i].lf_update = sg_webp_vp8_read_arith_flagged_signed_literal(dec, 6, 0);
        }
        if (data->update_segment_map) {
            for (size_t i = 0; i < SG_WEBP_COUNT_OF(data->segment_id_tree_probs); ++i) {
                if (sg_webp_vp8_read_arith_literal(dec, 1))
                    data->segment_id_tree_probs[i] = sg_webp_vp8_read_arith_literal(dec, 8);
            }
        }
    }
    data->loop_filter_type = (sg_webp_vp8_filter_type)sg_webp_vp8_read_arith_literal(dec, 1);
    data->loop_filter_level = sg_webp_vp8_read_arith_literal(dec, 6);
    data->loop_filter_sharpness = sg_webp_vp8_read_arith_literal(dec, 3);
    if (sg_webp_vp8_read_arith_literal(dec, 1) && sg_webp_vp8_read_arith_literal(dec, 1)) {
        /* Still WebP uses only the key-frame reference and 4x4 intra-mode deltas. */
        data->intra_filter_delta = sg_webp_vp8_read_arith_flagged_signed_literal(dec, 6, 0);
        for (int i = 1; i < 4; ++i)
            sg_webp_vp8_read_arith_flagged_signed_literal(dec, 6, 0);
        data->subblock_filter_delta = sg_webp_vp8_read_arith_flagged_signed_literal(dec, 6, 0);
        for (int i = 1; i < 4; ++i)
            sg_webp_vp8_read_arith_flagged_signed_literal(dec, 6, 0);
    }

    data->num_dct_partitions = 1 << sg_webp_vp8_read_arith_literal(dec, 2);
    data->frame_quant_idx_base = sg_webp_vp8_read_arith_literal(dec, 7);
    data->quant_idx_deltas[SG_WEBP_VP8_DCT_PLANE_Y][SG_WEBP_VP8_DC] = sg_webp_vp8_read_arith_flagged_signed_literal(dec, 4, 0);
    data->quant_idx_deltas[SG_WEBP_VP8_DCT_PLANE_Y2][SG_WEBP_VP8_DC] = sg_webp_vp8_read_arith_flagged_signed_literal(dec, 4, 0);
    data->quant_idx_deltas[SG_WEBP_VP8_DCT_PLANE_Y2][SG_WEBP_VP8_AC] = sg_webp_vp8_read_arith_flagged_signed_literal(dec, 4, 0);
    data->quant_idx_deltas[SG_WEBP_VP8_DCT_PLANE_U][SG_WEBP_VP8_DC] = sg_webp_vp8_read_arith_flagged_signed_literal(dec, 4, 0);
    data->quant_idx_deltas[SG_WEBP_VP8_DCT_PLANE_U][SG_WEBP_VP8_AC] = sg_webp_vp8_read_arith_flagged_signed_literal(dec, 4, 0);
    data->quant_idx_deltas[SG_WEBP_VP8_DCT_PLANE_V][SG_WEBP_VP8_DC] = data->quant_idx_deltas[SG_WEBP_VP8_DCT_PLANE_U][SG_WEBP_VP8_DC];
    data->quant_idx_deltas[SG_WEBP_VP8_DCT_PLANE_V][SG_WEBP_VP8_AC] = data->quant_idx_deltas[SG_WEBP_VP8_DCT_PLANE_U][SG_WEBP_VP8_AC];

    sg_webp_vp8_read_arith_literal(dec, 1); /* Entropy refresh across video frames. */
    memcpy(data->coeff_probs, sg_webp_vp8_default_coeff_probs, sizeof(data->coeff_probs));
    for (size_t i = 0; i < SG_WEBP_COUNT_OF(sg_webp_vp8_coeff_update_probs); ++i) {
        for (size_t j = 0; j < SG_WEBP_COUNT_OF(sg_webp_vp8_coeff_update_probs[0]); ++j) {
            for (size_t k = 0; k < SG_WEBP_COUNT_OF(sg_webp_vp8_coeff_update_probs[0][0]); ++k) {
                for (size_t l = 0; l < SG_WEBP_COUNT_OF(sg_webp_vp8_coeff_update_probs[0][0][0]); ++l) {
                    if (sg_webp_vp8_read_arith_bit(dec, sg_webp_vp8_coeff_update_probs[i][j][k][l]))
                        data->coeff_probs[i][j][k][l] = sg_webp_vp8_read_arith_literal(dec, 8);
                }
            }
        }
    }
    enable_mb_skipping = sg_webp_vp8_read_arith_literal(dec, 1);
    if (enable_mb_skipping)
        skip_mb_flag_prob = sg_webp_vp8_read_arith_literal(dec, 8);

    if (dec->err || !sg_webp_vp8_read_partitions(data, bytes + 10 + partition_size, size - 10 - partition_size))
        return 0;
    data->mb_infos = (sg_webp_vp8_mb_info *)calloc((size_t)data->mbs_per_row * (size_t)data->mbs_per_col, sizeof(*data->mb_infos));
    if (!data->mb_infos)
        return 0;

    for (int mb_idx = 0; mb_idx < data->mbs_per_row * data->mbs_per_col; ++mb_idx) {
        sg_webp_vp8_mb_info *mb_info = data->mb_infos + mb_idx;

        int mb_x = mb_idx % data->mbs_per_row;
        int mb_y = mb_idx / data->mbs_per_row;
        mb_info->x = mb_x;
        mb_info->y = mb_y;

        mb_info->segment_id = 0;
        if (data->update_segment_map)
            mb_info->segment_id = (uint8_t)sg_webp_vp8_read_arith_tree(dec, sg_webp_vp8_segment_id_tree, data->segment_id_tree_probs, 0);

        if (enable_mb_skipping)
            mb_info->skip = (uint8_t)sg_webp_vp8_read_arith_bit(dec, skip_mb_flag_prob);

        mb_info->y_mode = (uint8_t)sg_webp_vp8_read_arith_tree(dec, sg_webp_vp8_mb_y_mode_tree, sg_webp_vp8_mb_y_mode_tree_probs, 0);
        if (mb_info->y_mode == SG_WEBP_VP8_MB_MODE_B_PRED) {
            for (int y = 0; y < 4; ++y) {
                for (int x = 0; x < 4; ++x) {
                    int abs_x = mb_x * 4 + x;
                    int abs_y = mb_y * 4 + y;

                    int left;
                    if (abs_x > 0) {
                        if (x == 0)
                            left = mb_info[-1].y_sb_modes[y * 4 + 3];
                        else
                            left = mb_info->y_sb_modes[y * 4 + (x - 1)];
                    } else {
                        left = SG_WEBP_VP8_SB_MODE_DC_PRED;
                    }

                    int above;
                    if (abs_y > 0) {
                        if (y == 0)
                            above = mb_info[-data->mbs_per_row].y_sb_modes[3 * 4 + x];
                        else
                            above = mb_info->y_sb_modes[(y - 1) * 4 + x];
                    } else {
                        above = SG_WEBP_VP8_SB_MODE_DC_PRED;
                    }

                    int sb_mode = sg_webp_vp8_read_arith_tree(dec, sg_webp_vp8_sb_mode_tree, sg_webp_vp8_sb_mode_tree_probs[above][left], 0);
                    mb_info->y_sb_modes[y * 4 + x] = (uint8_t)sb_mode;
                }
            }
        } else {
            /* The neighboring 4x4 predictors use these modes as context. */
            uint8_t sb_mode = 0;
            switch (mb_info->y_mode) {
            case SG_WEBP_VP8_MB_MODE_DC_PRED:
                sb_mode = SG_WEBP_VP8_SB_MODE_DC_PRED;
                break;
            case SG_WEBP_VP8_MB_MODE_H_PRED:
                sb_mode = SG_WEBP_VP8_SB_MODE_HE_PRED;
                break;
            case SG_WEBP_VP8_MB_MODE_V_PRED:
                sb_mode = SG_WEBP_VP8_SB_MODE_VE_PRED;
                break;
            case SG_WEBP_VP8_MB_MODE_TM_PRED:
                sb_mode = SG_WEBP_VP8_SB_MODE_TM_PRED;
                break;
            default:
                break;
            }
            for (int i = 0; i < 16; ++i)
                mb_info->y_sb_modes[i] = sb_mode;
        }

        mb_info->uv_mode = (uint8_t)sg_webp_vp8_read_arith_tree(dec, sg_webp_vp8_mb_uv_mode_tree, sg_webp_vp8_mb_uv_mode_tree_probs, 0);
        if (dec->err)
            return 0;
    }

    return 1;
}

static void sg_webp_vp8_build_quant_table(const sg_webp_vp8_data *data, const sg_webp_vp8_mb_info *mb_info,
                                          int table[SG_WEBP_VP8_NUM_DCT_PLANES][SG_WEBP_VP8_NUM_DCT_COEFF_TYPES]) {
    int quant_base = data->frame_quant_idx_base;
    int plane, type;
    if (data->segmentation_enabled) {
        int delta = data->segments[mb_info->segment_id].quant_update;
        quant_base = data->segment_mode == SG_WEBP_VP8_SEGMENT_MODE_ABSOLUTE ? delta : quant_base + delta;
    }
    for (plane = 0; plane < SG_WEBP_VP8_NUM_DCT_PLANES; ++plane) {
        for (type = 0; type < SG_WEBP_VP8_NUM_DCT_COEFF_TYPES; ++type) {
            int index = quant_base + data->quant_idx_deltas[plane][type];
            int quant = sg_webp_vp8_get_quant((sg_webp_vp8_dct_coeff_type)type, index);
            if (plane == SG_WEBP_VP8_DCT_PLANE_Y2) {
                quant = type == SG_WEBP_VP8_DC ? 2 * quant : quant * 155 / 100;
                if (type == SG_WEBP_VP8_AC && quant < 8)
                    quant = 8;
            } else if (plane == SG_WEBP_VP8_DCT_PLANE_U || plane == SG_WEBP_VP8_DCT_PLANE_V) {
                if (type == SG_WEBP_VP8_DC && quant > 132)
                    quant = 132;
            }
            table[plane][type] = quant;
        }
    }
}

static int sg_webp_vp8_calc_mb_offset(int x, int y, int stride, int chroma) {
    int block_size = chroma ? 8 : 16;
    return (y * block_size + 1) * stride + x * block_size + 1;
}

static int sg_webp_vp8_read_yuv_data(sg_webp_vp8_data *data) {
    /* One extra row keeps row-wise pointer advances within their allocation. */
    size_t y_bufsize, uv_bufsize;
    if (!sg_webp_multiply((size_t)data->luma_stride, (size_t)(data->luma_height + 2), &y_bufsize) ||
        !sg_webp_multiply((size_t)data->chroma_stride, (size_t)(data->chroma_height + 2), &uv_bufsize) || uv_bufsize > (SIZE_MAX - y_bufsize) / 2)
        return 0;
    data->plane_y = (uint8_t *)malloc(y_bufsize + 2 * uv_bufsize);
    if (!data->plane_y)
        return 0;
    data->plane_u = data->plane_y + y_bufsize;
    data->plane_v = data->plane_u + uv_bufsize;

    /* Initialize the top and left borders used by intra prediction. */
    memset(data->plane_y, 127, (size_t)data->luma_stride);
    for (int i = 1; i < data->luma_height + 1; ++i) {
        data->plane_y[i * data->luma_stride] = 129;
    }
    memset(data->plane_u, 127, (size_t)data->chroma_stride);
    memset(data->plane_v, 127, (size_t)data->chroma_stride);
    for (int i = 1; i < data->chroma_height + 1; ++i) {
        data->plane_u[i * data->chroma_stride] = 129;
        data->plane_v[i * data->chroma_stride] = 129;
    }

    uint8_t nz_left[SG_WEBP_VP8_NUM_DCT_PLANES][4];
    uint8_t *nz_above[SG_WEBP_VP8_NUM_DCT_PLANES];
    size_t nz_above_alloc_size = (size_t)data->mbs_per_row * (4 + 1 + 2 + 2); /* Y, Y2, U, V */
    uint8_t *nz_above_alloc = (uint8_t *)calloc(nz_above_alloc_size, sizeof(**nz_above));
    if (!nz_above_alloc)
        return 0;
    nz_above[SG_WEBP_VP8_DCT_PLANE_Y] = nz_above_alloc;
    nz_above[SG_WEBP_VP8_DCT_PLANE_Y2] = nz_above[SG_WEBP_VP8_DCT_PLANE_Y] + data->mbs_per_row * 4;
    nz_above[SG_WEBP_VP8_DCT_PLANE_U] = nz_above[SG_WEBP_VP8_DCT_PLANE_Y2] + data->mbs_per_row;
    nz_above[SG_WEBP_VP8_DCT_PLANE_V] = nz_above[SG_WEBP_VP8_DCT_PLANE_U] + data->mbs_per_row * 2;

    int curr_partition_idx = 0;
    for (int mb_y = 0; mb_y < data->mbs_per_col; ++mb_y) {
        sg_webp_vp8_bool *dec = &data->dct_partitions[curr_partition_idx];
        memset(nz_left, 0, sizeof(nz_left));

        /* Extend the right edge of the row above these macroblocks. */
        memset(data->plane_y + ((mb_y * 16) * data->luma_stride) + data->luma_width + 1, data->plane_y[((mb_y * 16) * data->luma_stride) + data->luma_width],
               4);

        for (int mb_x = 0; mb_x < data->mbs_per_row; ++mb_x) {
            sg_webp_vp8_mb_info *mb_info = &data->mb_infos[mb_y * data->mbs_per_row + mb_x];
            int luma_mb_offset = sg_webp_vp8_calc_mb_offset(mb_x, mb_y, data->luma_stride, 0);
            int chroma_mb_offset = sg_webp_vp8_calc_mb_offset(mb_x, mb_y, data->chroma_stride, 1);
            int have_y2 = (mb_info->y_mode != SG_WEBP_VP8_MB_MODE_B_PRED);

            sg_webp_vp8_predict_macroblock(data->plane_u, mb_info, 1, chroma_mb_offset, data->chroma_stride);
            sg_webp_vp8_predict_macroblock(data->plane_v, mb_info, 1, chroma_mb_offset, data->chroma_stride);
            if (have_y2) {
                // if the mode is B_PRED, we need to fully reconstruct each subblock before going to the next subblock,
                // which means we can't just predict the entire 16x16 block first
                sg_webp_vp8_predict_macroblock(data->plane_y, mb_info, 0, luma_mb_offset, data->luma_stride);
            } else {
                /* 4x4 predictors at the right edge use samples from the row above the macroblock. */
                uint8_t *pred_row = data->plane_y + ((mb_y * 16) * data->luma_stride);
                uint8_t *row_at = pred_row;
                for (int y = 0; y < 3; ++y) {
                    row_at += 4 * data->luma_stride;
                    memcpy(row_at + mb_x * 16 + 17, pred_row + mb_x * 16 + 17, 4);
                }
            }

            if (mb_info->skip) {
                if (have_y2) {
                    nz_left[SG_WEBP_VP8_DCT_PLANE_Y2][0] = 0;
                    nz_above[SG_WEBP_VP8_DCT_PLANE_Y2][mb_x] = 0;
                    mb_info->skip_sb_filtering = 1;
                }

                for (int sb_y = 0; sb_y < 4; ++sb_y) {
                    for (int sb_x = 0; sb_x < 4; ++sb_x) {
                        nz_left[SG_WEBP_VP8_DCT_PLANE_Y][sb_y] = 0;
                        nz_above[SG_WEBP_VP8_DCT_PLANE_Y][mb_x * 4 + sb_x] = 0;

                        if (!have_y2)
                            sg_webp_vp8_predict_luma_subblock(data->plane_y, mb_info, sb_x, sb_y, luma_mb_offset, data->luma_stride);
                    }
                }

                for (int sb_y = 0; sb_y < 2; ++sb_y) {
                    for (int sb_x = 0; sb_x < 2; ++sb_x) {
                        nz_left[SG_WEBP_VP8_DCT_PLANE_U][sb_y] = 0;
                        nz_left[SG_WEBP_VP8_DCT_PLANE_V][sb_y] = 0;
                        nz_above[SG_WEBP_VP8_DCT_PLANE_U][mb_x * 2 + sb_x] = 0;
                        nz_above[SG_WEBP_VP8_DCT_PLANE_V][mb_x * 2 + sb_x] = 0;
                    }
                }

                continue;
            }

            int quant_table[SG_WEBP_VP8_NUM_DCT_PLANES][SG_WEBP_VP8_NUM_DCT_COEFF_TYPES];
            sg_webp_vp8_build_quant_table(data, mb_info, quant_table);

            int all_zero = 1;
            int dc_coeffs[16];
            int residue[16];

            if (have_y2) {
                all_zero &= sg_webp_vp8_read_residual_block(dec, SG_WEBP_VP8_DCT_TYPE_Y2, dc_coeffs, data->coeff_probs, &nz_left[SG_WEBP_VP8_DCT_PLANE_Y2][0],
                                                            &nz_above[SG_WEBP_VP8_DCT_PLANE_Y2][mb_x], quant_table[SG_WEBP_VP8_DCT_PLANE_Y2][SG_WEBP_VP8_DC],
                                                            quant_table[SG_WEBP_VP8_DCT_PLANE_Y2][SG_WEBP_VP8_AC]);
                sg_webp_vp8_iwht(dc_coeffs);
            }

            for (int sb_y = 0; sb_y < 4; ++sb_y) {
                for (int sb_x = 0; sb_x < 4; ++sb_x) {
                    all_zero &= sg_webp_vp8_read_residual_block(
                        dec, have_y2 ? SG_WEBP_VP8_DCT_TYPE_Y_WITHOUT_DC : SG_WEBP_VP8_DCT_TYPE_Y_WITH_DC, residue, data->coeff_probs,
                        &nz_left[SG_WEBP_VP8_DCT_PLANE_Y][sb_y], &nz_above[SG_WEBP_VP8_DCT_PLANE_Y][sb_x + mb_x * 4],
                        quant_table[SG_WEBP_VP8_DCT_PLANE_Y][SG_WEBP_VP8_DC], quant_table[SG_WEBP_VP8_DCT_PLANE_Y][SG_WEBP_VP8_AC]);
                    if (!have_y2)
                        sg_webp_vp8_predict_luma_subblock(data->plane_y, mb_info, sb_x, sb_y, luma_mb_offset, data->luma_stride);
                    else
                        residue[0] = dc_coeffs[sb_y * 4 + sb_x];

                    sg_webp_vp8_idct(residue, data->plane_y, luma_mb_offset, sb_x, sb_y, data->luma_stride);
                }
            }

            for (int sb_y = 0; sb_y < 2; ++sb_y) {
                for (int sb_x = 0; sb_x < 2; ++sb_x) {
                    all_zero &= sg_webp_vp8_read_residual_block(dec, SG_WEBP_VP8_DCT_TYPE_UV, residue, data->coeff_probs,
                                                                &nz_left[SG_WEBP_VP8_DCT_PLANE_U][sb_y], &nz_above[SG_WEBP_VP8_DCT_PLANE_U][sb_x + mb_x * 2],
                                                                quant_table[SG_WEBP_VP8_DCT_PLANE_U][SG_WEBP_VP8_DC],
                                                                quant_table[SG_WEBP_VP8_DCT_PLANE_U][SG_WEBP_VP8_AC]);
                    sg_webp_vp8_idct(residue, data->plane_u, chroma_mb_offset, sb_x, sb_y, data->chroma_stride);
                }
            }

            for (int sb_y = 0; sb_y < 2; ++sb_y) {
                for (int sb_x = 0; sb_x < 2; ++sb_x) {
                    all_zero &= sg_webp_vp8_read_residual_block(dec, SG_WEBP_VP8_DCT_TYPE_UV, residue, data->coeff_probs,
                                                                &nz_left[SG_WEBP_VP8_DCT_PLANE_V][sb_y], &nz_above[SG_WEBP_VP8_DCT_PLANE_V][sb_x + mb_x * 2],
                                                                quant_table[SG_WEBP_VP8_DCT_PLANE_V][SG_WEBP_VP8_DC],
                                                                quant_table[SG_WEBP_VP8_DCT_PLANE_V][SG_WEBP_VP8_AC]);
                    sg_webp_vp8_idct(residue, data->plane_v, chroma_mb_offset, sb_x, sb_y, data->chroma_stride);
                }
            }

            if (dec->err) {
                free(nz_above_alloc);
                return 0;
            }
            mb_info->skip_sb_filtering = (uint8_t)(all_zero && have_y2);
        }

        ++curr_partition_idx;
        if (curr_partition_idx >= data->num_dct_partitions)
            curr_partition_idx = 0;
    }

    free(nz_above_alloc);

    return 1;
}

static void sg_webp_vp8_filter_edge(uint8_t *q, int step, int advance, int samples, int limit, int interior, int hev_limit, int simple, int macroblock_edge) {
    int i;
    for (i = 0; i < samples; ++i) {
        uint8_t *edge = q + i * advance;
        int p1 = edge[-2 * step], p0 = edge[-step], q0 = edge[0], q1 = edge[step];
        int p2 = 0, q2 = 0, hev = 0, correction;
        if (2 * abs(p0 - q0) + abs(p1 - q1) / 2 > limit)
            continue;
        if (!simple) {
            p2 = edge[-3 * step];
            q2 = edge[2 * step];
            if (abs((int)edge[-4 * step] - p2) > interior || abs(p2 - p1) > interior || abs(p1 - p0) > interior || abs(q0 - q1) > interior ||
                abs(q1 - q2) > interior || abs(q2 - (int)edge[3 * step]) > interior)
                continue;
            hev = abs(p1 - p0) > hev_limit || abs(q1 - q0) > hev_limit;
        }
        correction = 3 * (q0 - p0);
        if (simple || hev || macroblock_edge)
            correction += sg_webp_clamp(p1 - q1, -128, 127);
        correction = sg_webp_clamp(correction, -128, 127);
        if (!simple && !hev && macroblock_edge) {
            int a = sg_webp_floor_shift(27 * correction + 63, 7);
            int b = sg_webp_floor_shift(18 * correction + 63, 7);
            int c = sg_webp_floor_shift(9 * correction + 63, 7);
            edge[-step] = (uint8_t)sg_webp_clamp(p0 + a, 0, 255);
            edge[0] = (uint8_t)sg_webp_clamp(q0 - a, 0, 255);
            edge[-2 * step] = (uint8_t)sg_webp_clamp(p1 + b, 0, 255);
            edge[step] = (uint8_t)sg_webp_clamp(q1 - b, 0, 255);
            edge[-3 * step] = (uint8_t)sg_webp_clamp(p2 + c, 0, 255);
            edge[2 * step] = (uint8_t)sg_webp_clamp(q2 - c, 0, 255);
        } else {
            int a = sg_webp_floor_shift(sg_webp_clamp(correction + 3, -128, 127), 3);
            int b = sg_webp_floor_shift(sg_webp_clamp(correction + 4, -128, 127), 3);
            edge[-step] = (uint8_t)sg_webp_clamp(p0 + a, 0, 255);
            edge[0] = (uint8_t)sg_webp_clamp(q0 - b, 0, 255);
            if (!simple && !hev) {
                int half = sg_webp_floor_shift(b + 1, 1);
                edge[-2 * step] = (uint8_t)sg_webp_clamp(p1 + half, 0, 255);
                edge[step] = (uint8_t)sg_webp_clamp(q1 - half, 0, 255);
            }
        }
    }
}

static void sg_webp_vp8_filter_plane(uint8_t *block, int stride, int span, const sg_webp_vp8_mb_info *mb, int limit, int interior, int hev_limit, int simple) {
    int direction;
    /* Filter vertical edges before horizontal edges. */
    for (direction = 0; direction < 2; ++direction) {
        int step = direction ? stride : 1;
        int advance = direction ? 1 : stride;
        if (direction ? mb->y : mb->x)
            sg_webp_vp8_filter_edge(block, step, advance, span, limit + 4, interior, hev_limit, simple, 1);
        if (!mb->skip_sb_filtering) {
            for (int i = 4; i < span; i += 4)
                sg_webp_vp8_filter_edge(block + i * step, step, advance, span, limit, interior, hev_limit, simple, 0);
        }
    }
}

static void sg_webp_vp8_filter(sg_webp_vp8_data *frame) {
    const int simple = frame->loop_filter_type == SG_WEBP_VP8_FILTER_SIMPLE;
    const int sharpness = frame->loop_filter_sharpness;
    int x, y;
    if (!frame->loop_filter_level)
        return;
    for (y = 0; y < frame->mbs_per_col; ++y) {
        for (x = 0; x < frame->mbs_per_row; ++x) {
            const sg_webp_vp8_mb_info *mb = frame->mb_infos + y * frame->mbs_per_row + x;
            int level = frame->loop_filter_level, interior, limit, hev_limit;
            if (frame->segmentation_enabled) {
                int delta = frame->segments[mb->segment_id].lf_update;
                level = frame->segment_mode == SG_WEBP_VP8_SEGMENT_MODE_ABSOLUTE ? delta : level + delta;
            }
            level += frame->intra_filter_delta;
            if (mb->y_mode == SG_WEBP_VP8_MB_MODE_B_PRED)
                level += frame->subblock_filter_delta;
            level = sg_webp_clamp(level, 0, 63);
            if (!level)
                continue;
            interior = sharpness ? sg_webp_clamp(level >> (1 + (sharpness > 4)), 1, 9 - sharpness) : level;
            limit = 2 * level + interior;
            hev_limit = (level >= 15) + (level >= 40);
            sg_webp_vp8_filter_plane(frame->plane_y + sg_webp_vp8_calc_mb_offset(x, y, frame->luma_stride, 0), frame->luma_stride, 16, mb, limit, interior,
                                     hev_limit, simple);
            if (!simple) {
                int offset = sg_webp_vp8_calc_mb_offset(x, y, frame->chroma_stride, 1);
                sg_webp_vp8_filter_plane(frame->plane_u + offset, frame->chroma_stride, 8, mb, limit, interior, hev_limit, 0);
                sg_webp_vp8_filter_plane(frame->plane_v + offset, frame->chroma_stride, 8, mb, limit, interior, hev_limit, 0);
            }
        }
    }
}

static inline int sg_webp_chroma_sample(const uint8_t *row, const uint8_t *nearby, int x, int neighbor) {
    return (9 * row[x] + 3 * row[neighbor] + 3 * nearby[x] + nearby[neighbor] + 8) >> 4;
}

static sg_webp_pixel *sg_webp_vp8_rgba(const sg_webp_vp8_data *frame) {
    size_t size;
    sg_webp_pixel *pixels, *dst;
    int x, y, chroma_width = (frame->width + 1) / 2, chroma_height = (frame->height + 1) / 2;
    int stride = frame->chroma_stride;
    const uint8_t *luma = frame->plane_y + frame->luma_stride + 1;
    const uint8_t *u = frame->plane_u + stride + 1;
    const uint8_t *v = frame->plane_v + stride + 1;
    if (!sg_webp_pixel_bytes(frame->width, frame->height, &size))
        return NULL;
    pixels = (sg_webp_pixel *)malloc(size);
    if (!pixels)
        return NULL;
    dst = pixels;
    for (y = 0; y < frame->height; ++y) {
        int current = y / 2;
        int neighbor = sg_webp_clamp(current + ((y & 1) ? 1 : -1), 0, chroma_height - 1);
        const uint8_t *y_row = luma + y * frame->luma_stride;
        const uint8_t *u_row = u + current * stride, *u_near = u + neighbor * stride;
        const uint8_t *v_row = v + current * stride, *v_near = v + neighbor * stride;
        for (x = 0; x < frame->width; ++x) {
            int cx = x / 2;
            int nx = sg_webp_clamp(cx + ((x & 1) ? 1 : -1), 0, chroma_width - 1);
            int us = sg_webp_chroma_sample(u_row, u_near, cx, nx);
            int vs = sg_webp_chroma_sample(v_row, v_near, cx, nx);
            /* BT.601 with the fixed-point precision and rounding used by libwebp. */
            int ys = (y_row[x] * 19077) >> 8;
            int r = ys + ((vs * 26149) >> 8) - 14234;
            int g = ys - ((us * 6419) >> 8) - ((vs * 13320) >> 8) + 8708;
            int b = ys + ((us * 33050) >> 8) - 17685;
            dst->r = (uint8_t)sg_webp_clamp(sg_webp_floor_shift(r, 6), 0, 255);
            dst->g = (uint8_t)sg_webp_clamp(sg_webp_floor_shift(g, 6), 0, 255);
            dst->b = (uint8_t)sg_webp_clamp(sg_webp_floor_shift(b, 6), 0, 255);
            dst->a = 255;
            ++dst;
        }
    }
    return pixels;
}

static int sg_webp_vp8_decode_frame(sg_webp_vp8_data *frame, const uint8_t *bytes, size_t size, int width, int height) {
    int ok;
    memset(frame, 0, sizeof(*frame));
    frame->width = width;
    frame->height = height;
    frame->mbs_per_row = sg_webp_div_ceil(width, 16);
    frame->mbs_per_col = sg_webp_div_ceil(height, 16);
    frame->luma_width = frame->mbs_per_row * 16;
    frame->luma_height = frame->mbs_per_col * 16;
    frame->chroma_width = frame->mbs_per_row * 8;
    frame->chroma_height = frame->mbs_per_col * 8;
    frame->luma_stride = frame->luma_width + 5;
    frame->chroma_stride = frame->chroma_width + 1;
    ok = sg_webp_vp8_read_header(frame, bytes, size) && sg_webp_vp8_read_yuv_data(frame);
    if (ok)
        sg_webp_vp8_filter(frame);
    else {
        free(frame->plane_y);
        frame->plane_y = frame->plane_u = frame->plane_v = NULL;
    }
    free(frame->mb_infos);
    frame->mb_infos = NULL;
    return ok;
}

static sg_webp_pixel *sg_webp_decode_vp8(const uint8_t *bytes, size_t size, int width, int height) {
    sg_webp_vp8_data frame;
    sg_webp_pixel *result;
    if (!sg_webp_vp8_decode_frame(&frame, bytes, size, width, height))
        return NULL;
    result = sg_webp_vp8_rgba(&frame);
    free(frame.plane_y);
    return result;
}

#undef SG_WEBP_COUNT_OF
#undef SG_WEBP_VP8_COEFF_BAND_MAX
#undef SG_WEBP_VP8_NUM_DCT_CTXS
#undef SG_WEBP_VP8_QUANT_TABLE_SIZE
#undef SG_WEBP_VP8_MAX_SEGMENTS

/* Alpha, public readers, and lossless writer */

static int sg_webp_decode_alpha(const sg_webp_chunk *chunk, sg_webp_pixel *rgba, int width, int height) {
    const uint8_t *data = chunk->data + 1;
    unsigned compression = chunk->data[0] & 3u;
    unsigned filter = (chunk->data[0] >> 2) & 3u;
    size_t count = (size_t)width * (size_t)height;
    sg_webp_pixel *alpha = NULL;
    int x, y;
    if (compression == 0) {
        if (chunk->size - 1 != count)
            return 0;
    } else if (compression == 1) {
        alpha = sg_webp_decode_vp8l(data, chunk->size - 1, width, height);
        if (!alpha)
            return 0;
    } else {
        return 0;
    }
    for (y = 0; y < height; ++y) {
        for (x = 0; x < width; ++x) {
            size_t i = (size_t)y * (size_t)width + (size_t)x;
            int predictor = 0;
            if (filter) {
                if (y == 0)
                    predictor = x ? rgba[i - 1].a : 0;
                else if (x == 0 || filter == 2)
                    predictor = rgba[i - (size_t)width].a;
                else if (filter == 1)
                    predictor = rgba[i - 1].a;
                else
                    predictor = sg_webp_clamp(rgba[i - 1].a + rgba[i - (size_t)width].a - rgba[i - (size_t)width - 1].a, 0, 255);
            }
            rgba[i].a = (uint8_t)(predictor + (alpha ? alpha[i].g : data[i]));
        }
    }
    free(alpha);
    return 1;
}

static int sg_webp_dimensions(const sg_webp_container *container, int *width, int *height) {
    const uint8_t *data = container->image.data;
    if (container->lossless) {
        uint32_t header = sg_webp_le32(data + 1);
        if (data[0] != 0x2f || (header >> 29))
            return 0;
        *width = (int)(header & 0x3fff) + 1;
        *height = (int)((header >> 14) & 0x3fff) + 1;
    } else {
        unsigned tag = data[0];
        if ((tag & 1) || !(tag & 16) || ((tag >> 1) & 7) > 3 || sg_webp_le24(data + 3) != UINT32_C(0x2a019d))
            return 0;
        *width = data[6] | ((data[7] & 0x3f) << 8);
        *height = data[8] | ((data[9] & 0x3f) << 8);
        if (!*width || !*height)
            return 0;
    }
    return !container->canvas_width || (*width == container->canvas_width && *height == container->canvas_height);
}

static unsigned char *sg_webp_read_input(sg_webp_input *input, int *width, int *height) {
    sg_webp_container container;
    sg_webp_pixel *result = NULL;
    int w, h;
    memset(&container, 0, sizeof(container));
    if (sg_webp_parse_container(input, &container) && sg_webp_dimensions(&container, &w, &h)) {
        const sg_webp_chunk *image = &container.image;
        if (container.lossless)
            result = sg_webp_decode_vp8l(image->data + 5, image->size - 5, w, h);
        else
            result = sg_webp_decode_vp8(image->data, image->size, w, h);
        free(container.image.allocation);
        container.image.allocation = NULL;
        if (result && container.alpha.data && !sg_webp_decode_alpha(&container.alpha, result, w, h)) {
            free(result);
            result = NULL;
        }
        if (result) {
            if (width)
                *width = w;
            if (height)
                *height = h;
        }
    }
    free(container.image.allocation);
    free(container.alpha.allocation);
    return (unsigned char *)result;
}

unsigned char *sg_webp_read_from_memory(const void *data, size_t size, int *width, int *height) {
    sg_webp_input input = {(const uint8_t *)data, NULL, size};
    return data ? sg_webp_read_input(&input, width, height) : NULL;
}

unsigned char *sg_webp_read(const char *path, int *width, int *height) {
    sg_webp_input input = {NULL, NULL, SIZE_MAX};
    int w, h;
    unsigned char *pixels;
    if (!path || !(input.file = fopen(path, "rb")))
        return NULL;
    pixels = sg_webp_read_input(&input, &w, &h);
    if (fclose(input.file) != 0) {
        free(pixels);
        return NULL;
    }
    if (pixels) {
        if (width)
            *width = w;
        if (height)
            *height = h;
    }
    return pixels;
}

typedef struct {
    FILE *file;
    uint32_t value, length;
    unsigned bits;
    size_t used;
    int failed;
    uint8_t buffer[4096];
} sg_webp_writer;

static void sg_webp_writer_flush(sg_webp_writer *writer) {
    if (!writer->failed && fwrite(writer->buffer, 1, writer->used, writer->file) != writer->used)
        writer->failed = 1;
    writer->used = 0;
}

static void sg_webp_bits_write(sg_webp_writer *writer, unsigned value, unsigned count) {
    if (writer->failed)
        return;
    writer->value |= (uint32_t)value << writer->bits;
    writer->bits += count;
    while (writer->bits >= 8 && !writer->failed) {
        if (writer->length == SG_WEBP_MAX_RIFF_SIZE - 12) {
            writer->failed = 1;
            return;
        }
        writer->buffer[writer->used++] = (uint8_t)writer->value;
        ++writer->length;
        writer->value >>= 8;
        writer->bits -= 8;
        if (writer->used == sizeof(writer->buffer))
            sg_webp_writer_flush(writer);
    }
}

typedef struct {
    unsigned count;
    uint8_t first, second;
} sg_webp_literal_code;

static void sg_webp_write_simple_tree(sg_webp_writer *writer, unsigned first, unsigned second, unsigned count) {
    unsigned wide = first > 1;
    sg_webp_bits_write(writer, 1, 1); /* Simple tree. */
    sg_webp_bits_write(writer, count - 1, 1);
    sg_webp_bits_write(writer, wide, 1);
    sg_webp_bits_write(writer, first, wide ? 8 : 1);
    if (count == 2)
        sg_webp_bits_write(writer, second, 8);
}

static void sg_webp_write_literal_tree(sg_webp_writer *writer, sg_webp_literal_code code, int green) {
    if (code.count <= 2) {
        sg_webp_write_simple_tree(writer, code.first, code.second, code.count);
    } else {
        unsigned i;
        /* All 256 literals have length 8. A singleton code-length tree
           represents the repeated length without additional bits. */
        sg_webp_bits_write(writer, 0, 1);
        sg_webp_bits_write(writer, 12 - 4, 4); /* Length 8 is at index 11. */
        for (i = 0; i < 12; ++i)
            sg_webp_bits_write(writer, sg_webp_code_length_order[i] == 8, 3);
        sg_webp_bits_write(writer, (unsigned)green, 1);
        if (green) {
            /* Green has extra length symbols. Its literal codes fill the tree. */
            sg_webp_bits_write(writer, 3, 3); /* Read an 8-bit count. */
            sg_webp_bits_write(writer, 256 - 2, 8);
        }
    }
}

static unsigned sg_webp_reverse_byte(unsigned value) {
    value = ((value & 0x55) << 1) | ((value >> 1) & 0x55);
    value = ((value & 0x33) << 2) | ((value >> 2) & 0x33);
    return ((value & 15) << 4) | (value >> 4);
}

static void sg_webp_write_literal(sg_webp_writer *writer, sg_webp_literal_code code, unsigned value) {
    if (code.count == 2)
        sg_webp_bits_write(writer, value == code.second, 1);
    else if (code.count > 2)
        sg_webp_bits_write(writer, sg_webp_reverse_byte(value), 8);
}

static void sg_webp_le32_write(uint8_t *dst, uint32_t value) {
    dst[0] = (uint8_t)value;
    dst[1] = (uint8_t)(value >> 8);
    dst[2] = (uint8_t)(value >> 16);
    dst[3] = (uint8_t)(value >> 24);
}

int sg_webp_write(const char *path, const unsigned char *rgba, int width, int height) {
    static const unsigned order[4] = {1, 0, 2, 3}; /* Green, red, blue, alpha. */
    uint8_t header[20] = {'R', 'I', 'F', 'F', 0, 0, 0, 0, 'W', 'E', 'B', 'P', 'V', 'P', '8', 'L', 0, 0, 0, 0};
    sg_webp_literal_code codes[4];
    sg_webp_writer writer;
    size_t size, i;
    unsigned channel;
    int ok = 0;
    if (!path || !rgba || width > SG_WEBP_VP8L_MAX_DIMENSION || height > SG_WEBP_VP8L_MAX_DIMENSION || !sg_webp_pixel_bytes(width, height, &size))
        return 0;

    for (channel = 0; channel < 4; ++channel) {
        sg_webp_literal_code *code = &codes[channel];
        code->count = 1;
        code->first = rgba[channel];
        code->second = 0;
        for (i = 4; i < size; i += 4) {
            uint8_t value = rgba[i + channel];
            if (value == code->first)
                continue;
            if (code->count == 1) {
                code->second = value;
                code->count = 2;
            } else if (value != code->second) {
                code->count = 3;
                break;
            }
        }
        if (code->count == 2 && code->first > code->second) {
            uint8_t temp = code->first;
            code->first = code->second;
            code->second = temp;
        }
    }

    memset(&writer, 0, sizeof(writer));
    writer.file = fopen(path, "wb");
    if (!writer.file)
        return 0;
    if (fwrite(header, 1, sizeof(header), writer.file) == sizeof(header)) {
        sg_webp_bits_write(&writer, 0x2f, 8);
        sg_webp_bits_write(&writer, (unsigned)(width - 1), 14);
        sg_webp_bits_write(&writer, (unsigned)(height - 1), 14);
        sg_webp_bits_write(&writer, codes[3].count != 1 || codes[3].first != 255, 1);
        sg_webp_bits_write(&writer, 0, 6); /* Version, transform, color cache, entropy image. */
        for (channel = 0; channel < 4; ++channel)
            sg_webp_write_literal_tree(&writer, codes[order[channel]], channel == 0);
        sg_webp_write_simple_tree(&writer, 0, 0, 1); /* Unused distance tree. */
        for (i = 0; i < size && !writer.failed; i += 4) {
            for (channel = 0; channel < 4; ++channel)
                sg_webp_write_literal(&writer, codes[order[channel]], rgba[i + order[channel]]);
        }
        if (writer.bits && !writer.failed)
            sg_webp_bits_write(&writer, 0, 8 - writer.bits);
        sg_webp_writer_flush(&writer);

        if (!writer.failed && (!(writer.length & 1) || fputc(0, writer.file) != EOF)) {
            sg_webp_le32_write(header + 4, 12 + writer.length + (writer.length & 1));
            sg_webp_le32_write(header + 16, writer.length);
            /* Patch from the start so even wide RIFF sizes need no wide seek. */
            ok = fseek(writer.file, 0, SEEK_SET) == 0 && fwrite(header, 1, sizeof(header), writer.file) == sizeof(header);
        }
    }
    if (fclose(writer.file) != 0)
        return 0;
    return ok;
}

#undef SG_WEBP_MAX_RIFF_SIZE
#endif /* SG_WEBP_IMPLEMENTATION */

/*
MIT License

Copyright (c) 2026 Samuel Gomes

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.

Scalar VP8 code and the VP8L distance table are adapted from tiny-webp.
Fixed-point YUV conversion follows libwebp. Their notices follow.

Copyright (c) 2010, 2011, Google Inc. All rights reserved.
Copyright (c) 2025, justus2510

Redistribution and use in source and binary forms, with or without
modification, are permitted provided that the following conditions are
met:

  * Redistributions of source code must retain the above copyright
    notice, this list of conditions and the following disclaimer.

  * Redistributions in binary form must reproduce the above copyright
    notice, this list of conditions and the following disclaimer in
    the documentation and/or other materials provided with the
    distribution.

  * Neither the name of Google nor the names of its contributors may
    be used to endorse or promote products derived from this software
    without specific prior written permission.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
"AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
HOLDER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
(INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

The WebM Project distributes its libwebp implementation with the following
additional grant.

Additional IP Rights Grant (Patents)
------------------------------------

"These implementations" means the copyrightable works that implement the WebM
codecs distributed by Google as part of the WebM Project.

Google hereby grants to you a perpetual, worldwide, non-exclusive, no-charge,
royalty-free, irrevocable (except as stated in this section) patent license to
make, have made, use, offer to sell, sell, import, transfer, and otherwise
run, modify and propagate the contents of these implementations of WebM, where
such license applies only to those patent claims, both currently owned by
Google and acquired in the future, licensable by Google that are necessarily
infringed by these implementations of WebM. This grant does not include claims
that would be infringed only as a consequence of further modification of these
implementations. If you or your agent or exclusive licensee institute or order
or agree to the institution of patent litigation or any other patent
enforcement activity against any entity (including a cross-claim or
counterclaim in a lawsuit) alleging that any of these implementations of WebM
or any code incorporated within any of these implementations of WebM
constitute direct or contributory patent infringement, or inducement of
patent infringement, then any patent rights granted to you under this License
for these implementations of WebM shall terminate as of the date such
litigation is filed.
*/
