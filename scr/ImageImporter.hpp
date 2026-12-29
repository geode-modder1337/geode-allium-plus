#pragma once

#include <Geode/Geode.hpp>
#include <cstdint>
#include <functional>
#include <vector>

class LevelEditorLayer;

// Image Importer popup interface.
class ImageImporterPopup : public geode::Popup {
protected:
    std::vector<std::uint8_t> m_imageBytes;

    cocos2d::CCLabelBMFont* m_status = nullptr;
    cocos2d::CCLabelBMFont* m_countLabel = nullptr;
    cocos2d::CCLabelBMFont* m_backgroundLabel = nullptr;
    cocos2d::CCDrawNode* m_imagePreview = nullptr;

    geode::SliderNode* m_countSlider = nullptr;

    int m_triangleCount = 2400;
    bool m_removeBackground = false;

    bool init(std::vector<std::uint8_t> bytes);

    void addButton(
        const char* text,
        float x,
        float y,
        std::function<void()> callback
    );

    void openImagePicker();
    void updateSettingsLabels();
    void importSelectedImage();
    void applyDeformedImage();

public:
    static ImageImporterPopup* create();

    static ImageImporterPopup* createWithImageData(
        std::vector<std::uint8_t> bytes
    );
};

// Public API shared by the popup and editor touch handler.
namespace image_importer {

bool beginPreview(
    LevelEditorLayer* editorLayer,
    std::vector<std::uint8_t> const& bytes,
    int triangleCount,
    bool removeBackground
);

bool isPreviewActive();
void updatePreview();

bool beginEdit(cocos2d::CCPoint point);
void moveEdit(cocos2d::CCPoint point);
void endEdit();

geode::Result<int> applyPreview();

void cancelPreview();

geode::Result<int> importImage(
    LevelEditorLayer* editorLayer,
    std::vector<std::uint8_t> const& bytes,
    int triangleCount,
    bool removeBackground
);

bool drawPopupPreview(
    cocos2d::CCDrawNode* node,
    std::vector<std::uint8_t> const& bytes,
    float width,
    float height
);

} // namespace image_importer