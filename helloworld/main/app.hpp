#pragma once

#include "screen.hpp"
#include "text.hpp"
#include "water.hpp"

// 앱에 무엇을 보여 줄지 적는 곳입니다.
class App {
public:
    void run(Display& display) const;

private:
    Screen black_screen{Colors::Black};
    Water water{Colors::Blue};

    Text greeting{"Hello Leo!!", Colors::White, Font{Fonts::NotoSansKR, FontSize{24}}};
    Text happiness{"오늘도 행복한 하루!", Colors::White, Font{Fonts::NotoSansKR, FontSize{24}}};
    Text confidence{"잘 할 수 있어!", Colors::White, Font{Fonts::NotoSansKR, FontSize{24}}};
};
