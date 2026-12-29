#include "ImageImporter.hpp"

#include <Geode/modify/EditorUI.hpp>

using namespace geode::prelude;

class $modify(ImageImporterEditorInput, EditorUI) {
    struct Fields {
        int m_imageImporterTouchID = -1;
    };

    bool ccTouchBegan(
        cocos2d::CCTouch* touch,
        cocos2d::CCEvent* event
    ) {
        if (!image_importer::isPreviewActive()) {
            return EditorUI::ccTouchBegan(touch, event);
        }

        if (m_fields->m_imageImporterTouchID != -1) {
            return EditorUI::ccTouchBegan(touch, event);
        }

        if (!m_editorLayer || !m_editorLayer->m_objectLayer) {
            return EditorUI::ccTouchBegan(touch, event);
        }

        auto glPoint = CCDirector::get()->convertToGL(
            touch->getLocationInView()
        );

        auto editorWorld = this->convertToWorldSpace(glPoint);

        auto objectPoint =
            m_editorLayer->m_objectLayer->convertToNodeSpace(
                editorWorld
            );

        if (image_importer::beginEdit(objectPoint)) {
            m_fields->m_imageImporterTouchID = touch->getID();
            return true;
        }

        return EditorUI::ccTouchBegan(touch, event);
    }

    void ccTouchMoved(
        cocos2d::CCTouch* touch,
        cocos2d::CCEvent* event
    ) {
        if (
            image_importer::isPreviewActive() &&
            touch->getID() == m_fields->m_imageImporterTouchID
        ) {
            if (!m_editorLayer || !m_editorLayer->m_objectLayer) {
                return;
            }

            auto glPoint = CCDirector::get()->convertToGL(
                touch->getLocationInView()
            );

            auto editorWorld = this->convertToWorldSpace(glPoint);

            auto objectPoint =
                m_editorLayer->m_objectLayer->convertToNodeSpace(
                    editorWorld
                );

            image_importer::moveEdit(objectPoint);
            return;
        }

        EditorUI::ccTouchMoved(touch, event);
    }

    void ccTouchEnded(
        cocos2d::CCTouch* touch,
        cocos2d::CCEvent* event
    ) {
        if (touch->getID() == m_fields->m_imageImporterTouchID) {
            image_importer::endEdit();
            m_fields->m_imageImporterTouchID = -1;
            return;
        }

        EditorUI::ccTouchEnded(touch, event);
    }
};