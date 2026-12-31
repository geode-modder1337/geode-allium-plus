#include "ArtStudioCore.hpp"

#include "ArtStudioPopup.hpp"
#include "ObjectBrushPopup.hpp"
#include "ShapePresets.hpp"
#include "ShapePresetsPopup.hpp"
#include "ShapeEditorCore.hpp"
#include "LassoTool.hpp"
#include "FillTool.hpp"
#include "DropperTool.hpp"
#include "ShapeEditorPopup.hpp"
#include "TextStudioPopup.hpp"
#include "ReferenceImage.hpp"

#include "ui/ToolBar.hpp"
#include "ui/EditorInput.hpp"


class $modify(ArtStudioEditorUI, EditorUI) {
    struct Fields {
        ArtStudioEditorInputState input;
        geode::Ref<CCArray> savedSelection = nullptr;
    };

    void captureTabSelection() {
        auto saved = CCArray::create();
        if (!saved) return;

        auto addUnique = [saved](GameObject* object) {
            if (!object) return;

            if (saved->indexOfObject(object) == UINT_MAX) {
                saved->addObject(object);
            }
        };

        if (m_selectedObject) {
            addUnique(m_selectedObject);
        }

        if (m_selectedObjects) {
            for (int i = 0; i < m_selectedObjects->count(); i++) {
                auto object = static_cast<GameObject*>(
                    m_selectedObjects->objectAtIndex(i)
                );

                addUnique(object);
            }
        }

        m_fields->savedSelection = saved;
    }

    void restoreTabSelection() {
        auto saved = m_fields->savedSelection;

        if (!saved || saved->count() == 0) return;

        if (!m_editorLayer || !m_editorLayer->m_objectLayer) {
            return;
        }

        auto validObjects = CCArray::create();
        if (!validObjects) return;

        for (int i = 0; i < saved->count(); i++) {
            auto object = static_cast<GameObject*>(
                saved->objectAtIndex(i)
            );

            if (!object) continue;

            if (
                object->getParent() !=
                m_editorLayer->m_objectLayer
            ) {
                continue;
            }

            validObjects->addObject(object);
        }

        if (validObjects->count() > 0) {
            this->changeSelectedObjects(
                validObjects,
                true
            );
        }
    }

    bool ccTouchBegan(
        cocos2d::CCTouch* touch,
        cocos2d::CCEvent* event
    ) {
        if (reference_tool::touchBegan(this, touch)) {
            return true;
        }

        if (dropper_tool::touchBegan(this, touch)) {
            return true;
        }

        if (
            editor_input::touchBegan(
                this,
                m_fields->input,
                touch,
                event
            )
        ) {
            return true;
        }

        return EditorUI::ccTouchBegan(touch, event);
    }

    void ccTouchMoved(
        cocos2d::CCTouch* touch,
        cocos2d::CCEvent* event
    ) {
        if (reference_tool::touchMoved(this, touch)) {
            return;
        }

        if (dropper_tool::touchMoved(this, touch)) {
            return;
        }

        if (
            editor_input::touchMoved(
                this,
                m_fields->input,
                touch,
                event
            )
        ) {
            return;
        }

        EditorUI::ccTouchMoved(touch, event);
    }

    void ccTouchEnded(
        cocos2d::CCTouch* touch,
        cocos2d::CCEvent* event
    ) {
        if (reference_tool::touchEnded(this, touch)) {
            return;
        }

        if (dropper_tool::touchEnded(this, touch)) {
            return;
        }

        if (
            editor_input::touchEnded(
                this,
                m_fields->input,
                touch,
                event
            )
        ) {
            return;
        }

        EditorUI::ccTouchEnded(touch, event);
    }

    void onExit() {
        reference_tool::reset(nullptr);
        EditorUI::onExit();
    }

    bool init(LevelEditorLayer* editorLayer) {
        if (!EditorUI::init(editorLayer)) {
            return false;
        }

        g_brushActive = false;

        g_shapeEditorActive = false;
        g_shapeEditorEditing = false;

        g_brushButtonBackground = nullptr;
        g_brushPreviewNode = nullptr;
        g_shapePreviewNode = nullptr;

        m_fields->savedSelection = nullptr;

        editor_input::reset(m_fields->input);

        lasso_tool::setPreviewNode(nullptr);
        lasso_tool::setActive(false);
        updateLassoButtonVisual();

        fill_tool::setActive(false);
        fill_tool::setButtonBackground(nullptr);

        dropper_tool::setActive(false);
        dropper_tool::setButtonBackground(nullptr);
        dropper_tool::setPreviewNode(nullptr);

        shape_presets::setPreviewNode(nullptr);
        shape_presets::setActive(false);
        shape_presets::cancel();

        updatePresetButtonVisual();

        if (
            m_editorLayer &&
            m_editorLayer->m_objectLayer
        ) {
            reference_tool::reset(
                m_editorLayer->m_objectLayer
            );

            auto brushPreview = CCDrawNode::create();

            if (brushPreview) {
                g_brushPreviewNode = brushPreview;

                editor_input::setBrushPreviewNode(
                    m_fields->input,
                    brushPreview
                );

                m_editorLayer->m_objectLayer->addChild(
                    brushPreview,
                    1000000
                );
            }

            auto shapePreview = CCDrawNode::create();

            if (shapePreview) {
                g_shapePreviewNode = shapePreview;

                m_editorLayer->m_objectLayer->addChild(
                    shapePreview,
                    1000001
                );
            }

            auto lassoPreview = CCDrawNode::create();

            if (lassoPreview) {
                m_editorLayer->m_objectLayer->addChild(
                    lassoPreview,
                    1000002
                );

                lasso_tool::setPreviewNode(lassoPreview);
            }

            auto presetPreview = CCDrawNode::create();

            if (presetPreview) {
                m_editorLayer->m_objectLayer->addChild(
                    presetPreview,
                    1000003
                );

                shape_presets::setPreviewNode(presetPreview);
            }

            auto dropperPreview = CCDrawNode::create();

            if (dropperPreview) {
                m_editorLayer->m_objectLayer->addChild(
                    dropperPreview,
                    1000004
                );

                dropper_tool::setPreviewNode(dropperPreview);
            }
        }

        auto buildMode = alpha::editor_tabs::getMode(
            alpha::editor_tabs::Build
        );

        if (!buildMode) {
            log::warn("Allium Plus: Build mode not found");
            return true;
        }

        for (auto const& tab : buildMode->getAllTabs()) {
            if (!tab) continue;

            auto tabNode = tab->getNode();
            if (!tabNode) continue;

            tabNode->addEventListener(
                alpha::editor_tabs::Tab::SwitchTabEvent(
                    tab.get()
                ),
                [this](bool show) {
                    if (!show) {
                        captureTabSelection();
                    }
                }
            );
        }

        auto buttons = art_studio_ui::createToolButtons();

        auto tabNode = alpha::editor_tabs::EditorTab::create(
            buttons
        );

        if (!tabNode) {
            log::warn(
                "Allium Plus: failed to create toolbar tab"
            );
            return true;
        }

        tabNode->setID("allium-plus-tab-bar");

        CCNode* icon = CCSprite::create(
            "allium-plus-tab.png"_spr
        );

        if (icon) {
            icon->setScale(0.65f);
        }
        else {
            log::warn(
                "Allium Plus: failed to load custom tab icon"
            );

            icon = geode::Label::create(
                "AP",
                "bigFont.fnt"
            );
        }

        auto artStudioTab = buildMode->createTab(
            "allium-plus-tab",
            tabNode,
            icon,
            100
        );

        tabNode->addEventListener(
            alpha::editor_tabs::Tab::SwitchTabEvent(
                artStudioTab
            ),
            [this](bool show) {
                if (show) {
                    restoreTabSelection();
                }
                else {
                    g_brushActive = false;

                    g_shapeEditorActive = false;
                    g_shapeEditorEditing = false;

                    lasso_tool::setActive(false);
                    fill_tool::setActive(false);
                    dropper_tool::setActive(false);

                    shape_presets::setActive(false);
                    shape_presets::cancel();

                    reference_tool::setActive(false);

                    editor_input::cancel(
                        m_fields->input
                    );

                    updateBrushButtonVisual();
                    updateLassoButtonVisual();
                    updatePresetButtonVisual();
                    fill_tool::updateButtonVisual();
                    dropper_tool::updateButtonVisual();
                }
            }
        );

        updateBrushButtonVisual();
        updateLassoButtonVisual();
        updatePresetButtonVisual();
        fill_tool::updateButtonVisual();
        dropper_tool::updateButtonVisual();

        log::info(
            "Allium Plus toolbar initialized!"
        );

        return true;
    }
};