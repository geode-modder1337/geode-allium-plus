
#include "ImageImporter.hpp"

#include "third_party/stb_image.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <deque>
#include <limits>
#include <vector>

using namespace geode::prelude;

namespace image_importer {

namespace {

constexpr int TRIANGLE_ID = 693;
constexpr int COLOR_ID = 999;
constexpr float TRIANGLE_UNIT = 30.f;
constexpr int MAX_LEAVES = 12000;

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

struct Image {
    int width = 0;
    int height = 0;
    std::vector<std::uint8_t> pixels;
};

struct Color {
    float r = 0.f;
    float g = 0.f;
    float b = 0.f;
    float a = 1.f;
};

struct HSV {
    float h = 0.f;
    float s = 0.f;
    float v = 0.f;
};

struct Rect {
    int x0 = 0;
    int y0 = 0;
    int x1 = 0;
    int y1 = 0;
};

struct Stats {
    Color color;
    double variance = 0.0;
};

HSV rgbToHSV(Color const& color) {
    float r = color.r / 255.f;
    float g = color.g / 255.f;
    float b = color.b / 255.f;

    float maximum = std::max({r, g, b});
    float minimum = std::min({r, g, b});
    float delta = maximum - minimum;

    HSV result;
    result.v = maximum;

    if (maximum > 0.0001f) {
        result.s = delta / maximum;
    }

    if (delta > 0.0001f) {
        if (maximum == r) {
            result.h = 60.f * std::fmod((g - b) / delta, 6.f);
        }
        else if (maximum == g) {
            result.h = 60.f * ((b - r) / delta + 2.f);
        }
        else {
            result.h = 60.f * ((r - g) / delta + 4.f);
        }
    }

    if (result.h < 0.f) {
        result.h += 360.f;
    }

    return result;
}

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

Image resizeImage(Image const& source, int maxDimension) {
    Image result;

    if (source.width <= 0 || source.height <= 0) {
        return result;
    }

    double scale = std::min(
        1.0,
        static_cast<double>(maxDimension) /
            static_cast<double>(std::max(source.width, source.height))
    );

    result.width = std::max(
        1,
        static_cast<int>(std::round(source.width * scale))
    );

    result.height = std::max(
        1,
        static_cast<int>(std::round(source.height * scale))
    );

    result.pixels.resize(
        static_cast<std::size_t>(result.width) *
        result.height * 4
    );

    for (int y = 0; y < result.height; ++y) {
        for (int x = 0; x < result.width; ++x) {
            double sourceX =
                (static_cast<double>(x) + 0.5) *
                source.width / result.width;

            double sourceY =
                (static_cast<double>(y) + 0.5) *
                source.height / result.height;

            int sx = std::clamp(
                static_cast<int>(sourceX),
                0,
                source.width - 1
            );

            int sy = std::clamp(
                static_cast<int>(sourceY),
                0,
                source.height - 1
            );

            Color color = readPixel(source, sx, sy);

            std::size_t index =
                (static_cast<std::size_t>(y) * result.width + x) * 4;

            result.pixels[index] =
                static_cast<std::uint8_t>(color.r);

            result.pixels[index + 1] =
                static_cast<std::uint8_t>(color.g);

            result.pixels[index + 2] =
                static_cast<std::uint8_t>(color.b);

            result.pixels[index + 3] =
                static_cast<std::uint8_t>(color.a * 255.f);
        }
    }

    return result;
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

        float distance =
            std::sqrt(dr * dr + dg * dg + db * db);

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

Stats calculateStats(Image const& image, Rect const& rect) {
    Stats result;

    double r = 0.0;
    double g = 0.0;
    double b = 0.0;
    double a = 0.0;

    int count = 0;

    for (int y = rect.y0; y < rect.y1; ++y) {
        for (int x = rect.x0; x < rect.x1; ++x) {
            Color color = readPixel(image, x, y);

            r += color.r;
            g += color.g;
            b += color.b;
            a += color.a;

            ++count;
        }
    }

    if (count <= 0) {
        return result;
    }

    r /= count;
    g /= count;
    b /= count;
    a /= count;

    result.color = {
        static_cast<float>(r),
        static_cast<float>(g),
        static_cast<float>(b),
        static_cast<float>(a)
    };

    double variance = 0.0;

    for (int y = rect.y0; y < rect.y1; ++y) {
        for (int x = rect.x0; x < rect.x1; ++x) {
            Color color = readPixel(image, x, y);

            double dr = color.r - r;
            double dg = color.g - g;
            double db = color.b - b;

            variance += dr * dr + dg * dg + db * db;
        }
    }

    result.variance = variance / count;

    return result;
}

Color triangleColor(
    Image const& image,
    int x0,
    int y0,
    int x1,
    int y1,
    int x2,
    int y2
) {
    Color a = readPixel(image, x0, y0);
    Color b = readPixel(image, x1, y1);
    Color c = readPixel(image, x2, y2);

    return {
        (a.r + b.r + c.r) / 3.f,
        (a.g + b.g + c.g) / 3.f,
        (a.b + b.b + c.b) / 3.f,
        (a.a + b.a + c.a) / 3.f
    };
}

void applyObjectColor(GameObject* object, Color const& color) {
    if (!object) {
        return;
    }

    HSV hsv = rgbToHSV(color);

    float hue = hsv.h;

    if (hue > 180.f) {
        hue -= 360.f;
    }

    int colorID = hsv.v <= 0.035f
        ? 1010
        : COLOR_ID;

    auto applyChannel = [&](GJSpriteColor* channel) {
        if (!channel) {
            return;
        }

        channel->m_colorID = colorID;

        if (colorID != 1010) {
            channel->m_hsv.h = hue;
            channel->m_hsv.s = hsv.s;
            channel->m_hsv.absoluteSaturation = false;

            channel->m_hsv.v = hsv.v - 1.f;
            channel->m_hsv.absoluteBrightness = true;

            channel->m_usesHSV = true;
        }

        channel->m_opacity = std::clamp(
            color.a,
            0.f,
            1.f
        );

        object->m_updateParents = true;
    };

    applyChannel(object->m_baseColor);
    applyChannel(object->m_detailColor);

    object->updateHSVState();
    object->saveActiveColors();

    ccColor3B target = {
        static_cast<GLubyte>(std::clamp(color.r, 0.f, 255.f)),
        static_cast<GLubyte>(std::clamp(color.g, 0.f, 255.f)),
        static_cast<GLubyte>(std::clamp(color.b, 0.f, 255.f))
    };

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

    constexpr double PI = 3.14159265358979323846;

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
        return std::atan2(from.cross(to), from.dot(to));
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

struct BuildContext {
    LevelEditorLayer* editorLayer = nullptr;
    cocos2d::CCArray* created = nullptr;

    Image const* image = nullptr;

    cocos2d::CCPoint center;
    double scale = 1.0;

    int leaves = 0;
    int maxLeaves = MAX_LEAVES;
};

void buildRegion(
    BuildContext& context,
    Rect const& rect
) {
    if (
        !context.image ||
        rect.x1 <= rect.x0 ||
        rect.y1 <= rect.y0
    ) {
        return;
    }

    Stats stats = calculateStats(*context.image, rect);

    if (stats.color.a < 0.04f) {
        return;
    }

    int width = rect.x1 - rect.x0;
    int height = rect.y1 - rect.y0;
    int largest = std::max(width, height);

    bool splitForSize = largest > 1;

    bool splitForColor =
        largest > 2 &&
        stats.variance > 1450.0;

    if (
        (splitForSize || splitForColor) &&
        context.leaves + 4 < context.maxLeaves
    ) {
        int middleX = rect.x0 + width / 2;
        int middleY = rect.y0 + height / 2;

        if (width > 1 && height > 1) {
            buildRegion(context, {
                rect.x0, rect.y0,
                middleX, middleY
            });

            buildRegion(context, {
                middleX, rect.y0,
                rect.x1, middleY
            });

            buildRegion(context, {
                middleX, middleY,
                rect.x1, rect.y1
            });

            buildRegion(context, {
                rect.x0, middleY,
                middleX, rect.y1
            });

            return;
        }

        if (width > 1) {
            buildRegion(context, {
                rect.x0, rect.y0,
                middleX, rect.y1
            });

            buildRegion(context, {
                middleX, rect.y0,
                rect.x1, rect.y1
            });

            return;
        }

        if (height > 1) {
            buildRegion(context, {
                rect.x0, rect.y0,
                rect.x1, middleY
            });

            buildRegion(context, {
                rect.x0, middleY,
                rect.x1, rect.y1
            });

            return;
        }
    }

    ++context.leaves;

    int x0 = rect.x0;
    int y0 = rect.y0;
    int x1 = rect.x1;
    int y1 = rect.y1;

    if (x1 <= x0 || y1 <= y0) {
        return;
    }

    Point topLeft = {
        static_cast<double>(x0),
        static_cast<double>(y0)
    };

    Point topRight = {
        static_cast<double>(x1),
        static_cast<double>(y0)
    };

    Point bottomRight = {
        static_cast<double>(x1),
        static_cast<double>(y1)
    };

    Point bottomLeft = {
        static_cast<double>(x0),
        static_cast<double>(y1)
    };

    Color firstColor = triangleColor(
        *context.image,
        x0,
        y0,
        std::max(x0, x1 - 1),
        y0,
        std::max(x0, x1 - 1),
        std::max(y0, y1 - 1)
    );

    Color secondColor = triangleColor(
        *context.image,
        x0,
        y0,
        std::max(x0, x1 - 1),
        std::max(y0, y1 - 1),
        x0,
        std::max(y0, y1 - 1)
    );

    createTriangle(
        context.editorLayer,
        context.created,
        topLeft,
        topRight,
        bottomRight,
        *context.image,
        context.center,
        context.scale,
        firstColor
    );

    createTriangle(
        context.editorLayer,
        context.created,
        topLeft,
        bottomRight,
        bottomLeft,
        *context.image,
        context.center,
        context.scale,
        secondColor
    );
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

    Image source;
    source.width = sourceWidth;
    source.height = sourceHeight;

    source.pixels.assign(
        decoded,
        decoded +
            static_cast<std::size_t>(sourceWidth) *
            sourceHeight * 4
    );

    triangleCount = std::clamp(triangleCount, 500, 24000);

    int targetLeaves = std::clamp(
        triangleCount / 2,
        250,
        MAX_LEAVES
    );

    int imageDetail = std::clamp(
        static_cast<int>(
            std::ceil(
                std::sqrt(static_cast<double>(triangleCount))
            )
        ),
        48,
        160
    );

    Image image = resizeImage(source, imageDetail);

    if (image.width <= 0 || image.height <= 0) {
        return Err("Could not prepare the image.");
    }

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
        static_cast<double>(std::max(image.width, image.height));

    BuildContext context;
    context.editorLayer = editorLayer;
    context.created = created;
    context.image = &image;
    context.center = center;
    context.scale = scale;
    context.maxLeaves = targetLeaves;

    buildRegion(
        context,
        {
            0,
            0,
            image.width,
            image.height
        }
    );

    if (created->count() == 0) {
        return Err("No visible image polygons were generated.");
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

    return Ok(static_cast<int>(created->count()));
}

} // namespace image_importer
