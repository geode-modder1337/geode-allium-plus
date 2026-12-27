
#include "TextStudioShape.hpp"

// Используем тот же рендерер, что и основной Text Editor.
// Он повторно использует существующий TTF parser,
// построение контуров и triangulateGlyph().
//
// Это предотвращает появление длинных ошибочных линий,
// возникавших из-за повторной интерпретации TTF-контуров.

bool textStudioDrawCleanFontPreview(
    cocos2d::CCDrawNode* node,
    std::string const& text,
    float width,
    float height
) {
    return textStudioDrawFontPreview(
        node,
        text,
        width,
        height
    );
}
