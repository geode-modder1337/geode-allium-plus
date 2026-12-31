
#include "ReferenceImage.hpp"
#include "ReferenceImagePopup.hpp"

#include <Geode/utils/file.hpp>
#include <Geode/utils/async.hpp>

namespace reference_tool {

    static std::vector<geode::Ref<CCSprite>> s_images;
    static CCNode* s_layer = nullptr;

    static bool s_active = false;
    static int s_selected = -1;

    static int s_touchID = -1;
    static bool s_resizing = false;

    static cocos2d::CCPoint s_touchStart;
    static cocos2d::CCPoint s_imageStart;
    static float s_scaleStart = 1.f;
    static float s_resizeStartDistance = 1.f;

    static float distance(cocos2d::CCPoint a, cocos2d::CCPoint b) {
        float x = a.x - b.x;
        float y = a.y - b.y;
        return std::sqrt(x * x + y * y);
    }

    static cocos2d::CCRect getSpriteRect(CCSprite* sprite) {
        auto size = sprite->getContentSize();
        auto anchor = sprite->getAnchorPoint();
        auto position = sprite->getPosition();

        float width = size.width * sprite->getScaleX();
        float height = size.height * sprite->getScaleY();

        return cocos2d::CCRectMake(
            position.x - anchor.x * width,
            position.y - anchor.y * height,
            width,
            height
        );
    }

    static cocos2d::CCPoint getTouchPoint(
        EditorUI* editor,
        cocos2d::CCTouch* touch
    ) {
        if (
            !editor ||
            !editor->m_editorLayer ||
            !editor->m_editorLayer->m_objectLayer
        ) {
            return ccp(0.f, 0.f);
        }

        return editor->m_editorLayer->m_objectLayer->convertToNodeSpace(
            touch->getLocation()
        );
    }

    static void addImage(std::string const& path) {
        if (!s_layer) return;

        auto sprite = CCSprite::create(path.c_str());

        if (!sprite) {
            log::warn("Reference Image: failed to load {}", path);
            return;
        }

        auto size = sprite->getContentSize();

        if (size.width <= 0.f || size.height <= 0.f) {
            return;
        }

        float scale = 1.f;
        float longestSide = std::max(size.width, size.height);

        if (longestSide > 220.f) {
            scale = 220.f / longestSide;
        }

        sprite->setScale(scale);

        auto winSize = CCDirector::sharedDirector()->getWinSize();

        // Новые изображения немного смещаем,
        // чтобы их можно было различать при импорте нескольких файлов.
        float offset = static_cast<float>(s_images.size() % 6) * 24.f;

        sprite->setPosition(
            s_layer->convertToNodeSpace(
                ccp(
                    winSize.width * 0.5f + offset,
                    winSize.height * 0.5f - offset
                )
            )
        );

        sprite->setOpacity(190);

        s_layer->addChild(sprite, 999900);

        s_images.push_back(sprite);
        s_selected = static_cast<int>(s_images.size()) - 1;
    }

    static void openPicker() {
        geode::utils::file::FilePickOptions options;

        options.filters.push_back({
            "Images",
            {
                "*.png",
                "*.jpg",
                "*.jpeg",
                "*.webp"
            }
        });

        geode::async::spawn(
            geode::utils::file::pickMany(options),
            [](geode::utils::file::PickManyResult result) {
                if (!result) {
                    log::warn("Reference Image: file selection failed");
                    return;
                }

                auto paths = std::move(result).unwrap();

                for (auto const& path : paths) {
                    addImage(path.string());
                }
            }
        );
    }

    void reset(CCNode* objectLayer) {
        s_images.clear();
        s_layer = objectLayer;

        s_active = false;
        s_selected = -1;

        s_touchID = -1;
        s_resizing = false;
    }

    void setActive(bool active) {
        s_active = active;
        s_touchID = -1;
        s_resizing = false;
    }

    bool isActive() {
        return s_active;
    }

    bool hasSelection() {
        return
            s_selected >= 0 &&
            s_selected < static_cast<int>(s_images.size()) &&
            s_images[s_selected] != nullptr;
    }

    float getSelectedScale() {
        if (!hasSelection()) return 1.f;
        return s_images[s_selected]->getScale();
    }

    int getSelectedOpacity() {
        if (!hasSelection()) return 190;
        return static_cast<int>(s_images[s_selected]->getOpacity());
    }

    void setSelectedScale(float scale) {
        if (!hasSelection()) return;

        scale = std::clamp(scale, 0.05f, 8.f);
        s_images[s_selected]->setScale(scale);
    }

    void setSelectedOpacity(int opacity) {
        if (!hasSelection()) return;

        opacity = std::clamp(opacity, 0, 255);

        s_images[s_selected]->setOpacity(
            static_cast<GLubyte>(opacity)
        );
    }

    void deleteSelected() {
        if (!hasSelection()) return;

        auto sprite = s_images[s_selected];

        if (sprite) {
            sprite->removeFromParentAndCleanup(true);
        }

        s_images.erase(s_images.begin() + s_selected);

        s_selected = -1;
        s_touchID = -1;
        s_resizing = false;
    }

    void addMoreImages() {
        if (!s_layer) return;

        s_active = true;
        s_touchID = -1;
        s_resizing = false;

        openPicker();
    }

    void buttonPressed(EditorUI* editor) {
        if (
            !editor ||
            !editor->m_editorLayer ||
            !editor->m_editorLayer->m_objectLayer
        ) {
            return;
        }

        s_layer = editor->m_editorLayer->m_objectLayer;

        // При открытии настроек оставляем инструмент активным,
        // чтобы после закрытия можно было сразу двигать изображения.
        s_active = true;

        if (hasSelection()) {
            auto popup = ReferenceImagePopup::create();

            if (popup) {
                popup->show();
            }

            return;
        }

        openPicker();
    }

    bool touchBegan(
        EditorUI* editor,
        cocos2d::CCTouch* touch
    ) {
        if (!s_active) return false;
        if (s_touchID != -1) return true;

        if (
            !editor ||
            !editor->m_editorLayer ||
            !editor->m_editorLayer->m_objectLayer
        ) {
            return true;
        }

        auto point = getTouchPoint(editor, touch);

        s_selected = -1;
        s_resizing = false;

        // Ищем верхнее изображение под пальцем.
        for (
            int i = static_cast<int>(s_images.size()) - 1;
            i >= 0;
            i--
        ) {
            auto sprite = s_images[i];
            if (!sprite) continue;

            auto rect = getSpriteRect(sprite);

            if (!rect.containsPoint(point)) {
                continue;
            }

            s_selected = i;
            s_touchID = touch->getID();

            s_touchStart = point;
            s_imageStart = sprite->getPosition();
            s_scaleStart = sprite->getScale();

            auto center = sprite->getPosition();

            float halfWidth =
                sprite->getContentSize().width *
                sprite->getScale() * 0.5f;

            float halfHeight =
                sprite->getContentSize().height *
                sprite->getScale() * 0.5f;

            auto resizeHandle = ccp(
                center.x + halfWidth,
                center.y - halfHeight
            );

            s_resizing =
                distance(point, resizeHandle) <= 24.f;

            s_resizeStartDistance = std::max(
                1.f,
                distance(point, center)
            );

            // Поднимаем выбранное изображение выше остальных.
            sprite->retain();
            sprite->removeFromParentAndCleanup(false);
            s_layer->addChild(sprite, 999901);
            sprite->release();

            return true;
        }

        // Не передаём касание редактору, пока активен Reference Image.
        s_touchID = touch->getID();

        return true;
    }

    bool touchMoved(
        EditorUI* editor,
        cocos2d::CCTouch* touch
    ) {
        if (!s_active) return false;
        if (touch->getID() != s_touchID) return false;

        if (!hasSelection()) return true;

        auto sprite = s_images[s_selected];
        auto point = getTouchPoint(editor, touch);

        if (s_resizing) {
            float currentDistance = distance(
                point,
                s_imageStart
            );

            float ratio =
                currentDistance /
                s_resizeStartDistance;

            float newScale = std::clamp(
                s_scaleStart * ratio,
                0.05f,
                8.f
            );

            sprite->setScale(newScale);
        }
        else {
            // Перемещение изображения за пальцем.
            auto delta = ccp(
                point.x - s_touchStart.x,
                point.y - s_touchStart.y
            );

            sprite->setPosition(
                ccp(
                    s_imageStart.x + delta.x,
                    s_imageStart.y + delta.y
                )
            );
        }

        return true;
    }

    bool touchEnded(
        EditorUI* editor,
        cocos2d::CCTouch* touch
    ) {
        if (!s_active) return false;
        if (touch->getID() != s_touchID) return false;

        s_touchID = -1;
        s_resizing = false;

        return true;
    }
}
