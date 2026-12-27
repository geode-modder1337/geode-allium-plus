
#include "TextStudioShape.hpp"
#include "TextStudioCore.hpp"

#include "third_party/ttfParser.h"
#include "third_party/earcut.hpp"

#include <Geode/utils/file.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <string>
#include <utility>
#include <vector>

using namespace geode::prelude;

namespace {
    constexpr int CURVE_STEPS = 12;

    struct PreviewPoint {
        double x = 0.0;
        double y = 0.0;
    };

    using PreviewRing = std::vector<PreviewPoint>;

    struct PreviewGlyph {
        std::vector<PreviewRing> rings;
    };

    double distanceSquared(
        PreviewPoint const& a,
        PreviewPoint const& b
    ) {
        double dx = a.x - b.x;
        double dy = a.y - b.y;

        return dx * dx + dy * dy;
    }

    double ringArea(PreviewRing const& ring) {
        double area = 0.0;

        for (std::size_t i = 0; i < ring.size(); ++i) {
            auto const& a = ring[i];
            auto const& b = ring[(i + 1) % ring.size()];

            area += a.x * b.y - b.x * a.y;
        }

        return area * 0.5;
    }

    bool pointInRing(
        PreviewPoint const& point,
        PreviewRing const& ring
    ) {
        if (ring.size() < 3) {
            return false;
        }

        bool inside = false;

        for (
            std::size_t i = 0, j = ring.size() - 1;
            i < ring.size();
            j = i++
        ) {
            auto const& a = ring[i];
            auto const& b = ring[j];

            bool crosses =
                ((a.y > point.y) != (b.y > point.y)) &&
                (
                    point.x <
                    (b.x - a.x) * (point.y - a.y) /
                    (
                        (b.y - a.y) == 0.0
                            ? 1e-12
                            : b.y - a.y
                    ) + a.x
                );

            if (crosses) {
                inside = !inside;
            }
        }

        return inside;
    }

    std::vector<std::uint32_t> decodeUTF8(
        std::string const& text
    ) {
        std::vector<std::uint32_t> result;

        for (std::size_t i = 0; i < text.size();) {
            unsigned char c =
                static_cast<unsigned char>(text[i]);

            std::uint32_t value = 0;
            std::size_t length = 1;

            if (c < 0x80) {
                value = c;
            }
            else if ((c & 0xE0) == 0xC0 && i + 1 < text.size()) {
                value = c & 0x1F;
                length = 2;
            }
            else if ((c & 0xF0) == 0xE0 && i + 2 < text.size()) {
                value = c & 0x0F;
                length = 3;
            }
            else if ((c & 0xF8) == 0xF0 && i + 3 < text.size()) {
                value = c & 0x07;
                length = 4;
            }
            else {
                result.push_back('?');
                ++i;
                continue;
            }

            bool valid = true;

            for (std::size_t j = 1; j < length; ++j) {
                unsigned char next =
                    static_cast<unsigned char>(text[i + j]);

                if ((next & 0xC0) != 0x80) {
                    valid = false;
                    break;
                }

                value = (value << 6) | (next & 0x3F);
            }

            if (!valid) {
                result.push_back('?');
                ++i;
            }
            else {
                result.push_back(value);
                i += length;
            }
        }

        return result;
    }

    PreviewPoint transformFontPoint(
        TTFFontParser::float_v2 const& point,
        double cursor,
        double baseline
    ) {
        return {
            cursor + point.x,
            baseline + point.y
        };
    }

    PreviewRing buildPath(
        TTFFontParser::Path const& path,
        double cursor,
        double baseline
    ) {
        PreviewRing ring;

        for (auto const& curve : path.geometry) {
            PreviewPoint start = transformFontPoint(
                curve.p0,
                cursor,
                baseline
            );

            if (curve.is_curve) {
                // Quadratic TTF segment:
                // p0 = start,
                // p1 = control point,
                // c = end point.
                PreviewPoint control = transformFontPoint(
                    curve.p1,
                    cursor,
                    baseline
                );

                PreviewPoint end = transformFontPoint(
                    curve.c,
                    cursor,
                    baseline
                );

                for (int step = 0; step < CURVE_STEPS; ++step) {
                    double t =
                        static_cast<double>(step) / CURVE_STEPS;

                    double u = 1.0 - t;

                    PreviewPoint point {
                        u * u * start.x +
                            2.0 * u * t * control.x +
                            t * t * end.x,

                        u * u * start.y +
                            2.0 * u * t * control.y +
                            t * t * end.y
                    };

                    ring.push_back(point);
                }
            }
            else {
                ring.push_back(start);
            }
        }

        if (ring.size() >= 3) {
            return ring;
        }

        return {};
    }

    bool buildPreviewGlyphs(
        TTFFontParser::FontData& font,
        std::string const& sourceText,
        std::vector<PreviewGlyph>& glyphs,
        double& minX,
        double& minY,
        double& maxX,
        double& maxY
    ) {
        glyphs.clear();

        auto codepoints = decodeUTF8(sourceText);

        if (
            codepoints.empty() ||
            font.meta_data.unitsPerEm == 0
        ) {
            return false;
        }

        std::vector<std::vector<std::uint32_t>> lines(1);

        for (auto cp : codepoints) {
            if (cp == '\n') {
                lines.emplace_back();
            }
            else {
                lines.back().push_back(cp);
            }
        }

        std::vector<double> lineWidths(lines.size(), 0.0);

        for (std::size_t line = 0; line < lines.size(); ++line) {
            double cursor = 0.0;
            TTFFontParser::Glyph const* previous = nullptr;

            for (auto cp : lines[line]) {
                auto it = font.glyphs.find(cp);

                if (it == font.glyphs.end()) {
                    it = font.glyphs.find('?');
                }

                if (it == font.glyphs.end()) {
                    continue;
                }

                auto const& glyph = it->second;

                if (previous && font.has_kearning_table) {
                    cursor += TTFFontParser::get_kearning_offset(
                        &font,
                        static_cast<std::uint32_t>(previous->glyph_index),
                        static_cast<std::uint32_t>(glyph.glyph_index)
                    );
                }

                cursor += glyph.advance_width;
                previous = &glyph;
            }

            lineWidths[line] = cursor;
        }

        double lineHeight =
            font.meta_data.Ascender -
            font.meta_data.Descender +
            font.meta_data.LineGap;

        if (lineHeight <= 0.0) {
            lineHeight = font.meta_data.unitsPerEm;
        }

        double totalHeight =
            lineHeight * static_cast<double>(lines.size() - 1);

        minX = std::numeric_limits<double>::max();
        minY = std::numeric_limits<double>::max();
        maxX = std::numeric_limits<double>::lowest();
        maxY = std::numeric_limits<double>::lowest();

        for (std::size_t line = 0; line < lines.size(); ++line) {
            double cursor = -lineWidths[line] * 0.5;

            double baseline =
                totalHeight * 0.5 -
                static_cast<double>(line) * lineHeight;

            TTFFontParser::Glyph const* previous = nullptr;

            for (auto cp : lines[line]) {
                auto it = font.glyphs.find(cp);

                if (it == font.glyphs.end()) {
                    it = font.glyphs.find('?');
                }

                if (it == font.glyphs.end()) {
                    continue;
                }

                auto const& sourceGlyph = it->second;

                if (previous && font.has_kearning_table) {
                    cursor += TTFFontParser::get_kearning_offset(
                        &font,
                        static_cast<std::uint32_t>(previous->glyph_index),
                        static_cast<std::uint32_t>(sourceGlyph.glyph_index)
                    );
                }

                PreviewGlyph glyph;

                for (auto const& path : sourceGlyph.path_list) {
                    auto ring = buildPath(
                        path,
                        cursor,
                        baseline
                    );

                    if (ring.size() < 3) {
                        continue;
                    }

                    double area = std::abs(ringArea(ring));

                    if (area < 0.01) {
                        continue;
                    }

                    for (auto const& point : ring) {
                        minX = std::min(minX, point.x);
                        minY = std::min(minY, point.y);
                        maxX = std::max(maxX, point.x);
                        maxY = std::max(maxY, point.y);
                    }

                    glyph.rings.push_back(std::move(ring));
                }

                if (!glyph.rings.empty()) {
                    glyphs.push_back(std::move(glyph));
                }

                cursor += sourceGlyph.advance_width;
                previous = &sourceGlyph;
            }
        }

        return
            !glyphs.empty() &&
            minX != std::numeric_limits<double>::max() &&
            maxX > minX &&
            maxY > minY;
    }

    void drawGlyph(
        cocos2d::CCDrawNode* node,
        PreviewGlyph const& glyph,
        double scale,
        double centerX,
        double centerY
    ) {
        if (!node || glyph.rings.empty()) {
            return;
        }

        std::vector<int> parents(glyph.rings.size(), -1);
        std::vector<int> depths(glyph.rings.size(), 0);
        std::vector<double> areas(glyph.rings.size(), 0.0);

        for (std::size_t i = 0; i < glyph.rings.size(); ++i) {
            areas[i] = std::abs(ringArea(glyph.rings[i]));
        }

        for (std::size_t i = 0; i < glyph.rings.size(); ++i) {
            double smallest = std::numeric_limits<double>::max();

            for (std::size_t j = 0; j < glyph.rings.size(); ++j) {
                if (i == j || areas[j] <= areas[i]) {
                    continue;
                }

                if (
                    pointInRing(
                        glyph.rings[i].front(),
                        glyph.rings[j]
                    ) &&
                    areas[j] < smallest
                ) {
                    smallest = areas[j];
                    parents[i] = static_cast<int>(j);
                }
            }
        }

        for (std::size_t i = 0; i < glyph.rings.size(); ++i) {
            int parent = parents[i];
            int guard = 0;

            while (
                parent >= 0 &&
                guard++ < static_cast<int>(glyph.rings.size())
            ) {
                ++depths[i];
                parent = parents[static_cast<std::size_t>(parent)];
            }
        }

        // Исправленный mapPoint: используем CCPoint напрямую,
        // без макроса ccp и без некорректного cocos2d::ccp.
        auto mapPoint = [&](PreviewPoint const& point) {
            return cocos2d::CCPoint{
                static_cast<float>((point.x - centerX) * scale),
                static_cast<float>((point.y - centerY) * scale)
            };
        };

        // Fill contours using Earcut, including inner holes.
        for (std::size_t outer = 0; outer < glyph.rings.size(); ++outer) {
            if (depths[outer] % 2 != 0) {
                continue;
            }

            using EarPoint = std::array<double, 2>;

            std::vector<std::vector<EarPoint>> polygon;
            std::vector<PreviewPoint> flattened;

            auto appendRing = [&](std::size_t index) {
                std::vector<EarPoint> earRing;
                earRing.reserve(glyph.rings[index].size());

                for (auto const& point : glyph.rings[index]) {
                    earRing.push_back({point.x, point.y});
                    flattened.push_back(point);
                }

                polygon.push_back(std::move(earRing));
            };

            appendRing(outer);

            for (std::size_t hole = 0; hole < glyph.rings.size(); ++hole) {
                if (
                    parents[hole] == static_cast<int>(outer) &&
                    depths[hole] == depths[outer] + 1
                ) {
                    appendRing(hole);
                }
            }

            auto indices = mapbox::earcut<std::uint32_t>(polygon);

            for (
                std::size_t i = 0;
                i + 2 < indices.size();
                i += 3
            ) {
                if (
                    indices[i] >= flattened.size() ||
                    indices[i + 1] >= flattened.size() ||
                    indices[i + 2] >= flattened.size()
                ) {
                    continue;
                }

                cocos2d::CCPoint triangle[3] = {
                    mapPoint(flattened[indices[i]]),
                    mapPoint(flattened[indices[i + 1]]),
                    mapPoint(flattened[indices[i + 2]])
                };

                node->drawPolygon(
                    triangle,
                    3,
                    ccc4f(0.30f, 0.78f, 1.0f, 0.85f),
                    0.f,
                    ccc4f(0.f, 0.f, 0.f, 0.f)
                );
            }
        }

        // Draw a thin, clean contour around each ring.
        for (auto const& ring : glyph.rings) {
            for (std::size_t i = 0; i < ring.size(); ++i) {
                node->drawSegment(
                    mapPoint(ring[i]),
                    mapPoint(ring[(i + 1) % ring.size()]),
                    0.75f,
                    ccc4f(0.78f, 0.94f, 1.0f, 0.95f)
                );
            }
        }
    }
}

bool textStudioDrawCleanFontPreview(
    cocos2d::CCDrawNode* node,
    std::string const& text,
    float width,
    float height
) {
    if (
        !node ||
        text.empty() ||
        width <= 12.f ||
        height <= 12.f
    ) {
        return false;
    }

    auto paths = text_studio::getFontPaths();
    int selected = text_studio::getSelectedFont();

    if (
        paths.empty() ||
        selected < 0 ||
        selected >= static_cast<int>(paths.size())
    ) {
        return false;
    }

    auto dataResult = utils::file::readBinary(
        asp::fs::Path{paths[selected]}
    );

    if (!dataResult) {
        return false;
    }

    auto data = std::move(dataResult).unwrap();

    if (data.empty()) {
        return false;
    }

    TTFFontParser::FontData font;

    if (
        TTFFontParser::parse_data(
            reinterpret_cast<char const*>(data.data()),
            &font
        ) != 0
    ) {
        return false;
    }

    std::vector<PreviewGlyph> glyphs;

    double minX = 0.0;
    double minY = 0.0;
    double maxX = 0.0;
    double maxY = 0.0;

    if (
        !buildPreviewGlyphs(
            font,
            text,
            glyphs,
            minX,
            minY,
            maxX,
            maxY
        )
    ) {
        return false;
    }

    double textWidth = maxX - minX;
    double textHeight = maxY - minY;

    if (textWidth <= 0.001 || textHeight <= 0.001) {
        return false;
    }

    double scale = std::min(
        (width - 24.f) / textWidth,
        (height - 14.f) / textHeight
    );

    if (!std::isfinite(scale) || scale <= 0.0) {
        return false;
    }

    double centerX = (minX + maxX) * 0.5;
    double centerY = (minY + maxY) * 0.5;

    for (auto const& glyph : glyphs) {
        drawGlyph(
            node,
            glyph,
            scale,
            centerX,
            centerY
        );
    }

    return true;
}
