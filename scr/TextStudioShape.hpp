#pragma once

#include <Geode/Geode.hpp>
#include <cstddef>
#include <string>
#include <vector>

struct TextStudioPoint {
    double x = 0.0;
    double y = 0.0;
};

struct TextStudioContour {
    std::vector<TextStudioPoint> vertices;
    std::vector<TextStudioPoint> controls;
    std::vector<bool> curved;
};

struct TextStudioGlyphShape {
    std::vector<TextStudioContour> contours;
};

bool textStudioCreatePreview();
void textStudioApply();
void textStudioCancel();
bool textStudioIsActive();

bool textStudioDrawFontPreview(
    cocos2d::CCDrawNode* node,
    std::string const& text,
    float width,
    float height
);

// Отдельный рендерер предпросмотра TTF.
// Не изменяет геометрию уже открытого текстового чертежа.
bool textStudioDrawCleanFontPreview(
    cocos2d::CCDrawNode* node,
    std::string const& text,
    float width,
    float height
);

void textStudioUpdatePreview();
bool textStudioBeginEdit(TextStudioPoint point);
void textStudioMoveEdit(TextStudioPoint point);
void textStudioEndEdit();

std::vector<TextStudioGlyphShape> const& textStudioGetGlyphs();
