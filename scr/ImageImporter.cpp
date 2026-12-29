#include "ImageImporter.hpp"
#include "third_party/stb_image.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <map>
#include <numeric>
#include <queue>
#include <utility>
#include <unordered_map>
#include <vector>

using namespace geode::prelude;

namespace image_importer {

void cancelPreview();
void updatePreview();

namespace {

constexpr int TRIANGLE_ID = 693;
constexpr int COLOR_ID = 999;
constexpr float HANDLE_RADIUS = 13.f;

struct Point {
    double x = 0.0;
    double y = 0.0;

    Point operator+(Point const& p) const {
        return {x + p.x, y + p.y};
    }

    Point operator-(Point const& p) const {
        return {x - p.x, y - p.y};
    }

    Point operator*(double v) const {
        return {x * v, y * v};
    }
};

struct Color {
    float r = 0.f;
    float g = 0.f;
    float b = 0.f;
    float a = 1.f;
};

struct Triangle {
    std::array<Point, 3> p;
    Color color;
};

struct Image {
    int width = 0;
    int height = 0;
    std::vector<std::uint8_t> pixels;
};

struct State {
    bool active = false;
    int selected = -1;
    Point last;

    Image image;
    std::vector<Triangle> triangles;

    std::array<Point, 8> box{};
    std::array<Point, 8> originalBox{};
    Point translation{};

    CCDrawNode* preview = nullptr;
    LevelEditorLayer* editor = nullptr;

    int requestedCount = 2400;
    bool removeBackground = false;
};

State g_state;

Color pixel(Image const& image, int x, int y) {
    x = std::clamp(x, 0, image.width - 1);
    y = std::clamp(y, 0, image.height - 1);

    std::size_t i =
        (static_cast<std::size_t>(y) * image.width + x) * 4;

    return {
        static_cast<float>(image.pixels[i]),
        static_cast<float>(image.pixels[i + 1]),
        static_cast<float>(image.pixels[i + 2]),
        static_cast<float>(image.pixels[i + 3]) / 255.f
    };
}

bool decodeImage(
    std::vector<std::uint8_t> const& bytes,
    Image& image
) {
    if (bytes.empty() || bytes.size() > 64ull * 1024ull * 1024ull) {
        return false;
    }

    int width = 0;
    int height = 0;
    int components = 0;

    auto decoded = stbi_load_from_memory(
        bytes.data(),
        static_cast<int>(bytes.size()),
        &width,
        &height,
        &components,
        4
    );

    if (!decoded) return false;

    if (
        width <= 0 || height <= 0 ||
        width > 4096 || height > 4096
    ) {
        stbi_image_free(decoded);
        return false;
    }

    double scale = std::min(
        1.0,
        180.0 / static_cast<double>(std::max(width, height))
    );

    image.width = std::max(1, static_cast<int>(width * scale));
    image.height = std::max(1, static_cast<int>(height * scale));

    image.pixels.resize(
        static_cast<std::size_t>(image.width) *
        image.height * 4
    );

    for (int y = 0; y < image.height; ++y) {
        for (int x = 0; x < image.width; ++x) {
            int sx = std::clamp(
                static_cast<int>((x + 0.5) * width / image.width),
                0,
                width - 1
            );

            int sy = std::clamp(
                static_cast<int>((y + 0.5) * height / image.height),
                0,
                height - 1
            );

            std::size_t src =
                (static_cast<std::size_t>(sy) * width + sx) * 4;

            std::size_t dst =
                (static_cast<std::size_t>(y) * image.width + x) * 4;

            for (int c = 0; c < 4; ++c) {
                image.pixels[dst + c] = decoded[src + c];
            }
        }
    }

    stbi_image_free(decoded);
    return true;
}

void removeBorder(Image& image) {
    if (image.width < 2 || image.height < 2) return;

    Color ref = pixel(image, 0, 0);
    if (ref.a < 0.05f) return;

    std::vector<int> queue;
    std::vector<bool> visited(
        static_cast<std::size_t>(image.width) * image.height,
        false
    );

    auto add = [&](int x, int y) {
        if (
            x < 0 || y < 0 ||
            x >= image.width || y >= image.height
        ) return;

        int index = y * image.width + x;
        if (visited[index]) return;

        Color c = pixel(image, x, y);
        float dr = c.r - ref.r;
        float dg = c.g - ref.g;
        float db = c.b - ref.b;

        if (
            c.a < 0.05f ||
            std::sqrt(dr * dr + dg * dg + db * db) > 48.f
        ) return;

        visited[index] = true;
        queue.push_back(index);
    };

    for (int x = 0; x < image.width; ++x) {
        add(x, 0);
        add(x, image.height - 1);
    }

    for (int y = 0; y < image.height; ++y) {
        add(0, y);
        add(image.width - 1, y);
    }

    constexpr int dx[] = {1, -1, 0, 0};
    constexpr int dy[] = {0, 0, 1, -1};

    for (std::size_t i = 0; i < queue.size(); ++i) {
        int index = queue[i];
        int x = index % image.width;
        int y = index / image.width;

        image.pixels[static_cast<std::size_t>(index) * 4 + 3] = 0;

        for (int d = 0; d < 4; ++d) {
            add(x + dx[d], y + dy[d]);
        }
    }
}

Color averageTriangleColor(
    Image const& image,
    Point const& a,
    Point const& b,
    Point const& c
) {
    int minX = std::clamp(
        static_cast<int>(std::floor(std::min({a.x, b.x, c.x}))),
        0,
        image.width - 1
    );

    int maxX = std::clamp(
        static_cast<int>(std::ceil(std::max({a.x, b.x, c.x}))) - 1,
        0,
        image.width - 1
    );

    int minY = std::clamp(
        static_cast<int>(std::floor(std::min({a.y, b.y, c.y}))),
        0,
        image.height - 1
    );

    int maxY = std::clamp(
        static_cast<int>(std::ceil(std::max({a.y, b.y, c.y}))) - 1,
        0,
        image.height - 1
    );

    auto cross = [](Point const& p1, Point const& p2, Point const& p) {
        return (p2.x - p1.x) * (p.y - p1.y)
             - (p2.y - p1.y) * (p.x - p1.x);
    };

    double signedArea = cross(a, b, c);

    if (std::abs(signedArea) < 0.000001) {
        return pixel(
            image,
            static_cast<int>((a.x + b.x + c.x) / 3.0),
            static_cast<int>((a.y + b.y + c.y) / 3.0)
        );
    }

    double sumR = 0.0;
    double sumG = 0.0;
    double sumB = 0.0;
    double sumA = 0.0;
    int samples = 0;

    for (int y = minY; y <= maxY; ++y) {
        for (int x = minX; x <= maxX; ++x) {
            Point sample{x + 0.5, y + 0.5};

            double c1 = cross(a, b, sample);
            double c2 = cross(b, c, sample);
            double c3 = cross(c, a, sample);

            bool inside = signedArea > 0.0
                ? (c1 >= -0.0001 && c2 >= -0.0001 && c3 >= -0.0001)
                : (c1 <= 0.0001 && c2 <= 0.0001 && c3 <= 0.0001);

            if (!inside) continue;

            Color color = pixel(image, x, y);

            sumR += color.r;
            sumG += color.g;
            sumB += color.b;
            sumA += color.a;

            ++samples;
        }
    }

    if (samples == 0) {
        return pixel(
            image,
            static_cast<int>((a.x + b.x + c.x) / 3.0),
            static_cast<int>((a.y + b.y + c.y) / 3.0)
        );
    }

    double inv = 1.0 / samples;

    return {
        static_cast<float>(sumR * inv),
        static_cast<float>(sumG * inv),
        static_cast<float>(sumB * inv),
        static_cast<float>(sumA * inv)
    };
}

double colorDistance(Color const& a, Color const& b) {
    double dr = a.r - b.r;
    double dg = a.g - b.g;
    double db = a.b - b.b;
    double da = (a.a - b.a) * 255.0;

    return std::sqrt(
        dr * dr + dg * dg + db * db + da * da * 2.0
    );
}

// ------------------------------------------------------------
// Global adaptive triangulation
// ------------------------------------------------------------

struct MeshTriangle {
    int a = 0;
    int b = 0;
    int c = 0;
};

struct MeshCandidate {
    Point point;
    double score = 0.0;
};

bool circumcircleContains(
    Point const& a,
    Point const& b,
    Point const& c,
    Point const& p
) {
    double ax = a.x - p.x;
    double ay = a.y - p.y;
    double bx = b.x - p.x;
    double by = b.y - p.y;
    double cx = c.x - p.x;
    double cy = c.y - p.y;

    double determinant =
        (ax * ax + ay * ay) * (bx * cy - cx * by) -
        (bx * bx + by * by) * (ax * cy - cx * ay) +
        (cx * cx + cy * cy) * (ax * by - bx * ay);

    double orientation =
        (b.x - a.x) * (c.y - a.y) -
        (b.y - a.y) * (c.x - a.x);

    return orientation >= 0.0
        ? determinant >= -0.0000001
        : determinant <= 0.0000001;
}

void addMeshEdge(
    std::map<std::pair<int, int>, int>& edges,
    int a,
    int b
) {
    if (a > b) std::swap(a, b);
    ++edges[{a, b}];
}

struct IndexedMeshTriangle {
    MeshTriangle triangle;
    double circleX = 0.0;
    double circleY = 0.0;
    double circleRadiusSquared = 0.0;
    bool active = true;
};

std::vector<MeshTriangle> triangulatePoints(
    std::vector<Point> const& input,
    int imageWidth,
    int imageHeight
) {
    std::vector<MeshTriangle> result;

    if (input.size() < 3 || imageWidth <= 0 || imageHeight <= 0) {
        return result;
    }

    std::vector<Point> points = input;
    const int originalCount = static_cast<int>(points.size());

    double span = static_cast<double>(
        std::max(imageWidth, imageHeight)
    );

    double cx = imageWidth * 0.5;
    double cy = imageHeight * 0.5;
    double radius = std::max(10.0, span * 16.0);

    points.push_back({cx - radius * 2.0, cy - radius});
    points.push_back({cx, cy + radius * 2.0});
    points.push_back({cx + radius * 2.0, cy - radius});

    constexpr int GRID_X = 32;
    constexpr int GRID_Y = 32;

    std::array<std::vector<int>, GRID_X * GRID_Y> buckets;
    std::vector<IndexedMeshTriangle> triangles;

    triangles.reserve(
        static_cast<std::size_t>(originalCount) * 3
    );

    auto bucketX = [&](double x) {
        return std::clamp(
            static_cast<int>(x * GRID_X / imageWidth),
            0,
            GRID_X - 1
        );
    };

    auto bucketY = [&](double y) {
        return std::clamp(
            static_cast<int>(y * GRID_Y / imageHeight),
            0,
            GRID_Y - 1
        );
    };

    auto addTriangle = [&](MeshTriangle triangle) {
        Point const& a = points[triangle.a];
        Point const& b = points[triangle.b];
        Point const& c = points[triangle.c];

        double denominator =
            2.0 * (
                a.x * (b.y - c.y) +
                b.x * (c.y - a.y) +
                c.x * (a.y - b.y)
            );

        if (std::abs(denominator) < 0.0000001) return;

        double aa = a.x * a.x + a.y * a.y;
        double bb = b.x * b.x + b.y * b.y;
        double cc = c.x * c.x + c.y * c.y;

        double ux = (
            aa * (b.y - c.y) +
            bb * (c.y - a.y) +
            cc * (a.y - b.y)
        ) / denominator;

        double uy = (
            aa * (c.x - b.x) +
            bb * (a.x - c.x) +
            cc * (b.x - a.x)
        ) / denominator;

        double dx = ux - a.x;
        double dy = uy - a.y;
        double radiusSquared = dx * dx + dy * dy;

        int id = static_cast<int>(triangles.size());

        triangles.push_back({
            triangle,
            ux,
            uy,
            radiusSquared,
            true
        });

        double circleRadius = std::sqrt(radiusSquared);

        double minX = std::max(0.0, ux - circleRadius);
        double maxX = std::min(
            static_cast<double>(imageWidth),
            ux + circleRadius
        );

        double minY = std::max(0.0, uy - circleRadius);
        double maxY = std::min(
            static_cast<double>(imageHeight),
            uy + circleRadius
        );

        if (minX > maxX || minY > maxY) return;

        int bx0 = bucketX(minX);
        int bx1 = bucketX(maxX);
        int by0 = bucketY(minY);
        int by1 = bucketY(maxY);

        for (int by = by0; by <= by1; ++by) {
            for (int bx = bx0; bx <= bx1; ++bx) {
                buckets[by * GRID_X + bx].push_back(id);
            }
        }
    };

    addTriangle({
        originalCount,
        originalCount + 1,
        originalCount + 2
    });

    for (int pointIndex = 0; pointIndex < originalCount; ++pointIndex) {
        Point const& point = points[pointIndex];

        auto& candidates = buckets[
            bucketY(point.y) * GRID_X + bucketX(point.x)
        ];

        std::map<std::pair<int, int>, int> boundary;

        for (int id : candidates) {
            auto& record = triangles[id];

            if (!record.active) continue;

            double dx = point.x - record.circleX;
            double dy = point.y - record.circleY;

            if (
                dx * dx + dy * dy >
                record.circleRadiusSquared + 0.0001
            ) {
                continue;
            }

            auto const& t = record.triangle;

            if (!circumcircleContains(
                points[t.a],
                points[t.b],
                points[t.c],
                point
            )) {
                continue;
            }

            record.active = false;

            addMeshEdge(boundary, t.a, t.b);
            addMeshEdge(boundary, t.b, t.c);
            addMeshEdge(boundary, t.c, t.a);
        }

        if (boundary.empty()) continue;

        for (auto const& edge : boundary) {
            if (edge.second != 1) continue;

            int a = edge.first.first;
            int b = edge.first.second;

            double area =
                (points[b].x - points[a].x) *
                    (point.y - points[a].y) -
                (points[b].y - points[a].y) *
                    (point.x - points[a].x);

            if (std::abs(area) < 0.0001) continue;

            if (area > 0.0) {
                addTriangle({a, b, pointIndex});
            }
            else {
                addTriangle({b, a, pointIndex});
            }
        }
    }

    result.reserve(
        static_cast<std::size_t>(originalCount) * 2
    );

    for (auto const& record : triangles) {
        if (!record.active) continue;

        auto const& t = record.triangle;

        if (
            t.a >= originalCount ||
            t.b >= originalCount ||
            t.c >= originalCount
        ) continue;

        result.push_back(t);
    }

    return result;
}

Color smoothedPixel(Image const& image, int x, int y) {
    double r = 0.0;
    double g = 0.0;
    double b = 0.0;
    double a = 0.0;
    int count = 0;

    for (int oy = -1; oy <= 1; ++oy) {
        for (int ox = -1; ox <= 1; ++ox) {
            Color c = pixel(image, x + ox, y + oy);

            r += c.r;
            g += c.g;
            b += c.b;
            a += c.a;

            ++count;
        }
    }

    double inv = 1.0 / count;

    return {
        static_cast<float>(r * inv),
        static_cast<float>(g * inv),
        static_cast<float>(b * inv),
        static_cast<float>(a * inv)
    };
}

void buildMesh(Image const& image, int requested) {
    g_state.triangles.clear();

    if (image.width <= 0 || image.height <= 0) return;

    requested = std::max(2, requested);

    // Approximately two triangles are produced per input vertex.
    // The slider value is the actual upper budget, without a hidden cap.
    const int pointBudget = std::max(3, requested / 2);

    double imageArea =
        static_cast<double>(image.width) * image.height;

    // Fractional spacing lets the density change continuously with the slider.
    double spacing = std::clamp(
        std::sqrt(
            imageArea / std::max(1.0, pointBudget * 0.42)
        ),
        1.0,
        48.0
    );

    const double minSpacing = std::max(0.35, spacing * 0.25);
    const double minSpacingSquared = minSpacing * minSpacing;

    std::vector<Point> points;
    points.reserve(pointBudget);

    // Spatial hash prevents the duplicate-point check from becoming quadratic.
    const double hashCellSize = minSpacing;

    std::unordered_map<
        std::uint64_t,
        std::vector<int>
    > pointBuckets;

    auto hashKey = [](int x, int y) -> std::uint64_t {
        return (
            static_cast<std::uint64_t>(
                static_cast<std::uint32_t>(x)
            ) << 32
        ) | static_cast<std::uint32_t>(y);
    };

    auto addPoint = [&](Point p) {
        if (
            points.size() >=
            static_cast<std::size_t>(pointBudget)
        ) {
            return false;
        }

        p.x = std::clamp(
            p.x,
            0.0,
            static_cast<double>(image.width)
        );

        p.y = std::clamp(
            p.y,
            0.0,
            static_cast<double>(image.height)
        );

        int cellX = static_cast<int>(
            std::floor(p.x / hashCellSize)
        );

        int cellY = static_cast<int>(
            std::floor(p.y / hashCellSize)
        );

        for (int oy = -1; oy <= 1; ++oy) {
            for (int ox = -1; ox <= 1; ++ox) {
                auto it = pointBuckets.find(
                    hashKey(cellX + ox, cellY + oy)
                );

                if (it == pointBuckets.end()) continue;

                for (int index : it->second) {
                    double dx = points[index].x - p.x;
                    double dy = points[index].y - p.y;

                    if (
                        dx * dx + dy * dy <
                        minSpacingSquared
                    ) {
                        return false;
                    }
                }
            }
        }

        int index = static_cast<int>(points.size());

        points.push_back(p);
        pointBuckets[hashKey(cellX, cellY)].push_back(index);

        return true;
    };

    // Preserve the complete rectangular image boundary.
    addPoint({0.0, 0.0});
    addPoint({static_cast<double>(image.width), 0.0});

    addPoint({
        static_cast<double>(image.width),
        static_cast<double>(image.height)
    });

    addPoint({0.0, static_cast<double>(image.height)});

    for (
        double x = spacing;
        x < image.width;
        x += spacing
    ) {
        addPoint({x, 0.0});

        addPoint({
            x,
            static_cast<double>(image.height)
        });
    }

    for (
        double y = spacing;
        y < image.height;
        y += spacing
    ) {
        addPoint({0.0, y});

        addPoint({
            static_cast<double>(image.width),
            y
        });
    }

    // Broad scaffold: large connected triangles cover calm areas.
    for (
        double y = spacing * 0.5;
        y < image.height &&
            points.size() < static_cast<std::size_t>(pointBudget);
        y += spacing
    ) {
        for (
            double x = spacing * 0.5;
            x < image.width &&
                points.size() < static_cast<std::size_t>(pointBudget);
            x += spacing
        ) {
            addPoint({x, y});
        }
    }

    // Refine only around strong, smoothed color transitions.
    std::vector<MeshCandidate> candidates;

    candidates.reserve(
        static_cast<std::size_t>(image.width) *
        image.height / 9
    );

    for (int y = 2; y < image.height - 2; y += 3) {
        for (int x = 2; x < image.width - 2; x += 3) {
            Color left = smoothedPixel(image, x - 1, y);
            Color right = smoothedPixel(image, x + 1, y);
            Color top = smoothedPixel(image, x, y - 1);
            Color bottom = smoothedPixel(image, x, y + 1);

            double horizontal = colorDistance(left, right);
            double vertical = colorDistance(top, bottom);

            double score = std::max(horizontal, vertical);

            if (score < 34.0) continue;

            candidates.push_back({
                {x + 0.5, y + 0.5},
                score
            });
        }
    }

    std::sort(
        candidates.begin(),
        candidates.end(),
        [](MeshCandidate const& a, MeshCandidate const& b) {
            return a.score > b.score;
        }
    );

    for (auto const& candidate : candidates) {
        if (
            points.size() >=
            static_cast<std::size_t>(pointBudget)
        ) {
            break;
        }

        addPoint(candidate.point);
    }

    // One global Delaunay mesh: neighboring triangles share vertices and edges.
    auto mesh = triangulatePoints(
        points,
        image.width,
        image.height
    );

    for (auto const& item : mesh) {
        Triangle triangle;

        triangle.p = {
            points[item.a],
            points[item.b],
            points[item.c]
        };

        double area = std::abs(
            (triangle.p[1].x - triangle.p[0].x) *
                (triangle.p[2].y - triangle.p[0].y) -
            (triangle.p[1].y - triangle.p[0].y) *
                (triangle.p[2].x - triangle.p[0].x)
        ) * 0.5;

        if (area < 1.0) continue;

        triangle.color = averageTriangleColor(
            image,
            triangle.p[0],
            triangle.p[1],
            triangle.p[2]
        );

        g_state.triangles.push_back(triangle);
    }
}

// ------------------------------------------------------------
// Existing preview, deformation and object creation
// ------------------------------------------------------------

Point transformPoint(Point const& p) {
    double width = std::max(
        1.0,
        g_state.originalBox[1].x - g_state.originalBox[0].x
    );

    double height = std::max(
        1.0,
        g_state.originalBox[3].y - g_state.originalBox[0].y
    );

    double u = std::clamp(
        (p.x - g_state.originalBox[0].x) / width,
        0.0,
        1.0
    );

    double v = std::clamp(
        (p.y - g_state.originalBox[0].y) / height,
        0.0,
        1.0
    );

    double w0 = (1.0 - u) * (1.0 - v);
    double w1 = u * (1.0 - v);
    double w2 = u * v;
    double w3 = (1.0 - u) * v;

    Point result {
        g_state.box[0].x * w0 +
            g_state.box[1].x * w1 +
            g_state.box[2].x * w2 +
            g_state.box[3].x * w3,

        g_state.box[0].y * w0 +
            g_state.box[1].y * w1 +
            g_state.box[2].y * w2 +
            g_state.box[3].y * w3
    };

    Point mids[4] = {
        {(g_state.box[0].x + g_state.box[1].x) * 0.5,
         (g_state.box[0].y + g_state.box[1].y) * 0.5},

        {(g_state.box[1].x + g_state.box[2].x) * 0.5,
         (g_state.box[1].y + g_state.box[2].y) * 0.5},

        {(g_state.box[2].x + g_state.box[3].x) * 0.5,
         (g_state.box[2].y + g_state.box[3].y) * 0.5},

        {(g_state.box[3].x + g_state.box[0].x) * 0.5,
         (g_state.box[3].y + g_state.box[0].y) * 0.5}
    };

    double weights[4] = {
        2.0 * u * (1.0 - u) * (1.0 - v),
        2.0 * v * (1.0 - v) * u,
        2.0 * u * (1.0 - u) * v,
        2.0 * v * (1.0 - v) * (1.0 - u)
    };

    for (int i = 0; i < 4; ++i) {
        result.x += (g_state.box[i + 4].x - mids[i].x) * weights[i];
        result.y += (g_state.box[i + 4].y - mids[i].y) * weights[i];
    }

    return result;
}

Point imageToEditor(Point p) {
    double width =
        g_state.originalBox[1].x - g_state.originalBox[0].x;

    double height =
        g_state.originalBox[3].y - g_state.originalBox[0].y;

    Point local {
        g_state.originalBox[0].x +
            p.x * width / g_state.image.width,

        g_state.originalBox[0].y +
            (g_state.image.height - p.y) *
            height / g_state.image.height
    };

    Point result = transformPoint(local);

    result.x += g_state.translation.x;
    result.y += g_state.translation.y;

    return result;
}

void drawLine(
    CCDrawNode* node,
    Point a,
    Point b,
    ccColor4F color,
    float width
) {
    node->drawSegment(
        ccp(a.x, a.y),
        ccp(b.x, b.y),
        width,
        color
    );
}

void drawTransformBox(CCDrawNode* node) {
    if (!node) return;

    int order[8] = {0, 4, 1, 5, 2, 6, 3, 7};

    auto frame = ccc4f(0.2f, 0.85f, 1.f, 1.f);
    auto outer = ccc4f(0.05f, 0.45f, 0.8f, 1.f);
    auto inner = ccc4f(1.f, 1.f, 1.f, 1.f);

    for (int i = 0; i < 8; ++i) {
        Point a = g_state.box[order[i]] + g_state.translation;
        Point b = g_state.box[order[(i + 1) % 8]] + g_state.translation;

        drawLine(node, a, b, frame, 2.2f);
    }

    for (auto p : g_state.box) {
        p = p + g_state.translation;
        node->drawDot(ccp(p.x, p.y), HANDLE_RADIUS, outer);
        node->drawDot(ccp(p.x, p.y), 6.f, inner);
    }

    Point center {
        (g_state.box[0].x + g_state.box[1].x +
         g_state.box[2].x + g_state.box[3].x) * 0.25 +
            g_state.translation.x,

        (g_state.box[0].y + g_state.box[1].y +
         g_state.box[2].y + g_state.box[3].y) * 0.25 +
            g_state.translation.y
    };

    node->drawDot(ccp(center.x, center.y), 15.f, outer);
    node->drawDot(ccp(center.x, center.y), 8.f, inner);
}

void drawMesh(CCDrawNode* node) {
    if (!node) return;

    node->clear();

    for (auto const& triangle : g_state.triangles) {
        CCPoint points[3];

        for (int i = 0; i < 3; ++i) {
            Point p = imageToEditor(triangle.p[i]);
            points[i] = ccp(p.x, p.y);
        }

        Color c = triangle.color;

        node->drawPolygon(
            points,
            3,
            ccc4f(
                c.r / 255.f,
                c.g / 255.f,
                c.b / 255.f,
                std::clamp(c.a, 0.f, 1.f)
            ),
            0.f,
            ccc4f(0.f, 0.f, 0.f, 0.f)
        );
    }

    drawTransformBox(node);
}

void dropLastUndo(LevelEditorLayer* editor) {
    if (
        editor &&
        editor->m_undoObjects &&
        editor->m_undoObjects->count() > 0
    ) {
        editor->m_undoObjects->removeLastObject();
    }
}

bool createTriangle(
    LevelEditorLayer* editor,
    CCArray* created,
    Point a,
    Point b,
    Point c,
    Color color
) {
    if (!editor || !created || color.a < 0.08f) return false;

    constexpr double PI = 3.14159265358979323846;
    constexpr double OBJECT_SCALE = 30.0;

    Point const& p1 = a;
    Point const& p2 = b;
    Point const& p3 = c;

    double ix = (p1.x - p3.x) / OBJECT_SCALE;
    double iy = (p1.y - p3.y) / OBJECT_SCALE;
    double jx = (p2.x - p1.x) / OBJECT_SCALE;
    double jy = (p2.y - p1.y) / OBJECT_SCALE;

    double scaleX = std::sqrt(ix * ix + iy * iy);
    double scaleY = std::sqrt(jx * jx + jy * jy);

    if (scaleX < 0.001 || scaleY < 0.001) return false;

    Point position {
        (p2.x + p3.x) * 0.5,
        (p2.y + p3.y) * 0.5
    };

    auto object = editor->createObject(
        TRIANGLE_ID,
        ccp(position.x, position.y),
        false
    );

    if (!object) return false;

    double rotationY = std::atan2(-iy, ix);
    double rotationX = std::atan2(jx, jy);

    object->setRotationX(
        static_cast<float>(rotationX * 180.0 / PI)
    );

    object->setRotationY(
        static_cast<float>(rotationY * 180.0 / PI)
    );

    object->updateCustomScaleX(static_cast<float>(scaleX));
    object->updateCustomScaleY(static_cast<float>(scaleY));

    float r = std::clamp(color.r / 255.f, 0.f, 1.f);
    float g = std::clamp(color.g / 255.f, 0.f, 1.f);
    float bl = std::clamp(color.b / 255.f, 0.f, 1.f);

    float mx = std::max({r, g, bl});
    float mn = std::min({r, g, bl});
    float delta = mx - mn;

    float hue = 0.f;
    float saturation = mx <= 0.0001f ? 0.f : delta / mx;

    if (delta > 0.0001f) {
        if (mx == r) {
            hue = 60.f * std::fmod((g - bl) / delta, 6.f);
        }
        else if (mx == g) {
            hue = 60.f * ((bl - r) / delta + 2.f);
        }
        else {
            hue = 60.f * ((r - g) / delta + 4.f);
        }
    }

    if (hue < 0.f) hue += 360.f;
    if (hue > 180.f) hue -= 360.f;

    auto applyColor = [&](GJSpriteColor* channel) {
        if (!channel) return;

        channel->m_colorID = COLOR_ID;
        channel->m_hsv.h = hue;
        channel->m_hsv.s = saturation;
        channel->m_hsv.absoluteSaturation = true;
        channel->m_hsv.v = mx;
        channel->m_hsv.absoluteBrightness = true;
        channel->m_usesHSV = true;
        channel->m_opacity = std::clamp(color.a, 0.f, 1.f);

        object->m_updateParents = true;
    };

    applyColor(object->m_baseColor);
    applyColor(object->m_detailColor);

    object->updateHSVState();
    object->saveActiveColors();

    object->setOpacity(static_cast<GLubyte>(
        std::clamp(color.a * 255.f, 0.f, 255.f)
    ));

    dropLastUndo(editor);
    created->addObject(object);

    return true;
}

bool setupPreview(
    LevelEditorLayer* editor,
    Image image,
    int count,
    bool removeBackground
) {
    if (!editor || !editor->m_objectLayer) return false;

    cancelPreview();

    g_state.editor = editor;
    g_state.image = std::move(image);
    g_state.requestedCount = count;
    g_state.removeBackground = removeBackground;

    if (removeBackground) {
        removeBorder(g_state.image);
    }

    buildMesh(g_state.image, count);

    auto size = CCDirector::sharedDirector()->getWinSize();

    auto world = EditorUI::get()->convertToWorldSpace(
        ccp(size.width * 0.5f, size.height * 0.5f)
    );

    auto center = editor->m_objectLayer->convertToNodeSpace(world);

    double scale = 300.0 /
        std::max(g_state.image.width, g_state.image.height);

    double width = g_state.image.width * scale;
    double height = g_state.image.height * scale;

    double left = center.x - width * 0.5;
    double bottom = center.y - height * 0.5;

    g_state.box = {{
        {left, bottom},
        {left + width, bottom},
        {left + width, bottom + height},
        {left, bottom + height},
        {left + width * 0.5, bottom},
        {left + width, bottom + height * 0.5},
        {left + width * 0.5, bottom + height},
        {left, bottom + height * 0.5}
    }};

    g_state.originalBox = g_state.box;
    g_state.translation = {};

    g_state.preview = CCDrawNode::create();

    if (!g_state.preview) return false;

    editor->m_objectLayer->addChild(g_state.preview, 1000002);

    g_state.active = true;
    updatePreview();

    return true;
}

} // namespace

bool beginPreview(
    LevelEditorLayer* editorLayer,
    std::vector<std::uint8_t> const& bytes,
    int triangleCount,
    bool removeBackground
) {
    Image image;

    if (!decodeImage(bytes, image)) return false;

    triangleCount = std::clamp(triangleCount, 500, 24000);
    triangleCount = 500 + ((triangleCount - 500) / 5) * 5;

    return setupPreview(
        editorLayer,
        std::move(image),
        triangleCount,
        removeBackground
    );
}

bool isPreviewActive() {
    return g_state.active;
}

void updatePreview() {
    if (!g_state.active || !g_state.preview) return;

    drawMesh(g_state.preview);
}

bool beginEdit(CCPoint point) {
    if (!g_state.active) return false;

    Point p{point.x, point.y};

    Point center {
        (g_state.box[0].x + g_state.box[1].x +
         g_state.box[2].x + g_state.box[3].x) * 0.25 +
            g_state.translation.x,

        (g_state.box[0].y + g_state.box[1].y +
         g_state.box[2].y + g_state.box[3].y) * 0.25 +
            g_state.translation.y
    };

    double centerDistance =
        std::pow(p.x - center.x, 2) +
        std::pow(p.y - center.y, 2);

    if (centerDistance <= 22.0 * 22.0) {
        g_state.selected = 8;
        g_state.last = p;
        return true;
    }

    double best = HANDLE_RADIUS * HANDLE_RADIUS * 2.2;
    int selected = -1;

    for (int i = 0; i < 8; ++i) {
        Point h = g_state.box[i] + g_state.translation;

        double d =
            std::pow(p.x - h.x, 2) +
            std::pow(p.y - h.y, 2);

        if (d < best) {
            best = d;
            selected = i;
        }
    }

    if (selected < 0) return false;

    g_state.selected = selected;
    g_state.last = p;

    return true;
}

void moveEdit(CCPoint point) {
    if (!g_state.active || g_state.selected < 0) return;

    Point p{point.x, point.y};

    if (g_state.selected == 8) {
        g_state.translation.x += p.x - g_state.last.x;
        g_state.translation.y += p.y - g_state.last.y;

        g_state.last = p;
    }
    else {
        g_state.box[g_state.selected] = {
            p.x - g_state.translation.x,
            p.y - g_state.translation.y
        };
    }

    updatePreview();
}

void endEdit() {
    g_state.selected = -1;
}

geode::Result<int> applyPreview() {
    if (!g_state.active || !g_state.editor) {
        return Err("There is no image preview to apply.");
    }

    auto editor = g_state.editor;
    auto created = CCArray::create();

    if (!created) {
        return Err("Could not allocate the object list.");
    }

    for (auto const& triangle : g_state.triangles) {
        Point p[3];

        for (int i = 0; i < 3; ++i) {
            p[i] = imageToEditor(triangle.p[i]);
        }

        int top = 0;

        for (int i = 1; i < 3; ++i) {
            if (p[i].y > p[top].y) {
                top = i;
            }
        }

        int next = (top + 1) % 3;
        int last = (top + 2) % 3;

        Point apex = p[top];
        Point baseA = p[next];
        Point baseB = p[last];

        if (baseA.x > baseB.x) {
            std::swap(baseA, baseB);
        }

        createTriangle(
            editor,
            created,
            apex,
            baseA,
            baseB,
            triangle.color
        );
    }

    if (created->count() == 0) {
        return Err("No visible triangles were created.");
    }

    if (editor->m_undoObjects) {
        if (auto undo = UndoObject::createWithArray(
            created,
            UndoCommand::Paste
        )) {
            editor->m_undoObjects->addObject(undo);
        }
    }

    if (auto ui = EditorUI::get()) {
        ui->deselectAll();
        ui->selectObjects(created, false);
    }

    int count = static_cast<int>(created->count());

    cancelPreview();

    return Ok(count);
}

void cancelPreview() {
    g_state.active = false;
    g_state.selected = -1;
    g_state.triangles.clear();
    g_state.image = {};

    if (g_state.preview) {
        g_state.preview->removeFromParentAndCleanup(true);
        g_state.preview = nullptr;
    }

    g_state.editor = nullptr;
    g_state.translation = {};
    g_state.box = {};
    g_state.originalBox = {};
}

geode::Result<int> importImage(
    LevelEditorLayer* editorLayer,
    std::vector<std::uint8_t> const& bytes,
    int triangleCount,
    bool removeBackground
) {
    if (!beginPreview(
        editorLayer,
        bytes,
        triangleCount,
        removeBackground
    )) {
        return Err("Could not create the image preview.");
    }

    return Ok(static_cast<int>(g_state.triangles.size()));
}

bool drawPopupPreview(
    CCDrawNode* node,
    std::vector<std::uint8_t> const& bytes,
    float width,
    float height
) {
    if (!node || bytes.empty() || width <= 0.f || height <= 0.f) {
        return false;
    }

    Image image;

    if (!decodeImage(bytes, image)) return false;

    node->clear();

    float scale = std::min(
        (width - 8.f) / image.width,
        (height - 8.f) / image.height
    );

    float drawWidth = image.width * scale;
    float drawHeight = image.height * scale;

    float left = (width - drawWidth) * 0.5f;
    float bottom = (height - drawHeight) * 0.5f;

    for (int y = 0; y < image.height; ++y) {
        for (int x = 0; x < image.width; ++x) {
            Color c = pixel(image, x, y);

            if (c.a < 0.03f) continue;

            float x0 = left + x * scale;
            float y0 = bottom + (image.height - y - 1) * scale;

            CCPoint points[4] = {
                ccp(x0, y0),
                ccp(x0 + scale + 0.2f, y0),
                ccp(x0 + scale + 0.2f, y0 + scale + 0.2f),
                ccp(x0, y0 + scale + 0.2f)
            };

            node->drawPolygon(
                points,
                4,
                ccc4f(
                    c.r / 255.f,
                    c.g / 255.f,
                    c.b / 255.f,
                    c.a
                ),
                0.f,
                ccc4f(0.f, 0.f, 0.f, 0.f)
            );
        }
    }

    return true;
}

} // namespace image_importer