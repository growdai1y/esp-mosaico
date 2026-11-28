#pragma once

enum class Fonts {
    NotoSansKR
};

// 글자 크기는 픽셀 단위입니다.
class FontSize {
public:
    explicit constexpr FontSize(int pixels) : pixels{pixels} {}

    const int pixels;
};

// 글꼴과 크기를 함께 담습니다.
class Font {
public:
    constexpr Font(Fonts family, FontSize size) : family{family}, size{size} {}

    const Fonts family;
    const FontSize size;
};
