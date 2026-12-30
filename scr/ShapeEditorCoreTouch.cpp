#include "ShapeEditorCore.hpp"

void shapeEditorMoveLastPoint(ShapePoint point) {
    if (g_shapePolygon.closed || g_shapePolygon.vertices.empty()) {
        return;
    }

    const std::size_t lastIndex =
        g_shapePolygon.vertices.size() - 1;

    g_shapePolygon.vertices[lastIndex] = point;

    if (
        lastIndex > 0 &&
        lastIndex - 1 < g_shapePolygon.edgeControls.size()
    ) {
        auto const& previous = g_shapePolygon.vertices[lastIndex - 1];

        g_shapePolygon.edgeControls[lastIndex - 1] = {
            (previous.x + point.x) * 0.5,
            (previous.y + point.y) * 0.5
        };
    }

    updateShapeEditorPreview();
}