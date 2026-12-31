#include "ImageImporter.hpp"
#include "third_party/stb_image.h"
#include "third_party/earcut.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <queue>
#include <unordered_map>
#include <vector>

using namespace geode::prelude;

namespace image_importer {

namespace {

constexpr int TRIANGLE_ID = 693;
constexpr int COLOR_ID = 999;
constexpr float HANDLE_RADIUS = 13.f;
constexpr double PI = 3.14159265358979323846;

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

struct Quad {
    std::array<Point, 4> p;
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
    std::vector<Quad> quads;

    std::array<Point, 8> box{};
    std::array<Point, 8> originalBox{};
    Point translation{};

    CCDrawNode* preview = nullptr;
    LevelEditorLayer* editor = nullptr;

    int requestedCount = 2400;
    bool removeBackground = false;
    bool polygonMode = true;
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

        image.pixels[
            static_cast<std::size_t>(index) * 4 + 3
        ] = 0;

        for (int d = 0; d < 4; ++d) {
            add(x + dx[d], y + dy[d]);
        }
    }
}

double colorDistanceSq(Color const& a, Color const& b) {
    double dr = a.r - b.r;
    double dg = a.g - b.g;
    double db = a.b - b.b;

    return dr * dr + dg * dg + db * db;
}

double cross(Point const& a, Point const& b, Point const& c) {
    return
        (b.x - a.x) * (c.y - a.y) -
        (b.y - a.y) * (c.x - a.x);
}

double signedArea(std::vector<Point> const& polygon) {
    double area = 0.0;

    for (std::size_t i = 0; i < polygon.size(); ++i) {
        auto const& a = polygon[i];
        auto const& b = polygon[(i + 1) % polygon.size()];

        area += a.x * b.y - b.x * a.y;
    }

    return area * 0.5;
}

double pointSegmentDistance(
    Point const& p,
    Point const& a,
    Point const& b
) {
    double dx = b.x - a.x;
    double dy = b.y - a.y;

    double lengthSq = dx * dx + dy * dy;

    if (lengthSq < 0.000001) {
        double px = p.x - a.x;
        double py = p.y - a.y;
        return std::sqrt(px * px + py * py);
    }

    double t = (
        (p.x - a.x) * dx +
        (p.y - a.y) * dy
    ) / lengthSq;

    t = std::clamp(t, 0.0, 1.0);

    double qx = a.x + t * dx;
    double qy = a.y + t * dy;

    double px = p.x - qx;
    double py = p.y - qy;

    return std::sqrt(px * px + py * py);
}

std::vector<Point> simplifyLoop(
    std::vector<Point> points,
    double epsilon
) {
    if (points.size() < 4) return points;

    bool changed = true;

    while (changed && points.size() > 3) {
        changed = false;

        for (std::size_t i = 0; i < points.size(); ++i) {
            std::size_t prev =
                (i + points.size() - 1) % points.size();

            std::size_t next =
                (i + 1) % points.size();

            double distance = pointSegmentDistance(
                points[i],
                points[prev],
                points[next]
            );

            if (distance <= epsilon) {
                points.erase(points.begin() + i);
                changed = true;
                break;
            }
        }
    }

    return points;
}

bool pointInPolygon(
    Point const& point,
    std::vector<Point> const& polygon
) {
    bool inside = false;

    if (polygon.size() < 3) return false;

    for (
        std::size_t i = 0, j = polygon.size() - 1;
        i < polygon.size();
        j = i++
    ) {
        auto const& a = polygon[i];
        auto const& b = polygon[j];

        bool intersects =
            ((a.y > point.y) != (b.y > point.y)) &&
            (
                point.x <
                (b.x - a.x) * (point.y - a.y) /
                (b.y - a.y) + a.x
            );

        if (intersects) inside = !inside;
    }

    return inside;
}

std::uint64_t vertexKey(int x, int y) {
    return
        (static_cast<std::uint64_t>(
            static_cast<std::uint32_t>(x)
        ) << 32) |
        static_cast<std::uint32_t>(y);
}

struct Edge {
    int sx;
    int sy;
    int ex;
    int ey;
    bool used = false;
};

std::vector<std::vector<Point>> traceComponent(
    std::vector<int> const& componentMap,
    int component,
    int width,
    int height
) {
    std::vector<Edge> edges;

    auto same = [&](int x, int y) {
        if (
            x < 0 || y < 0 ||
            x >= width || y >= height
        ) return false;

        return componentMap[
            static_cast<std::size_t>(y) * width + x
        ] == component;
    };

    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            if (!same(x, y)) continue;

            if (!same(x, y - 1)) {
                edges.push_back({x, y, x + 1, y});
            }

            if (!same(x + 1, y)) {
                edges.push_back({x + 1, y, x + 1, y + 1});
            }

            if (!same(x, y + 1)) {
                edges.push_back({x + 1, y + 1, x, y + 1});
            }

            if (!same(x - 1, y)) {
                edges.push_back({x, y + 1, x, y});
            }
        }
    }

    std::unordered_map<std::uint64_t, std::vector<int>> starts;

    for (int i = 0; i < static_cast<int>(edges.size()); ++i) {
        starts[vertexKey(edges[i].sx, edges[i].sy)].push_back(i);
    }

    std::vector<std::vector<Point>> loops;

    for (int start = 0; start < static_cast<int>(edges.size()); ++start) {
        if (edges[start].used) continue;

        std::vector<Point> loop;

        int current = start;
        int startX = edges[start].sx;
        int startY = edges[start].sy;

        for (std::size_t guard = 0; guard <= edges.size(); ++guard) {
            Edge& edge = edges[current];

            if (edge.used) break;

            edge.used = true;
            loop.push_back({
                static_cast<double>(edge.sx),
                static_cast<double>(edge.sy)
            });

            if (edge.ex == startX && edge.ey == startY) {
                break;
            }

            auto found = starts.find(vertexKey(edge.ex, edge.ey));

            if (found == starts.end()) break;

            int next = -1;

            for (int candidate : found->second) {
                if (!edges[candidate].used) {
                    next = candidate;
                    break;
                }
            }

            if (next < 0) break;

            current = next;
        }

        if (loop.size() >= 3) {
            loops.push_back(std::move(loop));
        }
    }

    return loops;
}

void addTriangle(
    Point a,
    Point b,
    Point c,
    Color color
) {
    double area = std::abs(cross(a, b, c)) * 0.5;

    if (area < 0.0001) return;

    Triangle triangle;
    triangle.p = {a, b, c};
    triangle.color = color;

    g_state.triangles.push_back(triangle);
}

void buildPolygonMesh(Image const& image, int requested) {
    g_state.triangles.clear();
    g_state.quads.clear();

    if (image.width <= 0 || image.height <= 0) return;

    requested = std::clamp(requested, 500, 24000);

    const int width = image.width;
    const int height = image.height;

    const std::size_t count =
        static_cast<std::size_t>(width) * height;

    std::vector<Color> samples;
    samples.reserve(count);

    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            Color c = pixel(image, x, y);

            if (c.a >= 0.08f) {
                samples.push_back(c);
            }
        }
    }

    if (samples.empty()) return;

    constexpr int MAX_COLORS = 36;

    std::vector<Color> palette;
    palette.push_back(samples.front());

    while (
        palette.size() < MAX_COLORS &&
        palette.size() < samples.size()
    ) {
        double bestDistance = -1.0;
        Color bestColor = samples.front();

        for (auto const& sample : samples) {
            double nearest = std::numeric_limits<double>::max();

            for (auto const& center : palette) {
                nearest = std::min(
                    nearest,
                    colorDistanceSq(sample, center)
                );
            }

            if (nearest > bestDistance) {
                bestDistance = nearest;
                bestColor = sample;
            }
        }

        if (bestDistance < 25.0) break;

        palette.push_back(bestColor);
    }

    std::vector<int> labels(count, -1);

    for (int pass = 0; pass < 5; ++pass) {
        std::vector<double> sumR(palette.size(), 0.0);
        std::vector<double> sumG(palette.size(), 0.0);
        std::vector<double> sumB(palette.size(), 0.0);
        std::vector<double> sumA(palette.size(), 0.0);
        std::vector<int> totals(palette.size(), 0);

        for (std::size_t i = 0; i < count; ++i) {
            Color c = {
                static_cast<float>(image.pixels[i * 4]),
                static_cast<float>(image.pixels[i * 4 + 1]),
                static_cast<float>(image.pixels[i * 4 + 2]),
                static_cast<float>(image.pixels[i * 4 + 3]) / 255.f
            };

            if (c.a < 0.08f) {
                labels[i] = -1;
                continue;
            }

            int best = 0;
            double bestDistance = std::numeric_limits<double>::max();

            for (int p = 0; p < static_cast<int>(palette.size()); ++p) {
                double d = colorDistanceSq(c, palette[p]);

                if (d < bestDistance) {
                    bestDistance = d;
                    best = p;
                }
            }

            labels[i] = best;

            sumR[best] += c.r;
            sumG[best] += c.g;
            sumB[best] += c.b;
            sumA[best] += c.a;
            totals[best]++;
        }

        for (int p = 0; p < static_cast<int>(palette.size()); ++p) {
            if (totals[p] == 0) continue;

            double inv = 1.0 / totals[p];

            palette[p] = {
                static_cast<float>(sumR[p] * inv),
                static_cast<float>(sumG[p] * inv),
                static_cast<float>(sumB[p] * inv),
                static_cast<float>(sumA[p] * inv)
            };
        }
    }

    std::vector<int> components(count, -1);
    std::vector<Color> componentColors;

    constexpr int dx[] = {1, -1, 0, 0};
    constexpr int dy[] = {0, 0, 1, -1};

    int componentCount = 0;

    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            std::size_t start =
                static_cast<std::size_t>(y) * width + x;

            if (labels[start] < 0 || components[start] >= 0) {
                continue;
            }

            int wantedLabel = labels[start];

            std::queue<int> queue;
            queue.push(static_cast<int>(start));
            components[start] = componentCount;

            double sumR = 0.0;
            double sumG = 0.0;
            double sumB = 0.0;
            double sumA = 0.0;
            int total = 0;

            while (!queue.empty()) {
                int index = queue.front();
                queue.pop();

                int px = index % width;
                int py = index / width;

                Color c = pixel(image, px, py);

                sumR += c.r;
                sumG += c.g;
                sumB += c.b;
                sumA += c.a;
                total++;

                for (int d = 0; d < 4; ++d) {
                    int nx = px + dx[d];
                    int ny = py + dy[d];

                    if (
                        nx < 0 || ny < 0 ||
                        nx >= width || ny >= height
                    ) continue;

                    std::size_t ni =
                        static_cast<std::size_t>(ny) * width + nx;

                    if (
                        components[ni] >= 0 ||
                        labels[ni] != wantedLabel
                    ) continue;

                    components[ni] = componentCount;
                    queue.push(static_cast<int>(ni));
                }
            }

            if (total > 0) {
                double inv = 1.0 / total;

                componentColors.push_back({
                    static_cast<float>(sumR * inv),
                    static_cast<float>(sumG * inv),
                    static_cast<float>(sumB * inv),
                    static_cast<float>(sumA * inv)
                });
            }

            componentCount++;
        }
    }

    double epsilon =
        0.3 + (24000.0 - requested) / 24000.0 * 5.7;

    epsilon = std::clamp(epsilon, 0.3, 6.0);

    for (int component = 0; component < componentCount; ++component) {
        auto loops = traceComponent(
            components,
            component,
            width,
            height
        );

        if (loops.empty()) continue;

        for (auto& loop : loops) {
            loop = simplifyLoop(std::move(loop), epsilon);
        }

        loops.erase(
            std::remove_if(
                loops.begin(),
                loops.end(),
                [](auto const& loop) {
                    return loop.size() < 3;
                }
            ),
            loops.end()
        );

        if (loops.empty()) continue;

        auto largest = std::max_element(
            loops.begin(),
            loops.end(),
            [](auto const& a, auto const& b) {
                return std::abs(signedArea(a)) <
                       std::abs(signedArea(b));
            }
        );

        std::vector<Point> outer = *largest;

        std::vector<std::vector<std::array<double, 2>>> polygon;
        polygon.emplace_back();

        for (auto const& p : outer) {
            polygon[0].push_back({p.x, p.y});
        }

        for (auto const& loop : loops) {
            if (&loop == &(*largest)) continue;
            if (loop.empty()) continue;

            if (pointInPolygon(loop.front(), outer)) {
                polygon.emplace_back();

                for (auto const& p : loop) {
                    polygon.back().push_back({p.x, p.y});
                }
            }
        }

        if (polygon[0].size() < 3) continue;

        std::vector<std::uint32_t> indices;

        try {
            indices = mapbox::earcut<std::uint32_t>(polygon);
        }
        catch (...) {
            continue;
        }

        Color color = componentColors[component];

        for (std::size_t i = 0; i + 2 < indices.size(); i += 3) {
            auto getPoint = [&](std::uint32_t index) {
                std::size_t offset = index;

                for (auto const& ring : polygon) {
                    if (offset < ring.size()) {
                        return Point{
                            ring[offset][0],
                            ring[offset][1]
                        };
                    }

                    offset -= ring.size();
                }

                return Point{};
            };

            Point a = getPoint(indices[i]);
            Point b = getPoint(indices[i + 1]);
            Point c = getPoint(indices[i + 2]);

            addTriangle(a, b, c, color);
        }
    }

    // Subdivide the existing contour triangles until the selected
    // object budget is reached. The original contour stays unchanged.
    struct LargestTriangleFirst {
        bool operator()(Triangle const& a, Triangle const& b) const {
            double areaA = std::abs(cross(a.p[0], a.p[1], a.p[2]));
            double areaB = std::abs(cross(b.p[0], b.p[1], b.p[2]));
            return areaA < areaB;
        }
    };

    std::priority_queue<
        Triangle,
        std::vector<Triangle>,
        LargestTriangleFirst
    > pending;

    for (auto const& triangle : g_state.triangles) {
        pending.push(triangle);
    }

    g_state.triangles.clear();

    auto makeChild = [&](Point a, Point b, Point c) {
        Triangle child;
        child.p = {a, b, c};

        Point center {
            (a.x + b.x + c.x) / 3.0,
            (a.y + b.y + c.y) / 3.0
        };

        child.color = pixel(
            image,
            static_cast<int>(std::floor(center.x)),
            static_cast<int>(std::floor(center.y))
        );

        return child;
    };

    while (
        !pending.empty() &&
        pending.size() < static_cast<std::size_t>(requested)
    ) {
        Triangle current = pending.top();
        pending.pop();

        Point a = current.p[0];
        Point b = current.p[1];
        Point c = current.p[2];

        auto distanceSq = [](Point const& p1, Point const& p2) {
            double dx = p1.x - p2.x;
            double dy = p1.y - p2.y;
            return dx * dx + dy * dy;
        };

        double ab = distanceSq(a, b);
        double bc = distanceSq(b, c);
        double ca = distanceSq(c, a);

        if (ab >= bc && ab >= ca) {
            Point mid{(a.x + b.x) * 0.5, (a.y + b.y) * 0.5};

            pending.push(makeChild(a, mid, c));
            pending.push(makeChild(mid, b, c));
        }
        else if (bc >= ca) {
            Point mid{(b.x + c.x) * 0.5, (b.y + c.y) * 0.5};

            pending.push(makeChild(b, mid, a));
            pending.push(makeChild(mid, c, a));
        }
        else {
            Point mid{(c.x + a.x) * 0.5, (c.y + a.y) * 0.5};

            pending.push(makeChild(c, mid, b));
            pending.push(makeChild(mid, a, b));
        }
    }

    while (!pending.empty()) {
        g_state.triangles.push_back(pending.top());
        pending.pop();
    }
}

std::uint32_t hashValue(std::uint32_t x) {
    x ^= x >> 16;
    x *= 0x7feb352d;
    x ^= x >> 15;
    x *= 0x846ca68b;
    x ^= x >> 16;
    return x;
}

double randomSigned(int x, int y, int seed) {
    std::uint32_t value =
        static_cast<std::uint32_t>(x) * 73856093u ^
        static_cast<std::uint32_t>(y) * 19349663u ^
        static_cast<std::uint32_t>(seed) * 83492791u;

    value = hashValue(value);

    return (
        static_cast<double>(value) /
        static_cast<double>(UINT32_MAX)
    ) * 2.0 - 1.0;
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

    double area = cross(a, b, c);

    double sumR = 0.0;
    double sumG = 0.0;
    double sumB = 0.0;
    double sumA = 0.0;
    int samples = 0;

    for (int y = minY; y <= maxY; ++y) {
        for (int x = minX; x <= maxX; ++x) {
            Point p{x + 0.5, y + 0.5};

            double c1 = cross(a, b, p);
            double c2 = cross(b, c, p);
            double c3 = cross(c, a, p);

            bool inside = area > 0.0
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

// PIXEL mode: each entry is a complete four-sided tile.
void buildPixelMesh(Image const& image, int requested) {
    g_state.triangles.clear();
    g_state.quads.clear();

    if (image.width <= 0 || image.height <= 0) return;

    requested = std::clamp(requested, 500, 24000);

    const double aspect =
        static_cast<double>(image.width) / image.height;

    int columns = std::max(
        1,
        static_cast<int>(
            std::round(std::sqrt(requested * aspect))
        )
    );

    int rows = std::max(
        1,
        static_cast<int>(
            std::ceil(static_cast<double>(requested) / columns)
        )
    );

    g_state.quads.reserve(requested);

    for (int i = 0; i < requested; ++i) {
        int x = i % columns;
        int y = i / columns;

        if (y >= rows) break;

        double x0 = static_cast<double>(x) * image.width / columns;
        double x1 = static_cast<double>(x + 1) * image.width / columns;

        double y0 = static_cast<double>(y) * image.height / rows;
        double y1 = static_cast<double>(y + 1) * image.height / rows;

        int sampleX = std::clamp(
            static_cast<int>((x0 + x1) * 0.5),
            0,
            image.width - 1
        );

        int sampleY = std::clamp(
            static_cast<int>((y0 + y1) * 0.5),
            0,
            image.height - 1
        );

        Color color = pixel(image, sampleX, sampleY);

        if (color.a < 0.08f) continue;

        Quad quad;
        quad.p = {{
            {x0, y0},
            {x1, y0},
            {x1, y1},
            {x0, y1}
        }};

        quad.color = color;

        g_state.quads.push_back(quad);
    }
}

void buildMesh(Image const& image, int requested) {
    if (g_state.polygonMode) {
        buildPolygonMesh(image, requested);
    }
    else {
        buildPixelMesh(image, requested);
    }
}

// ------------------------------------------------------------
// Preview and deformation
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
        result.x +=
            (g_state.box[i + 4].x - mids[i].x) * weights[i];

        result.y +=
            (g_state.box[i + 4].y - mids[i].y) * weights[i];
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
        Point a =
            g_state.box[order[i]] + g_state.translation;

        Point b =
            g_state.box[order[(i + 1) % 8]] +
            g_state.translation;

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

    if (g_state.polygonMode) {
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
    }
    else {
        for (auto const& quad : g_state.quads) {
            CCPoint points[4];

            for (int i = 0; i < 4; ++i) {
                Point p = imageToEditor(quad.p[i]);
                points[i] = ccp(p.x, p.y);
            }

            Color c = quad.color;

            node->drawPolygon(
                points,
                4,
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
    }

    drawTransformBox(node);
}

// ------------------------------------------------------------
// Game object creation
// ------------------------------------------------------------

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

bool createSquare(
    LevelEditorLayer* editor,
    CCArray* created,
    std::array<Point, 4> const& points,
    Color color
) {
    if (!editor || !created || color.a < 0.08f) return false;

    Point p[4];

    for (int i = 0; i < 4; ++i) {
        p[i] = points[i];
    }

    Point center {
        (p[0].x + p[1].x + p[2].x + p[3].x) * 0.25,
        (p[0].y + p[1].y + p[2].y + p[3].y) * 0.25
    };

    double dx = p[1].x - p[0].x;
    double dy = p[1].y - p[0].y;

    double width = std::sqrt(dx * dx + dy * dy);

    double hx = p[3].x - p[0].x;
    double hy = p[3].y - p[0].y;

    double height = std::sqrt(hx * hx + hy * hy);

    if (width < 0.5 || height < 0.5) return false;

    auto object = editor->createObject(
        1,
        ccp(center.x, center.y),
        false
    );

    if (!object) return false;

    object->setRotation(
        static_cast<float>(
            std::atan2(dy, dx) * 180.0 / PI
        )
    );

    object->updateCustomScaleX(
        static_cast<float>(width / 30.0)
    );

    object->updateCustomScaleY(
        static_cast<float>(height / 30.0)
    );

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
    bool removeBackground,
    bool polygonMode
) {
    if (!editor || !editor->m_objectLayer) return false;

    cancelPreview();

    g_state.editor = editor;
    g_state.image = std::move(image);
    g_state.requestedCount = count;
    g_state.removeBackground = removeBackground;
    g_state.polygonMode = polygonMode;

    g_state.triangles.clear();
    g_state.quads.clear();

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
    bool removeBackground,
    bool polygonMode
) {
    Image image;

    if (!decodeImage(bytes, image)) return false;

    triangleCount = std::clamp(triangleCount, 500, 24000);
    triangleCount = 500 + ((triangleCount - 500) / 5) * 5;

    return setupPreview(
        editorLayer,
        std::move(image),
        triangleCount,
        removeBackground,
        polygonMode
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

    if (g_state.polygonMode) {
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
    }
    else {
        for (auto const& quad : g_state.quads) {
            std::array<Point, 4> transformed;

            for (int i = 0; i < 4; ++i) {
                transformed[i] = imageToEditor(quad.p[i]);
            }

            createSquare(
                editor,
                created,
                transformed,
                quad.color
            );
        }
    }

    if (created->count() == 0) {
        return Err("No visible image objects were created.");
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
    g_state.quads.clear();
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
    bool removeBackground,
    bool polygonMode
) {
    if (!beginPreview(
        editorLayer,
        bytes,
        triangleCount,
        removeBackground,
        polygonMode
    )) {
        return Err("Could not create the image preview.");
    }

    return Ok(static_cast<int>(
        g_state.polygonMode
            ? g_state.triangles.size()
            : g_state.quads.size()
    ));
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