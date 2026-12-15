#pragma once
#include <SFML/Graphics.hpp>
#include <vector>

// ============================================================================
// ShapeArt: Purrlody's built-in artwork, drawn in code from outlined shapes.
// Shared palette and drawing helpers used by the cat (CatRig) and the
// Pomodoro clock sign, so both look like one set. Art is drawn once at
// startup into textures, at 2x the size it appears on screen.
// ============================================================================
namespace ShapeArt {
    inline const sf::Color FUR{250, 178, 104};
    inline const sf::Color FUR_LIGHT{255, 241, 222};
    inline const sf::Color STRIPE{228, 140, 72};
    inline const sf::Color OUTLINE{76, 46, 38};
    inline const sf::Color PINK{255, 156, 172};
    inline const sf::Color BLUSH{255, 128, 148, 110};
    inline const sf::Color PUPIL{48, 34, 42};
    inline constexpr float LINE = 7.0f; // Outline width, art px
    // Colour of the outlines drawEllipse, drawRoundedRect and drawConvex draw
    // (the cat sets it to its coat's while it draws itself, then puts it back)
    inline sf::Color edgeColor = OUTLINE;

    // The colour opposite c on the colour wheel (hue turned half way round), at the
    // given lightness (0 black .. 1 white) and kept vivid, so it stands out on c
    sf::Color opposite(sf::Color c, float lightness);
    // How light a colour looks, 0..1
    float luminance(sf::Color c);

    // Filled ellipse with an even outline (outline 0 = fill only)
    void drawEllipse(sf::RenderTarget& rt, sf::Vector2f center, sf::Vector2f radii,
                     sf::Color fill, float outline = LINE);

    // Rectangle with rounded corners and an even outline
    void drawRoundedRect(sf::RenderTarget& rt, sf::Vector2f position, sf::Vector2f size,
                         float radius, sf::Color fill, float outline = LINE);

    // Thick round-capped line through points
    void drawStroke(sf::RenderTarget& rt, const std::vector<sf::Vector2f>& points,
                    float width, sf::Color color);

    void drawTriangle(sf::RenderTarget& rt, sf::Vector2f a, sf::Vector2f b, sf::Vector2f c, sf::Color fill);

    // Filled convex polygon, with an OUTLINE-coloured edge when outline > 0
    void drawConvex(sf::RenderTarget& rt, const std::vector<sf::Vector2f>& points,
                    sf::Color fill, float outline = 0.0f);

    // A soft cat ear: gently bulging sides that meet in a round tip.
    // tip is the top of the ear; bulge pushes the sides outward (art px)
    std::vector<sf::Vector2f> earShape(sf::Vector2f baseLeft, sf::Vector2f baseRight,
                                       sf::Vector2f tip, float tipRadius, float bulge);

    // Points along an ellipse arc from angle a0 to a1 (radians)
    std::vector<sf::Vector2f> arc(sf::Vector2f center, sf::Vector2f radii, float a0, float a1, int n = 16);

    // Clears a rectangle back to transparent (to cut shapes in half)
    void eraseRect(sf::RenderTarget& rt, sf::Vector2f position, sf::Vector2f size);

    // Uploads an image as a smooth texture, first spreading edge colours into
    // the transparent pixels around shapes so scaled edges don't darken
    bool textureFromImage(sf::Image image, sf::Texture& texture);

    // Draws into a transparent canvas of the given size and stores the result as a texture
    template <typename DrawFn>
    bool render(sf::Vector2u size, sf::Texture& out, DrawFn draw) {
        sf::RenderTexture rt;
        if (!rt.resize(size)) return false;
        rt.clear(sf::Color::Transparent);
        draw(rt);
        rt.display();
        return textureFromImage(rt.getTexture().copyToImage(), out);
    }

    // The Pomodoro clock: a cat-shaped chalkboard sign. textArea receives the
    // chalkboard rectangle (art px) where the time is written.
    bool drawClockSign(sf::Texture& out, sf::FloatRect& textArea, sf::Color earLeft = FUR, sf::Color earRight = FUR);   // Ears in the cat's coat
}
