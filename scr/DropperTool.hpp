#pragma once

#include "ArtStudioCore.hpp"

namespace dropper_tool {

    void setActive(bool active);
    bool isActive();

    void setButtonBackground(CCSprite* background);
    void updateButtonVisual();

    void setPreviewNode(CCDrawNode* node);

    bool touchBegan(
        EditorUI* editor,
        cocos2d::CCTouch* touch
    );

    bool touchMoved(
        EditorUI* editor,
        cocos2d::CCTouch* touch
    );

    bool touchEnded(
        EditorUI* editor,
        cocos2d::CCTouch* touch
    );

}