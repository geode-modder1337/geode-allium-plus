#pragma once

#include <Geode/Geode.hpp>
#include <cstdint>
#include <functional>
#include <vector>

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