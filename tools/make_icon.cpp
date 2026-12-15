// Renders the built-in cat into the app icon: packaging/purrlody.ico (16-256 px)
// and packaging/purrlody-256.png. Run from the repo root (see packaging/build_release.sh).
#include "../CatRig.hpp"
#include <SFML/Graphics.hpp>
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <optional>
#include <vector>

int main() {
    CatRig cat;
    cat.setCoat(CatRig::coatNamed("tabby"));
    cat.setCollar(sf::Color(214, 54, 64));
    if (!cat.load("assets/cat")) return 1;
    cat.update(0.0f, {});

    // The cat on transparency, at its full drawn size
    const sf::Vector2u canvas(cat.canvasSize());
    sf::RenderTexture full;
    if (!full.resize(canvas)) return 2;
    full.clear(sf::Color::Transparent);
    cat.draw(full, sf::RenderStates::Default);
    full.display();
    const sf::Image image = full.getTexture().copyToImage();

    // Crop to the cat, as a square (a little margin round it)
    unsigned minX = canvas.x, minY = canvas.y, maxX = 0, maxY = 0;
    for (unsigned y = 0; y < canvas.y; ++y)
        for (unsigned x = 0; x < canvas.x; ++x)
            if (image.getPixel({x, y}).a > 8) {
                minX = std::min(minX, x); maxX = std::max(maxX, x);
                minY = std::min(minY, y); maxY = std::max(maxY, y);
            }
    if (maxX < minX) return 3;
    const float side = static_cast<float>(std::max(maxX - minX, maxY - minY)) * 1.04f;
    const sf::Vector2f centre{(minX + maxX) / 2.0f, (minY + maxY) / 2.0f};

    sf::Texture source(image);
    source.setSmooth(true);
    if (!source.generateMipmap()) return 4;   // Clean shrinking down to 16 px

    const unsigned sizes[] = {16, 20, 24, 32, 40, 48, 64, 128, 256};
    std::vector<std::vector<std::uint8_t>> pngs;
    for (unsigned size : sizes) {
        sf::RenderTexture rt;
        if (!rt.resize({size, size})) return 5;
        rt.clear(sf::Color::Transparent);
        sf::Sprite sprite(source);
        sprite.setOrigin(centre);
        sprite.setScale({size / side, size / side});
        sprite.setPosition({size / 2.0f, size / 2.0f});
        rt.draw(sprite, sf::BlendNone);
        rt.display();
        const sf::Image icon = rt.getTexture().copyToImage();
        if (size == 256 && !icon.saveToFile("packaging/purrlody-256.png")) return 6;
        const std::optional<std::vector<std::uint8_t>> png = icon.saveToMemory("png");
        if (!png) return 7;
        pngs.push_back(*png);
    }

    // .ico: a directory of PNG images (Windows Vista and later)
    std::ofstream ico("packaging/purrlody.ico", std::ios::binary);
    auto u16 = [&](unsigned v) { ico.put(char(v & 0xFF)); ico.put(char(v >> 8)); };
    auto u32 = [&](unsigned v) { u16(v & 0xFFFF); u16(v >> 16); };
    u16(0); u16(1); u16(static_cast<unsigned>(pngs.size()));
    unsigned offset = 6 + 16 * static_cast<unsigned>(pngs.size());
    for (size_t i = 0; i < pngs.size(); ++i) {
        const unsigned s = sizes[i];
        ico.put(char(s >= 256 ? 0 : s)); ico.put(char(s >= 256 ? 0 : s));   // 0 = 256
        ico.put(0); ico.put(0);   // No palette
        u16(1); u16(32);          // Planes, bits per pixel
        u32(static_cast<unsigned>(pngs[i].size())); u32(offset);
        offset += static_cast<unsigned>(pngs[i].size());
    }
    for (const auto& png : pngs) ico.write(reinterpret_cast<const char*>(png.data()), static_cast<std::streamsize>(png.size()));
    std::printf("Wrote packaging/purrlody.ico (%zu sizes) and packaging/purrlody-256.png\n", pngs.size());
    return ico ? 0 : 8;
}
