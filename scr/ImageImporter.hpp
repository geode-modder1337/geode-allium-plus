#pragma once

#include <Geode/Geode.hpp>
#include <cstdint>
#include <vector>

namespace image_importer {

geode::Result<int> importImage(
    LevelEditorLayer* editorLayer,
    std::vector<std::uint8_t> const& bytes,
    int triangleCount,
    bool removeBackground
);

bool beginPreview(
    LevelEditorLayer* editorLayer,
    std::vector<std::uint8_t> const& bytes,
    int triangleCount,
    bool removeBackground
);

bool isPreviewActive();
bool beginEdit(cocos2d::CCPoint point);
void moveEdit(cocos2d::CCPoint point);
void endEdit();
void updatePreview();
geode::Result<int> applyPreview();
void cancelPreview();

bool drawPopupPreview(
    cocos2d::CCDrawNode* node,
    std::vector<std::uint8_t> const& bytes,
    float width,
    float height
);

}