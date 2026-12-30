
#include "GeometryBrush.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

using namespace geode::prelude;

float g_geometryBrushOverlapSetting = 0.35f;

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

float distanceToSegment(
    cocos2d::CCPoint const& point,
    cocos2d::CCPoint const& start,
    cocos2d::CCPoint const& end
) {
    auto segment = end - start;
    float segmentLengthSquared = dot(segment, segment);

    if (segmentLengthSquared <= 0.0001f) {
        return point.getDistance(start);
    }

    float t = dot(point - start, segment) /
        segmentLengthSquared;

    t = std::clamp(t, 0.f, 1.f);

    auto projection = start + segment * t;

    return point.getDistance(projection);
}

// Упрощение траектории методом Ramer-Douglas-Peucker.
// Убирает промежуточные точки, которые почти не меняют форму линии.
void simplifyRange(
    std::vector<cocos2d::CCPoint> const& input,
    size_t first,
    size_t last,
    float tolerance,
    std::vector<bool>& keep
) {
    if (last <= first + 1) return;

    float maxDistance = tolerance;
    size_t farthest = first;

    for (size_t i = first + 1; i < last; ++i) {
        float distance = distanceToSegment(
            input[i],
            input[first],
            input[last]
        );

        if (distance > maxDistance) {
            maxDistance = distance;
            farthest = i;
        }
    }

    if (farthest == first) return;

    keep[farthest] = true;

    simplifyRange(
        input,
        first,
        farthest,
        tolerance,
        keep
    );

    simplifyRange(
        input,
        farthest,
        last,
        tolerance,
        keep
    );
}

std::vector<cocos2d::CCPoint> simplifyPath(
    std::vector<cocos2d::CCPoint> const& input,
    float tolerance
) {
    std::vector<cocos2d::CCPoint> points;

    if (input.empty()) return points;

    // Сначала удаляем почти совпадающие точки.
    std::vector<cocos2d::CCPoint> filtered;
    filtered.reserve(input.size());

    for (auto const& point : input) {
        if (
            filtered.empty() ||
            filtered.back().getDistance(point) > 1.f
        ) {
            filtered.push_back(point);
        }
    }

    if (filtered.size() <= 2) {
        return filtered;
    }

    std::vector<bool> keep(filtered.size(), false);

    keep.front() = true;
    keep.back() = true;

    simplifyRange(
        filtered,
        0,
        filtered.size() - 1,
        tolerance,
        keep
    );

    points.reserve(filtered.size());

    for (size_t i = 0; i < filtered.size(); ++i) {
        if (keep[i]) {
            points.push_back(filtered[i]);
        }
    }

    return points;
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

    // Все созданные части штриха попадут в один Undo.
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

    if (segmentLength < 0.5f) return;

    cocos2d::CCPoint normal = ccp(
        -direction.y * halfWidth,
        direction.x * halfWidth
    );

    auto extendedStart = start - direction * overlap;
    auto extendedEnd = end + direction * overlap;

    auto center = (extendedStart + extendedEnd) / 2.f;

    float rectangleWidth = halfWidth * 2.f;
    float rectangleHeight =
        segmentLength + overlap * 2.f;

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

    // Чем шире кисть, тем сильнее можно упростить траекторию.
    // Это не меняет размер штриха, только удаляет лишние точки.
    const float simplifyTolerance = std::clamp(
        width * 0.15f,
        2.5f,
        5.f
    );

    // Перекрытие соседних прямоугольников задаётся в настройках.
    const float overlap = std::clamp(
        g_geometryBrushOverlapSetting,
        0.f,
        5.f
    );

    auto points = simplifyPath(
        inputPoints,
        simplifyTolerance
    );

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

        for (size_t i = 0; i < segmentCount; ++i) {
            directions[i] = normalize(
                points[i + 1] - points[i]
            );
        }

        // Один вытянутый прямоугольник на каждый
        // оставшийся после упрощения участок линии.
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

        // Закруглённые окончания всего штриха.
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

        // Соединения только на заметных поворотах.
        // Мелкие изменения направления больше не создают
        // дополнительные объекты на каждом шаге пальца.
        constexpr float MIN_CORNER_ANGLE = 15.f;
        constexpr float MIN_CORNER_ANGLE_RAD =
            MIN_CORNER_ANGLE * PI / 180.f;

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

            if (std::abs(turn) >= MIN_CORNER_ANGLE_RAD) {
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

    // Весь штрих связывается в одну группу.
    if (objects->count() > 1) {
        layer->groupStickyObjects(objects);
    }

    // Один Undo для всего штриха.
    layer->m_undoObjects->addObject(
        UndoObject::createWithArray(
            objects,
            UndoCommand::Paste
        )
    );
}

} // namespace geometry_brush
