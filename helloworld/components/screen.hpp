#pragma once

#include "color.hpp"
#include "display.hpp"

// 화면 전체를 채울 바탕색을 담습니다.
class Screen {
public:
    explicit Screen(Color color) : color{color} {}

    void draw_on(Display& display) const { display.draw(*this); }

    const Color color;
};
