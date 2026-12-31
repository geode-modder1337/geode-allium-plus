
#pragma once

#include "ArtStudioCore.hpp"
#include "ReferenceImage.hpp"

#include <Geode/ui/SliderNode.hpp>

class ReferenceImagePopup : public geode::Popup {
protected:
    CCLabelBMFont* m_scaleLabel = nullptr;
    CCLabelBMFont* m_opacityLabel = nullptr;

    void updateScaleLabel() {
        if (!m_scaleLabel) return;

        m_scaleLabel->setString(
            fmt::format(
                "SIZE: {:.2f}x",
                reference_tool::getSelectedScale()
            ).c_str()
        );
    }

    void updateOpacityLabel() {
        if (!m_opacityLabel) return;

        m_opacityLabel->setString(
            fmt::format(
                "OPACITY: {}%",
                static_cast<int>(
                    reference_tool::getSelectedOpacity() * 100.f / 255.f
                )
            ).c_str()
        );
    }

    void addButton(
        const char* text,
        float x,
        float y,
        std::function<void()> callback
    ) {
        auto menu = CCMenu::create();
        menu->setPosition({x, y});

        auto sprite = ButtonSprite::create(
            text,
            80,
            0,
            0.35f,
            false,
            "bigFont.fnt",
            "GJ_button_01.png",
            0.f
        );

        auto button = CCMenuItemExt::createSpriteExtra(
            sprite,
            [callback](CCMenuItemSpriteExtra*) {
                callback();
            }
        );

        menu->addChild(button);
        m_mainLayer->addChild(menu);
    }

    bool init() {
        if (!Popup::init(340.f, 220.f)) {
            return false;
        }

        setTitle("REFERENCE IMAGE");

        m_scaleLabel = CCLabelBMFont::create(
            "",
            "bigFont.fnt"
        );

        m_scaleLabel->setScale(0.32f);
        m_scaleLabel->setPosition({170.f, 170.f});
        m_mainLayer->addChild(m_scaleLabel);

        auto scaleSlider = geode::SliderNode::create(
            [this](geode::SliderNode*, float value) {
                reference_tool::setSelectedScale(value);
                updateScaleLabel();
            }
        );

        if (scaleSlider) {
            scaleSlider->setMin(0.05f);
            scaleSlider->setMax(8.f);
            scaleSlider->setSnapStep(0.05f);
            scaleSlider->setContentSize({200.f, 12.f});
            scaleSlider->setPosition({170.f, 143.f});
            scaleSlider->setTouchPriority(
                kCCMenuHandlerPriority - 1
            );

            m_mainLayer->addChild(scaleSlider, 5);
            scaleSlider->setValue(
                reference_tool::getSelectedScale()
            );
        }

        m_opacityLabel = CCLabelBMFont::create(
            "",
            "bigFont.fnt"
        );

        m_opacityLabel->setScale(0.32f);
        m_opacityLabel->setPosition({170.f, 105.f});
        m_mainLayer->addChild(m_opacityLabel);

        auto opacitySlider = geode::SliderNode::create(
            [this](geode::SliderNode*, float value) {
                reference_tool::setSelectedOpacity(
                    static_cast<int>(value)
                );

                updateOpacityLabel();
            }
        );

        if (opacitySlider) {
            opacitySlider->setMin(0.f);
            opacitySlider->setMax(255.f);
            opacitySlider->setSnapStep(1.f);
            opacitySlider->setContentSize({200.f, 12.f});
            opacitySlider->setPosition({170.f, 78.f});
            opacitySlider->setTouchPriority(
                kCCMenuHandlerPriority - 1
            );

            m_mainLayer->addChild(opacitySlider, 5);
            opacitySlider->setValue(
                static_cast<float>(
                    reference_tool::getSelectedOpacity()
                )
            );
        }

        addButton("ADD IMAGE", 65.f, 30.f, [this]() {
            this->onClose(nullptr);
            reference_tool::addMoreImages();
        });

        addButton("DELETE", 170.f, 30.f, [this]() {
            reference_tool::deleteSelected();
            this->onClose(nullptr);
        });

        addButton("DONE", 275.f, 30.f, [this]() {
            this->onClose(nullptr);
        });

        updateScaleLabel();
        updateOpacityLabel();

        return true;
    }

public:
    static ReferenceImagePopup* create() {
        auto ret = new ReferenceImagePopup();

        if (ret->init()) {
            ret->autorelease();
            return ret;
        }

        delete ret;
        return nullptr;
    }
};
