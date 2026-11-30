#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <filesystem>
#include <iomanip>
#include <sstream>
#include <string>

#include "app.hpp"

namespace {
std::ostringstream scene;
std::ostringstream water_config;
std::uint32_t background = 0;
int water_count = 0;

std::string quote(const char* text)
{
    std::ostringstream result;
    result << '"';
    for (const auto* p = reinterpret_cast<const unsigned char*>(text); *p; ++p) {
        if (*p == '"' || *p == '\\') result << '\\' << static_cast<char>(*p);
        else if (*p < 32) result << "\\u" << std::hex << std::setw(4) << std::setfill('0') << static_cast<int>(*p);
        else result << static_cast<char>(*p);
    }
    result << '"';
    return result.str();
}

std::string color(Color value)
{
    std::ostringstream result;
    result << '"' << '#' << std::uppercase << std::hex << std::setw(6) << std::setfill('0') << value.rgb << '"';
    return result.str();
}
}

void Display::draw(const Screen& screen)
{
    background = screen.color.rgb;
    scene << "{\n  \"screen\": \"hello\", \"w\": 480, \"h\": 480,\n"
          << "  \"screen_bg\": " << color(screen.color)
          << ", \"font\": \"fonts/NotoSansKR-Regular.otf\", \"objects\": [\n";
}

void Display::draw(const Text& text, Alignment alignment)
{
    if (text.font.family != Fonts::NotoSansKR || text.font.size.pixels <= 0) std::abort();
    const char* align = alignment == Alignment::Center ? "center" : alignment == Alignment::Right ? "right" : "left";
    scene << "    {\"type\": \"label\", \"name\": \"message\", \"x\": 0, \"y\": 220, \"w\": 480, \"h\": 40, "
          << "\"text\": " << quote(text.text) << ", \"font_size\": " << text.font.size.pixels
          << ", \"fg_color\": " << color(text.color) << ", \"text_align\": " << quote(align) << "}\n  ]\n}\n";
}

void Display::draw(const Water& water, const Text& text)
{
    if (text.font.family != Fonts::NotoSansKR || text.font.size.pixels <= 0) std::abort();
    if(water_count++)water_config << ",";
    water_config << "{\"text\":" << quote(text.text)
                 << ",\"font_size\":" << text.font.size.pixels
                 << ",\"text_color\":" << color(text.color)
                 << ",\"water_color\":" << color(water.color)
                 << ",\"background\":" << color(Color{background}) << "}";
    if(water_count==1)scene << "{\"type\":\"image\",\"name\":\"floating_message\","
          << "\"x\":0,\"y\":0,\"w\":480,\"h\":480,"
          << "\"image\":\"water.gif\",\"animation_codec\":\"lossless\",\"max_fps\":25}]}";
}

int main(int argc, char** argv)
{
    if (argc != 2) return 2;
    Display display;
    App app;
    app.run(display);
    std::ofstream file(argv[1], std::ios::binary);
    file << scene.str();
    if (!water_config.str().empty()) {
        std::ofstream config(std::filesystem::path(argv[1]).parent_path() / "water.json", std::ios::binary);
        config << "{\"messages\":[" << water_config.str() << "]}";
        if (!config) return 1;
    }
    return file ? 0 : 1;
}
