
#include "GeometryBrush.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

using namespace geode::prelude;

namespace geometry_brush {

namespace {

constexpr int SQUARE_OBJECT_ID = 211;
constexpr int CIRCLE_OBJECT_ID = 725;

constexpr float SQUARE_BASE_SIZE = 30.f;
constexpr float CIRCLE_BASE_SIZE = 9.f;

constexpr float PI = 3.14159265358979323846f;

float length(cocos2d::CCPoint const& p) {
    return std::sqrt(p.x * p.x + p.y * p.y);
}

cocos2d::CCPoint normalize(cocos2d::CCPoint const& p) {
    float len = length(p);

    if (len <= 0.0001f) {
        return ccp(0.f, 0.f);
    }

    return ccp(p.x / len, p.y / len);
}

float dot(
    cocos2d::CCPoint const& a,
    cocos2d::CCPoint const& b
) {
    return a.x * b.x + a.y * b.y;
}

float cross(
    cocos2d::CCPoint const& a,
    cocos2d::CCPoint const& b
) {
    return a.x * b.y - a.y * b.x;
}

GameObject* createDecorativeObject(
    LevelEditorLayer* layer,
    int objectID,
    cocos2d::CCPoint const& position
) {
    if (!layer) return nullptr;

    auto object = layer->createObject(
        objectID,
        position,
        false
    );

    if (!object) return nullptr;

    // Объединяем создание всех частей штриха в один Undo.
    if (
        layer->m_undoObjects &&
        layer->m_undoObjects->count() > 0
    ) {
        layer->m_undoObjects->removeLastObject();
    }

    return object;
}

void createRectangle(
    LevelEditorLayer* layer,
    cocos2d::CCPoint const& start,
    cocos2d::CCPoint const& end,
    float halfWidth,
    float overlap,
    std::vector<GameObject*>& created
) {
    auto direction = normalize(end - start);

    float segmentLength = length(end - start);

    if (segmentLength < 0.01f) return;

    // Один и тот же normal на обоих концах:
    // получаем настоящий прямоугольник без перекоса.
    cocos2d::CCPoint normal = ccp(
        -direction.y * halfWidth,
        direction.x * halfWidth
    );

    auto extendedStart = start - direction * overlap;
    auto extendedEnd = end + direction * overlap;

    auto p1 = extendedStart + normal;
    auto p2 = extendedStart - normal;

    float rectangleWidth = length(p2 - p1);
    float rectangleHeight =
        segmentLength + overlap * 2.f;

    if (
        rectangleWidth < 0.5f ||
        rectangleHeight < 0.5f
    ) {
        return;
    }

    auto center = (extendedStart + extendedEnd) / 2.f;

    float directionAngle = std::atan2(
        direction.y,
        direction.x
    );

    float rotation =
        90.f - directionAngle * 180.f / PI;

    auto object = createDecorativeObject(
        layer,
        SQUARE_OBJECT_ID,
        center
    );

    if (!object) return;

    object->setRotation(rotation);

    object->updateCustomScaleX(
        rectangleWidth / SQUARE_BASE_SIZE
    );

    object->updateCustomScaleY(
        rectangleHeight / SQUARE_BASE_SIZE
    );

    created.push_back(object);
}

void createCircle(
    LevelEditorLayer* layer,
    cocos2d::CCPoint const& center,
    float radius,
    std::vector<GameObject*>& created
) {
    if (radius <= 0.5f) return;

    auto object = createDecorativeObject(
        layer,
        CIRCLE_OBJECT_ID,
        center
    );

    if (!object) return;

    float scale = radius * 2.f / CIRCLE_BASE_SIZE;

    object->updateCustomScaleX(scale);
    object->updateCustomScaleY(scale);

    created.push_back(object);
}

} // namespace


void draw(
    LevelEditorLayer* layer,
    std::vector<cocos2d::CCPoint> const& inputPoints,
    float width
) {
    if (!layer || !layer->m_undoObjects) return;
    if (inputPoints.empty()) return;

    width = std::clamp(width, 3.f, 300.f);

    const float halfWidth = width * 0.5f;

    // Уменьшенное перекрытие:
    // сегменты соприкасаются, но почти не заходят друг на друга.
    const float overlap = std::clamp(
        width * 0.025f,
        0.35f,
        0.8f
    );

    std::vector<cocos2d::CCPoint> points;
    points.reserve(inputPoints.size());

    // Удаляем только практически совпадающие точки.
    for (auto const& point : inputPoints) {
        if (
            points.empty() ||
            points.back().getDistance(point) > 0.5f
        ) {
            points.push_back(point);
        }
    }

    if (points.empty()) return;

    std::vector<GameObject*> created;

    // Одиночное касание.
    if (points.size() == 1) {
        auto object = createDecorativeObject(
            layer,
            SQUARE_OBJECT_ID,
            points.front()
        );

        if (object) {
            float scale = width / SQUARE_BASE_SIZE;

            object->updateCustomScaleX(scale);
            object->updateCustomScaleY(scale);

            created.push_back(object);
        }
    }
    else {
        const size_t segmentCount = points.size() - 1;

        std::vector<cocos2d::CCPoint> directions(
            segmentCount
        );

        // Сначала вычисляем все направления.
        for (size_t i = 0; i < segmentCount; ++i) {
            directions[i] = normalize(
                points[i + 1] - points[i]
            );
        }

        // Прямоугольные сегменты.
        for (size_t i = 0; i < segmentCount; ++i) {
            if (length(directions[i]) <= 0.0001f) {
                continue;
            }

            createRectangle(
                layer,
                points[i],
                points[i + 1],
                halfWidth,
                overlap,
                created
            );
        }

        // Закруглённые окончания штриха.
        createCircle(
            layer,
            points.front(),
            halfWidth,
            created
        );

        createCircle(
            layer,
            points.back(),
            halfWidth,
            created
        );

        // Соединения на поворотах.
        for (size_t i = 1; i + 1 < points.size(); ++i) {
            auto const& previous = directions[i - 1];
            auto const& next = directions[i];

            if (
                length(previous) <= 0.0001f ||
                length(next) <= 0.0001f
            ) {
                continue;
            }

            float turn = std::atan2(
                cross(previous, next),
                dot(previous, next)
            );

            if (std::abs(turn) > PI / 90.f) {
                createCircle(
                    layer,
                    points[i],
                    halfWidth,
                    created
                );
            }
        }
    }

    if (created.empty()) return;

    auto objects = CCArray::create();

    if (!objects) return;

    for (auto object : created) {
        if (object) {
            objects->addObject(object);
        }
    }

    if (objects->count() == 0) return;

    // Настоящий Link Controls для всего одного штриха.
    // Прямоугольники, окончания и соединения входят в одну группу.
    if (objects->count() > 1) {
        layer->groupStickyObjects(objects);
    }

    // Один Undo для всего созданного штриха.
    layer->m_undoObjects->addObject(
        UndoObject::createWithArray(
            objects,
            UndoCommand::Paste
        )
    );
}

} // namespace geometry_brush
