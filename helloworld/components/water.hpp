#pragma once

#include "color.hpp"
#include "display.hpp"
#include "text.hpp"

// 화면 높이의 절반을 수면으로 삼아 글자를 띄웁니다.
class Water {
public:
    explicit constexpr Water(Color color) : color{color} {}
    void float_on(Display& display, const Text& text) const { display.draw(*this, text); }
    const Color color;
};
