#include "ImageImporterPopup.hpp"
#include "ImageImporter.hpp"

#include <Geode/ui/SliderNode.hpp>
#include <Geode/utils/async.hpp>
#include <Geode/utils/file.hpp>

#include <algorithm>
#include <functional>
#include <optional>
#include <utility>
#include <vector>

using namespace geode::prelude;

void ImageImporterPopup::addButton(
    const char* text,
    float x,
    float y,
    std::function<void()> callback
) {
    auto menu = CCMenu::create();
    if (!menu) return;

    menu->setPosition({x, y});

    auto sprite = ButtonSprite::create(
        text,
        85,
        0,
        0.32f,
        false,
        "bigFont.fnt",
        "GJ_button_01.png",
        0.f
    );

    auto button = geode::cocos::CCMenuItemExt::createSpriteExtra(
        sprite,
        [callback](CCMenuItemSpriteExtra*) {
            if (callback) callback();
        }
    );

    menu->addChild(button);
    m_mainLayer->addChild(menu);
}

void ImageImporterPopup::updateSettingsLabels() {
    m_triangleCount = std::clamp(m_triangleCount, 500, 24000);
    m_triangleCount = 500 + ((m_triangleCount - 500) / 5) * 5;

    if (m_countLabel) {
        m_countLabel->setString(
            fmt::format("TRIANGLES: {}", m_triangleCount).c_str()
        );
    }

    if (m_backgroundLabel) {
        m_backgroundLabel->setString(
            m_removeBackground
                ? "BACKGROUND: REMOVE"
                : "BACKGROUND: KEEP"
        );
    }

    if (m_modeLabel) {
        m_modeLabel->setString(
            m_polygonMode
                ? "MODE: POLYGON"
                : "MODE: PIXEL"
        );
    }

    if (m_status) {
        if (image_importer::isPreviewActive()) {
            m_status->setString("IMAGE PREVIEW READY - DEFORM IT");
        }
        else {
            m_status->setString(
                m_imageBytes.empty()
                    ? "SELECT AN IMAGE"
                    : "IMAGE READY"
            );
        }
    }
}

void ImageImporterPopup::openImagePicker() {
    this->onClose(nullptr);

    geode::async::spawn(
        geode::utils::file::pick(
            geode::utils::file::PickMode::OpenFile,
            geode::utils::file::FilePickOptions {
                .filters = {
                    geode::utils::file::FilePickOptions::Filter {
                        .description = "Images",
                        .files = {
                            "*.png",
                            "*.jpg",
                            "*.jpeg",
                            "*.bmp"
                        }
                    }
                }
            }
        ),
        [](geode::Result<std::optional<asp::fs::Path>> result) {
            if (!result) {
                FLAlertLayer::create(
                    "IMAGE IMPORTER",
                    "Could not open the image picker.",
                    "OK"
                )->show();
                return;
            }

            auto selected = std::move(result).unwrap();
            if (!selected.has_value()) return;

            auto readResult =
                geode::utils::file::readBinary(*selected);

            if (!readResult) {
                FLAlertLayer::create(
                    "IMAGE IMPORTER",
                    "Could not read the selected image.",
                    "OK"
                )->show();
                return;
            }

            auto data = std::move(readResult).unwrap();

            std::vector<std::uint8_t> bytes(
                data.begin(),
                data.end()
            );

            auto popup =
                ImageImporterPopup::createWithImageData(
                    std::move(bytes)
                );

            if (popup) popup->show();
        }
    );
}

void ImageImporterPopup::importSelectedImage() {
    if (m_imageBytes.empty()) {
        if (m_status) m_status->setString("SELECT AN IMAGE FIRST");
        return;
    }

    auto ui = EditorUI::get();

    if (!ui || !ui->m_editorLayer) {
        FLAlertLayer::create(
            "IMAGE IMPORTER",
            "Open a level in the Geometry Dash editor first.",
            "OK"
        )->show();
        return;
    }

    if (!image_importer::beginPreview(
        ui->m_editorLayer,
        m_imageBytes,
        m_triangleCount,
        m_removeBackground,
        m_polygonMode
    )) {
        FLAlertLayer::create(
            "IMAGE IMPORTER",
            "Could not create the image preview. Check that the image is valid.",
            "OK"
        )->show();
        return;
    }

    this->onClose(nullptr);

    FLAlertLayer::create(
        "IMAGE IMPORTER",
        "Image preview created. Drag the eight handles to deform it. Drag the center to move it. Open Image Importer again and press APPLY when ready.",
        "OK"
    )->show();
}

void ImageImporterPopup::applyDeformedImage() {
    auto result = image_importer::applyPreview();

    if (!result) {
        FLAlertLayer::create(
            "IMAGE IMPORTER",
            result.unwrapErr().c_str(),
            "OK"
        )->show();
        return;
    }

    int count = result.unwrap();
    this->onClose(nullptr);

    FLAlertLayer::create(
        "IMAGE IMPORTER",
        fmt::format(
            "Image applied. Created {} editable triangle objects.",
            count
        ).c_str(),
        "OK"
    )->show();
}

bool ImageImporterPopup::init(
    std::vector<std::uint8_t> bytes
) {
    if (!Popup::init(360.f, 300.f)) {
        return false;
    }

    m_imageBytes = std::move(bytes);

    setTitle("IMAGE IMPORTER");

    m_status = CCLabelBMFont::create(
        "SELECT AN IMAGE",
        "bigFont.fnt"
    );

    if (m_status) {
        m_status->setScale(0.30f);
        m_status->setPosition({180.f, 265.f});
        m_mainLayer->addChild(m_status);
    }

    auto previewBackground = CCLayerColor::create(
        {20, 20, 25, 255},
        150.f,
        100.f
    );

    previewBackground->setPosition({105.f, 145.f});
    m_mainLayer->addChild(previewBackground);

    m_imagePreview = CCDrawNode::create();

    if (m_imagePreview) {
        m_imagePreview->setPosition({105.f, 145.f});
        m_mainLayer->addChild(m_imagePreview, 2);

        if (!m_imageBytes.empty()) {
            image_importer::drawPopupPreview(
                m_imagePreview,
                m_imageBytes,
                150.f,
                100.f
            );
        }
    }

    addButton(
        "SELECT IMAGE",
        180.f,
        125.f,
        [this]() {
            openImagePicker();
        }
    );

    // Режим импорта находится справа от кнопки выбора изображения.
    m_modeLabel = CCLabelBMFont::create(
        "MODE: POLYGON",
        "bigFont.fnt"
    );

    if (m_modeLabel) {
        m_modeLabel->setScale(0.25f);
        m_modeLabel->setPosition({290.f, 98.f});
        m_mainLayer->addChild(m_modeLabel);
    }

    addButton(
        "SWITCH",
        290.f,
        125.f,
        [this]() {
            m_polygonMode = !m_polygonMode;
            updateSettingsLabels();
        }
    );

    m_countLabel = CCLabelBMFont::create(
        "TRIANGLES: 500",
        "bigFont.fnt"
    );

    if (m_countLabel) {
        m_countLabel->setScale(0.30f);
        m_countLabel->setPosition({180.f, 96.f});
        m_mainLayer->addChild(m_countLabel);
    }

    m_countSlider = geode::SliderNode::create(
        [this](geode::SliderNode*, float value) {
            m_triangleCount = static_cast<int>(
                std::round(value / 5.f) * 5.f
            );

            m_triangleCount = std::clamp(
                m_triangleCount,
                500,
                24000
            );

            updateSettingsLabels();
        }
    );

    if (m_countSlider) {
        m_countSlider->setMin(500.f);
        m_countSlider->setMax(24000.f);
        m_countSlider->setSnapStep(5.f);
        m_countSlider->setContentSize({190.f, 12.f});
        m_countSlider->setPosition({180.f, 76.f});
        m_countSlider->setTouchPriority(
            kCCMenuHandlerPriority - 1
        );

        m_mainLayer->addChild(m_countSlider, 5);
        m_countSlider->setValue(
            static_cast<float>(m_triangleCount)
        );
    }

    m_backgroundLabel = CCLabelBMFont::create(
        "BACKGROUND: KEEP",
        "bigFont.fnt"
    );

    if (m_backgroundLabel) {
        m_backgroundLabel->setScale(0.27f);
        m_backgroundLabel->setPosition({180.f, 48.f});
        m_mainLayer->addChild(m_backgroundLabel);
    }

    addButton(
        "TOGGLE",
        180.f,
        24.f,
        [this]() {
            m_removeBackground = !m_removeBackground;
            updateSettingsLabels();
        }
    );

    if (image_importer::isPreviewActive()) {
        addButton(
            "APPLY",
            180.f,
            -3.f,
            [this]() {
                applyDeformedImage();
            }
        );
    }
    else {
        addButton(
            "IMPORT",
            180.f,
            -3.f,
            [this]() {
                importSelectedImage();
            }
        );
    }

    updateSettingsLabels();

    return true;
}

ImageImporterPopup* ImageImporterPopup::create() {
    auto ret = new ImageImporterPopup();

    if (ret->init({})) {
        ret->autorelease();
        return ret;
    }

    delete ret;
    return nullptr;
}

ImageImporterPopup* ImageImporterPopup::createWithImageData(
    std::vector<std::uint8_t> bytes
) {
    auto ret = new ImageImporterPopup();

    if (ret->init(std::move(bytes))) {
        ret->autorelease();
        return ret;
    }

    delete ret;
    return nullptr;
}