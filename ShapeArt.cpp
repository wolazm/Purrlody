/**
 * @file ShapeArt.cpp
 *  Purrlody's built-in artwork: drawing helpers and the Pomodoro clock sign.
 */

#include "ShapeArt.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace ShapeArt {
namespace {
    constexpr float PI = 3.14159265f;

    // Copies each opaque pixel's color into the transparent pixels around it.
    // Smooth scaling/rotation then blends edges toward the outline color
    // instead of toward black or white.
    void bleedEdgeColors(sf::Image& image) {
        const sf::Vector2u size = image.getSize();
        const sf::Image source = image;
        for (unsigned int y = 0; y < size.y; ++y) {
            for (unsigned int x = 0; x < size.x; ++x) {
                if (source.getPixel({x, y}).a != 0) continue;
                for (int dy = -1; dy <= 1; ++dy) {
                    for (int dx = -1; dx <= 1; ++dx) {
                        const int nx = static_cast<int>(x) + dx;
                        const int ny = static_cast<int>(y) + dy;
                        if (nx < 0 || ny < 0 || nx >= static_cast<int>(size.x) || ny >= static_cast<int>(size.y)) continue;
                        const sf::Color n = source.getPixel({static_cast<unsigned int>(nx), static_cast<unsigned int>(ny)});
                        if (n.a == 0) continue;
                        image.setPixel({x, y}, sf::Color(n.r, n.g, n.b, 0));
                        dx = dy = 2; // Done with this pixel
                    }
                }
            }
        }
    }

    // Outline of a rounded rectangle as a convex polygon
    sf::ConvexShape roundedRectShape(sf::Vector2f position, sf::Vector2f size, float radius) {
        radius = std::min({radius, size.x / 2.0f, size.y / 2.0f});
        constexpr int CORNER_POINTS = 12;
        const sf::Vector2f centers[4] = {
            {position.x + size.x - radius, position.y + radius},          // Top right
            {position.x + size.x - radius, position.y + size.y - radius}, // Bottom right
            {position.x + radius,          position.y + size.y - radius}, // Bottom left
            {position.x + radius,          position.y + radius},          // Top left
        };
        sf::ConvexShape shape(4 * CORNER_POINTS);
        for (int corner = 0; corner < 4; ++corner) {
            const float start = -PI / 2.0f + corner * PI / 2.0f;
            for (int i = 0; i < CORNER_POINTS; ++i) {
                const float a = start + (PI / 2.0f) * i / (CORNER_POINTS - 1);
                shape.setPoint(corner * CORNER_POINTS + i,
                               centers[corner] + sf::Vector2f(std::cos(a), std::sin(a)) * radius);
            }
        }
        return shape;
    }

    // A little paw print (pad + three toes) centered on c
    void drawPaw(sf::RenderTarget& rt, sf::Vector2f c, float size, sf::Color color) {
        drawEllipse(rt, c, {size, size * 0.8f}, color, 0.0f);
        drawEllipse(rt, c + sf::Vector2f(-size * 1.05f, -size * 1.05f), {size * 0.4f, size * 0.45f}, color, 0.0f);
        drawEllipse(rt, c + sf::Vector2f(0.0f, -size * 1.45f), {size * 0.4f, size * 0.45f}, color, 0.0f);
        drawEllipse(rt, c + sf::Vector2f(size * 1.05f, -size * 1.05f), {size * 0.4f, size * 0.45f}, color, 0.0f);
    }
}

void drawEllipse(sf::RenderTarget& rt, sf::Vector2f center, sf::Vector2f radii,
                 sf::Color fill, float outline) {
    // A dark ellipse, then the fill inset by the outline width (smooth on both
    // axes, unlike a stroked shape)
    sf::CircleShape shape(1.0f, 96);
    shape.setOrigin({1.0f, 1.0f});
    shape.setPosition(center);
    if (outline > 0.0f) {
        shape.setScale(radii + sf::Vector2f(outline, outline) / 2.0f);
        shape.setFillColor(edgeColor);
        rt.draw(shape);
    }
    shape.setScale(radii - sf::Vector2f(outline, outline) / 2.0f);
    shape.setFillColor(fill);
    rt.draw(shape);
}

void drawRoundedRect(sf::RenderTarget& rt, sf::Vector2f position, sf::Vector2f size,
                     float radius, sf::Color fill, float outline) {
    const float half = outline / 2.0f;
    if (outline > 0.0f) {
        sf::ConvexShape border = roundedRectShape(position - sf::Vector2f(half, half),
                                                  size + sf::Vector2f(outline, outline), radius + half);
        border.setFillColor(edgeColor);
        rt.draw(border);
    }
    sf::ConvexShape inner = roundedRectShape(position + sf::Vector2f(half, half),
                                             size - sf::Vector2f(outline, outline), radius - half);
    inner.setFillColor(fill);
    rt.draw(inner);
}

void drawStroke(sf::RenderTarget& rt, const std::vector<sf::Vector2f>& points,
                float width, sf::Color color) {
    // A chain of round dots, close enough together to read as a smooth line
    sf::CircleShape dot(width / 2.0f, 12);
    dot.setOrigin({width / 2.0f, width / 2.0f});
    dot.setFillColor(color);
    for (std::size_t i = 0; i + 1 < points.size(); ++i) {
        const sf::Vector2f a = points[i], b = points[i + 1];
        const float len = std::hypot(b.x - a.x, b.y - a.y);
        const int steps = std::max(1, static_cast<int>(len / std::max(1.0f, width * 0.08f)));
        for (int s = 0; s <= steps; ++s) {
            dot.setPosition(a + (b - a) * (static_cast<float>(s) / steps));
            rt.draw(dot);
        }
    }
}

void drawTriangle(sf::RenderTarget& rt, sf::Vector2f a, sf::Vector2f b, sf::Vector2f c, sf::Color fill) {
    sf::ConvexShape tri(3);
    tri.setPoint(0, a);
    tri.setPoint(1, b);
    tri.setPoint(2, c);
    tri.setFillColor(fill);
    rt.draw(tri);
}

void drawConvex(sf::RenderTarget& rt, const std::vector<sf::Vector2f>& points, sf::Color fill, float outline) {
    sf::ConvexShape shape(points.size());
    for (std::size_t i = 0; i < points.size(); ++i) shape.setPoint(i, points[i]);
    shape.setFillColor(fill);
    if (outline > 0.0f) {
        shape.setOutlineColor(edgeColor);
        shape.setOutlineThickness(outline);
    }
    rt.draw(shape);
}

std::vector<sf::Vector2f> earShape(sf::Vector2f baseLeft, sf::Vector2f baseRight,
                                   sf::Vector2f tip, float tipRadius, float bulge) {
    auto normalize = [](sf::Vector2f v) { return v / std::max(0.001f, std::hypot(v.x, v.y)); };
    const sf::Vector2f center = tip + sf::Vector2f(0.0f, tipRadius);   // Round tip

    // Where each side meets the tip circle (outward normals of the sides)
    const sf::Vector2f dl = normalize(center - baseLeft), dr = normalize(center - baseRight);
    const sf::Vector2f nl{dl.y, -dl.x}, nr{-dr.y, dr.x};
    const sf::Vector2f tl = center + nl * tipRadius, tr = center + nr * tipRadius;

    // Quadratic curve from a to b, bowed outward along n
    std::vector<sf::Vector2f> pts;
    auto side = [&pts, bulge](sf::Vector2f a, sf::Vector2f b, sf::Vector2f n) {
        const sf::Vector2f control = (a + b) * 0.5f + n * bulge;
        constexpr int steps = 14;
        for (int i = 0; i < steps; ++i) {
            const float t = static_cast<float>(i) / steps, u = 1.0f - t;
            pts.push_back(a * (u * u) + control * (2.0f * u * t) + b * (t * t));
        }
    };

    side(baseLeft, tl, nl);
    const float a0 = std::atan2(tl.y - center.y, tl.x - center.x);
    const float a1 = std::atan2(tr.y - center.y, tr.x - center.x);
    for (const sf::Vector2f& p : arc(center, {tipRadius, tipRadius}, a0, a1, 16)) pts.push_back(p);
    side(tr, baseRight, nr);
    pts.push_back(baseRight);
    return pts;
}

std::vector<sf::Vector2f> arc(sf::Vector2f center, sf::Vector2f radii, float a0, float a1, int n) {
    std::vector<sf::Vector2f> pts;
    for (int i = 0; i <= n; ++i) {
        const float a = a0 + (a1 - a0) * i / n;
        pts.push_back(center + sf::Vector2f(std::cos(a) * radii.x, std::sin(a) * radii.y));
    }
    return pts;
}

void eraseRect(sf::RenderTarget& rt, sf::Vector2f position, sf::Vector2f size) {
    sf::RectangleShape cut(size);
    cut.setPosition(position);
    cut.setFillColor(sf::Color::Transparent);
    rt.draw(cut, sf::RenderStates(sf::BlendNone));
}

bool textureFromImage(sf::Image image, sf::Texture& texture) {
    bleedEdgeColors(image);
    if (!texture.loadFromImage(image)) return false;
    texture.setSmooth(true);
    return true;
}

/**
 *  The clock reads as a cat's face: orange ears poke up behind a wooden
 * frame, whiskers stick out the sides and a pink nose sits on the bottom edge.
 * The time is written in chalk on the chalkboard in the middle.
 */
bool drawClockSign(sf::Texture& out, sf::FloatRect& textArea, sf::Color earLeft, sf::Color earRight) {
    const sf::Color WOOD(200, 142, 96);
    const sf::Color WOOD_GRAIN(178, 120, 80);
    const sf::Color BOARD(58, 86, 78);
    const sf::Color CHALK(214, 228, 212);

    const sf::Vector2f boardPos{60, 100}, boardSize{400, 138};
    textArea = sf::FloatRect(boardPos, boardSize);

    return render({520, 284}, out, [&](sf::RenderTarget& rt) {
        // Ears, behind the frame, leaning outward
        for (float side : {-1.0f, 1.0f}) {
            const float cx = 260.0f + side * 152.0f;
            const sf::Vector2f base1{cx - 46, 104}, base2{cx + 46, 104}, tip{cx + side * 20, 18};
            drawTriangle(rt, base1 + sf::Vector2f(-6, 2), base2 + sf::Vector2f(6, 2), tip + sf::Vector2f(side * 2, -9), OUTLINE);
            drawTriangle(rt, base1, base2, tip, (side < 0.0f) ? earLeft : earRight);
            drawTriangle(rt, {cx - 26, 104}, {cx + 26, 104}, tip + sf::Vector2f(-side * 3, 24), PINK);
        }

        // Whiskers sticking out of the sides
        for (float side : {-1.0f, 1.0f}) {
            const float edge = 260.0f + side * 226.0f, end = 260.0f + side * 256.0f;
            drawStroke(rt, {{edge, 160}, {end, 148}}, 4.0f, OUTLINE);
            drawStroke(rt, {{edge, 184}, {end, 192}}, 4.0f, OUTLINE);
        }

        // Wooden frame with a little grain, then the chalkboard
        drawRoundedRect(rt, {36, 76}, {448, 186}, 42.0f, WOOD);
        drawStroke(rt, {{76, 89}, {150, 89}}, 3.0f, WOOD_GRAIN);
        drawStroke(rt, {{330, 89}, {440, 89}}, 3.0f, WOOD_GRAIN);
        drawStroke(rt, {{90, 250}, {180, 250}}, 3.0f, WOOD_GRAIN);
        drawStroke(rt, {{360, 250}, {430, 250}}, 3.0f, WOOD_GRAIN);
        drawRoundedRect(rt, boardPos, boardSize, 24.0f, BOARD, 5.0f);

        // Chalk paw prints in two corners of the board
        drawPaw(rt, {98, 214}, 8.0f, CHALK);
        drawPaw(rt, {424, 132}, 7.0f, CHALK);

        // Pink nose on the bottom edge of the frame
        drawEllipse(rt, {260, 262}, {16, 10}, PINK, 4.0f);
    });
}

float luminance(sf::Color c) {
    return (0.2126f * c.r + 0.7152f * c.g + 0.0722f * c.b) / 255.0f;
}

sf::Color opposite(sf::Color c, float lightness) {
    // To hue / saturation (HSL), turn the hue half way round, back to RGB
    const float r = c.r / 255.0f, g = c.g / 255.0f, b = c.b / 255.0f;
    const float hi = std::max({r, g, b}), lo = std::min({r, g, b}), span = hi - lo;
    float hue = 0.0f;
    if (span > 1e-4f) {
        if (hi == r)      hue = std::fmod((g - b) / span, 6.0f);
        else if (hi == g) hue = (b - r) / span + 2.0f;
        else              hue = (r - g) / span + 4.0f;
        hue *= 60.0f;
    }
    hue = std::fmod(hue + 180.0f + 360.0f, 360.0f);
    const float l = std::clamp(lightness, 0.0f, 1.0f);
    const float sat = 1.0f;
    const float chroma = (1.0f - std::abs(2.0f * l - 1.0f)) * sat;
    const float x = chroma * (1.0f - std::abs(std::fmod(hue / 60.0f, 2.0f) - 1.0f));
    float r1 = 0, g1 = 0, b1 = 0;
    switch (static_cast<int>(hue / 60.0f) % 6) {
        case 0: r1 = chroma; g1 = x; break;
        case 1: r1 = x; g1 = chroma; break;
        case 2: g1 = chroma; b1 = x; break;
        case 3: g1 = x; b1 = chroma; break;
        case 4: r1 = x; b1 = chroma; break;
        default: r1 = chroma; b1 = x; break;
    }
    const float m = l - chroma / 2.0f;
    auto byte = [m](float v) { return static_cast<std::uint8_t>(std::lround(std::clamp(v + m, 0.0f, 1.0f) * 255.0f)); };
    return {byte(r1), byte(g1), byte(b1)};
}

}
