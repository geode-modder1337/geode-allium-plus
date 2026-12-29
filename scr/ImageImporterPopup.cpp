
#include "ImageImporterPopup.hpp"

#include "ImageImporter.hpp"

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

    if (!menu) {
        return;
    }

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
            if (callback) {
                callback();
            }
        }
    );

    menu->addChild(button);
    m_mainLayer->addChild(menu);
}

void ImageImporterPopup::updateSettingsLabels() {
    m_triangleCount = std::clamp(
        m_triangleCount,
        500,
        24000
    );

    m_triangleCount =
        500 + ((m_triangleCount - 500) / 5) * 5;

    if (m_countLabel) {
        m_countLabel->setString(
            fmt::format(
                "TRIANGLES: {}",
                m_triangleCount
            ).c_str()
        );
    }

    if (m_backgroundLabel) {
        m_backgroundLabel->setString(
            m_removeBackground
                ? "BACKGROUND: REMOVE"
                : "BACKGROUND: KEEP"
        );
    }

    if (m_status) {
        m_status->setString(
            m_imageBytes.empty()
                ? "SELECT AN IMAGE"
                : "IMAGE READY"
        );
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

            if (!selected.has_value()) {
                return;
            }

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

            if (popup) {
                popup->show();
            }
        }
    );
}

void ImageImporterPopup::importSelectedImage() {
    if (m_imageBytes.empty()) {
        if (m_status) {
            m_status->setString("SELECT AN IMAGE FIRST");
        }

        return;
    }

    auto editorUI = EditorUI::get();

    if (!editorUI || !editorUI->m_editorLayer) {
        FLAlertLayer::create(
            "IMAGE IMPORTER",
            "Open a level in the Geometry Dash editor first.",
            "OK"
        )->show();

        return;
    }

    auto result = image_importer::importImage(
        editorUI->m_editorLayer,
        m_imageBytes,
        m_triangleCount,
        m_removeBackground
    );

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
            "Image imported successfully. Created {} polygon objects.",
            count
        ).c_str(),
        "OK"
    )->show();
}

bool ImageImporterPopup::init(
    std::vector<std::uint8_t> bytes
) {
    if (!Popup::init(340.f, 220.f)) {
        return false;
    }

    m_imageBytes = std::move(bytes);

    setTitle("IMAGE IMPORTER");

    m_status = CCLabelBMFont::create(
        "SELECT AN IMAGE",
        "bigFont.fnt"
    );

    if (m_status) {
        m_status->setScale(0.32f);
        m_status->setPosition({170.f, 184.f});
        m_mainLayer->addChild(m_status);
    }

    addButton(
        "SELECT IMAGE",
        170.f,
        145.f,
        [this]() {
            openImagePicker();
        }
    );

    m_countLabel = CCLabelBMFont::create(
        "TRIANGLES: 500",
        "bigFont.fnt"
    );

    if (m_countLabel) {
        m_countLabel->setScale(0.31f);
        m_countLabel->setPosition({170.f, 105.f});
        m_mainLayer->addChild(m_countLabel);
    }

    addButton(
        "-500",
        65.f,
        105.f,
        [this]() {
            m_triangleCount = std::max(
                500,
                m_triangleCount - 500
            );

            updateSettingsLabels();
        }
    );

    addButton(
        "-5",
        115.f,
        105.f,
        [this]() {
            m_triangleCount = std::max(
                500,
                m_triangleCount - 5
            );

            updateSettingsLabels();
        }
    );

    addButton(
        "+5",
        225.f,
        105.f,
        [this]() {
            m_triangleCount = std::min(
                24000,
                m_triangleCount + 5
            );

            updateSettingsLabels();
        }
    );

    addButton(
        "+500",
        275.f,
        105.f,
        [this]() {
            m_triangleCount = std::min(
                24000,
                m_triangleCount + 500
            );

            updateSettingsLabels();
        }
    );

    m_backgroundLabel = CCLabelBMFont::create(
        "BACKGROUND: KEEP",
        "bigFont.fnt"
    );

    if (m_backgroundLabel) {
        m_backgroundLabel->setScale(0.28f);
        m_backgroundLabel->setPosition({170.f, 68.f});
        m_mainLayer->addChild(m_backgroundLabel);
    }

    addButton(
        "TOGGLE",
        170.f,
        39.f,
        [this]() {
            m_removeBackground = !m_removeBackground;
            updateSettingsLabels();
        }
    );

    addButton(
        "IMPORT",
        170.f,
        5.f,
        [this]() {
            importSelectedImage();
        }
    );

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
