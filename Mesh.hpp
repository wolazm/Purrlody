#pragma once
#include <SFML/Graphics.hpp>
#include <cmath>
#include <vector>

// ============================================================================
// Mesh: solid-colour shapes gathered into one triangle list and drawn with a
// single draw call. Every sf::Shape drawn on its own is a separate call to the
// graphics driver, which costs far more than the few triangles in it, so art
// made of many small pieces (the yarn's strands, the bowl) is built here.
// Points pass through `tf` as they're added.
// ============================================================================
struct Mesh {
    sf::VertexArray vertices{sf::PrimitiveType::Triangles};
    sf::Transform   tf;

    void clear() { vertices.clear(); tf = sf::Transform::Identity; }

    void triangle(sf::Vector2f a, sf::Vector2f b, sf::Vector2f c, sf::Color color) {
        vertices.append({tf.transformPoint(a), color});
        vertices.append({tf.transformPoint(b), color});
        vertices.append({tf.transformPoint(c), color});
    }

    // A convex polygon, fanned out from its first point
    void convex(const std::vector<sf::Vector2f>& pts, sf::Color color) {
        for (size_t i = 1; i + 1 < pts.size(); ++i) triangle(pts[0], pts[i], pts[i + 1], color);
    }

    void ellipse(sf::Vector2f centre, sf::Vector2f radii, sf::Color color, int segments = 24) {
        sf::Vector2f prev = centre + sf::Vector2f{radii.x, 0.0f};
        for (int i = 1; i <= segments; ++i) {
            const float a = 2.0f * 3.14159265f * i / segments;
            const sf::Vector2f p = centre + sf::Vector2f{radii.x * std::cos(a), radii.y * std::sin(a)};
            triangle(centre, prev, p, color);
            prev = p;
        }
    }
    void circle(sf::Vector2f centre, float radius, sf::Color color, int segments = 16) {
        ellipse(centre, {radius, radius}, color, segments);
    }

    // The band between two lines of points (same count), e.g. a rim
    void band(const std::vector<sf::Vector2f>& outer, const std::vector<sf::Vector2f>& inner, sf::Color color) {
        for (size_t i = 0; i + 1 < outer.size() && i + 1 < inner.size(); ++i) {
            triangle(outer[i], inner[i], outer[i + 1], color);
            triangle(outer[i + 1], inner[i], inner[i + 1], color);
        }
    }

    // A line of round-jointed bars through the points
    void polyline(const std::vector<sf::Vector2f>& pts, float width, sf::Color color) {
        const float half = width / 2.0f;
        for (size_t i = 0; i < pts.size(); ++i) {
            circle(pts[i], half, color, 10);
            if (i + 1 == pts.size()) break;
            const sf::Vector2f d = pts[i + 1] - pts[i];
            const float len = std::hypot(d.x, d.y);
            if (len < 0.01f) continue;
            const sf::Vector2f n{-d.y / len * half, d.x / len * half};
            triangle(pts[i] + n, pts[i] - n, pts[i + 1] + n, color);
            triangle(pts[i + 1] + n, pts[i] - n, pts[i + 1] - n, color);
        }
    }

    // A convex polygon pushed outward by `by` all round (draw it first, in the
    // outline colour, for an outline)
    static std::vector<sf::Vector2f> grown(const std::vector<sf::Vector2f>& pts, float by) {
        const size_t n = pts.size();
        float area = 0.0f;
        for (size_t i = 0; i < n; ++i) {
            const sf::Vector2f a = pts[i], b = pts[(i + 1) % n];
            area += a.x * b.y - b.x * a.y;
        }
        const float side = (area > 0.0f) ? -1.0f : 1.0f;   // Outward, whichever way round the points go
        std::vector<sf::Vector2f> out(n);
        for (size_t i = 0; i < n; ++i) {
            const sf::Vector2f prev = pts[(i + n - 1) % n], cur = pts[i], next = pts[(i + 1) % n];
            auto normal = [side](sf::Vector2f a, sf::Vector2f b) {
                const sf::Vector2f d = b - a;
                const float len = std::hypot(d.x, d.y);
                return (len > 1e-4f) ? sf::Vector2f{side * d.y / len, -side * d.x / len} : sf::Vector2f{};
            };
            sf::Vector2f m = normal(prev, cur) + normal(cur, next);
            const float len = std::hypot(m.x, m.y);
            if (len < 1e-4f) { out[i] = cur; continue; }
            m /= len;
            const float along = std::max(0.35f, m.x * normal(cur, next).x + m.y * normal(cur, next).y);   // (Sharp corners: capped)
            out[i] = cur + m * (by / along);
        }
        return out;
    }

    void draw(sf::RenderTarget& target, const sf::RenderStates& states = sf::RenderStates::Default) const {
        if (vertices.getVertexCount() > 0) target.draw(vertices, states);
    }
};
