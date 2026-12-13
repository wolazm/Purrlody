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
    // Built-in art: the official Purrlody cat, drawn in code from outlined
    // shapes once at startup and turned into textures
    // ------------------------------------------------------------------------
    const sf::Color FUR(250, 178, 104);
    const sf::Color FUR_LIGHT(255, 241, 222);
    const sf::Color STRIPE(228, 140, 72);
    const sf::Color OUTLINE(76, 46, 38);
    const sf::Color PINK(255, 156, 172);
    const sf::Color BLUSH(255, 128, 148, 110);
    const sf::Color PUPIL(48, 34, 42);
    constexpr float LINE = 7.0f;

    // Filled ellipse with an even outline: a dark ellipse, then the fill inset
    // by the outline width (smooth on both axes, unlike a stroked shape)
    void drawEllipse(sf::RenderTarget& rt, sf::Vector2f center, sf::Vector2f radii,
                     sf::Color fill, float outline = LINE) {
        sf::CircleShape shape(1.0f, 96);
        shape.setOrigin({1.0f, 1.0f});
        shape.setPosition(center);
        if (outline > 0.0f) {
            shape.setScale(radii + sf::Vector2f(outline, outline) / 2.0f);
            shape.setFillColor(OUTLINE);
            rt.draw(shape);
        }
        shape.setScale(radii - sf::Vector2f(outline, outline) / 2.0f);
        shape.setFillColor(fill);
        rt.draw(shape);
    }

    // Clears a rectangle back to transparent (to cut shapes in half)
    void eraseRect(sf::RenderTarget& rt, sf::Vector2f position, sf::Vector2f size) {
        sf::RectangleShape cut(size);
        cut.setPosition(position);
        cut.setFillColor(sf::Color::Transparent);
        rt.draw(cut, sf::RenderStates(sf::BlendNone));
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
                        : (buildBuiltInCat(), true);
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
    m_builtIn = false;
    return true;
}

/**
 *  Draws the built-in Purrlody cat from shapes (same part layout as rig.ini art),
 * so the app needs no image files for the cat.
 */
void CatRig::buildBuiltInCat() {
    m_builtIn = true;
    m_canvas = {520.0f, 480.0f};
    m_ground = {250.0f, 474.0f};

    auto setPart = [this](Part p, sf::Vector2f attach, sf::Vector2f pivot) {
        m_parts[p].attach = attach;
        m_parts[p].pivot  = pivot;
        m_parts[p].loaded = true;
    };

    // Body: small round chibi body with a cream chest and toe-bean paws
    renderPart({230, 206}, m_parts[Body].texture, [](sf::RenderTarget& rt) {
        drawEllipse(rt, {115, 108}, {92, 78}, FUR);
        drawEllipse(rt, {115, 124}, {50, 58}, FUR_LIGHT, 0.0f);             // Chest
        for (float x : {82.0f, 148.0f}) {                                   // Front paws
            drawEllipse(rt, {x, 186}, {28, 16}, FUR_LIGHT);
            drawStroke(rt, {{x - 8, 180}, {x - 8, 192}}, 3.5f, OUTLINE);   // Toe lines
            drawStroke(rt, {{x + 8, 180}, {x + 8, 192}}, 3.5f, OUTLINE);
        }
    });
    setPart(Body, {0, 0}, {115, 200});

    // Tail: two segments so the tip can lag behind the base. The base leans out
    // to the right and the tip curls back up. The base is drawn over the tip,
    // and its top end has fill but no outline, so the joint looks seamless.
    renderPart({70, 180}, m_parts[Tail].texture, [](sf::RenderTarget& rt) {
        drawStroke(rt, {{35, 168}, {35, 26}}, 46.0f, OUTLINE);
        drawStroke(rt, {{35, 168}, {35, 6}}, 34.0f, FUR);
        drawStroke(rt, {{22, 118}, {48, 118}}, 9.0f, STRIPE);
        drawStroke(rt, {{22, 66}, {48, 66}}, 9.0f, STRIPE);
    });
    setPart(Tail, {192, 150}, {35, 160});
    m_parts[Tail].restRotation = 55.0f;
    m_parts[Tail].z = 1;

    renderPart({70, 136}, m_parts[TailTip].texture, [](sf::RenderTarget& rt) {
        drawStroke(rt, {{35, 124}, {35, 25}}, 46.0f, OUTLINE);
        drawStroke(rt, {{35, 124}, {35, 25}}, 34.0f, FUR);
        drawStroke(rt, {{22, 88}, {48, 88}}, 9.0f, STRIPE);
        drawStroke(rt, {{35, 44}, {35, 25}}, 34.0f, FUR_LIGHT);           // Cream tip
    });
    setPart(TailTip, {35, 14}, {35, 118});
    m_parts[TailTip].restRotation = -75.0f;
    m_parts[TailTip].z = 0;

    // Head: big and round (chibi), tabby stripes, blush, button nose, ω mouth
    renderPart({290, 250}, m_parts[Head].texture, [](sf::RenderTarget& rt) {
        drawEllipse(rt, {145, 132}, {124, 100}, FUR);
        drawStroke(rt, {{131, 46}, {135, 72}}, 9.0f, STRIPE);              // Forehead stripes
        drawStroke(rt, {{145, 42}, {145, 76}}, 9.0f, STRIPE);
        drawStroke(rt, {{159, 46}, {155, 72}}, 9.0f, STRIPE);
        drawEllipse(rt, {145, 174}, {44, 28}, FUR_LIGHT, 0.0f);            // Muzzle
        drawEllipse(rt, {68, 166}, {25, 15}, BLUSH, 0.0f);                 // Blush
        drawEllipse(rt, {222, 166}, {25, 15}, BLUSH, 0.0f);
        drawEllipse(rt, {145, 161}, {12, 8}, PINK, 3.0f);                  // Nose
        drawStroke(rt, arc({135, 175}, {10, 8}, 0.1f, PI - 0.1f), 4.5f, OUTLINE); // ω mouth
        drawStroke(rt, arc({155, 175}, {10, 8}, 0.1f, PI - 0.1f), 4.5f, OUTLINE);
        for (float side : {-1.0f, 1.0f}) {                                  // Whiskers
            drawStroke(rt, {{145 + side * 72, 166}, {145 + side * 118, 156}}, 3.5f, OUTLINE);
            drawStroke(rt, {{145 + side * 72, 178}, {145 + side * 118, 184}}, 3.5f, OUTLINE);
        }
    });
    setPart(Head, {115, 44}, {145, 228});

    // Ears: soft outlined triangles leaning outward, pink inside, pivot at the base
    auto ear = [](float lean) {
        return [lean](sf::RenderTarget& rt) {
            const sf::Vector2f base1{12, 96}, base2{86, 96}, tip{49 + lean, 10};
            drawTriangle(rt, base1 + sf::Vector2f(-6, 3), base2 + sf::Vector2f(6, 3), tip + sf::Vector2f(lean * 0.06f, -8), OUTLINE);
            drawTriangle(rt, base1, base2, tip, FUR);
            drawTriangle(rt, {28, 96}, {70, 96}, {49 + lean * 0.8f, 32}, PINK);
        };
    };
    renderPart({100, 104}, m_parts[EarLeft].texture, ear(-12.0f));
    setPart(EarLeft, {66, 66}, {49, 92});
    renderPart({100, 104}, m_parts[EarRight].texture, ear(12.0f));
    setPart(EarRight, {224, 66}, {49, 92});

    // Eyes: big and sparkly. Whites, pupils (with two highlights), half and
    // closed variants share one 220x96 canvas so they line up exactly
    const sf::Vector2u eyesSize{220, 96};
    const sf::Vector2f eyesPivot{110, 48}, eyesAttach{145, 124};
    const sf::Vector2f eyeL{58, 48}, eyeR{162, 48};

    renderPart(eyesSize, m_parts[Eyes].texture, [&](sf::RenderTarget& rt) {
        for (sf::Vector2f c : {eyeL, eyeR}) drawEllipse(rt, c, {31, 36}, sf::Color::White, 5.5f);
    });
    setPart(Eyes, eyesAttach, eyesPivot);

    renderPart(eyesSize, m_parts[Pupils].texture, [&](sf::RenderTarget& rt) {
        for (sf::Vector2f c : {eyeL, eyeR}) {
            drawEllipse(rt, c + sf::Vector2f(0, 4), {19, 24}, PUPIL, 0.0f);
            drawEllipse(rt, c + sf::Vector2f(-7, -6), {7.5f, 7.5f}, sf::Color::White, 0.0f);
            drawEllipse(rt, c + sf::Vector2f(8, 10), {3.5f, 3.5f}, sf::Color::White, 0.0f);
        }
    });
    setPart(Pupils, eyesPivot, eyesPivot);

    renderPart(eyesSize, m_parts[EyesHalf].texture, [&](sf::RenderTarget& rt) {
        for (sf::Vector2f c : {eyeL, eyeR}) {
            drawEllipse(rt, c + sf::Vector2f(0, 6), {31, 28}, sf::Color::White, 5.5f);
            drawEllipse(rt, c + sf::Vector2f(0, 12), {18, 18}, PUPIL, 0.0f);
            drawEllipse(rt, c + sf::Vector2f(-6, 8), {5, 5}, sf::Color::White, 0.0f);
        }
        eraseRect(rt, {0, 0}, {220, 50});                                    // Upper lids
        for (sf::Vector2f c : {eyeL, eyeR}) {
            drawStroke(rt, {c + sf::Vector2f(-33, 3), c + sf::Vector2f(33, 3)}, 6.0f, OUTLINE);
        }
    });
    setPart(EyesHalf, eyesAttach, eyesPivot);

    renderPart(eyesSize, m_parts[EyesClosed].texture, [&](sf::RenderTarget& rt) {
        for (sf::Vector2f c : {eyeL, eyeR}) {
            drawStroke(rt, arc(c + sf::Vector2f(0, -2), {24, 16}, 0.15f, PI - 0.15f), 6.5f, OUTLINE);
        }
    });
    setPart(EyesClosed, eyesAttach, eyesPivot);

    // Umbrella held at the body's right edge, clear of the face. The canopy
    // spans the image width (rain hits are worked out from the image bounds)
    // and sits off-center over the handle so it still covers the big head.
    renderPart({360, 400}, m_parts[Umbrella].texture, [](sf::RenderTarget& rt) {
        drawStroke(rt, arc({244, 384}, {18, 14}, 0.0f, PI), 12.0f, OUTLINE);   // Hook
        drawEllipse(rt, {180, 110}, {170, 102}, sf::Color(150, 205, 240), 8.0f);
        drawEllipse(rt, {180, 110}, {56, 98}, sf::Color(205, 232, 250), 0.0f); // Middle panel
        eraseRect(rt, {0, 112}, {360, 150});                                  // Keep the top half
        drawStroke(rt, {{8, 110}, {352, 110}}, 8.0f, OUTLINE);
        drawStroke(rt, {{262, 384}, {262, 106}}, 12.0f, OUTLINE);             // Handle
    });
    setPart(Umbrella, {251, 120}, {262, 384});
}

// =============================================================================
// Animation
// =============================================================================

void CatRig::Spring::update(float target, float stiffness, float damping, float dt) {
    // Small fixed substeps keep stiff springs stable at low frame rates
    const int steps = std::max(1, static_cast<int>(std::ceil(dt * 240.0f)));
    const float h = dt / steps;
    for (int i = 0; i < steps; ++i) {
        velocity += (stiffness * (target - value) - damping * velocity) * h;
        value    += velocity * h;
    }
}

void CatRig::pet() {
    m_petTimer = 0.9f;
    m_squash.kick(-4.5f);     // Squish down, then spring back up past rest
    m_headBob.kick(90.0f);
    m_headTilt.kick(60.0f);
    m_earLeft.kick(-220.0f);  // Ears flatten happily
    m_earRight.kick(220.0f);
}

void CatRig::update(float dt, const Inputs& in) {
    m_time += dt;
    const float t = m_time;
    auto uniform = [this](float lo, float hi) { return std::uniform_real_distribution<float>(lo, hi)(m_rng); };

    m_sleepAmount = approach(m_sleepAmount, in.sleepy ? 1.0f : 0.0f, 0.6f, dt);
    const float sleep = m_sleepAmount;
    const float awake = 1.0f - sleep;
    m_energy = approach(m_energy, in.musicActive ? std::clamp(in.audioEnergy / 0.15f, 0.0f, 1.0f) : 0.0f, 3.0f, dt);
    const float energy = m_energy;

    m_petTimer = std::max(0.0f, m_petTimer - dt);

    // Beats: a little hop through the whole cat (springs turn kicks into bounces)
    if (in.beat) {
        m_squash.kick(-1.4f);
        m_headBob.kick(45.0f);
        m_earLeft.kick(-70.0f);
        m_earRight.kick(70.0f);
        m_tailTip.kick(120.0f * (std::sin(t * 3.0f) > 0.0f ? 1.0f : -1.0f));
    }

    for (auto& pose : m_pose) pose = Pose{};

    // Body: breathing (slower and deeper asleep) plus springy squash & stretch
    const float breath = std::sin(t * 2.0f * PI / (3.4f + 1.8f * sleep));
    m_squash.update(0.0f, 170.0f, 7.5f, dt);
    const float squash = std::clamp(m_squash.value, -0.25f, 0.25f);
    m_pose[Body].scale = {1.0f - 0.006f * breath - 0.7f * squash,
                          1.0f + (0.016f + 0.014f * sleep) * breath + squash};

    // Where the cursor is relative to the head: for a curious tilt and the eyes
    float lookSide = 0.0f;
    if (in.lookAt && m_parts[Head].loaded) {
        const sf::Vector2f headCenter = worldTransform(Head).transformPoint(m_parts[Head].pivot);
        lookSide = std::clamp((in.lookAt->x - headCenter.x) / 260.0f, -1.0f, 1.0f);
    }

    // Head: lazy idle tilt, leans toward the cursor, grooves, droops asleep
    const float tiltTarget = awake * (2.5f * std::sin(t * 0.9f) + 7.0f * lookSide)
                           + energy * 7.0f * std::sin(t * 5.5f)
                           + sleep * 8.0f
                           + (m_petTimer > 0.0f ? 6.0f : 0.0f);
    m_headTilt.update(tiltTarget, 45.0f, 7.0f, dt);
    m_headBob.update(12.0f * sleep, 160.0f, 10.0f, dt);
    m_pose[Head].rotation = m_headTilt.value;
    m_pose[Head].offset   = {0.0f, std::clamp(m_headBob.value, -12.0f, 22.0f)};

    // Tail: two springs chasing a lazy sway, the tip floppier so it trails behind
    const float tailAmp = 1.0f - 0.8f * sleep;
    m_tailBase.update(tailAmp * (9.0f * std::sin(t * 1.5f) + 3.0f * std::sin(t * 2.7f))
                          + energy * 12.0f * std::sin(t * 6.0f),
                      30.0f, 6.0f, dt);
    m_tailTip.update(tailAmp * (14.0f * std::sin(t * 1.5f - 0.8f) + 4.0f * std::sin(t * 3.1f))
                         + energy * 16.0f * std::sin(t * 6.0f - 1.0f),
                     20.0f, 3.2f, dt);
    m_pose[Tail].rotation    = m_tailBase.value;
    m_pose[TailTip].rotation = m_tailTip.value;

    // Ears: occasional twitch that wobbles back; perk up to music, droop asleep
    m_earTimer -= dt;
    if (m_earTimer <= 0.0f) {
        m_earTimer = uniform(3.0f, 9.0f);
        if (sleep < 0.5f) {
            const bool left = uniform(0.0f, 1.0f) < 0.5f;
            (left ? m_earLeft : m_earRight).kick(left ? -420.0f : 420.0f);
        }
    }
    const float earRest = 12.0f * sleep - 4.0f * energy;
    m_earLeft.update(-earRest, 260.0f, 9.0f, dt);
    m_earRight.update(earRest, 260.0f, 9.0f, dt);
    m_pose[EarLeft].rotation  = std::clamp(m_earLeft.value, -35.0f, 35.0f);
    m_pose[EarRight].rotation = std::clamp(m_earRight.value, -35.0f, 35.0f);

    // Eyes: quick blinks (sometimes double), and now and then the slow,
    // contented "cat kiss" blink. Closed while asleep or just petted.
    enum { Open, Half, Closed } eyes = Open;
    m_blinkTimer -= dt;
    if (m_blinkPhase < 0.0f && m_blinkTimer <= 0.0f) {
        m_blinkPhase  = 0.0f;
        m_doubleBlink = uniform(0.0f, 1.0f) < 0.2f;
        m_blinkTimer  = uniform(2.5f, 6.5f);
    }
    if (m_blinkPhase >= 0.0f) {
        m_blinkPhase += dt;
        const float p = m_blinkPhase;
        eyes = (p < 0.045f || (p >= 0.12f && p < 0.18f)) ? Half : (p < 0.12f ? Closed : Open);
        if (p >= 0.18f) {
            m_blinkPhase = -1.0f;
            if (m_doubleBlink) { m_doubleBlink = false; m_blinkTimer = 0.12f; }
        }
    }

    m_slowBlinkTimer -= dt;
    if (m_slowBlinkPhase < 0.0f && m_slowBlinkTimer <= 0.0f) {
        m_slowBlinkTimer = uniform(18.0f, 40.0f);
        if (sleep < 0.1f && energy < 0.1f) m_slowBlinkPhase = 0.0f;
    }
    if (m_slowBlinkPhase >= 0.0f) {
        m_slowBlinkPhase += dt;
        const float p = m_slowBlinkPhase;
        eyes = (p < 0.35f || (p >= 1.1f && p < 1.45f)) ? Half : (p < 1.1f ? Closed : eyes);
        if (p >= 1.45f) m_slowBlinkPhase = -1.0f;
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
    m_look.x = approach(m_look.x, lookTarget.x, 10.0f, dt);
    m_look.y = approach(m_look.y, lookTarget.y, 10.0f, dt);
    m_pose[Pupils].offset = m_look;

    // Umbrella: gentle sway in the wind
    m_pose[Umbrella].visible = in.raining;
    m_umbrellaSway.update(-5.0f + 2.0f * std::sin(t * 1.1f) + 1.0f * std::sin(t * 2.3f), 25.0f, 5.0f, dt);
    m_pose[Umbrella].rotation = m_umbrellaSway.value;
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
