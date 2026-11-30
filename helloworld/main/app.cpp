#include "app.hpp"

void App::run(Display& display) const
{
    // 1. 디스플레이에 검은 바탕을 그립니다.
    black_screen.draw_on(display);

    // 2. 처음부터 수면 위에 띄우고, 파도 세기 UI와 회전하는 태양을 표시합니다.
    water.float_on(display, greeting);
    water.float_on(display, happiness);
    water.float_on(display, confidence);
}
