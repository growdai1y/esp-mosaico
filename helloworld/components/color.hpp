#pragma once

#include <cstdint>

// 색 하나입니다. 0x 뒤의 여섯 자리는 빨강, 초록, 파랑의 양입니다.
class Color {
public:
    explicit constexpr Color(std::uint32_t rgb) : rgb{rgb} {}

    const std::uint32_t rgb;
};

// 자주 쓰는 색에 읽기 쉬운 이름을 붙였습니다.
namespace Colors {
inline constexpr Color Black{0x000000};
inline constexpr Color White{0xFFFFFF};
inline constexpr Color Red{0xFF0000};
inline constexpr Color Green{0x00FF00};
inline constexpr Color Blue{0x0000FF};
}
