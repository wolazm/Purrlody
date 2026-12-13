/**
 * @file CatRig.cpp
 *  The cat as a puppet of parts moved by code: breathing, tail sway, blinks,
 * ear twitches, eyes following the cursor, music grooving, petting and dozing.
 */

#include "CatRig.hpp"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <sstream>

namespace {
    constexpr float PI = 3.14159265f;

    struct PartInfo {
        const char* name;
        int         defaultParent; // -1 = ground
        int         defaultZ;
    };

    // Indexed by CatRig::Part
    constexpr PartInfo PART_INFO[CatRig::PartCount] = {
        {"tail",        CatRig::Body,  0},
        {"tail_tip",    CatRig::Tail,  1},
        {"body",        -1,            2},
        {"head",        CatRig::Body,  4},
        {"ear_left",    CatRig::Head,  3},
        {"ear_right",   CatRig::Head,  3},
        {"eyes",        CatRig::Head,  5},
        {"pupils",      CatRig::Eyes,  6},
        {"eyes_half",   CatRig::Head,  5},
        {"eyes_closed", CatRig::Head,  5},
        {"umbrella",    CatRig::Body,  7},
    };

    float approach(float current, float target, float rate, float dt) {
        return current + (target - current) * std::min(1.0f, rate * dt);
    }

    std::string trim(const std::string& s) {
        const auto first = s.find_first_not_of(" \t\r\n");
        if (first == std::string::npos) return {};
        const auto last = s.find_last_not_of(" \t\r\n");
        return s.substr(first, last - first + 1);
    }

    bool parseVec(const std::string& value, sf::Vector2f& out) {
        std::string text = value;
        std::replace(text.begin(), text.end(), ',', ' ');
        std::istringstream in(text);
        float x = 0.0f, y = 0.0f;
        if (!(in >> x >> y)) return false;
        out = {x, y};
        return true;
    }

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

    bool textureFromImage(sf::Image image, sf::Texture& texture) {
        bleedEdgeColors(image);
        if (!texture.loadFromImage(image)) return false;
        texture.setSmooth(true);
        return true;
    }

    // ------------------------------------------------------------------------
    // Placeholder art: simple outlined shapes, drawn once into textures
    // ------------------------------------------------------------------------
    const sf::Color FUR(244, 170, 98);
    const sf::Color FUR_LIGHT(255, 232, 200);
    const sf::Color OUTLINE(58, 36, 28);
    const sf::Color PINK(246, 160, 170);
    constexpr float LINE = 6.0f;

    void drawEllipse(sf::RenderTarget& rt, sf::Vector2f center, sf::Vector2f radii,
                     sf::Color fill, float outline = LINE) {
        sf::CircleShape shape(1.0f, 64);
        shape.setOrigin({1.0f, 1.0f});
        shape.setPosition(center);
        shape.setScale(radii);
        shape.setFillColor(fill);
        rt.draw(shape);
        if (outline > 0.0f) {
            // Outline as a slightly larger dark ellipse behind would need a second
            // pass; draw it as a ring of dots so it scales evenly on both axes
            constexpr int DOTS = 160;
            sf::CircleShape dot(outline / 2.0f, 12);
            dot.setOrigin({outline / 2.0f, outline / 2.0f});
            dot.setFillColor(OUTLINE);
            for (int i = 0; i < DOTS; ++i) {
                const float a = i * 2.0f * PI / DOTS;
                dot.setPosition(center + sf::Vector2f(std::cos(a) * radii.x, std::sin(a) * radii.y));
                rt.draw(dot);
            }
        }
    }

    // Thick polyline through points, as a chain of round dots
    void drawStroke(sf::RenderTarget& rt, const std::vector<sf::Vector2f>& points,
                    float width, sf::Color color) {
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

    // Arc of an ellipse from angle a0 to a1 (radians), as points
    std::vector<sf::Vector2f> arc(sf::Vector2f center, sf::Vector2f radii, float a0, float a1, int n = 16) {
        std::vector<sf::Vector2f> pts;
        for (int i = 0; i <= n; ++i) {
            const float a = a0 + (a1 - a0) * i / n;
            pts.push_back(center + sf::Vector2f(std::cos(a) * radii.x, std::sin(a) * radii.y));
        }
        return pts;
    }

    template <typename DrawFn>
    bool renderPart(sf::Vector2u size, sf::Texture& out, DrawFn draw) {
        sf::RenderTexture rt;
        if (!rt.resize(size)) return false;
        rt.clear(sf::Color::Transparent);
        draw(rt);
        rt.display();
        return textureFromImage(rt.getTexture().copyToImage(), out);
    }
}

// =============================================================================
// Loading
// =============================================================================

bool CatRig::load(const std::string& folder) {
    for (int i = 0; i < PartCount; ++i) {
        m_parts[i].parent = PART_INFO[i].defaultParent;
        m_parts[i].z      = PART_INFO[i].defaultZ;
    }

    const bool ok = std::filesystem::exists(std::filesystem::path(folder) / "rig.ini")
                        ? loadFromFile(folder)
                        : (buildPlaceholder(), true);
    if (!ok) return false;

    for (int i = 0; i < PartCount; ++i) m_drawOrder[i] = i;
    std::stable_sort(m_drawOrder.begin(), m_drawOrder.end(),
                     [this](int a, int b) { return m_parts[a].z < m_parts[b].z; });

    std::uniform_real_distribution<float> start(1.5f, 4.0f);
    m_blinkTimer = start(m_rng);
    m_earTimer   = start(m_rng) + 2.0f;
    return true;
}

/**
 *  Reads rig.ini: a [canvas] section plus one section per part, e.g.
 *    [head]
 *    image  = head.png
 *    parent = body        (optional; sensible default per part)
 *    attach = 150, 60     (point in the parent's image)
 *    pivot  = 120, 200    (point in this image that sits on attach)
 *    z      = 4           (optional draw order)
 */
bool CatRig::loadFromFile(const std::string& folder) {
    const std::filesystem::path dir(folder);
    std::ifstream file(dir / "rig.ini");
    if (!file) return false;

    std::map<std::string, int> partByName;
    for (int i = 0; i < PartCount; ++i) partByName[PART_INFO[i].name] = i;

    std::string line, section;
    int lineNo = 0;
    while (std::getline(file, line)) {
        ++lineNo;
        const auto comment = line.find_first_of("#;");
        if (comment != std::string::npos) line.erase(comment);
        line = trim(line);
        if (line.empty()) continue;

        if (line.front() == '[' && line.back() == ']') {
            section = trim(line.substr(1, line.size() - 2));
            if (section != "canvas" && !partByName.count(section)) {
                std::cerr << "[Warning] rig.ini line " << lineNo << ": unknown part [" << section << "]" << std::endl;
            }
            continue;
        }

        const auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string key   = trim(line.substr(0, eq));
        const std::string value = trim(line.substr(eq + 1));
        auto warn = [&] {
            std::cerr << "[Warning] rig.ini line " << lineNo << ": bad value for " << key << std::endl;
        };

        if (section == "canvas") {
            if (key == "size" && !parseVec(value, m_canvas)) warn();
            if (key == "ground" && !parseVec(value, m_ground)) warn();
            continue;
        }

        const auto it = partByName.find(section);
        if (it == partByName.end()) continue;
        PartDef& part = m_parts[it->second];

        if (key == "image") {
            sf::Image image;
            if (!std::filesystem::exists(dir / value)) {
                std::cerr << "[Warning] rig.ini: " << (dir / value).string() << " not found; skipping [" << section << "]" << std::endl;
            } else if (image.loadFromFile((dir / value).string()) && textureFromImage(image, part.texture)) {
                part.loaded = true;
                // Until told otherwise, pivot at the bottom center
                const sf::Vector2u size = part.texture.getSize();
                if (part.pivot == sf::Vector2f()) part.pivot = {size.x / 2.0f, static_cast<float>(size.y)};
            } else {
                std::cerr << "[Warning] rig.ini: couldn't load " << (dir / value).string() << std::endl;
            }
        } else if (key == "parent") {
            const auto parent = partByName.find(value);
            if (value == "ground" || value == "none") part.parent = -1;
            else if (parent != partByName.end() && parent->second != it->second) part.parent = parent->second;
            else warn();
        } else if (key == "attach") {
            if (!parseVec(value, part.attach)) warn();
        } else if (key == "pivot") {
            if (!parseVec(value, part.pivot)) warn();
        } else if (key == "z") {
            try { part.z = std::stoi(value); } catch (...) { warn(); }
        } else if (key == "rotation") {
            try { part.restRotation = std::stof(value); } catch (...) { warn(); }
        }
    }

    if (!m_parts[Body].loaded) {
        std::cerr << "[Error] rig.ini needs at least a [body] with an image" << std::endl;
        return false;
    }

    // A parent that isn't drawn can't carry children: reattach them to the body
    for (int i = 0; i < PartCount; ++i) {
        int& p = m_parts[i].parent;
        if (p >= 0 && !m_parts[p].loaded && i != Body) p = Body;
    }
    m_parts[Body].parent = -1;
    m_placeholder = false;
    return true;
}

/**
 *  Builds a simple shape-drawn cat (same part layout as real art would use),
 * so motion can be tried and tuned before any artwork exists.
 */
void CatRig::buildPlaceholder() {
    m_placeholder = true;
    m_canvas = {520.0f, 480.0f};
    m_ground = {250.0f, 474.0f};

    auto setPart = [this](Part p, sf::Vector2f attach, sf::Vector2f pivot) {
        m_parts[p].attach = attach;
        m_parts[p].pivot  = pivot;
        m_parts[p].loaded = true;
    };

    // Body: sitting pear shape with front paws, pivot at the feet
    renderPart({260, 220}, m_parts[Body].texture, [](sf::RenderTarget& rt) {
        drawEllipse(rt, {130, 118}, {108, 92}, FUR);
        drawEllipse(rt, {130, 132}, {52, 70}, FUR_LIGHT, 0.0f);             // Chest
        drawEllipse(rt, {92, 196}, {30, 18}, FUR_LIGHT);                    // Paws
        drawEllipse(rt, {168, 196}, {30, 18}, FUR_LIGHT);
    });
    setPart(Body, {0, 0}, {130, 212});

    // Tail: two segments so the tip can lag behind the base. The base leans out
    // to the right and the tip curls back up. The base is drawn over the tip,
    // and its top end has fill but no outline, so the joint looks seamless.
    renderPart({56, 160}, m_parts[Tail].texture, [](sf::RenderTarget& rt) {
        drawStroke(rt, {{28, 150}, {28, 24}}, 40.0f, OUTLINE);
        drawStroke(rt, {{28, 150}, {28, 6}}, 28.0f, FUR);
    });
    setPart(Tail, {214, 168}, {28, 150});
    m_parts[Tail].restRotation = 55.0f;
    m_parts[Tail].z = 1;

    renderPart({56, 120}, m_parts[TailTip].texture, [](sf::RenderTarget& rt) {
        drawStroke(rt, {{28, 110}, {28, 22}}, 40.0f, OUTLINE);
        drawStroke(rt, {{28, 110}, {28, 22}}, 28.0f, FUR);
        drawStroke(rt, {{28, 50}, {28, 22}}, 28.0f, sf::Color(120, 80, 60)); // Dark tip
    });
    setPart(TailTip, {28, 14}, {28, 104});
    m_parts[TailTip].restRotation = -75.0f;
    m_parts[TailTip].z = 0;

    // Head with muzzle, nose and whiskers; pivot at the chin
    renderPart({240, 200}, m_parts[Head].texture, [](sf::RenderTarget& rt) {
        drawEllipse(rt, {120, 106}, {104, 84}, FUR);
        drawEllipse(rt, {120, 142}, {44, 30}, FUR_LIGHT, 0.0f);
        drawTriangle(rt, {108, 126}, {132, 126}, {120, 140}, PINK);
        drawStroke(rt, arc({110, 146}, {10, 8}, 0.2f, PI - 0.2f), 4.0f, OUTLINE);
        drawStroke(rt, arc({130, 146}, {10, 8}, 0.2f, PI - 0.2f), 4.0f, OUTLINE);
        for (float side : {-1.0f, 1.0f}) {
            drawStroke(rt, {{120 + side * 50, 140}, {120 + side * 96, 130}}, 3.0f, OUTLINE);
            drawStroke(rt, {{120 + side * 50, 150}, {120 + side * 96, 154}}, 3.0f, OUTLINE);
        }
    });
    setPart(Head, {130, 40}, {120, 186});

    // Ears: outlined triangles leaning outward, pivot at the base
    auto ear = [](float lean) {
        return [lean](sf::RenderTarget& rt) {
            const sf::Vector2f base1{10, 86}, base2{78, 86}, tip{44 + lean, 6};
            drawTriangle(rt, base1 + sf::Vector2f(-5, 3), base2 + sf::Vector2f(5, 3), tip + sf::Vector2f(0, -7), OUTLINE);
            drawTriangle(rt, base1, base2, tip, FUR);
            drawTriangle(rt, {24, 84}, {64, 84}, {44 + lean * 0.8f, 26}, PINK);
        };
    };
    renderPart({88, 92}, m_parts[EarLeft].texture, ear(-14.0f));
    setPart(EarLeft, {52, 52}, {44, 84});
    renderPart({88, 92}, m_parts[EarRight].texture, ear(14.0f));
    setPart(EarRight, {188, 52}, {44, 84});

    // Eyes (whites), pupils, half-closed and closed variants: all 180x70, pivot at center
    const sf::Vector2f eyesPivot{90, 35};
    const sf::Vector2f eyeL{48, 35}, eyeR{132, 35};
    renderPart({180, 70}, m_parts[Eyes].texture, [&](sf::RenderTarget& rt) {
        drawEllipse(rt, eyeL, {24, 27}, sf::Color::White, 5.0f);
        drawEllipse(rt, eyeR, {24, 27}, sf::Color::White, 5.0f);
    });
    setPart(Eyes, {120, 92}, eyesPivot);

    renderPart({180, 70}, m_parts[Pupils].texture, [&](sf::RenderTarget& rt) {
        for (sf::Vector2f c : {eyeL, eyeR}) {
            drawEllipse(rt, c + sf::Vector2f(0, 3), {13, 17}, sf::Color(40, 30, 30), 0.0f);
            drawEllipse(rt, c + sf::Vector2f(-4, -4), {4, 4}, sf::Color::White, 0.0f);
        }
    });
    setPart(Pupils, eyesPivot, eyesPivot);

    renderPart({180, 70}, m_parts[EyesHalf].texture, [&](sf::RenderTarget& rt) {
        for (sf::Vector2f c : {eyeL, eyeR}) {
            drawEllipse(rt, c + sf::Vector2f(0, 8), {24, 16}, sf::Color::White, 5.0f);
            drawEllipse(rt, c + sf::Vector2f(0, 10), {12, 9}, sf::Color(40, 30, 30), 0.0f);
            drawStroke(rt, {c + sf::Vector2f(-26, 4), c + sf::Vector2f(26, 4)}, 6.0f, OUTLINE);
        }
    });
    setPart(EyesHalf, {120, 92}, eyesPivot);

    renderPart({180, 70}, m_parts[EyesClosed].texture, [&](sf::RenderTarget& rt) {
        for (sf::Vector2f c : {eyeL, eyeR}) {
            drawStroke(rt, arc(c + sf::Vector2f(0, -4), {20, 14}, 0.15f, PI - 0.15f), 6.0f, OUTLINE);
        }
    });
    setPart(EyesClosed, {120, 92}, eyesPivot);

    // Umbrella held at the body's right edge, clear of the face. The canopy
    // spans the image width (rain hits are worked out from the image bounds)
    // and sits off-center over the handle so it still covers the head.
    renderPart({320, 400}, m_parts[Umbrella].texture, [](sf::RenderTarget& rt) {
        drawStroke(rt, arc({212, 384}, {18, 14}, 0.0f, PI), 12.0f, OUTLINE);  // Hook
        sf::CircleShape canopy(1.0f, 64);
        canopy.setOrigin({1.0f, 1.0f});
        canopy.setPosition({160, 110});
        canopy.setScale({152, 100});
        canopy.setFillColor(OUTLINE);
        rt.draw(canopy);
        canopy.setScale({144, 92});
        canopy.setFillColor(sf::Color(140, 200, 235));
        rt.draw(canopy);
        sf::RectangleShape cut({320, 140});
        cut.setPosition({0, 112});
        cut.setFillColor(sf::Color::Transparent);
        rt.draw(cut, sf::RenderStates(sf::BlendNone));                    // Keep the top half only
        drawStroke(rt, {{10, 110}, {310, 110}}, 8.0f, OUTLINE);
        drawStroke(rt, {{230, 384}, {230, 106}}, 12.0f, OUTLINE);           // Handle
    });
    setPart(Umbrella, {252, 120}, {230, 384});
}

// =============================================================================
// Animation
// =============================================================================

void CatRig::pet() {
    m_petTimer = 0.7f;
}

void CatRig::update(float dt, const Inputs& in) {
    m_time += dt;
    const float t = m_time;

    m_sleepAmount = approach(m_sleepAmount, in.sleepy ? 1.0f : 0.0f, 0.6f, dt);
    const float sleep  = m_sleepAmount;
    const float awake  = 1.0f - sleep;
    const float energy = in.musicActive ? std::clamp(in.audioEnergy / 0.15f, 0.0f, 1.0f) : 0.0f;

    if (in.beat) m_beatPulse = 1.0f;
    m_beatPulse = std::max(0.0f, m_beatPulse - dt * 5.0f);
    const float pulse = m_beatPulse * m_beatPulse;

    m_petTimer = std::max(0.0f, m_petTimer - dt);
    const float petProgress = 1.0f - m_petTimer / 0.7f;
    const float squash = (m_petTimer > 0.0f && petProgress < 0.5f) ? std::sin(petProgress * 2.0f * PI) : 0.0f;

    for (auto& pose : m_pose) pose = Pose{};

    // Breathing: slower and deeper while asleep
    const float breathPeriod = 3.4f + 1.8f * sleep;
    const float breath = std::sin(t * 2.0f * PI / breathPeriod);
    Pose& body = m_pose[Body];
    body.scale = {1.0f - 0.006f * breath, 1.0f + (0.016f + 0.014f * sleep) * breath};
    body.scale.x *= 1.0f + 0.12f * squash + 0.03f * pulse;
    body.scale.y *= 1.0f - 0.15f * squash - 0.05f * pulse;

    // Head: lazy idle tilt, grooves to music, droops when asleep, tilts when petted
    Pose& head = m_pose[Head];
    head.rotation = awake * 2.5f * std::sin(t * 0.9f)
                  + energy * 6.0f * std::sin(t * 5.5f)
                  + sleep * 7.0f
                  + (m_petTimer > 0.0f ? 9.0f * std::sin(std::min(1.0f, petProgress * 3.0f) * PI * 0.5f) * (m_petTimer / 0.7f) : 0.0f);
    head.offset = {0.0f, 6.0f * pulse + 10.0f * sleep};

    // Tail: two-segment sway with the tip lagging; swishes harder with music
    const float tailAmp = (1.0f - 0.8f * sleep);
    m_pose[Tail].rotation    = tailAmp * (9.0f * std::sin(t * 1.6f) + 3.0f * std::sin(t * 2.9f))
                             + energy * 12.0f * std::sin(t * 6.5f);
    m_pose[TailTip].rotation = tailAmp * (16.0f * std::sin(t * 1.6f - 0.9f) + 5.0f * std::sin(t * 3.3f - 0.5f))
                             + energy * 18.0f * std::sin(t * 6.5f - 1.1f);

    // Ears: random single-ear twitch, flick on beats, droop when asleep
    m_earTimer -= dt;
    if (m_earPhase < 0.0f && m_earTimer <= 0.0f && sleep < 0.5f) {
        m_earPhase = 0.0f;
        m_earSide  = std::uniform_int_distribution<int>(0, 1)(m_rng);
        m_earTimer = std::uniform_real_distribution<float>(3.0f, 9.0f)(m_rng);
    }
    float twitch = 0.0f;
    if (m_earPhase >= 0.0f) {
        m_earPhase += dt;
        constexpr float TWITCH = 0.28f;
        twitch = 16.0f * std::sin(std::min(1.0f, m_earPhase / TWITCH) * PI);
        if (m_earPhase >= TWITCH) m_earPhase = -1.0f;
    }
    m_pose[EarLeft].rotation  = -(m_earSide == 0 ? twitch : 0.0f) - 5.0f * pulse - 10.0f * sleep;
    m_pose[EarRight].rotation =  (m_earSide == 1 ? twitch : 0.0f) + 5.0f * pulse + 10.0f * sleep;

    // Blinks: random, sometimes double; skipped while asleep or happy
    enum { Open, Half, Closed } eyes = Open;
    m_blinkTimer -= dt;
    if (m_blinkPhase < 0.0f && m_blinkTimer <= 0.0f) {
        m_blinkPhase  = 0.0f;
        m_doubleBlink = std::uniform_real_distribution<float>(0.0f, 1.0f)(m_rng) < 0.2f;
        m_blinkTimer  = std::uniform_real_distribution<float>(2.5f, 6.5f)(m_rng);
    }
    if (m_blinkPhase >= 0.0f) {
        m_blinkPhase += dt;
        const float p = m_blinkPhase;
        eyes = (p < 0.04f || (p >= 0.11f && p < 0.16f)) ? Half : (p < 0.11f ? Closed : Open);
        if (p >= 0.16f) {
            if (m_doubleBlink) { m_doubleBlink = false; m_blinkPhase = -1.0f; m_blinkTimer = 0.12f; }
            else m_blinkPhase = -1.0f;
        }
    }
    if (sleep > 0.65f || m_petTimer > 0.0f) eyes = Closed;
    else if (sleep > 0.3f) eyes = Half;
    if (eyes == Half && !m_parts[EyesHalf].loaded) eyes = Closed;
    if (eyes == Closed && !m_parts[EyesClosed].loaded) eyes = Open;

    m_pose[Eyes].visible       = eyes == Open;
    m_pose[Pupils].visible     = eyes == Open;
    m_pose[EyesHalf].visible   = eyes == Half;
    m_pose[EyesClosed].visible = eyes == Closed;

    // Pupils follow the cursor (or wander slowly when there is none)
    sf::Vector2f lookTarget{3.0f * std::sin(t * 0.37f), 1.5f * std::sin(t * 0.23f)};
    if (in.lookAt && m_parts[Eyes].loaded) {
        const sf::Vector2f eyesCenter = worldTransform(Eyes).transformPoint(m_parts[Eyes].pivot);
        const sf::Vector2f d = *in.lookAt - eyesCenter;
        const float len = std::hypot(d.x, d.y);
        if (len > 1.0f) {
            constexpr float MAX_LOOK = 9.0f;
            const float reach = std::min(1.0f, len / 60.0f) * MAX_LOOK;
            lookTarget = {d.x / len * reach, d.y / len * reach * 0.6f};
        }
    }
    m_look.x = approach(m_look.x, lookTarget.x, 8.0f, dt);
    m_look.y = approach(m_look.y, lookTarget.y, 8.0f, dt);
    m_pose[Pupils].offset = m_look;

    m_pose[Umbrella].visible = in.raining;
    m_pose[Umbrella].rotation = -2.0f + 1.5f * std::sin(t * 1.1f);
}

// =============================================================================
// Geometry & Drawing
// =============================================================================

sf::Transform CatRig::worldTransform(int part) const {
    const PartDef& def = m_parts[part];
    const Pose& pose   = m_pose[part];

    sf::Transform t;
    if (def.parent < 0) {
        t.translate(m_ground + def.attach + pose.offset);
    } else {
        t = worldTransform(def.parent);
        t.translate(def.attach + pose.offset);
    }
    t.rotate(sf::degrees(def.restRotation + pose.rotation));
    t.scale(pose.scale);
    t.translate(-def.pivot);
    return t;
}

sf::FloatRect CatRig::worldBounds(int part) const {
    const sf::Vector2u size = m_parts[part].texture.getSize();
    return worldTransform(part).transformRect(sf::FloatRect({0.0f, 0.0f}, sf::Vector2f(size)));
}

void CatRig::draw(sf::RenderTarget& target, sf::RenderStates states) const {
    const sf::Transform base = states.transform;
    for (int part : m_drawOrder) {
        if (!m_parts[part].loaded || !m_pose[part].visible) continue;
        states.transform = base * worldTransform(part);
        target.draw(sf::Sprite(m_parts[part].texture), states);
    }
}

std::optional<float> CatRig::rainSurfaceY(float x) const {
    const bool umbrella = m_pose[Umbrella].visible && m_parts[Umbrella].loaded;
    const Part shield = umbrella ? Umbrella : Head;
    if (!m_parts[shield].loaded) return std::nullopt;

    const sf::FloatRect b = worldBounds(shield);
    const float halfWidth = b.size.x / 2.0f * (umbrella ? 1.0f : 0.85f);
    const float n = (x - (b.position.x + b.size.x / 2.0f)) / halfWidth;
    if (std::abs(n) > 1.0f) return std::nullopt;

    // Dome: highest in the middle, dropping toward the edges
    const float drop = umbrella ? 0.25f : 0.45f;
    return b.position.y + n * n * b.size.y * drop + (umbrella ? 0.0f : b.size.y * 0.08f);
}
