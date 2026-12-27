//----------------------------------------------------------------------------------------------------------------------
// QB64-PE Color Glyph Renderer
//
// The COLR v1 part follows the OpenType specification:
// https://learn.microsoft.com/en-us/typography/opentype/spec/colr
//----------------------------------------------------------------------------------------------------------------------

#include "color_glyph.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

#include FT_COLOR_H
#include FT_OUTLINE_H
#include FT_TRUETYPE_TABLES_H

namespace ColorGlyph {
    namespace {
        constexpr auto Pi = 3.14159265358979323846f;
        constexpr auto MaxPaintDepth = 32;                // guards against cyclic paint graphs in broken fonts
        constexpr auto MaxPaintNodes = 20000;             // guards against fonts that fan out exponentially
        constexpr auto MaxBitmapSize = 4096;              // guards against absurd render sizes
        constexpr FT_UInt16 ForegroundPaletteIndex = 0xFFFFu;

        inline float FromFixed(FT_Fixed v) {
            return float(v) / 65536.0f;
        }

        inline float FromF2Dot14(FT_F2Dot14 v) {
            return float(v) / 16384.0f;
        }

        /// @brief A color with pre-multiplied alpha. Components are in the range 0 - 1
        struct Color {
            float r = 0.0f, g = 0.0f, b = 0.0f, a = 0.0f;
        };

        inline Color Scale(const Color &c, float s) {
            return {c.r * s, c.g * s, c.b * s, c.a * s};
        }

        inline Color Lerp(const Color &a, const Color &b, float t) {
            return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, a.a + (b.a - a.a) * t};
        }

        inline Color SourceOver(const Color &s, const Color &d) {
            auto k = 1.0f - s.a;
            return {s.r + d.r * k, s.g + d.g * k, s.b + d.b * k, s.a + d.a * k};
        }

        /// @brief 2D affine transform: x' = xx * x + xy * y + dx, y' = yx * x + yy * y + dy
        struct Matrix {
            float xx = 1.0f, xy = 0.0f, dx = 0.0f;
            float yx = 0.0f, yy = 1.0f, dy = 0.0f;

            /// @brief Returns the transform that applies `m` first, and then this
            Matrix operator*(const Matrix &m) const {
                return {xx * m.xx + xy * m.yx, xx * m.xy + xy * m.yy, xx * m.dx + xy * m.dy + dx,
                        yx * m.xx + yy * m.yx, yx * m.xy + yy * m.yy, yx * m.dx + yy * m.dy + dy};
            }

            void Apply(float x, float y, float &outX, float &outY) const {
                outX = xx * x + xy * y + dx;
                outY = yx * x + yy * y + dy;
            }

            bool Invert(Matrix &out) const {
                auto det = xx * yy - xy * yx;
                if (!std::isfinite(det) || std::fabs(det) < 1e-12f)
                    return false;
                auto k = 1.0f / det;
                out.xx = yy * k;
                out.xy = -xy * k;
                out.yx = -yx * k;
                out.yy = xx * k;
                out.dx = -(out.xx * dx + out.xy * dy);
                out.dy = -(out.yx * dx + out.yy * dy);
                return true;
            }

            static Matrix Translation(float x, float y) {
                return {1.0f, 0.0f, x, 0.0f, 1.0f, y};
            }

            /// @brief Applies `m` around a center point
            static Matrix Around(const Matrix &m, float cx, float cy) {
                return Translation(cx, cy) * m * Translation(-cx, -cy);
            }
        };

        /// @brief Clips drawing to the outline of a glyph
        struct Mask {
            int32_t left = 0, top = 0, right = 0, bottom = 0; // bounds of the non-zero area
            std::vector<uint8_t> coverage;
        };

        using Layer = std::vector<Color>;

        // ---- Blending (W3C Compositing and Blending Level 1) ----

        inline float Luminosity(const float c[3]) {
            return 0.3f * c[0] + 0.59f * c[1] + 0.11f * c[2];
        }

        void SetLuminosity(const float c[3], float l, float out[3]) {
            auto d = l - Luminosity(c);
            for (auto i = 0; i < 3; i++)
                out[i] = c[i] + d;
            auto lum = Luminosity(out);
            auto n = std::min({out[0], out[1], out[2]});
            auto x = std::max({out[0], out[1], out[2]});
            for (auto i = 0; i < 3; i++) {
                if (n < 0.0f && lum != n)
                    out[i] = lum + (out[i] - lum) * lum / (lum - n);
                if (x > 1.0f && x != lum)
                    out[i] = lum + (out[i] - lum) * (1.0f - lum) / (x - lum);
            }
        }

        inline float Saturation(const float c[3]) {
            return std::max({c[0], c[1], c[2]}) - std::min({c[0], c[1], c[2]});
        }

        void SetSaturation(const float c[3], float s, float out[3]) {
            auto n = std::min({c[0], c[1], c[2]});
            auto x = std::max({c[0], c[1], c[2]});
            for (auto i = 0; i < 3; i++)
                out[i] = x > n ? (c[i] - n) * s / (x - n) : 0.0f;
        }

        /// @brief Blends a single component. s and b are the source and backdrop without pre-multiplied alpha
        float BlendComponent(FT_Composite_Mode mode, float s, float b) {
            switch (mode) {
            case FT_COLR_COMPOSITE_SCREEN:
                return s + b - s * b;
            case FT_COLR_COMPOSITE_OVERLAY:
                return b <= 0.5f ? 2.0f * s * b : 1.0f - 2.0f * (1.0f - s) * (1.0f - b);
            case FT_COLR_COMPOSITE_DARKEN:
                return std::min(s, b);
            case FT_COLR_COMPOSITE_LIGHTEN:
                return std::max(s, b);
            case FT_COLR_COMPOSITE_COLOR_DODGE:
                return b <= 0.0f ? 0.0f : (s >= 1.0f ? 1.0f : std::min(1.0f, b / (1.0f - s)));
            case FT_COLR_COMPOSITE_COLOR_BURN:
                return b >= 1.0f ? 1.0f : (s <= 0.0f ? 0.0f : 1.0f - std::min(1.0f, (1.0f - b) / s));
            case FT_COLR_COMPOSITE_HARD_LIGHT:
                return s <= 0.5f ? 2.0f * s * b : 1.0f - 2.0f * (1.0f - s) * (1.0f - b);
            case FT_COLR_COMPOSITE_SOFT_LIGHT: {
                if (s <= 0.5f)
                    return b - (1.0f - 2.0f * s) * b * (1.0f - b);
                auto d = b <= 0.25f ? ((16.0f * b - 12.0f) * b + 4.0f) * b : std::sqrt(b);
                return b + (2.0f * s - 1.0f) * (d - b);
            }
            case FT_COLR_COMPOSITE_DIFFERENCE:
                return std::fabs(s - b);
            case FT_COLR_COMPOSITE_EXCLUSION:
                return s + b - 2.0f * s * b;
            case FT_COLR_COMPOSITE_MULTIPLY:
                return s * b;
            default:
                return s;
            }
        }

        Color Composite(FT_Composite_Mode mode, const Color &s, const Color &d) {
            auto porterDuff = [&](float fs, float fd) {
                return Color{std::min(1.0f, s.r * fs + d.r * fd), std::min(1.0f, s.g * fs + d.g * fd), std::min(1.0f, s.b * fs + d.b * fd),
                             std::min(1.0f, s.a * fs + d.a * fd)};
            };

            switch (mode) {
            case FT_COLR_COMPOSITE_CLEAR:
                return {};
            case FT_COLR_COMPOSITE_SRC:
                return s;
            case FT_COLR_COMPOSITE_DEST:
                return d;
            case FT_COLR_COMPOSITE_SRC_OVER:
                return SourceOver(s, d);
            case FT_COLR_COMPOSITE_DEST_OVER:
                return SourceOver(d, s);
            case FT_COLR_COMPOSITE_SRC_IN:
                return porterDuff(d.a, 0.0f);
            case FT_COLR_COMPOSITE_DEST_IN:
                return porterDuff(0.0f, s.a);
            case FT_COLR_COMPOSITE_SRC_OUT:
                return porterDuff(1.0f - d.a, 0.0f);
            case FT_COLR_COMPOSITE_DEST_OUT:
                return porterDuff(0.0f, 1.0f - s.a);
            case FT_COLR_COMPOSITE_SRC_ATOP:
                return porterDuff(d.a, 1.0f - s.a);
            case FT_COLR_COMPOSITE_DEST_ATOP:
                return porterDuff(1.0f - d.a, s.a);
            case FT_COLR_COMPOSITE_XOR:
                return porterDuff(1.0f - d.a, 1.0f - s.a);
            case FT_COLR_COMPOSITE_PLUS:
                return porterDuff(1.0f, 1.0f);
            default:
                break;
            }

            // The remaining modes blend the colors where both overlap, and are source-over elsewhere
            if (s.a <= 0.0f)
                return d;
            if (d.a <= 0.0f)
                return s;

            const float cs[3] = {s.r / s.a, s.g / s.a, s.b / s.a};
            const float cb[3] = {d.r / d.a, d.g / d.a, d.b / d.a};
            float mixed[3], tmp[3];

            switch (mode) {
            case FT_COLR_COMPOSITE_HSL_HUE:
                SetSaturation(cs, Saturation(cb), tmp);
                SetLuminosity(tmp, Luminosity(cb), mixed);
                break;
            case FT_COLR_COMPOSITE_HSL_SATURATION:
                SetSaturation(cb, Saturation(cs), tmp);
                SetLuminosity(tmp, Luminosity(cb), mixed);
                break;
            case FT_COLR_COMPOSITE_HSL_COLOR:
                SetLuminosity(cs, Luminosity(cb), mixed);
                break;
            case FT_COLR_COMPOSITE_HSL_LUMINOSITY:
                SetLuminosity(cb, Luminosity(cs), mixed);
                break;
            default:
                for (auto i = 0; i < 3; i++)
                    mixed[i] = BlendComponent(mode, cs[i], cb[i]);
            }

            auto both = s.a * d.a;
            auto ks = 1.0f - d.a, kd = 1.0f - s.a;
            return {s.r * ks + d.r * kd + both * mixed[0], s.g * ks + d.g * kd + both * mixed[1], s.b * ks + d.b * kd + both * mixed[2],
                    s.a + d.a - both};
        }

        // ---- Gradients ----

        struct ColorStop {
            float offset;
            Color color;
        };

        struct Gradient {
            FT_PaintExtend extend = FT_COLR_PAINT_EXTEND_PAD;
            std::vector<ColorStop> stops;

            Color At(float t) const {
                auto first = stops.front().offset, last = stops.back().offset;
                auto span = last - first;

                if (span <= 0.0f)
                    return t < first ? stops.front().color : stops.back().color;

                if (extend == FT_COLR_PAINT_EXTEND_REPEAT) {
                    auto u = (t - first) / span;
                    t = first + (u - std::floor(u)) * span;
                } else if (extend == FT_COLR_PAINT_EXTEND_REFLECT) {
                    auto u = std::fmod(std::fabs((t - first) / span), 2.0f);
                    t = first + (u > 1.0f ? 2.0f - u : u) * span;
                }

                if (t <= first)
                    return stops.front().color;
                if (t >= last)
                    return stops.back().color;

                for (size_t i = 1; i < stops.size(); i++) {
                    if (t < stops[i].offset) {
                        auto w = stops[i].offset - stops[i - 1].offset;
                        return w > 0.0f ? Lerp(stops[i - 1].color, stops[i].color, (t - stops[i - 1].offset) / w) : stops[i].color;
                    }
                }

                return stops.back().color;
            }
        };

        /// @brief Draws the paint graph of a single glyph onto a canvas
        class Painter {
          public:
            Painter(FT_Face face, int32_t width, int32_t height, uint32_t foreground)
                : face_(face), width_(width), height_(height), canvas_(size_t(width) * size_t(height)) {
                foreground_ = MakeColor(uint8_t(foreground >> 16), uint8_t(foreground >> 8), uint8_t(foreground), float(foreground >> 24) / 255.0f);

                FT_Palette_Data paletteData;
                if (!FT_Palette_Data_Get(face, &paletteData) && paletteData.num_palettes && !FT_Palette_Select(face, 0, &palette_) && palette_)
                    paletteSize_ = paletteData.num_palette_entries;
            }

            bool PaintColrV1(FT_UInt glyphIndex, const Matrix &matrix) {
                FT_OpaquePaint paint = {nullptr, 0};
                if (!FT_Get_Color_Glyph_Paint(face_, glyphIndex, FT_COLOR_NO_ROOT_TRANSFORM, &paint))
                    return false;

                Paint(paint, matrix, canvas_, nullptr, 0);
                return true;
            }

            bool PaintColrV0(FT_UInt glyphIndex, const Matrix &matrix) {
                FT_LayerIterator iterator;
                iterator.p = nullptr;
                FT_UInt layerGlyph, layerColor;
                auto painted = false;

                while (FT_Get_Color_Glyph_Layer(face_, glyphIndex, &layerGlyph, &layerColor, &iterator)) {
                    painted = true;
                    Mask mask;
                    if (RasterizeGlyph(layerGlyph, matrix, nullptr, mask))
                        FillSolid(ResolveColor(FT_UInt16(layerColor), 1.0f), canvas_, &mask);
                }

                return painted;
            }

            /// @brief Draws a bitmap with pre-multiplied BGRA pixels. `matrix` maps bitmap pixels to canvas pixels
            void PaintBitmap(const FT_Bitmap &bitmap, const Matrix &matrix) {
                Matrix inverse;
                if (!bitmap.buffer || !bitmap.width || !bitmap.rows || !matrix.Invert(inverse))
                    return;

                auto fetch = [&](int32_t x, int32_t y) {
                    if (x < 0 || y < 0 || x >= int32_t(bitmap.width) || y >= int32_t(bitmap.rows))
                        return Color{};
                    auto p = bitmap.buffer + ptrdiff_t(y) * bitmap.pitch + ptrdiff_t(x) * 4;
                    return Color{p[2] / 255.0f, p[1] / 255.0f, p[0] / 255.0f, p[3] / 255.0f};
                };

                auto stepX = std::fabs(inverse.xx), stepY = std::fabs(inverse.yy);

                for (int32_t y = 0; y < height_; y++) {
                    for (int32_t x = 0; x < width_; x++) {
                        float cx, cy;
                        inverse.Apply(float(x) + 0.5f, float(y) + 0.5f, cx, cy);
                        Color sum;

                        if (stepX > 1.0f || stepY > 1.0f) {
                            // Shrinking: average the source pixels weighted by how much of them is covered
                            auto hw = std::max(stepX, 1.0f) * 0.5f, hh = std::max(stepY, 1.0f) * 0.5f;
                            auto x0 = cx - hw, x1 = cx + hw, y0 = cy - hh, y1 = cy + hh;
                            if (x1 <= 0.0f || y1 <= 0.0f || x0 >= float(bitmap.width) || y0 >= float(bitmap.rows))
                                continue;
                            auto total = (x1 - x0) * (y1 - y0);
                            for (auto sy = int32_t(std::floor(y0)); float(sy) < y1; sy++) {
                                auto wy = std::min(y1, float(sy + 1)) - std::max(y0, float(sy));
                                for (auto sx = int32_t(std::floor(x0)); float(sx) < x1; sx++) {
                                    auto wx = std::min(x1, float(sx + 1)) - std::max(x0, float(sx));
                                    auto c = Scale(fetch(sx, sy), wx * wy / total);
                                    sum = {sum.r + c.r, sum.g + c.g, sum.b + c.b, sum.a + c.a};
                                }
                            }
                        } else {
                            // Enlarging: bilinear interpolation
                            auto fx = cx - 0.5f, fy = cy - 0.5f;
                            auto sx = int32_t(std::floor(fx)), sy = int32_t(std::floor(fy));
                            fx -= float(sx);
                            fy -= float(sy);
                            sum = Lerp(Lerp(fetch(sx, sy), fetch(sx + 1, sy), fx), Lerp(fetch(sx, sy + 1), fetch(sx + 1, sy + 1), fx), fy);
                        }

                        auto &dst = canvas_[size_t(y) * size_t(width_) + size_t(x)];
                        dst = SourceOver(sum, dst);
                    }
                }
            }

            bool UsesForeground() const {
                return usesForeground_;
            }

            void Export(std::vector<uint32_t> &pixels) const {
                auto toByte = [](float v) { return uint32_t(std::clamp(v * 255.0f + 0.5f, 0.0f, 255.0f)); };

                pixels.resize(canvas_.size());
                for (size_t i = 0; i < canvas_.size(); i++) {
                    auto &c = canvas_[i];
                    auto a = toByte(c.a);
                    pixels[i] = a ? (a << 24) | (toByte(c.r / c.a) << 16) | (toByte(c.g / c.a) << 8) | toByte(c.b / c.a) : 0u;
                }
            }

            /// @brief Rasterizes the outline of a glyph to a mask, and combines it with the clip if there is one
            /// @return False if there is nothing to draw
            bool RasterizeGlyph(FT_UInt glyphIndex, const Matrix &matrix, const Mask *clip, Mask &out) {
                if (FT_Load_Glyph(face_, glyphIndex, FT_LOAD_NO_SCALE | FT_LOAD_NO_BITMAP | FT_LOAD_NO_HINTING) ||
                    face_->glyph->format != FT_GLYPH_FORMAT_OUTLINE || face_->glyph->outline.n_points <= 0)
                    return false;

                auto &outline = face_->glyph->outline;
                for (auto i = 0; i < outline.n_points; i++) {
                    float x, y;
                    matrix.Apply(float(outline.points[i].x), float(outline.points[i].y), x, y);
                    // FreeType cannot rasterize coordinates that do not fit in 16 bits
                    outline.points[i].x = FT_Pos(std::lround(std::clamp(x, -16000.0f, 16000.0f) * 64.0f));
                    outline.points[i].y = FT_Pos(std::lround(std::clamp(float(height_) - y, -16000.0f, 16000.0f) * 64.0f));
                }

                FT_BBox box;
                FT_Outline_Get_CBox(&outline, &box);
                out.left = int32_t(std::clamp<FT_Pos>(box.xMin >> 6, 0, width_));
                out.right = int32_t(std::clamp<FT_Pos>((box.xMax + 63) >> 6, 0, width_));
                out.top = int32_t(std::clamp<FT_Pos>(height_ - ((box.yMax + 63) >> 6), 0, height_));
                out.bottom = int32_t(std::clamp<FT_Pos>(height_ - (box.yMin >> 6), 0, height_));

                if (clip) {
                    out.left = std::max(out.left, clip->left);
                    out.top = std::max(out.top, clip->top);
                    out.right = std::min(out.right, clip->right);
                    out.bottom = std::min(out.bottom, clip->bottom);
                }
                if (out.left >= out.right || out.top >= out.bottom)
                    return false;

                out.coverage.assign(canvas_.size(), 0);

                FT_Bitmap bitmap = {};
                bitmap.width = (unsigned)width_;
                bitmap.rows = (unsigned)height_;
                bitmap.pitch = width_;
                bitmap.buffer = out.coverage.data();
                bitmap.num_grays = 256;
                bitmap.pixel_mode = FT_PIXEL_MODE_GRAY;
                if (FT_Outline_Get_Bitmap(face_->glyph->library, &outline, &bitmap))
                    return false;

                if (clip) {
                    for (auto y = out.top; y < out.bottom; y++) {
                        for (auto x = out.left; x < out.right; x++) {
                            auto i = size_t(y) * size_t(width_) + size_t(x);
                            out.coverage[i] = uint8_t((unsigned(out.coverage[i]) * clip->coverage[i] + 127u) / 255u);
                        }
                    }
                }

                return true;
            }

          private:
            static Color MakeColor(uint8_t r, uint8_t g, uint8_t b, float a) {
                return {float(r) / 255.0f * a, float(g) / 255.0f * a, float(b) / 255.0f * a, a};
            }

            Color ResolveColor(FT_UInt16 index, float alpha) {
                alpha = std::clamp(alpha, 0.0f, 1.0f);

                if (index == ForegroundPaletteIndex) {
                    usesForeground_ = true;
                    return Scale(foreground_, alpha);
                }
                if (index >= paletteSize_)
                    return {};

                auto &c = palette_[index];
                return MakeColor(c.red, c.green, c.blue, float(c.alpha) / 255.0f * alpha);
            }

            /// @brief Calls shader(x, y) for every pixel in the clipped area, and draws the color that it returns
            template <typename Shader> void Fill(Layer &target, const Mask *clip, Shader shader) {
                auto left = clip ? clip->left : 0, right = clip ? clip->right : width_;
                auto top = clip ? clip->top : 0, bottom = clip ? clip->bottom : height_;

                for (auto y = top; y < bottom; y++) {
                    for (auto x = left; x < right; x++) {
                        auto i = size_t(y) * size_t(width_) + size_t(x);
                        auto coverage = clip ? float(clip->coverage[i]) / 255.0f : 1.0f;
                        if (coverage > 0.0f)
                            target[i] = SourceOver(Scale(shader(x, y), coverage), target[i]);
                    }
                }
            }

            void FillSolid(const Color &color, Layer &target, const Mask *clip) {
                Fill(target, clip, [&](int32_t, int32_t) { return color; });
            }

            bool LoadGradient(FT_ColorLine &line, Gradient &out) {
                out.extend = line.extend;
                FT_ColorStop stop;
                while (FT_Get_Colorline_Stops(face_, &stop, &line.color_stop_iterator))
                    out.stops.push_back({FromFixed(stop.stop_offset), ResolveColor(stop.color.palette_index, FromF2Dot14(stop.color.alpha))});
                std::stable_sort(out.stops.begin(), out.stops.end(), [](const ColorStop &a, const ColorStop &b) { return a.offset < b.offset; });
                return !out.stops.empty();
            }

            /// @brief Fills the clipped area using a gradient, where position(x, y, t) maps a point in font units to a gradient offset
            template <typename Position>
            void FillGradient(const Gradient &gradient, const Matrix &matrix, Layer &target, const Mask *clip, Position position) {
                Matrix inverse;
                if (!matrix.Invert(inverse))
                    return;

                Fill(target, clip, [&](int32_t px, int32_t py) {
                    float x, y, t;
                    inverse.Apply(float(px) + 0.5f, float(py) + 0.5f, x, y);
                    return position(x, y, t) ? gradient.At(t) : Color{};
                });
            }

            void PaintLinear(FT_PaintLinearGradient &paint, const Matrix &matrix, Layer &target, const Mask *clip) {
                Gradient gradient;
                if (!LoadGradient(paint.colorline, gradient))
                    return;

                auto x0 = FromFixed(paint.p0.x), y0 = FromFixed(paint.p0.y);
                auto x1 = FromFixed(paint.p1.x) - x0, y1 = FromFixed(paint.p1.y) - y0;
                auto x2 = FromFixed(paint.p2.x) - x0, y2 = FromFixed(paint.p2.y) - y0;

                // p2 rotates the gradient: project p1 onto the line perpendicular to p0 - p2
                auto nx = y2, ny = -x2;
                auto length = nx * nx + ny * ny;
                if (length <= 0.0f || std::fabs(x1 * y2 - y1 * x2) <= 0.0f)
                    return; // the specification says that a degenerate gradient is not painted
                auto k = (x1 * nx + y1 * ny) / length;
                nx *= k;
                ny *= k;
                auto scale = 1.0f / (nx * nx + ny * ny);

                FillGradient(gradient, matrix, target, clip, [=](float x, float y, float &t) {
                    t = ((x - x0) * nx + (y - y0) * ny) * scale;
                    return true;
                });
            }

            void PaintRadial(FT_PaintRadialGradient &paint, const Matrix &matrix, Layer &target, const Mask *clip) {
                Gradient gradient;
                if (!LoadGradient(paint.colorline, gradient))
                    return;

                auto x0 = FromFixed(paint.c0.x), y0 = FromFixed(paint.c0.y), r0 = FromFixed(paint.r0);
                auto dx = FromFixed(paint.c1.x) - x0, dy = FromFixed(paint.c1.y) - y0, dr = FromFixed(paint.r1) - r0;
                auto a = dx * dx + dy * dy - dr * dr;

                // Find the largest t where the circle at t touches the point and has a radius that is not negative
                FillGradient(gradient, matrix, target, clip, [=](float x, float y, float &t) {
                    auto px = x - x0, py = y - y0;
                    auto b = px * dx + py * dy + r0 * dr;
                    auto c = px * px + py * py - r0 * r0;

                    if (std::fabs(a) < 1e-6f) {
                        if (std::fabs(b) < 1e-6f)
                            return false;
                        t = c / (2.0f * b);
                        return r0 + t * dr >= 0.0f;
                    }

                    auto discriminant = b * b - a * c;
                    if (discriminant < 0.0f)
                        return false;
                    auto root = std::sqrt(discriminant);
                    auto t0 = (b + root) / a, t1 = (b - root) / a;
                    if (t0 < t1)
                        std::swap(t0, t1);
                    t = r0 + t0 * dr >= 0.0f ? t0 : t1;
                    return r0 + t * dr >= 0.0f;
                });
            }

            void PaintSweep(FT_PaintSweepGradient &paint, const Matrix &matrix, Layer &target, const Mask *clip) {
                Gradient gradient;
                if (!LoadGradient(paint.colorline, gradient))
                    return;

                auto cx = FromFixed(paint.center.x), cy = FromFixed(paint.center.y);
                // Angles are stored as multiples of 180 degrees
                auto start = FromFixed(paint.start_angle) * Pi, end = FromFixed(paint.end_angle) * Pi;
                if (std::fabs(end - start) < 1e-6f)
                    return;

                FillGradient(gradient, matrix, target, clip, [=](float x, float y, float &t) {
                    auto angle = std::atan2(y - cy, x - cx);
                    if (angle < 0.0f)
                        angle += 2.0f * Pi;
                    t = (angle - start) / (end - start);
                    return true;
                });
            }

            void Paint(const FT_OpaquePaint &opaque, const Matrix &matrix, Layer &target, const Mask *clip, int32_t depth) {
                FT_COLR_Paint paint;
                if (depth > MaxPaintDepth || ++nodes_ > MaxPaintNodes || !FT_Get_Paint(face_, opaque, &paint))
                    return;

                auto &u = paint.u;
                switch (paint.format) {
                case FT_COLR_PAINTFORMAT_COLR_LAYERS: {
                    FT_OpaquePaint layer = {nullptr, 0};
                    while (FT_Get_Paint_Layers(face_, &u.colr_layers.layer_iterator, &layer))
                        Paint(layer, matrix, target, clip, depth + 1);
                } break;

                case FT_COLR_PAINTFORMAT_SOLID:
                    FillSolid(ResolveColor(u.solid.color.palette_index, FromF2Dot14(u.solid.color.alpha)), target, clip);
                    break;

                case FT_COLR_PAINTFORMAT_LINEAR_GRADIENT:
                    PaintLinear(u.linear_gradient, matrix, target, clip);
                    break;

                case FT_COLR_PAINTFORMAT_RADIAL_GRADIENT:
                    PaintRadial(u.radial_gradient, matrix, target, clip);
                    break;

                case FT_COLR_PAINTFORMAT_SWEEP_GRADIENT:
                    PaintSweep(u.sweep_gradient, matrix, target, clip);
                    break;

                case FT_COLR_PAINTFORMAT_GLYPH: {
                    Mask mask;
                    if (RasterizeGlyph(u.glyph.glyphID, matrix, clip, mask))
                        Paint(u.glyph.paint, matrix, target, &mask, depth + 1);
                } break;

                case FT_COLR_PAINTFORMAT_COLR_GLYPH: {
                    FT_OpaquePaint child = {nullptr, 0};
                    if (FT_Get_Color_Glyph_Paint(face_, u.colr_glyph.glyphID, FT_COLOR_NO_ROOT_TRANSFORM, &child))
                        Paint(child, matrix, target, clip, depth + 1);
                } break;

                case FT_COLR_PAINTFORMAT_TRANSFORM: {
                    auto &t = u.transform.affine;
                    Matrix m = {FromFixed(t.xx), FromFixed(t.xy), FromFixed(t.dx), FromFixed(t.yx), FromFixed(t.yy), FromFixed(t.dy)};
                    Paint(u.transform.paint, matrix * m, target, clip, depth + 1);
                } break;

                case FT_COLR_PAINTFORMAT_TRANSLATE:
                    Paint(u.translate.paint, matrix * Matrix::Translation(FromFixed(u.translate.dx), FromFixed(u.translate.dy)), target, clip, depth + 1);
                    break;

                case FT_COLR_PAINTFORMAT_SCALE: {
                    Matrix m = {FromFixed(u.scale.scale_x), 0.0f, 0.0f, 0.0f, FromFixed(u.scale.scale_y), 0.0f};
                    Paint(u.scale.paint, matrix * Matrix::Around(m, FromFixed(u.scale.center_x), FromFixed(u.scale.center_y)), target, clip, depth + 1);
                } break;

                case FT_COLR_PAINTFORMAT_ROTATE: {
                    auto angle = FromFixed(u.rotate.angle) * Pi;
                    auto s = std::sin(angle), c = std::cos(angle);
                    Matrix m = {c, -s, 0.0f, s, c, 0.0f};
                    Paint(u.rotate.paint, matrix * Matrix::Around(m, FromFixed(u.rotate.center_x), FromFixed(u.rotate.center_y)), target, clip, depth + 1);
                } break;

                case FT_COLR_PAINTFORMAT_SKEW: {
                    Matrix m = {1.0f, -std::tan(FromFixed(u.skew.x_skew_angle) * Pi), 0.0f, std::tan(FromFixed(u.skew.y_skew_angle) * Pi), 1.0f, 0.0f};
                    Paint(u.skew.paint, matrix * Matrix::Around(m, FromFixed(u.skew.center_x), FromFixed(u.skew.center_y)), target, clip, depth + 1);
                } break;

                case FT_COLR_PAINTFORMAT_COMPOSITE: {
                    Layer backdrop(canvas_.size()), source(canvas_.size());
                    Paint(u.composite.backdrop_paint, matrix, backdrop, nullptr, depth + 1);
                    Paint(u.composite.source_paint, matrix, source, nullptr, depth + 1);
                    Fill(target, clip, [&](int32_t x, int32_t y) {
                        auto i = size_t(y) * size_t(width_) + size_t(x);
                        return Composite(u.composite.composite_mode, source[i], backdrop[i]);
                    });
                } break;

                default:
                    break;
                }
            }

            FT_Face face_;
            int32_t width_, height_;
            Layer canvas_;
            Color foreground_;
            FT_Color *palette_ = nullptr;
            uint32_t paletteSize_ = 0;
            bool usesForeground_ = false;
            int32_t nodes_ = 0;
        };

        /// @brief The vertical extents and advance of a glyph in em units
        struct Metrics {
            float ascent, descent, advance;
        };

        bool HasBitmaps(FT_Face face) {
            return FT_HAS_FIXED_SIZES(face) && FT_HAS_COLOR(face);
        }

        /// @brief Selects an embedded bitmap size while it is in scope
        class StrikeSelector {
          public:
            StrikeSelector(FT_Face face, float pixelsPerEm) : face_(face) {
                // Shrinking looks better than enlarging, so take the smallest size that is large enough
                auto best = -1;
                for (auto i = 0; i < face->num_fixed_sizes; i++) {
                    auto size = PixelsPerEm(i);
                    if (size <= 0.0f)
                        continue;
                    auto bestSize = best < 0 ? 0.0f : PixelsPerEm(best);
                    if (best < 0 || (bestSize < pixelsPerEm ? size > bestSize : (size >= pixelsPerEm && size < bestSize)))
                        best = i;
                }

                savedX_ = face->size->metrics.x_ppem;
                savedY_ = face->size->metrics.y_ppem;
                if (best >= 0 && !FT_Select_Size(face, best)) {
                    selected_ = true;
                    pixelsPerEm_ = PixelsPerEm(best);
                }
            }

            ~StrikeSelector() {
                if (selected_ && FT_IS_SCALABLE(face_) && savedY_)
                    FT_Set_Pixel_Sizes(face_, savedX_, savedY_);
            }

            StrikeSelector(const StrikeSelector &) = delete;
            StrikeSelector &operator=(const StrikeSelector &) = delete;

            explicit operator bool() const {
                return selected_;
            }

            float PixelsPerEm() const {
                return pixelsPerEm_;
            }

          private:
            float PixelsPerEm(int32_t i) const {
                return float(face_->available_sizes[i].y_ppem) / 64.0f;
            }

            FT_Face face_;
            FT_UInt savedX_ = 0, savedY_ = 0;
            bool selected_ = false;
            float pixelsPerEm_ = 0.0f;
        };

        Metrics GetMetrics(FT_Face face, FT_UInt glyphIndex) {
            Metrics m = {1.0f, 0.0f, 1.0f};
            auto unitsPerEm = 1000.0f;
            if (auto extents = GetLineExtents(face); extents.unitsPerEm > 0) {
                unitsPerEm = float(extents.unitsPerEm);
                m.ascent = float(extents.ascent) / unitsPerEm;
                m.descent = float(extents.descent) / unitsPerEm;
            }

            if (FT_IS_SCALABLE(face)) {
                if (!FT_Load_Glyph(face, glyphIndex, FT_LOAD_NO_SCALE | FT_LOAD_NO_BITMAP | FT_LOAD_NO_HINTING))
                    m.advance = float(face->glyph->metrics.horiAdvance) / unitsPerEm;
            } else if (StrikeSelector strike(face, 0.0f); strike) {
                if (!FT_Load_Glyph(face, glyphIndex, FT_LOAD_COLOR))
                    m.advance = float(face->glyph->metrics.horiAdvance) / 64.0f / strike.PixelsPerEm();
            }

            return m;
        }

        /// @brief Renders a glyph to a canvas where the pen is at (originX, originY)
        bool RenderCanvas(FT_Face face, FT_UInt glyphIndex, float pixelsPerEm, float originX, float originY, int32_t width, int32_t height, uint32_t foreground,
                          Bitmap &out) {
            if (width < 1 || height < 1 || width > MaxBitmapSize || height > MaxBitmapSize)
                return false;

            Painter painter(face, width, height, foreground);
            auto painted = false;

            if (FT_HAS_COLOR(face) && FT_IS_SCALABLE(face)) {
                auto scale = pixelsPerEm / float(face->units_per_EM);
                Matrix matrix = {scale, 0.0f, originX, 0.0f, -scale, originY};
                painted = painter.PaintColrV1(glyphIndex, matrix) || painter.PaintColrV0(glyphIndex, matrix);
            }

            if (!painted && HasBitmaps(face)) {
                StrikeSelector strike(face, pixelsPerEm);
                if (strike && !FT_Load_Glyph(face, glyphIndex, FT_LOAD_COLOR) && face->glyph->format == FT_GLYPH_FORMAT_BITMAP &&
                    face->glyph->bitmap.pixel_mode == FT_PIXEL_MODE_BGRA) {
                    auto scale = pixelsPerEm / strike.PixelsPerEm();
                    Matrix matrix = {scale, 0.0f, originX + float(face->glyph->bitmap_left) * scale, 0.0f, scale,
                                     originY - float(face->glyph->bitmap_top) * scale};
                    painter.PaintBitmap(face->glyph->bitmap, matrix);
                    painted = true;
                }
            }

            if (!painted)
                return false;

            out.width = width;
            out.height = height;
            out.usesForeground = painter.UsesForeground();
            painter.Export(out.pixels);
            return true;
        }

        /// @brief Removes the fully transparent border of a bitmap
        void Trim(Bitmap &bitmap) {
            int32_t left = bitmap.width, right = 0, top = bitmap.height, bottom = 0;
            for (int32_t y = 0; y < bitmap.height; y++) {
                for (int32_t x = 0; x < bitmap.width; x++) {
                    if (bitmap.pixels[size_t(y) * size_t(bitmap.width) + size_t(x)] >> 24) {
                        left = std::min(left, x);
                        right = std::max(right, x + 1);
                        top = std::min(top, y);
                        bottom = std::max(bottom, y + 1);
                    }
                }
            }

            if (left >= right) { // an empty glyph still needs a bitmap
                left = top = 0;
                right = bottom = 1;
            }

            std::vector<uint32_t> trimmed;
            trimmed.reserve(size_t(right - left) * size_t(bottom - top));
            for (auto y = top; y < bottom; y++) {
                auto row = bitmap.pixels.begin() + ptrdiff_t(y) * bitmap.width;
                trimmed.insert(trimmed.end(), row + left, row + right);
            }

            bitmap.pixels.swap(trimmed);
            bitmap.left += left;
            bitmap.top -= top;
            bitmap.width = right - left;
            bitmap.height = bottom - top;
        }

        /// @brief Calculates the size and pen position that centers a glyph in a box
        void FitToBox(const Metrics &m, int32_t width, int32_t height, float &pixelsPerEm, float &originX, float &originY) {
            auto advance = m.advance > 0.0f ? m.advance : 1.0f;
            auto lineHeight = std::max(m.ascent + m.descent, 0.01f);
            pixelsPerEm = std::min(float(width) / advance, float(height) / lineHeight);
            originX = (float(width) - advance * pixelsPerEm) * 0.5f;
            originY = (float(height) - lineHeight * pixelsPerEm) * 0.5f + m.ascent * pixelsPerEm;
        }
    } // namespace

    LineExtents GetLineExtents(FT_Face face) {
        LineExtents e;

        // FreeType does not set these for fonts that only have bitmaps, so read them from the tables
        auto head = static_cast<TT_Header *>(FT_Get_Sfnt_Table(face, FT_SFNT_HEAD));
        auto hhea = static_cast<TT_HoriHeader *>(FT_Get_Sfnt_Table(face, FT_SFNT_HHEA));
        auto os2 = static_cast<TT_OS2 *>(FT_Get_Sfnt_Table(face, FT_SFNT_OS2));
        e.unitsPerEm = face->units_per_EM ? face->units_per_EM : head ? head->Units_Per_EM : 0;
        if (!e.unitsPerEm)
            return {};

        if (face->ascender > face->descender) {
            e.ascent = face->ascender;
            e.descent = -face->descender;
        } else if (hhea && hhea->Ascender > hhea->Descender) {
            e.ascent = hhea->Ascender;
            e.descent = -hhea->Descender;
        } else {
            e.ascent = e.unitsPerEm;
        }

        // The glyphs of some fonts (e.g. Segoe UI Emoji) are higher than a line. These are the limits that Windows uses for clipping. Some fonts have nonsense
        // in there, so this ignores very large values
        if (os2 && os2->version != 0xFFFFu && int32_t(os2->usWinAscent) + int32_t(os2->usWinDescent) <= e.unitsPerEm * 2) {
            e.ascent = std::max<int32_t>(e.ascent, os2->usWinAscent);
            e.descent = std::max<int32_t>(e.descent, os2->usWinDescent);
        }

        return e;
    }

    bool IsColorFont(FT_Face face) {
        return face && FT_HAS_COLOR(face);
    }

    bool Render(FT_Face face, FT_UInt glyphIndex, float pixelsPerEm, uint32_t foreground, Bitmap &out) {
        if (!IsColorFont(face) || !(pixelsPerEm > 0.0f))
            return false;

        auto metrics = GetMetrics(face, glyphIndex);
        auto margin = pixelsPerEm * 0.25f + 1.0f; // glyphs may stick out of their nominal box
        auto left = int32_t(std::ceil(margin));
        auto top = int32_t(std::ceil(metrics.ascent * pixelsPerEm + margin));
        auto width = left + int32_t(std::ceil(std::max(metrics.advance, 0.0f) * pixelsPerEm + margin));
        auto height = top + int32_t(std::ceil(std::max(metrics.descent, 0.0f) * pixelsPerEm + margin));

        if (!RenderCanvas(face, glyphIndex, pixelsPerEm, float(left), float(top), width, height, foreground, out))
            return false;

        out.left = -left;
        out.top = top;
        out.advance = int32_t(std::lround(metrics.advance * pixelsPerEm));
        Trim(out);
        return true;
    }

    bool RenderToBox(FT_Face face, FT_UInt glyphIndex, int32_t width, int32_t height, uint32_t foreground, Bitmap &out) {
        if (!IsColorFont(face) || width < 1 || height < 1)
            return false;

        float pixelsPerEm, originX, originY;
        FitToBox(GetMetrics(face, glyphIndex), width, height, pixelsPerEm, originX, originY);
        out.left = 0;
        out.top = height;
        out.advance = width;
        return RenderCanvas(face, glyphIndex, pixelsPerEm, originX, originY, width, height, foreground, out);
    }

    bool RenderOutlineToBox(FT_Face face, FT_UInt glyphIndex, int32_t width, int32_t height, std::vector<uint8_t> &coverage) {
        if (!face || !FT_IS_SCALABLE(face) || width < 1 || height < 1 || width > MaxBitmapSize || height > MaxBitmapSize)
            return false;

        float pixelsPerEm, originX, originY;
        FitToBox(GetMetrics(face, glyphIndex), width, height, pixelsPerEm, originX, originY);
        auto scale = pixelsPerEm / float(face->units_per_EM);
        Matrix matrix = {scale, 0.0f, originX, 0.0f, -scale, originY};

        Painter painter(face, width, height, 0xFFFFFFFFu);
        Mask mask;
        if (!painter.RasterizeGlyph(glyphIndex, matrix, nullptr, mask))
            return false;

        coverage = std::move(mask.coverage);
        return true;
    }
} // namespace ColorGlyph
