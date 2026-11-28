#pragma once

class Screen;
class Text;
class Drawing;
class Water;
enum class Alignment;

// 실제 Mosaico 디스플레이에 그림을 전달합니다.
class Display {
public:
    void draw(const Screen& screen);
    void draw(const Text& text, Alignment alignment);
    void draw(const Water& water, const Text& text);
};
