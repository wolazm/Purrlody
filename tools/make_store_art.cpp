// Renders the Steam store and library graphics (and the itch.io cover) from the
// built-in cat, at the exact sizes the stores ask for, into dist/steam-art/. Run from the repo root
// (see PUBLISHING.md for the build command).
#include "../CatRig.hpp"
#include "../ShapeArt.hpp"
#include <SFML/Graphics.hpp>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

namespace {
    const sf::Color BROWN(76, 46, 38);          // The cat's outline brown
    const sf::Color SKY_TOP(255, 236, 214);     // Warm cream
    const sf::Color SKY_BOTTOM(250, 206, 214);  // Soft rose
    const sf::Color NOTE_COLORS[] = {
        {255, 138, 170}, {255, 202, 105}, {120, 222, 170}, {125, 180, 250},
        {200, 150, 245}, {255, 158, 120}, {110, 210, 225}, {245, 150, 220}};

    sf::Font  g_font;
    sf::Image g_cat;      // The cat on transparency, cropped tight
    sf::Texture g_catTex;

    void background(sf::RenderTarget& rt, sf::Vector2f size) {
        sf::VertexArray quad(sf::PrimitiveType::TriangleStrip, 4);
        quad[0] = {{0, 0}, SKY_TOP};
        quad[1] = {{size.x, 0}, SKY_TOP};
        quad[2] = {{0, size.y}, SKY_BOTTOM};
        quad[3] = {{size.x, size.y}, SKY_BOTTOM};
        rt.draw(quad);
    }

    // A music note like the app's: oval head, stem, a flag (eighth) or not (quarter)
    void note(sf::RenderTarget& rt, sf::Vector2f at, float s, float tilt, sf::Color fill, bool eighth) {
        const sf::Color edge(static_cast<std::uint8_t>(fill.r * 0.45f + 19),
                             static_cast<std::uint8_t>(fill.g * 0.45f + 12),
                             static_cast<std::uint8_t>(fill.b * 0.45f + 10));
        sf::Transform tf;
        tf.translate(at).rotate(sf::degrees(tilt));
        const float headR = s * 0.55f, stemW = std::max(1.6f, s * 0.17f), stemH = s * 2.1f;
        const float edgeW = std::max(1.3f, s * 0.12f);
        for (int pass = 0; pass < 2; ++pass) {
            const float grow = pass == 0 ? edgeW : 0.0f;
            const sf::Color c = pass == 0 ? edge : fill;
            sf::CircleShape oval(headR + grow, 40);
            oval.setOrigin({headR + grow, headR + grow});
            oval.setScale({1.25f, 0.88f});
            oval.setRotation(sf::radians(-0.4f));
            oval.setFillColor(c);
            rt.draw(oval, tf);
            const sf::Vector2f base(headR * 1.05f - stemW, -headR * 0.15f);
            sf::RectangleShape stem({stemW + 2 * grow, stemH + 2 * grow});
            stem.setPosition(base - sf::Vector2f(grow, stemH + grow));
            stem.setFillColor(c);
            rt.draw(stem, tf);
            if (eighth) {
                // The flag: a smooth curl from the top of the stem, out and down
                const sf::Vector2f top = base + sf::Vector2f(stemW * 0.5f, -stemH + stemW * 0.4f);
                const sf::Vector2f ctrl1 = top + sf::Vector2f(s * 0.15f, s * 0.35f);
                const sf::Vector2f ctrl2 = top + sf::Vector2f(s * 0.85f, s * 0.55f);
                const sf::Vector2f end   = top + sf::Vector2f(s * 0.55f, s * 1.25f);
                std::vector<sf::Vector2f> curve;
                for (int i = 0; i <= 16; ++i) {
                    const float t = i / 16.0f, u = 1.0f - t;
                    const sf::Vector2f p = top * (u * u * u) + ctrl1 * (3 * u * u * t) +
                                           ctrl2 * (3 * u * t * t) + end * (t * t * t);
                    curve.push_back(tf.transformPoint(p));
                }
                ShapeArt::drawStroke(rt, curve, stemW * 1.15f + 2 * grow, c);
            }
        }
    }

    // A sprinkle of notes over a region (fractions of the canvas), avoiding nothing:
    // place them where the layout leaves room
    struct NoteSpot { float x, y, size, tilt; bool eighth; };
    void notes(sf::RenderTarget& rt, sf::Vector2f size, float unit, const std::vector<NoteSpot>& spots) {
        int i = 0;
        for (const NoteSpot& n : spots)
            note(rt, {n.x * size.x, n.y * size.y}, n.size * unit, n.tilt,
                 NOTE_COLORS[(i++ * 3) % std::size(NOTE_COLORS)], n.eighth);
    }

    // The cat with its feet at `ground`, centred on x, `height` px tall, with a soft shadow
    void cat(sf::RenderTarget& rt, sf::Vector2f ground, float height, bool shadow = true) {
        const sf::Vector2f catSize(g_catTex.getSize());
        const float k = height / catSize.y;
        if (shadow) {
            sf::CircleShape blob(catSize.x * k * 0.42f, 64);
            blob.setOrigin({blob.getRadius(), blob.getRadius()});
            blob.setScale({1.0f, 0.13f});
            blob.setPosition(ground + sf::Vector2f(0, -height * 0.01f));
            blob.setFillColor(sf::Color(150, 90, 100, 60));
            rt.draw(blob);
        }
        sf::Sprite sprite(g_catTex);
        sprite.setOrigin({catSize.x / 2.0f, catSize.y});
        sprite.setScale({k, k});
        sprite.setPosition(ground);
        rt.draw(sprite);
    }

    // "Purrlody" in Comfortaa: brown with a cream outline, centred on `centre`, `height` px cap-to-baseline
    void title(sf::RenderTarget& rt, sf::Vector2f centre, float height, bool shadow = true) {
        const unsigned px = static_cast<unsigned>(height * 1.35f);
        sf::Text text(g_font, "Purrlody", px);
        text.setStyle(sf::Text::Bold);
        text.setOutlineThickness(px * 0.07f);
        text.setOutlineColor(sf::Color(255, 250, 240));
        text.setFillColor(BROWN);
        const sf::FloatRect b = text.getLocalBounds();
        text.setOrigin({b.position.x + b.size.x / 2.0f, b.position.y + b.size.y / 2.0f});
        text.setPosition(centre);
        if (shadow) {
            sf::Text drop = text;
            drop.setFillColor(sf::Color(150, 90, 100, 70));
            drop.setOutlineColor(sf::Color(150, 90, 100, 70));
            drop.move({0, px * 0.05f});
            rt.draw(drop);
        }
        rt.draw(text);
    }

    // Width the title takes at a given height (to fit it into a box)
    float titleWidth(float height) {
        sf::Text text(g_font, "Purrlody", static_cast<unsigned>(height * 1.35f));
        text.setStyle(sf::Text::Bold);
        text.setOutlineThickness(height * 1.35f * 0.07f);
        return text.getLocalBounds().size.x;
    }
    float titleFit(float maxWidth, float maxHeight) {
        float h = maxHeight;
        while (h > 8 && titleWidth(h) > maxWidth) h *= 0.97f;
        return h;
    }

    template <typename DrawFn>
    bool save(const char* name, sf::Vector2u size, bool transparent, DrawFn draw) {
        // Drawn at 2x and shrunk, for smooth edges
        sf::RenderTexture big;
        if (!big.resize(size * 2u, sf::ContextSettings{0, 0, 8})) return false;
        big.clear(transparent ? sf::Color::Transparent : SKY_TOP);
        sf::View view(sf::FloatRect({0, 0}, sf::Vector2f(size)));
        big.setView(view);
        draw(big, sf::Vector2f(size));
        big.display();
        sf::Texture tex = big.getTexture();
        tex.setSmooth(true);
        if (!tex.generateMipmap()) return false;
        sf::RenderTexture out;
        if (!out.resize(size)) return false;
        out.clear(sf::Color::Transparent);
        sf::Sprite sprite(tex);
        sprite.setScale({0.5f, 0.5f});
        out.draw(sprite, sf::BlendNone);
        out.display();
        const std::string path = std::string("dist/steam-art/") + name;
        if (!out.getTexture().copyToImage().saveToFile(path)) return false;
        std::printf("  %-28s %ux%u\n", name, size.x, size.y);
        return true;
    }

    // Landscape capsule: title on the left, cat on the right
    void landscape(sf::RenderTarget& rt, sf::Vector2f s, bool notesToo = true) {
        background(rt, s);
        const float unit = s.y / 100.0f;
        if (notesToo)
            notes(rt, s, unit, {{0.08f, 0.22f, 6, -12, true}, {0.47f, 0.17f, 5, 10, false},
                                {0.56f, 0.40f, 4, -8, true}, {0.12f, 0.84f, 4.5f, 14, false},
                                {0.50f, 0.86f, 5, -6, true}, {0.95f, 0.15f, 4, 12, true}});
        cat(rt, {s.x * 0.76f, s.y * 0.97f}, s.y * 0.90f);
        const float h = titleFit(s.x * 0.44f, s.y * 0.26f);
        title(rt, {s.x * 0.27f, s.y * 0.50f}, h);
    }
}

int main() {
    std::filesystem::create_directories("dist/steam-art");
    if (!g_font.openFromFile("assets/fonts/Comfortaa.ttf")) return 1;

    // The cat, as in the icon, settled into its idle pose
    CatRig rig;
    rig.setCoat(CatRig::coatNamed("tabby"));
    rig.setCollar(sf::Color(214, 54, 64));
    if (!rig.load("assets/cat")) return 2;
    rig.update(0.0f, {});

    const sf::Vector2u canvas(rig.canvasSize());
    sf::RenderTexture full;
    if (!full.resize(canvas)) return 3;
    full.clear(sf::Color::Transparent);
    rig.draw(full, sf::RenderStates::Default);
    full.display();
    const sf::Image image = full.getTexture().copyToImage();
    unsigned minX = canvas.x, minY = canvas.y, maxX = 0, maxY = 0;
    for (unsigned y = 0; y < canvas.y; ++y)
        for (unsigned x = 0; x < canvas.x; ++x)
            if (image.getPixel({x, y}).a > 8) {
                minX = std::min(minX, x); maxX = std::max(maxX, x);
                minY = std::min(minY, y); maxY = std::max(maxY, y);
            }
    if (maxX < minX) return 4;
    g_cat = sf::Image({maxX - minX + 1, maxY - minY + 1});
    if (!g_cat.copy(image, {0, 0}, sf::IntRect({int(minX), int(minY)}, {int(maxX - minX + 1), int(maxY - minY + 1)}))) return 5;
    if (!g_catTex.loadFromImage(g_cat)) return 6;
    g_catTex.setSmooth(true);
    if (!g_catTex.generateMipmap()) return 7;
    std::printf("Cat art %ux%u px\nWriting dist/steam-art/:\n", g_cat.getSize().x, g_cat.getSize().y);

    bool ok = true;

    // Store capsules
    ok &= save("header_capsule.png", {920, 430}, false, [](auto& rt, sf::Vector2f s) { landscape(rt, s); });
    ok &= save("small_capsule.png", {462, 174}, false, [](auto& rt, sf::Vector2f s) {
        // Small: the title must read at thumbnail size, so it gets most of the room
        background(rt, s);
        cat(rt, {s.x * 0.83f, s.y * 0.98f}, s.y * 0.92f);
        title(rt, {s.x * 0.37f, s.y * 0.50f}, titleFit(s.x * 0.64f, s.y * 0.40f));
    });
    ok &= save("main_capsule.png", {1232, 706}, false, [](auto& rt, sf::Vector2f s) { landscape(rt, s); });
    auto portrait = [](auto& rt, sf::Vector2f s) {
        background(rt, s);
        const float unit = s.x / 100.0f;
        notes(rt, s, unit, {{0.11f, 0.235f, 4.5f, -12, true}, {0.86f, 0.33f, 5.5f, 10, false},
                            {0.92f, 0.80f, 4.5f, -8, true}, {0.10f, 0.80f, 4.5f, 14, false},
                            {0.50f, 0.27f, 4, 6, true}});
        cat(rt, {s.x * 0.5f, s.y * 0.96f}, s.y * 0.66f);
        title(rt, {s.x * 0.5f, s.y * 0.14f}, titleFit(s.x * 0.84f, s.y * 0.11f));
    };
    ok &= save("vertical_capsule.png", {748, 896}, false, portrait);

    // Library
    ok &= save("library_capsule.png", {600, 900}, false, portrait);
    ok &= save("library_header.png", {920, 430}, false, [](auto& rt, sf::Vector2f s) { landscape(rt, s); });
    ok &= save("library_hero.png", {3840, 1240}, false, [](auto& rt, sf::Vector2f s) {
        // No text or logo (Steam draws the library logo over it); keep the middle
        // band clear-ish since the hero is cropped on narrow windows
        background(rt, s);
        const float unit = s.y / 100.0f;
        notes(rt, s, unit, {{0.46f, 0.30f, 5, -12, true}, {0.51f, 0.68f, 4, 10, false},
                            {0.75f, 0.22f, 4.5f, -8, true}, {0.79f, 0.66f, 4, 14, false},
                            {0.38f, 0.78f, 3.5f, -6, true}, {0.90f, 0.40f, 3.5f, 8, true}});
        // Right of centre (Steam puts the library logo at the left), and no more
        // than ~1.6x the art's size so its outlines stay clean
        cat(rt, {s.x * 0.62f, s.y * 0.92f}, s.y * 0.50f);
    });
    ok &= save("library_logo.png", {1280, 720}, true, [](auto& rt, sf::Vector2f s) {
        title(rt, {s.x * 0.5f, s.y * 0.5f}, titleFit(s.x * 0.92f, s.y * 0.40f), false);
    });
    ok &= save("page_background.png", {1438, 810}, false, [](auto& rt, sf::Vector2f s) {
        background(rt, s);
        notes(rt, s, s.y / 100.0f, {{0.06f, 0.20f, 5, -12, true}, {0.93f, 0.30f, 5, 10, false},
                                    {0.08f, 0.70f, 4, 14, false}, {0.91f, 0.78f, 4, -8, true}});
    });

    // Community icon (JPG, no transparency)
    ok &= save("community_icon.jpg", {184, 184}, false, [](auto& rt, sf::Vector2f s) {
        background(rt, s);
        cat(rt, {s.x * 0.5f, s.y * 0.97f}, s.y * 0.92f, false);
    });

    // itch.io cover (630x500, close to square): title on top, cat below
    ok &= save("itch_cover.png", {630, 500}, false, [](auto& rt, sf::Vector2f s) {
        background(rt, s);
        notes(rt, s, s.y / 100.0f, {{0.10f, 0.42f, 5, -12, true}, {0.90f, 0.46f, 5, 10, false},
                                    {0.14f, 0.84f, 4, 14, false}, {0.86f, 0.86f, 4, -8, true}});
        cat(rt, {s.x * 0.5f, s.y * 0.97f}, s.y * 0.66f);
        title(rt, {s.x * 0.5f, s.y * 0.17f}, titleFit(s.x * 0.84f, s.y * 0.20f));
    });

    std::printf(ok ? "Done.\n" : "Some images failed.\n");
    return ok ? 0 : 8;
}
