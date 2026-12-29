#include "ImageImporter.hpp"
#include "third_party/stb_image.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <deque>
#include <random>
#include <string>
#include <vector>

using namespace geode::prelude;

namespace image_importer {

namespace {

constexpr int TRIANGLE_ID = 693;
constexpr float TRIANGLE_UNIT = 30.f;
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

    Point operator/(double v) const {
        return {x / v, y / v};
    }

    double dot(Point const& p) const {
        return x * p.x + y * p.y;
    }

    double cross(Point const& p) const {
        return x * p.y - y * p.x;
    }

    double length() const {
        return std::sqrt(x * x + y * y);
    }
};

struct Color {
    float r = 0.f;
    float g = 0.f;
    float b = 0.f;
    float a = 1.f;
};

struct Image {
    int width = 0;
    int height = 0;
    std::vector<std::uint8_t> pixels;
};

Color readPixel(Image const& image, int x, int y) {
    x = std::clamp(x, 0, image.width - 1);
    y = std::clamp(y, 0, image.height - 1);

    std::size_t index =
        (static_cast<std::size_t>(y) * image.width + x) * 4;

    return {
        static_cast<float>(image.pixels[index]),
        static_cast<float>(image.pixels[index + 1]),
        static_cast<float>(image.pixels[index + 2]),
        static_cast<float>(image.pixels[index + 3]) / 255.f
    };
}

Color sampleColor(Image const& image, Point const& point) {
    return readPixel(
        image,
        static_cast<int>(std::round(point.x)),
        static_cast<int>(std::round(point.y))
    );
}

void removeBorderBackground(Image& image) {
    if (image.width < 2 || image.height < 2) {
        return;
    }

    Color reference = readPixel(image, 0, 0);

    if (reference.a < 0.05f) {
        return;
    }

    int width = image.width;
    int height = image.height;

    std::vector<std::uint8_t> visited(
        static_cast<std::size_t>(width) * height,
        0
    );

    std::deque<int> queue;

    auto enqueue = [&](int x, int y) {
        if (
            x < 0 || y < 0 ||
            x >= width || y >= height
        ) {
            return;
        }

        int index = y * width + x;

        if (visited[index]) {
            return;
        }

        Color color = readPixel(image, x, y);

        if (color.a < 0.05f) {
            visited[index] = 1;
            return;
        }

        float dr = color.r - reference.r;
        float dg = color.g - reference.g;
        float db = color.b - reference.b;

        float distance = std::sqrt(
            dr * dr + dg * dg + db * db
        );

        if (distance > 48.f) {
            return;
        }

        visited[index] = 1;
        queue.push_back(index);
    };

    for (int x = 0; x < width; ++x) {
        enqueue(x, 0);
        enqueue(x, height - 1);
    }

    for (int y = 0; y < height; ++y) {
        enqueue(0, y);
        enqueue(width - 1, y);
    }

    constexpr int dx[4] = {1, -1, 0, 0};
    constexpr int dy[4] = {0, 0, 1, -1};

    while (!queue.empty()) {
        int index = queue.front();
        queue.pop_front();

        int x = index % width;
        int y = index / width;

        std::size_t pixel =
            static_cast<std::size_t>(index) * 4;

        image.pixels[pixel + 3] = 0;

        for (int i = 0; i < 4; ++i) {
            enqueue(x + dx[i], y + dy[i]);
        }
    }
}

Point toGamePosition(
    Point const& point,
    Image const& image,
    cocos2d::CCPoint center,
    double scale
) {
    return {
        center.x + (point.x - image.width * 0.5) * scale,
        center.y + (image.height * 0.5 - point.y) * scale
    };
}

void applyObjectColor(GameObject* object, Color const& color) {
    if (!object) {
        return;
    }

    ccColor3B target = {
        static_cast<GLubyte>(
            std::clamp(color.r, 0.f, 255.f)
        ),
        static_cast<GLubyte>(
            std::clamp(color.g, 0.f, 255.f)
        ),
        static_cast<GLubyte>(
            std::clamp(color.b, 0.f, 255.f)
        )
    };

    // Apply the sampled RGB color directly.
    // Do not overwrite it afterwards with HSV channel updates.
    object->updateMainColor(target);
    object->updateSecondaryColor(target);

    object->setOpacity(
        static_cast<GLubyte>(
            std::clamp(color.a * 255.f, 0.f, 255.f)
        )
    );
}

void dropLastUndo(LevelEditorLayer* editorLayer) {
    if (
        !editorLayer ||
        !editorLayer->m_undoObjects
    ) {
        return;
    }

    if (editorLayer->m_undoObjects->count() > 0) {
        editorLayer->m_undoObjects->removeLastObject();
    }
}

bool createTriangle(
    LevelEditorLayer* editorLayer,
    cocos2d::CCArray* created,
    Point const& a,
    Point const& b,
    Point const& c,
    Image const& image,
    cocos2d::CCPoint center,
    double scale,
    Color const& color
) {
    if (!editorLayer || !created) {
        return false;
    }

    if (color.a < 0.08f) {
        return false;
    }

    Point p1 = toGamePosition(a, image, center, scale);
    Point p2 = toGamePosition(b, image, center, scale);
    Point p3 = toGamePosition(c, image, center, scale);

    Point a30 = p1 / TRIANGLE_UNIT;
    Point b30 = p2 / TRIANGLE_UNIT;
    Point c30 = p3 / TRIANGLE_UNIT;

    Point position = (c30 + b30) * 0.5;

    struct Matrix {
        Point first;
        Point second;

        Point multiply(Point const& p) const {
            return {
                first.x * p.x + second.x * p.y,
                first.y * p.x + second.y * p.y
            };
        }
    };

    Matrix matrix;
    matrix.first = b30 - a30;
    matrix.second = c30 - a30;

    double angle = -PI * 0.5;

    Point rotatedFirst = {
        std::cos(angle),
        std::sin(angle)
    };

    Point rotatedSecond = {
        -std::sin(angle),
        std::cos(angle)
    };

    Point axisX = matrix.multiply(rotatedFirst);
    Point axisY = matrix.multiply(rotatedSecond);

    auto signedAngle = [](Point const& from, Point const& to) {
        return std::atan2(
            from.cross(to),
            from.dot(to)
        );
    };

    double angleX = signedAngle(axisY, {0.0, 1.0});
    double angleY = signedAngle(axisX, {1.0, 0.0});

    double lengthX = axisX.length();
    double lengthY = axisY.length();

    if (lengthX < 0.001 || lengthY < 0.001) {
        return false;
    }

    auto object = editorLayer->createObject(
        TRIANGLE_ID,
        {
            static_cast<float>(position.x * TRIANGLE_UNIT),
            static_cast<float>(position.y * TRIANGLE_UNIT)
        },
        false
    );

    if (!object) {
        return false;
    }

    object->setRotationX(
        static_cast<float>(
            std::fmod(
                angleX * 180.0 / PI + 360.0,
                360.0
            )
        )
    );

    object->setRotationY(
        static_cast<float>(
            std::fmod(
                angleY * 180.0 / PI + 360.0,
                360.0
            )
        )
    );

    object->updateCustomScaleX(
        static_cast<float>(lengthX)
    );

    object->updateCustomScaleY(
        static_cast<float>(lengthY)
    );

    applyObjectColor(object, color);

    dropLastUndo(editorLayer);

    created->addObject(object);

    return true;
}

struct Mesh {
    int columns = 0;
    int rows = 0;
    double cellWidth = 0.0;
    double cellHeight = 0.0;

    std::vector<Point> vertices;
};

int vertexIndex(Mesh const& mesh, int x, int y) {
    return y * (mesh.columns + 1) + x;
}

Mesh createMesh(
    int width,
    int height,
    int triangleCount
) {
    Mesh mesh;

    // Each grid cell produces two triangles.
    // The final cell can be partially used to reach the exact count.
    double aspect =
        static_cast<double>(width) /
        static_cast<double>(height);

    int cells = (triangleCount + 1) / 2;

    mesh.columns = std::max(
        1,
        static_cast<int>(
            std::ceil(std::sqrt(cells * aspect))
        )
    );

    mesh.rows = std::max(
        1,
        static_cast<int>(
            std::ceil(
                static_cast<double>(cells) / mesh.columns
            )
        )
    );

    mesh.cellWidth =
        static_cast<double>(width) / mesh.columns;

    mesh.cellHeight =
        static_cast<double>(height) / mesh.rows;

    mesh.vertices.resize(
        static_cast<std::size_t>(
            mesh.columns + 1
        ) * (mesh.rows + 1)
    );

    std::mt19937 random(0xA57A91u);
    std::uniform_real_distribution<double> jitter(-0.22, 0.22);

    for (int y = 0; y <= mesh.rows; ++y) {
        for (int x = 0; x <= mesh.columns; ++x) {
            double px = x * mesh.cellWidth;
            double py = y * mesh.cellHeight;

            // Keep the outside boundary fixed.
            // Interior vertices are displaced to avoid a rigid square grid.
            if (
                x > 0 && x < mesh.columns &&
                y > 0 && y < mesh.rows
            ) {
                px += jitter(random) * mesh.cellWidth;
                py += jitter(random) * mesh.cellHeight;
            }

            mesh.vertices[vertexIndex(mesh, x, y)] = {
                std::clamp(px, 0.0, static_cast<double>(width)),
                std::clamp(py, 0.0, static_cast<double>(height))
            };
        }
    }

    return mesh;
}

Point midpoint(Point const& a, Point const& b) {
    return {
        (a.x + b.x) * 0.5,
        (a.y + b.y) * 0.5
    };
}

Color triangleColor(
    Image const& image,
    Point const& a,
    Point const& b,
    Point const& c
) {
    Point center = {
        (a.x + b.x + c.x) / 3.0,
        (a.y + b.y + c.y) / 3.0
    };

    return sampleColor(image, center);
}

int generateMesh(
    LevelEditorLayer* editorLayer,
    cocos2d::CCArray* created,
    Image const& image,
    cocos2d::CCPoint center,
    double scale,
    int triangleCount
) {
    Mesh mesh = createMesh(
        image.width,
        image.height,
        triangleCount
    );

    int generated = 0;

    for (int y = 0; y < mesh.rows; ++y) {
        for (int x = 0; x < mesh.columns; ++x) {
            if (generated >= triangleCount) {
                break;
            }

            Point topLeft =
                mesh.vertices[vertexIndex(mesh, x, y)];

            Point topRight =
                mesh.vertices[vertexIndex(mesh, x + 1, y)];

            Point bottomLeft =
                mesh.vertices[vertexIndex(mesh, x, y + 1)];

            Point bottomRight =
                mesh.vertices[vertexIndex(mesh, x + 1, y + 1)];

            // Alternate the diagonal to make the mesh less repetitive.
            bool alternate = ((x + y) % 2) != 0;

            if (!alternate) {
                if (generated < triangleCount) {
                    Color color = triangleColor(
                        image,
                        topLeft,
                        topRight,
                        bottomRight
                    );

                    createTriangle(
                        editorLayer,
                        created,
                        topLeft,
                        topRight,
                        bottomRight,
                        image,
                        center,
                        scale,
                        color
                    );

                    ++generated;
                }

                if (generated < triangleCount) {
                    Color color = triangleColor(
                        image,
                        topLeft,
                        bottomRight,
                        bottomLeft
                    );

                    createTriangle(
                        editorLayer,
                        created,
                        topLeft,
                        bottomRight,
                        bottomLeft,
                        image,
                        center,
                        scale,
                        color
                    );

                    ++generated;
                }
            }
            else {
                if (generated < triangleCount) {
                    Color color = triangleColor(
                        image,
                        topLeft,
                        topRight,
                        bottomLeft
                    );

                    createTriangle(
                        editorLayer,
                        created,
                        topLeft,
                        topRight,
                        bottomLeft,
                        image,
                        center,
                        scale,
                        color
                    );

                    ++generated;
                }

                if (generated < triangleCount) {
                    Color color = triangleColor(
                        image,
                        topRight,
                        bottomRight,
                        bottomLeft
                    );

                    createTriangle(
                        editorLayer,
                        created,
                        topRight,
                        bottomRight,
                        bottomLeft,
                        image,
                        center,
                        scale,
                        color
                    );

                    ++generated;
                }
            }
        }

        if (generated >= triangleCount) {
            break;
        }
    }

    return generated;
}

} // namespace

geode::Result<int> importImage(
    LevelEditorLayer* editorLayer,
    std::vector<std::uint8_t> const& bytes,
    int triangleCount,
    bool removeBackground
) {
    if (!editorLayer || !editorLayer->m_objectLayer) {
        return Err("The level editor is not ready.");
    }

    if (bytes.empty()) {
        return Err("The selected image is empty.");
    }

    if (bytes.size() > 64ull * 1024ull * 1024ull) {
        return Err("The image is too large. Maximum size is 64 MB.");
    }

    triangleCount = std::clamp(
        triangleCount,
        500,
        24000
    );

    triangleCount =
        500 + ((triangleCount - 500) / 5) * 5;

    int sourceWidth = 0;
    int sourceHeight = 0;
    int components = 0;

    stbi_uc* decoded = stbi_load_from_memory(
        bytes.data(),
        static_cast<int>(bytes.size()),
        &sourceWidth,
        &sourceHeight,
        &components,
        4
    );

    if (!decoded) {
        std::string reason = stbi_failure_reason()
            ? stbi_failure_reason()
            : "Unknown decoder error";

        return Err(
            "Could not decode the image: " + reason
        );
    }

    struct ImageGuard {
        stbi_uc* data;

        ~ImageGuard() {
            if (data) {
                stbi_image_free(data);
            }
        }
    } guard{decoded};

    if (
        sourceWidth <= 0 ||
        sourceHeight <= 0 ||
        sourceWidth > 4096 ||
        sourceHeight > 4096
    ) {
        return Err("Unsupported image dimensions.");
    }

    Image image;
    image.width = sourceWidth;
    image.height = sourceHeight;

    image.pixels.assign(
        decoded,
        decoded +
            static_cast<std::size_t>(sourceWidth) *
            sourceHeight * 4
    );

    if (removeBackground) {
        removeBorderBackground(image);
    }

    auto created = CCArray::create();

    if (!created) {
        return Err("Could not allocate the object list.");
    }

    cocos2d::CCSize screen =
        CCDirector::sharedDirector()->getWinSize();

    cocos2d::CCPoint screenCenter = {
        screen.width * 0.5f,
        screen.height * 0.5f
    };

    cocos2d::CCPoint center =
        editorLayer->m_objectLayer->convertToNodeSpace(
            screenCenter
        );

    constexpr double IMAGE_WIDTH_UNITS = 300.0;

    double scale =
        IMAGE_WIDTH_UNITS /
        static_cast<double>(
            std::max(image.width, image.height)
        );

    int generated = generateMesh(
        editorLayer,
        created,
        image,
        center,
        scale,
        triangleCount
    );

    if (created->count() == 0) {
        return Err("No visible image triangles were generated.");
    }

    if (editorLayer->m_undoObjects) {
        if (
            auto undo = UndoObject::createWithArray(
                created,
                UndoCommand::Paste
            )
        ) {
            editorLayer->m_undoObjects->addObject(undo);
        }
    }

    if (auto editorUI = EditorUI::get()) {
        editorUI->deselectAll();
        editorUI->selectObjects(created, false);
    }

    return Ok(generated);
}

} // namespace image_importer