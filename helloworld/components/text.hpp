#pragma once

#include "alignment.hpp"
#include "color.hpp"
#include "font.hpp"
#include "display.hpp"

// 글의 내용, 색, 글꼴을 담습니다.
class Text {
public:
    Text(const char* text, Color color, Font font)
        : text{text}, color{color}, font{font} {}

    void draw_on(Display& display, Alignment alignment) const { display.draw(*this, alignment); }

    // "Hello Mosaico!" 같은 문자열 리터럴은 프로그램이 끝날 때까지 남습니다.
    // 다른 버퍼를 쓴다면 draw_on()이 끝날 때까지 그 내용을 유지해야 합니다.
    const char* const text;
    const Color color;
    const Font font;
};
