/**
 * @file CatRig.cpp
 *  The cat as a puppet of parts moved by code: breathing, tail sway, blinks,
 * ear twitches, eyes following the cursor, music grooving, petting and dozing.
 */

#include "CatRig.hpp"
#include "ShapeArt.hpp"
#include <algorithm>
#include <cmath>
#include <cwctype>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <sstream>

namespace {
    constexpr float PI = 3.14159265f;

    // Built-in tail: where each piece's top joint sits in its texture, where the
    // cream end begins (in pieces from the base) and which pieces carry a stripe
    constexpr float TAIL_JOINT_Y           = 26.0f;
    constexpr float TAIL_CREAM_START       = 10.7f;
    constexpr int   TAIL_STRIPE_SEGMENTS[] = {1, 4, 7};
    // Curled up asleep: extra bend per joint, base out, so the tail goes out,
    // arcs down round its hip and lies along the ground across its paws
    constexpr float TAIL_CURL[] = {82.0f, 52.0f, 38.0f, 30.0f, 22.0f, 14.0f, 8.0f, 4.0f, 0.0f, -2.0f, 4.0f, 8.0f};
    constexpr float TAIL_CURL_RAISE = 55.0f;   // Its base rises behind the body, so the tail has room to wrap down round
    constexpr float TAIL_CURL_OUT   = 20.0f;   // ...and moves out to the side, so it comes round the outside of the hip
    // Curled, the tail is drawn again in front of the body and paws from this joint out (where it
    // has come round the outside of the hip, so the join lies over the tail itself), from this
    // far into the curl, sliding out tip first; no stripe on the sharp bend near its base
    constexpr float TAIL_FRONT_FROM    = 3.0f;
    constexpr float TAIL_FRONT_CURL    = 0.75f;
    constexpr int   TAIL_FRONT_STRIPES = 2;
    // Dangling, picked up: how far it lifts in its window (art px), how much lower
    // its paws hang, its tail drooping in a lazy J (extra bend per joint), and
    // the most it swings (degrees)
    constexpr float DANGLE_LIFT  = 80.0f;
    constexpr float DANGLE_PAWS  = 55.0f;
    constexpr float DANGLE_SWING = 15.0f;
    constexpr float TAIL_HANG[]  = {58.0f, 31.0f, 28.0f, 19.0f, 3.0f, -11.0f, -26.0f, -35.0f, -38.0f, -29.0f, -23.0f, -17.0f};

    struct PartInfo {
        const char* name;
        int         defaultParent; // -1 = ground
        int         defaultZ;
    };

    // Indexed by CatRig::Part
    constexpr PartInfo PART_INFO[CatRig::PartCount] = {
        {"tail",        CatRig::Body,  0},
        {"tail_mid",    CatRig::Tail,  0},   // Optional middle segments (the built-in cat uses them)
        {"tail_mid2",   CatRig::TailMid, 0},
        {"tail_mid3",   CatRig::TailMid2, 0},
        {"tail_mid4",   CatRig::TailMid3, 0},
        {"tail_mid5",   CatRig::TailMid4, 0},
        {"tail_mid6",   CatRig::TailMid5, 0},
        {"tail_mid7",   CatRig::TailMid6, 0},
        {"tail_mid8",   CatRig::TailMid7, 0},
        {"tail_mid9",   CatRig::TailMid8, 0},
        {"tail_mid10",  CatRig::TailMid9, 0},
        {"tail_tip",    CatRig::Tail,  1},   // Parent stays tail so two-part rig.ini tails still work
        {"body",        -1,            2},
        {"paw_left",    -1,            3},   // Optional front paws, standing on the ground (not riding the body)
        {"paw_right",   -1,            3},
        {"head",        CatRig::Body,  4},
        {"ear_left",    CatRig::Head,  3},
        {"ear_right",   CatRig::Head,  3},
        {"whiskers_left",  CatRig::Head, 5},   // Optional; the built-in cat's whiskers twitch on their own
        {"whiskers_right", CatRig::Head, 5},
        {"mouth",       CatRig::Head,  6},   // Optional: the closed mouth line (the built-in cat's ω)
        {"mouth_open",  CatRig::Head,  5},   // Optional: the opening, stretched open downward from its top
        {"tongue",      CatRig::Head,  5},   // Optional: a tongue tip that pokes out below the mouth
        {"eyes",        CatRig::Head,  5},
        {"pupils",      CatRig::Eyes,  6},
        {"eyes_half",   CatRig::Head,  5},
        {"eyes_closed", CatRig::Head,  5},
        {"umbrella",    CatRig::Body,  7},
    };

    float smoothstep(float x) {
        x = std::clamp(x, 0.0f, 1.0f);
        return x * x * (3.0f - 2.0f * x);
    }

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
}

using namespace ShapeArt;

// ----------------------------------------------------------------------------
// Batting at notes: a quick swipe with one front paw. The paw cocks back a
// little, shoots out to the target, hangs there a beat and drops back down;
// a foreleg is drawn from the shoulder to the raised paw
// ----------------------------------------------------------------------------
namespace {
    constexpr float COLLAR_Y     = 58.0f;    // The collar's front, body art px (just under the chin)
    const sf::Vector2f HAT_OFFSET{-10.0f, -120.0f};   // Where the hat art sits on the head (head art px of its top left)
    const sf::Vector2u HAT_SIZE{320, 220};
    constexpr float TAG_RADIUS   = 15.0f;
    constexpr float BAT_SECONDS  = 0.62f;
    constexpr float BAT_REACH    = 175.0f;   // Furthest the paw goes from its resting spot, art px
    constexpr float BAT_HIT_FROM = 0.17f;    // The part of the swipe that can hit something, seconds
    constexpr float BAT_HIT_TO   = 0.40f;
    constexpr float PAW_RADIUS   = 24.0f;

    // Paw position along the swipe, as a fraction of the reach
    float batCurve(float t, float& sideways) {
        struct Key { float t, out, back; };   // out: toward the target; back: drawn in sideways
        static const Key keys[] = {
            {0.00f,       0.00f, 0.00f},
            {0.14f,       0.30f, 0.18f},   // Cocked: up a little, drawn back in
            {0.25f,       1.00f, 0.00f},   // Strike
            {0.36f,       0.96f, 0.00f},   // Hangs there a moment
            {BAT_SECONDS, 0.00f, 0.00f},   // Back down
        };
        for (size_t i = 1; i < std::size(keys); ++i) {
            if (t <= keys[i].t) {
                const float u = smoothstep((t - keys[i - 1].t) / (keys[i].t - keys[i - 1].t));
                sideways = keys[i - 1].back + (keys[i].back - keys[i - 1].back) * u;
                return keys[i - 1].out + (keys[i].out - keys[i - 1].out) * u;
            }
        }
        sideways = 0.0f;
        return 0.0f;
    }
}


// =============================================================================
// Loading
// =============================================================================

void CatRig::refreshMasks() {
    for (PartDef& part : m_parts)
        if (part.loaded && part.texture.getSize().x > 0) part.mask = part.texture.copyToImage();
}

/**
 *  The coats: an orange tabby (stripes, cream chest, muzzle, paws and tail
 * tip), a black cat (all black, with pale lines where its face would vanish),
 * a tuxedo (black, white chest, muzzle and paws) and a calico (white with
 * orange and black patches, one ear of each, an orange tail banded black).
 */
CatRig::Coat CatRig::coatNamed(const std::string& name) {
    const sf::Color black{60, 56, 68}, ink{20, 16, 24}, pale{222, 216, 230};
    const sf::Color white{252, 249, 243}, orange{240, 152, 74};
    Coat c;
    if (name == "black") {
        c.body = c.head = c.earLeft = c.earRight = c.tail = c.legs = c.light = black;
        c.chest = c.muzzle = c.tailTip = false;
        c.stripe = black;
        c.line = ink;
        c.eyeLine = c.whisker = c.mouth = c.toe = pale;
    } else if (name == "tuxedo") {
        c.body = c.head = c.earLeft = c.earRight = c.tail = c.legs = black;
        c.light = white;
        c.tailTip = false;
        c.stripe = black;
        c.line = ink;
        c.eyeLine = c.whisker = pale;
        c.mouth = c.toe = ink;
    } else if (name == "calico") {
        c.body = c.head = c.legs = c.light = white;
        c.earLeft = c.tail = orange;
        c.earRight = black;
        c.stripe = black;
        c.tailStripes = true;
        c.line = c.eyeLine = c.whisker = c.mouth = c.toe = OUTLINE;
        c.bodyPatches = {{{46, 98}, {40, 48}, orange}, {{186, 90}, {36, 42}, black}};
        c.headPatches = {{{84, 66}, {64, 42}, orange}, {{212, 72}, {50, 40}, black}};
    } else if (name == "torbie") {   // A brown tabby with ginger patches, white bib, socks and tail tip, green eyes
        const sf::Color brown{142, 121, 101}, ginger{228, 152, 94};
        c.body = c.head = c.earLeft = c.earRight = c.tail = c.legs = brown;
        c.light = white;   // (Also the tail tip)
        c.stripe = {70, 55, 46};
        c.headStripes = c.tailStripes = c.bodyStripes = true;
        c.line = c.mouth = c.toe = OUTLINE;
        c.eyeLine = {44, 32, 30};
        c.whisker = {244, 240, 234};
        c.eyes = {184, 206, 128};
        c.bodyPatches = {{{180, 70}, {34, 26}, ginger}, {{50, 140}, {26, 20}, ginger}};
        c.headPatches = {{{214, 150}, {58, 50}, ginger}, {{80, 170}, {30, 22}, ginger}};
    } else {   // Tabby
        c.body = c.head = c.earLeft = c.earRight = c.tail = c.legs = FUR;
        c.light = FUR_LIGHT;
        c.stripe = STRIPE;
        c.headStripes = c.tailStripes = true;
        c.line = c.eyeLine = c.whisker = c.mouth = c.toe = OUTLINE;
    }
    return c;
}

void CatRig::setCollar(std::optional<sf::Color> color) {
    m_collar = color;
    if (m_tagText && m_collar) m_tagText->setFillColor(ShapeArt::opposite(*m_collar, 0.24f));   // Stands out on the gold
    if (!m_builtIn) return;
    buildBuiltInCat();
    refreshMasks();
    buildAccessories();   // (The scarf is in the collar's colour)
}

void CatRig::setCoat(const Coat& coat) {
    m_coat = coat;
    if (!m_builtIn) return;   // (Not loaded yet: the coat is used when it is)
    buildBuiltInCat();
    refreshMasks();
    buildAccessories();   // (Outlined in the coat's colour)
}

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
    refreshMasks();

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

    // Drawn in the coat's colours (outlines too, while it draws)
    const Coat c = m_coat;
    const sf::Color savedEdge = edgeColor;
    edgeColor = c.line;
    for (PartDef& part : m_parts) part.detailLayer.reset();   // (Redrawn: a coat without stripes has none)
    // A patch of colour, kept inside the outline of the shape it's on
    auto patch = [](sf::RenderTarget& rt, const Coat::Patch& p, sf::Vector2f clipCentre, sf::Vector2f clipRadii) {
        std::vector<sf::Vector2f> pts;
        for (int i = 0; i < 64; ++i) {
            const float a = 2.0f * PI * i / 64.0f;
            sf::Vector2f q = p.centre + sf::Vector2f{p.radii.x * std::cos(a), p.radii.y * std::sin(a)};
            const sf::Vector2f d = q - clipCentre;
            const float k = std::hypot(d.x / clipRadii.x, d.y / clipRadii.y);
            if (k > 1.0f) q = clipCentre + d / k;
            pts.push_back(q);
        }
        drawConvex(rt, pts, p.color);
    };
    const sf::Vector2f inset{LINE / 2.0f + 0.5f, LINE / 2.0f + 0.5f};   // The fill inside an outline

    auto setPart = [this](Part p, sf::Vector2f attach, sf::Vector2f pivot) {
        m_parts[p].attach = attach;
        m_parts[p].pivot  = pivot;
        m_parts[p].loaded = true;
    };

    // Body: small round chibi body with a cream chest
    render({230, 206}, m_parts[Body].texture, [&](sf::RenderTarget& rt) {
        drawEllipse(rt, {115, 108}, {92, 78}, c.body);
        for (const Coat::Patch& p : c.bodyPatches) patch(rt, p, {115, 108}, sf::Vector2f{92, 78} - inset);
        if (c.bodyStripes) {                                              // Tabby stripes curving down its sides
            for (float side : {-1.0f, 1.0f})
                for (float y : {78.0f, 104.0f, 130.0f}) {
                    const float x = 115.0f + side * 74.0f;
                    drawStroke(rt, {{x, y}, {x - side * 14.0f, y + 4.0f}, {x - side * 26.0f, y + 11.0f}}, 9.0f, c.stripe);
                }
        }
        if (c.chest) drawEllipse(rt, {115, 124}, {50, 58}, c.light, 0.0f);   // Chest
        if (m_collar) {                                                   // Collar: a band round its neck, curving with it
            std::vector<sf::Vector2f> band;
            for (int i = 0; i <= 24; ++i) {
                const float u = -1.0f + 2.0f * i / 24.0f;
                band.push_back({115.0f + 47.0f * u, COLLAR_Y - 11.0f * u * u});
            }
            drawStroke(rt, band, 15.0f, c.line);
            drawStroke(rt, band, 9.0f, *m_collar);
        }
    });
    setPart(Body, {0, 0}, {115, 200});

    // Front paws: plump, round beans, each its own part standing on the
    // ground, so they stay planted while the body breathes and can knead and tap
    for (Part paw : {PawLeft, PawRight}) {
        render({64, 60}, m_parts[paw].texture, [&](sf::RenderTarget& rt) {
            drawEllipse(rt, {32, 28}, {24, 21}, c.light);
            for (float side : {-1.0f, 1.0f})                                // Toe lines, curving with the paw
                drawStroke(rt, {{32 + side * 8.0f, 32}, {32 + side * 7.5f, 37}, {32 + side * 6.5f, 41}}, 3.5f, c.toe);
        });
        setPart(paw, {(paw == PawLeft) ? -31.0f : 31.0f, 2.0f}, {32, 49});   // Same spot as on the old body art
    }

    // The underside of a front paw, toes up: shown while it's raised to the
    // face to groom (the front view would look back to front there)
    render({64, 64}, m_padTexture, [&](sf::RenderTarget& rt) {
        drawEllipse(rt, {32, 34}, {24, 24}, c.light);
        drawEllipse(rt, {32, 41}, {11, 8.5f}, PINK, 0.0f);              // Main pad
        for (sf::Vector2f toe : {sf::Vector2f{19, 26}, sf::Vector2f{28, 20}, sf::Vector2f{37, 20}, sf::Vector2f{45, 26}})
            drawEllipse(rt, toe, {4.6f, 5.2f}, PINK, 0.0f);              // Toe beans
    });

    // Tail: eight short tapered segments with small bends, so the tail
    // reads as one smooth curve and the sway ripples down it. Every segment
    // runs from its pivot to its top joint with round ends of matching width,
    // and all the outlines are drawn before all the fills (outline layers),
    // so the overlapping ends merge into one tube with rounded elbows.
    auto taper = [](sf::RenderTarget& rt, sf::Vector2f from, sf::Vector2f to,
                    float w0, float w1, sf::Color color) {
        sf::CircleShape dot(1.0f, 24);
        dot.setFillColor(color);
        const float len = std::hypot(to.x - from.x, to.y - from.y);
        const int steps = std::max(2, static_cast<int>(len / 1.5f));
        for (int s = 0; s <= steps; ++s) {
            const float t = static_cast<float>(s) / steps, r = (w0 + (w1 - w0) * t) / 2.0f;
            dot.setRadius(r);
            dot.setOrigin({r, r});
            dot.setPosition(from + (to - from) * t);
            rt.draw(dot);
        }
    };

    // Resting S: the base leans out, the middle curves up, the tip hooks back out.
    // The base piece is short, so the curve (and the sway) starts right at the body
    struct TailSegment { float length, restRotation; bool stripe; };
    // Short pieces with small bends, so no joint shows as a corner
    const TailSegment shape[TAIL_SEGMENTS] = {
        {34.0f,  52.0f, false},
        {19.5f,   -6.0f, true},
        {19.5f,  -8.0f, false},
        {19.5f,  -9.0f, false},
        {19.5f,   -8.0f, true},
        {19.5f,   -4.0f, false},
        {19.5f,    1.0f, false},
        {19.5f,    5.0f, true},
        {19.5f,    8.0f, false},
        {19.5f,    9.0f, false},
        {19.5f,    8.0f, false},   // Cream starts halfway along this piece...
        {19.5f,    7.0f, false},   // ...and fills the tip, so the white end bends in the middle
    };
    constexpr int CREAM_START = TAIL_SEGMENTS - 2;
    constexpr float pad = TAIL_JOINT_Y, w = 70.0f, cx = w / 2.0f;   // Room for the round ends
    const float o = 2.0f * LINE * 0.86f;                     // Outline adds ~6 px per side
    for (int i = 0; i < TAIL_SEGMENTS; ++i) {
        struct { Part part; float length, wBottom, wTop, restRotation; } seg{
            TAIL_PARTS[i], shape[i].length,
            36.0f - 14.0f * i / TAIL_SEGMENTS, 36.0f - 14.0f * (i + 1) / TAIL_SEGMENTS,   // Tapers evenly, 36 -> 22
            shape[i].restRotation};
        const float jointY = pad, pivotY = pad + seg.length;
        const sf::Vector2f pivot{cx, pivotY}, joint{cx, jointY};
        const sf::Vector2u size{static_cast<unsigned>(w), static_cast<unsigned>(pivotY + pad)};

        render(size, m_parts[seg.part].outlineLayer.emplace(), [&](sf::RenderTarget& rt) {
            taper(rt, pivot, joint, seg.wBottom + o, seg.wTop + o, c.line);
        });
        render(size, m_parts[seg.part].texture, [&](sf::RenderTarget& rt) {
            taper(rt, pivot, joint, seg.wBottom, seg.wTop, c.tail);
            if (!c.tailTip) {
            } else if (i == CREAM_START) {                   // Cream end, first half
                const float mid = (seg.wBottom + seg.wTop) / 2.0f;
                taper(rt, (pivot + joint) * 0.5f, joint, mid, seg.wTop, c.light);
            } else if (i > CREAM_START) {             // Cream end, second half
                taper(rt, pivot, joint, seg.wBottom, seg.wTop, c.light);
            }
        });
        if (shape[i].stripe && c.tailStripes) {                        // Stripe across the middle, drawn over all the fills
            render(size, m_parts[seg.part].detailLayer.emplace(), [&](sf::RenderTarget& rt) {
                const float sw = (seg.wBottom + seg.wTop) / 4.0f - 4.0f;
                const float sy = (jointY + pivotY) / 2.0f;
                drawStroke(rt, {{cx - sw, sy}, {cx + sw, sy}}, 8.0f, c.stripe);
            });
        }

        // The base hangs off the body; each next segment sits on the previous one's top joint
        setPart(seg.part, (i == 0) ? sf::Vector2f{176, 150} : sf::Vector2f{cx, pad}, {cx, pivotY});
        m_parts[seg.part].restRotation = seg.restRotation;
        m_parts[seg.part].z = 1;
        if (i > 0) m_parts[seg.part].parent = TAIL_PARTS[i - 1];
    }

    // Head: big and round (chibi), tabby stripes, blush, button nose, ω mouth
    render({290, 250}, m_parts[Head].texture, [&](sf::RenderTarget& rt) {
        drawEllipse(rt, {145, 132}, {124, 100}, c.head);
        for (const Coat::Patch& p : c.headPatches) patch(rt, p, {145, 132}, sf::Vector2f{124, 100} - inset);
        if (c.headStripes) {                                                 // Forehead stripes
            drawStroke(rt, {{131, 46}, {135, 72}}, 9.0f, c.stripe);
            drawStroke(rt, {{145, 42}, {145, 76}}, 9.0f, c.stripe);
            drawStroke(rt, {{159, 46}, {155, 72}}, 9.0f, c.stripe);
        }
        if (c.muzzle) drawEllipse(rt, {145, 174}, {44, 28}, c.light, 0.0f);  // Muzzle
        drawEllipse(rt, {68, 166}, {25, 15}, BLUSH, 0.0f);                 // Blush
        drawEllipse(rt, {222, 166}, {25, 15}, BLUSH, 0.0f);
        drawEllipse(rt, {145, 161}, {12, 8}, PINK, 3.0f);                  // Nose
    });
    setPart(Head, {115, 44}, {145, 228});

    // Mouth, in three pieces so it can move: the ω line on top; under it the
    // opening, stretched downward from its top edge to open the mouth any
    // amount (yawns, meows); and a tongue tip that pokes out below the ω
    render({60, 30}, m_parts[Mouth].texture, [&](sf::RenderTarget& rt) {
        drawStroke(rt, arc({20, 8}, {10, 8}, 0.1f, PI - 0.1f), 4.5f, c.mouth);
        drawStroke(rt, arc({40, 8}, {10, 8}, 0.1f, PI - 0.1f), 4.5f, c.mouth);
    });
    setPart(Mouth, {145, 175}, {30, 8});

    render({40, 40}, m_parts[MouthOpen].texture, [](sf::RenderTarget& rt) {
        drawEllipse(rt, {20, 17}, {12, 15}, sf::Color(122, 44, 58), 4.0f);   // Inside of the mouth
        drawEllipse(rt, {20, 25}, {7.5f, 6}, PINK, 0.0f);                    // Tongue resting inside
    });
    setPart(MouthOpen, {145, 178}, {20, 2});

    render({30, 26}, m_parts[Tongue].texture, [](sf::RenderTarget& rt) {
        drawEllipse(rt, {15, 9}, {7.5f, 8.5f}, PINK, 3.5f);
        drawStroke(rt, {{15, 7}, {15, 12}}, 2.0f, sf::Color(226, 120, 140));   // Little centre crease
    });
    setPart(Tongue, {145, 179}, {15, 1});

    // Whiskers: their own pieces, pivoting at the cheek so they can twitch.
    // Two gently curved whiskers per side, reaching a little past the face
    auto whiskers = [&c](bool mirrored) {
        return [mirrored, &c](sf::RenderTarget& rt) {
            auto curve = [mirrored](sf::Vector2f a, sf::Vector2f c, sf::Vector2f b) {
                std::vector<sf::Vector2f> pts;
                for (int i = 0; i <= 10; ++i) {
                    const float t = i / 10.0f, u = 1.0f - t;
                    sf::Vector2f p = a * (u * u) + c * (2.0f * u * t) + b * (t * t);
                    if (mirrored) p.x = 80.0f - p.x;
                    pts.push_back(p);
                }
                return pts;
            };
            drawStroke(rt, curve({72, 20}, {42, 11}, {10, 10}), 3.5f, c.whisker);
            drawStroke(rt, curve({72, 30}, {42, 37}, {12, 42}), 3.5f, c.whisker);
        };
    };
    render({80, 50}, m_parts[WhiskersLeft].texture, whiskers(false));
    setPart(WhiskersLeft, {78, 172}, {74, 25});
    render({80, 50}, m_parts[WhiskersRight].texture, whiskers(true));
    setPart(WhiskersRight, {212, 172}, {6, 25});

    // Ears: rounded tips and softly curved sides, leaning outward, pivot at the base
    auto ear = [](float lean, sf::Color fur) {
        return [lean, fur](sf::RenderTarget& rt) {
            // Soft rounded ear (outline drawn as the shape's edge), pink inside.
            // A wide base sunk into the head, so the ear grows out of it
            drawConvex(rt, earShape({10, 112}, {110, 112}, {60 + lean, 9}, 16.0f, 6.0f), fur, LINE);
            drawConvex(rt, earShape({32, 112}, {88, 112}, {60 + lean * 0.8f, 32}, 11.0f, 3.0f), PINK);
        };
    };
    // Tilted outward along the head's curve, so each ear's outer edge
    // flows on from the side of the head
    render({120, 120}, m_parts[EarLeft].texture, ear(-6.0f, c.earLeft));
    setPart(EarLeft, {74, 80}, {60, 100});
    m_parts[EarLeft].restRotation = -22.0f;
    render({120, 120}, m_parts[EarRight].texture, ear(6.0f, c.earRight));
    setPart(EarRight, {216, 80}, {60, 100});
    m_parts[EarRight].restRotation = 22.0f;

    const Coat& coat = c;   // (The eyes below use c for each eye's centre)
    // Eyes: big and sparkly. Whites, pupils (with two highlights), half and
    // closed variants share one 220x96 canvas so they line up exactly
    const sf::Vector2u eyesSize{220, 96};
    const sf::Vector2f eyesPivot{110, 48}, eyesAttach{145, 124};
    const sf::Vector2f eyeL{58, 48}, eyeR{162, 48};

    render(eyesSize, m_parts[Eyes].texture, [&](sf::RenderTarget& rt) {
        for (sf::Vector2f c : {eyeL, eyeR}) drawEllipse(rt, c, {31, 36}, coat.eyes, 5.5f);
    });
    setPart(Eyes, eyesAttach, eyesPivot);

    render(eyesSize, m_parts[Pupils].texture, [&](sf::RenderTarget& rt) {
        for (sf::Vector2f c : {eyeL, eyeR}) {
            drawEllipse(rt, c + sf::Vector2f(0, 4), {19, 24}, PUPIL, 0.0f);
            drawEllipse(rt, c + sf::Vector2f(-7, -6), {7.5f, 7.5f}, sf::Color::White, 0.0f);
            drawEllipse(rt, c + sf::Vector2f(8, 10), {3.5f, 3.5f}, sf::Color::White, 0.0f);
        }
    });
    setPart(Pupils, eyesPivot, eyesPivot);
    m_pupilCentre = {eyeL + sf::Vector2f(0, 4), eyeR + sf::Vector2f(0, 4)};

    render(eyesSize, m_parts[EyesHalf].texture, [&](sf::RenderTarget& rt) {
        for (sf::Vector2f c : {eyeL, eyeR}) {
            drawEllipse(rt, c + sf::Vector2f(0, 6), {31, 28}, coat.eyes, 5.5f);
            drawEllipse(rt, c + sf::Vector2f(0, 12), {18, 18}, PUPIL, 0.0f);
            drawEllipse(rt, c + sf::Vector2f(-6, 8), {5, 5}, sf::Color::White, 0.0f);
        }
        eraseRect(rt, {0, 0}, {220, 50});                                    // Upper lids
        for (sf::Vector2f e : {eyeL, eyeR}) {
            drawStroke(rt, {e + sf::Vector2f(-33, 3), e + sf::Vector2f(33, 3)}, 6.0f, coat.line);
        }
    });
    setPart(EyesHalf, eyesAttach, eyesPivot);

    render(eyesSize, m_parts[EyesClosed].texture, [&](sf::RenderTarget& rt) {
        for (sf::Vector2f e : {eyeL, eyeR}) {
            drawStroke(rt, arc(e + sf::Vector2f(0, -2), {24, 16}, 0.15f, PI - 0.15f), 6.5f, coat.eyeLine);
        }
    });
    setPart(EyesClosed, eyesAttach, eyesPivot);

    // Squinting (into the wind): each eye squeezed to a thin slit, the upper
    // lid pressed down heavy and curved, the lower lid pushed up by the
    // cheek, and little crinkles fanning out from the outer corners
    render(eyesSize, m_squintTexture, [&](sf::RenderTarget& rt) {
        for (int e = 0; e < 2; ++e) {
            const sf::Vector2f c = (e == 0) ? eyeL : eyeR;
            const float out = (e == 0) ? -1.0f : 1.0f;   // Toward the outer corner
            const std::vector<sf::Vector2f> upper = arc(c + sf::Vector2f(0, 7), {26, 7}, PI, 2.0f * PI, 14);
            const std::vector<sf::Vector2f> lower = arc(c + sf::Vector2f(0, 7), {26, 2.5f}, 0.0f, PI, 12);
            std::vector<sf::Vector2f> slit = upper;
            slit.insert(slit.end(), lower.begin(), lower.end());
            drawConvex(rt, slit, PUPIL);
            drawStroke(rt, upper, 7.0f, coat.eyeLine);
            drawStroke(rt, lower, 3.5f, coat.eyeLine);
            const sf::Vector2f corner = c + sf::Vector2f(out * 27.0f, 7.0f);
            drawStroke(rt, {corner + sf::Vector2f(out * 5.0f, -3.0f), corner + sf::Vector2f(out * 12.0f, -7.0f)}, 3.0f, coat.eyeLine);
            drawStroke(rt, {corner + sf::Vector2f(out * 5.0f, 2.0f), corner + sf::Vector2f(out * 12.0f, 4.5f)}, 3.0f, coat.eyeLine);
        }
    });

    // The "umbrella" of the built-in cat is a plant rooted in the ground at
    // the cat's left: a stem grows up past its head into one big leaf that
    // arches over it. It bends and flutters, so it's drawn fresh every frame
    // (CatRig::drawBuiltInLeaf) from the shape worked out in update().
    // Behind the cat, so whiskers and ears cross in front of it.
    setPart(Umbrella, {-150, 0}, {0, 0});   // Rooted on the ground, 150 px left of the cat's feet
    m_parts[Umbrella].parent = -1;
    m_parts[Umbrella].z = -1;
    edgeColor = savedEdge;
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

bool CatRig::pet(bool withVoice) {
    auto uniform = [this](float lo, float hi) { return std::uniform_real_distribution<float>(lo, hi)(m_rng); };

    // Grumpy: pets are put up with, barely (a small flinch)
    if (m_grumpyTime > 0.0f) {
        m_squash.kick(-1.5f);
        m_earLeft.kick(-260.0f);
        m_earRight.kick(260.0f);
        return false;
    }

    // A streak: each click soon after the last makes it more pleased...
    m_petStreak = (m_time - m_lastPetAt < 1.6f) ? m_petStreak + 1 : 1;
    m_lastPetAt = m_time;
    m_pleased = std::min(1.0f, m_pleased + 0.17f);

    // ...until it's too much: one grumpy flick of the tail and a twitch of
    // the ears, flattened, eyes narrowed; it wants a moment
    if (m_petStreak >= 10) {
        m_grumpyTime = 2.2f;
        m_petStreak  = 0;
        m_pleased   *= 0.3f;
        m_happyWiggle = -1.0f;
        m_kneadTime   = std::min(m_kneadTime, 0.0f);
        if (m_rollTime >= 0.0f) m_rollTime = std::max(m_rollTime, 3.0f);   // Gets up
        const float spread[5] = {1.0f, 0.85f, 0.65f, 0.45f, 0.25f};
        for (int j = 0; j < 5; ++j) m_tail[TAIL_SEGMENTS - 1 - j].kick(260.0f * spread[j]);
        m_tail[TAIL_SEGMENTS - 7].kick(-120.0f);
        m_earLeft.kick(-650.0f);
        m_earRight.kick(650.0f);
        m_squash.kick(-1.0f);
        m_bliss = 0.0f;
        m_blissClosed = false;
        return false;
    }

    // Treats along the way: at the 3rd pet a happy wiggle or a good long
    // knead; at the 6th it flops over on its side, paws curled in the air
    if (m_petStreak == 3) {
        if (uniform(0.0f, 1.0f) < 0.6f) m_happyWiggle = 0.0f;
        else m_kneadTime = 4.5f;
    } else if (m_petStreak == 6 && m_rollTime < 0.0f) {
        m_rollTime = 0.0f;
        m_rollSide = (uniform(0.0f, 1.0f) < 0.5f) ? -1.0f : 1.0f;   // Either side
    }

    m_petTimer = 0.9f;
    // Eyes pop open to look at you, even mid-purr; they stay open a while
    // before drifting shut again
    m_bliss = 0.0f;
    m_blissClosed = false;
    m_blissTimer = std::uniform_real_distribution<float>(2.0f, 4.0f)(m_rng);
    m_slowBlinkPhase = -1.0f;
    m_squash.kick(-4.5f);     // Squish down, then spring back up past rest
    m_headBob.kick(90.0f);
    m_headTilt.kick(60.0f);
    m_earLeft.kick(-220.0f);  // Ears flatten happily
    m_earRight.kick(220.0f);
    m_whisker[0].kick(150.0f);   // Whiskers spread up
    m_whisker[1].kick(-150.0f);
    if (!withVoice) m_mouth.kick(20.0f);   // A little silent meow
    m_kneadTime = std::max(m_kneadTime, 2.6f);   // Happy kneading
    return true;
}

void CatRig::update(float dt, const Inputs& in) {
    m_time += dt;
    const float t = m_time;
    auto uniform = [this](float lo, float hi) { return std::uniform_real_distribution<float>(lo, hi)(m_rng); };

    m_sleepAmount = approach(m_sleepAmount, in.sleepy ? 1.0f : 0.0f, 0.6f, dt);
    const float sleep = m_sleepAmount;
    const float awake = 1.0f - sleep;
    // Deep asleep, it settles down: lower and rounder, chin sunk, tail wrapped
    // round its paws. Slowly in, quickly out when it wakes
    m_asleepFor = (in.sleepy && sleep > 0.9f) ? m_asleepFor + dt : 0.0f;
    const bool settle = m_asleepFor > 4.0f || (in.loaf && !in.held);   // Fast asleep, or loafing beside you while you focus
    m_curl = settle ? std::min(1.0f, m_curl + dt / 6.0f) : std::max(0.0f, m_curl - dt / 1.2f);   // Steady, so the tail sweeps round on cue
    const float sunk = 0.35f + 0.65f * sleep;   // Awake in a loaf, the chin stays up
    const float curled = smoothstep(m_curl);

    // Picked up: it dangles from where it's held, legs and tail hanging, and
    // swings behind the way it's carried. Set down, it drops onto its feet,
    // squashes, and gives itself a shake
    m_held = approach(m_held, in.held ? 1.0f : 0.0f, in.held ? 7.0f : 14.0f, dt);
    const float held = smoothstep(m_held);
    if (in.held && in.grabPoint) m_hangPivot = *in.grabPoint;
    const float swingTarget = in.held ? std::clamp(in.carryVelocity.x * 0.03f, -DANGLE_SWING, 0.65f * DANGLE_SWING)   /* (less toward the tail side: it would dip) */ : 0.0f;
    m_swing.update(swingTarget, 38.0f, in.held ? 2.0f : 9.0f, dt);   // Swings and overshoots; settles quickly once down
    m_swing.value = std::clamp(m_swing.value, -DANGLE_SWING * 1.3f, DANGLE_SWING * 0.85f);
    if (m_wasHeld && !in.held) { m_squash.kick(-2.2f); m_shakeTime = 0.0f; }
    m_wasHeld = in.held;
    float shake = 0.0f;   // Degrees, a quick head-and-shoulders shake after landing
    if (m_shakeTime >= 0.0f) {
        m_shakeTime += dt;
        const float s = (m_shakeTime - 0.3f) / 0.55f;
        if (s >= 1.0f)      m_shakeTime = -1.0f;
        else if (s > 0.0f)  shake = 11.0f * std::sin(2.0f * PI * 3.5f * s) * (1.0f - s);
    }
    m_energy = approach(m_energy, in.musicActive ? std::clamp(in.audioEnergy / 0.15f, 0.0f, 1.0f) : 0.0f, 3.0f, dt);
    const float energy = m_energy;

    m_petTimer = std::max(0.0f, m_petTimer - dt);

    // Purring: head tilts and ears relax for the whole purr, but the eyes
    // don't stay shut: they drift closed for a few seconds, open again to
    // gaze at you (often with a slow blink), and so on
    if (in.purring) {
        if (m_purringFor <= 0.0f) { m_blissClosed = false; m_blissTimer = std::max(m_blissTimer, uniform(0.4f, 1.5f)); }
        m_purringFor += dt;
        m_blissTimer -= dt;
        if (m_blissTimer <= 0.0f) {
            m_blissClosed = !m_blissClosed;
            m_blissTimer = m_blissClosed ? uniform(2.5f, 6.0f) : uniform(1.5f, 4.0f);
            if (!m_blissClosed && uniform(0.0f, 1.0f) < 0.4f) m_slowBlinkTimer = uniform(0.6f, 1.5f);
        }
        // Kneads while it purrs ("making biscuits"), in bouts of a few
        // seconds with short rests between, eyes open or shut
        m_kneadRest -= dt;
        if (m_purringFor > 0.6f && m_kneadTime <= 0.0f && m_kneadRest <= 0.0f && sleep < 0.5f) {
            m_kneadTime = uniform(3.0f, 7.0f);
            m_kneadRest = m_kneadTime + uniform(0.8f, 2.5f);
        }
    } else {
        if (m_purringFor > 0.0f) m_kneadTime = std::min(m_kneadTime, 0.4f);   // Settles its paws when you leave
        m_kneadRest = 0.0f;
        m_purringFor = 0.0f;
        m_blissClosed = false;
        m_blissTimer = std::max(0.0f, m_blissTimer - dt);   // A pet just before the purr still keeps them open
    }
    // Basking on a sunny day (nothing else going on): chin up into the warmth,
    // ears soft, and its eyes drift shut for a few seconds at a time
    const bool basking = in.basking && !in.purring && !in.cursorActive && !in.held && sleep < 0.5f;
    m_bask = approach(m_bask, basking ? 1.0f : 0.0f, basking ? 0.5f : 3.0f, dt);
    if (basking) {
        m_baskTimer -= dt;
        if (m_baskTimer <= 0.0f) {
            m_baskClosed = !m_baskClosed;
            m_baskTimer  = m_baskClosed ? uniform(5.0f, 10.0f) : uniform(1.2f, 2.5f);   // Mostly dozing, with a peek now and then
        }
    } else {
        m_baskClosed = false;
    }
    const bool shut = (in.purring && m_blissClosed) || (m_baskClosed && m_bask > 0.6f);
    m_content = approach(m_content, in.purring ? 1.0f : 0.6f * m_bask, in.purring ? 2.2f : 4.0f, dt);
    m_bliss = approach(m_bliss, (shut && sleep < 0.65f) ? 1.0f : 0.0f, shut ? 1.6f : 3.0f, dt);

    // A thunderclap: it puffs right up (bigger, fluffed tail, ears flat, eyes
    // wide), then slowly calms down
    float puff = 0.0f;
    if (m_puffTime >= 0.0f) {
        m_puffTime += dt;
        puff = smoothstep(m_puffTime / 0.12f) * (1.0f - smoothstep((m_puffTime - 1.6f) / 1.4f));
        if (m_puffTime > 3.0f) m_puffTime = -1.0f;
    }
    m_puff = puff;

    // Zoomies: a crouch, then a mad dash one way, a skid, a dash back the other
    // way, and home again: hopping as it runs, leaning into it, puffed up
    float zoomLean = 0.0f;
    m_dash = {0.0f, 0.0f};
    if (m_zoomTime >= 0.0f) {
        m_zoomTime += dt;
        static const float KEY_T[] = {0.0f, 0.45f, 0.8f, 1.1f, 1.65f, 1.95f, 2.4f};
        static const float KEY_X[] = {0.0f, 0.0f, -110.0f, -110.0f, 100.0f, 100.0f, 0.0f};
        constexpr int KEYS = 7;
        auto dashAt = [&](float t) {
            if (t >= KEY_T[KEYS - 1]) return 0.0f;
            int k = 0;
            while (k + 2 < KEYS && t >= KEY_T[k + 1]) ++k;
            const float u = smoothstep((t - KEY_T[k]) / (KEY_T[k + 1] - KEY_T[k]));
            return KEY_X[k] + (KEY_X[k + 1] - KEY_X[k]) * u;
        };
        const float z = m_zoomTime;
        const float x = dashAt(z), speed = (dashAt(z + 0.02f) - x) / 0.02f;   // Art px/s
        const float running = std::min(1.0f, std::abs(speed) / 250.0f);
        m_dash = {x, -running * 12.0f * std::abs(std::sin(z * 2.0f * PI * 4.5f))};   // Hops as it runs
        zoomLean = std::clamp(speed / 500.0f, -1.0f, 1.0f) * 9.0f;                    // ...leaning into it
        m_dilate = 1.0f;
        if (z >= 2.9f || m_held > 0.05f) m_zoomTime = -1.0f;
    }

    // Playing: a fast, zig-zagging cursor is prey. Its pupils go big, it
    // crouches low and watches, its haunches wiggle (faster and faster), the
    // tail tip twitches, and then: a little pounce, a hop with both front
    // paws up, and a squishy landing. Then it gets ready to go again
    constexpr float POUNCE_GATHER = 0.14f, POUNCE_LAND = 0.38f, POUNCE_SECONDS = 0.62f;
    const bool prey = in.jitter > 0.35f && sleep < 0.3f && !in.purring && m_batSide < 0 && m_rollTime < 0.0f;
    m_hunt = approach(m_hunt, prey ? 1.0f : 0.0f, prey ? 4.0f : 1.2f, dt);
    m_pounceRest -= dt;
    float crouch = smoothstep(m_hunt), wiggle = 0.0f, hop = 0.0f, pawUp = 0.0f, pawIn = 0.0f;
    if (m_pounceTime >= 0.0f) {
        const float before = m_pounceTime;
        m_pounceTime += dt;
        const float p = m_pounceTime;
        if (p < POUNCE_GATHER) {                       // Gathers itself, lower still
            crouch = 1.0f + 0.6f * smoothstep(p / POUNCE_GATHER);
        } else if (p < POUNCE_LAND) {                  // Up it goes, paws first, stretching out
            const float u = (p - POUNCE_GATHER) / (POUNCE_LAND - POUNCE_GATHER);
            hop    = 26.0f * std::sin(PI * u);
            pawUp  = 22.0f * std::sin(PI * std::min(1.0f, u * 1.25f));
            pawIn  = 10.0f * std::sin(PI * u);
            crouch = 1.6f * (1.0f - smoothstep(u * 3.0f)) - 0.6f * std::sin(PI * u);
        } else {                                       // Lands with a squish, settles
            if (before < POUNCE_LAND) {
                m_squash.kick(-3.0f);
                m_pawLift[0].kick(-60.0f);
                m_pawLift[1].kick(-60.0f);
            }
            crouch = std::max(crouch, 1.0f - smoothstep((p - POUNCE_LAND) / (POUNCE_SECONDS - POUNCE_LAND)) * (1.0f - crouch));
        }
        if (p >= POUNCE_SECONDS) {
            m_pounceTime = -1.0f;
            m_pounceRest = uniform(2.0f, 4.5f);
            m_stalkTime  = 0.0f;
            m_stalkNeed  = uniform(0.8f, 1.8f);
        }
    } else if (m_hunt > 0.7f) {
        m_stalkTime += dt;
        const float build = smoothstep(m_stalkTime / 0.6f);   // The wiggle builds up
        wiggle = build * 2.8f * std::sin(2.0f * PI * (3.2f + 1.5f * build) * m_stalkTime);
        if (m_stalkTime > m_stalkNeed && m_pounceRest <= 0.0f) m_pounceTime = 0.0f;
    } else {
        m_stalkTime = std::max(0.0f, m_stalkTime - 2.0f * dt);
    }
    const bool pouncing = m_pounceTime >= 0.0f;
    m_dilate = approach(m_dilate, pouncing ? 1.0f : std::max(m_hunt, 0.9f * puff), (pouncing || prey || puff > 0.1f) ? 6.0f : 0.6f, dt);   // Stays big a while after

    // Pet streaks: pleasure fades a few seconds after the last pet (slower
    // while it's still being purred over); grumpiness wears off
    if (m_time - m_lastPetAt > 3.0f) m_pleased = std::max(0.0f, m_pleased - (in.purring ? 0.04f : 0.12f) * dt);
    m_grumpyTime = std::max(0.0f, m_grumpyTime - dt);
    const float grumpy = smoothstep(std::min(1.0f, m_grumpyTime / 0.4f));   // Eases out at the end

    // The weather: while a strong gust blows through the leaf it squints,
    // ducks a little and leans its head away, ears pressed back; the moment
    // one picks up, it flinches. (A heavy drip's plop flattens the ears: dripStartle)
    const bool windy = m_builtIn && in.raining && m_leafGrow.value > 0.6f && sleep < 0.5f;
    m_windSquint = approach(m_windSquint, windy ? smoothstep((std::abs(m_gust) - 0.55f) / 0.3f) : 0.0f, 3.0f, dt);
    if (windy && std::abs(m_gust) > 0.65f && std::abs(m_prevGust) <= 0.65f) {
        m_squash.kick(-1.2f);
        m_headBob.kick(70.0f);
        m_blinkTimer = 0.0f;
        m_earLeft.kick(-300.0f);
        m_earRight.kick(300.0f);
        m_whisker[0].kick(-200.0f);
        m_whisker[1].kick(200.0f);
    }
    m_prevGust = m_gust;
    const float windAway = ((m_gust >= 0.0f) ? -1.0f : 1.0f) * m_windSquint;   // Head leans away from the wind
    m_dripTime = std::max(0.0f, m_dripTime - dt);
    const float dripFlat = smoothstep(std::min(1.0f, m_dripTime / 0.5f));
    // Loud music: the ears go back and stay back while it lasts
    m_loud = approach(m_loud, (in.loud && sleep < 0.5f) ? 1.0f : 0.0f, 1.2f, dt);

    // A happy wiggle: a quick wriggle side to side, eyes squeezed shut
    float happySway = 0.0f;
    if (m_happyWiggle >= 0.0f) {
        m_happyWiggle += dt;
        constexpr float WIGGLE_SECONDS = 1.1f;
        const float env = std::sin(PI * std::min(1.0f, m_happyWiggle / WIGGLE_SECONDS));
        happySway = 4.5f * env * std::sin(2.0f * PI * 3.6f * m_happyWiggle);
        if (m_happyWiggle >= WIGGLE_SECONDS) m_happyWiggle = -1.0f;
    }

    // Flopping on its side: it tips over, sinks down and lies there a while,
    // squirming a little, paws curled up kneading the air, then gets back up
    float roll = 0.0f;
    if (m_rollTime >= 0.0f) {
        m_rollTime += dt;
        constexpr float ROLL_SECONDS = 3.8f;
        roll = smoothstep(m_rollTime / 0.55f) * (1.0f - smoothstep((m_rollTime - (ROLL_SECONDS - 0.7f)) / 0.7f));
        if (m_rollTime >= ROLL_SECONDS) m_rollTime = -1.0f;
    }
    const float rollAngle = m_rollSide * 24.0f * roll + roll * 2.0f * std::sin(m_time * 4.0f);   // Degrees, onto its side
    const float rollShift = -m_rollSide * ((m_rollSide > 0.0f) ? 46.0f : 38.0f) * roll;   // Art px it slides the other way, to stay in view (the tail needs more room)

    // Grooming: now and then, when it's calm and nothing's going on, it
    // raises a paw to its mouth and licks it a few times, then wipes it over
    // its cheek and behind its ear, twice, eyes shut, and sets it down.
    // Anything exciting (a pet, the mouse on it, prey) cuts it short
    constexpr float GROOM_LICK = 0.55f, GROOM_WIPE = 1.9f, GROOM_DOWN = 3.7f, GROOM_SECONDS = 4.25f;
    m_groomTimer -= dt;
    const bool calm = sleep < 0.3f && !in.purring && m_attention < 0.3f && m_batSide < 0 && m_rollTime < 0.0f
                   && m_hunt < 0.05f && m_pounceTime < 0.0f && m_happyWiggle < 0.0f && m_grumpyTime <= 0.0f
                   && m_curl < 0.05f && m_reachTime < 0.0f && m_puffTime < 0.0f && m_zoomTime < 0.0f;   // (Not tucked up in a loaf, reaching or spooked)
    if (m_groomTimer <= 0.0f) {
        if (calm && m_groomTime < 0.0f && m_kneadTime <= 0.0f) {
            m_groomTime  = 0.0f;
            m_groomSide  = (uniform(0.0f, 1.0f) < 0.5f) ? 0 : 1;
            m_groomTimer = uniform(15.0f, 35.0f);
        } else {
            m_groomTimer = uniform(3.0f, 8.0f);   // Busy: tries again soon
        }
    }
    // ...and while the music is very loud, every so often a paw goes up over an ear for a few seconds
    if (m_loud > 0.6f) {
        m_coverTimer -= dt;
        if (m_coverTimer <= 0.0f) {
            if (m_groomTime < 0.0f && m_batSide < 0 && m_reachTime < 0.0f && m_rollTime < 0.0f && m_held < 0.05f && !in.purring) {
                m_groomTime  = 0.0f;
                m_groomSide  = (uniform(0.0f, 1.0f) < 0.5f) ? 0 : 1;
                m_groomCover = true;
                m_coverTimer = uniform(10.0f, 18.0f);
            } else {
                m_coverTimer = 1.0f;
            }
        }
    } else {
        m_coverTimer = std::min(std::max(m_coverTimer, 2.0f), 4.0f);   // Soon after it gets loud
    }
    float groomLick = 0.0f, groomWipe = 0.0f, groomTongue = 0.0f, chew = 0.0f;
    if (m_groomTime >= 0.0f) {
        if ((in.purring || m_petTimer > 0.0f || m_hunt > 0.05f || m_batSide >= 0 || m_rollTime >= 0.0f || m_puffTime >= 0.0f) && m_groomTime < GROOM_DOWN)
            m_groomTime = GROOM_DOWN;                     // Interrupted: paw back down
        m_groomTime += dt;
        const float g = m_groomTime;
        const float up = smoothstep(g / 0.4f) * (1.0f - smoothstep((g - GROOM_DOWN) / 0.4f));
        groomLick = up * (1.0f - smoothstep((g - GROOM_WIPE) / 0.25f));
        groomWipe = up * smoothstep((g - GROOM_WIPE) / 0.25f);
        if (m_groomCover) {   // Paw held over the ear, eyes squeezed shut
            groomLick = up;
            groomWipe = 0.0f;
            if (g >= 3.0f && g < GROOM_DOWN) m_groomTime = GROOM_DOWN;
        } else         if (m_groomEat) {
            // Eating a treat off its paw: it's gone as the paw reaches the mouth,
            // then a few chews (the mouth working, the head bobbing), then a lick of the lips
            if (m_hasTreat && g > 0.45f) { m_hasTreat = false; m_justAte = true; }
            if (g > GROOM_LICK && g < GROOM_WIPE) {
                const float c = std::sin(2.0f * PI * (g - GROOM_LICK) / 0.34f);
                chew = std::max(0.0f, c);
                groomLick *= 0.6f;      // (Head not dipped as far as for a lick)
            }
            if (g >= GROOM_WIPE && g < GROOM_DOWN) { m_groomTime = GROOM_DOWN; m_lickTime = 0.0f; }
            groomWipe = 0.0f;
        } else if (g > GROOM_LICK && g < GROOM_WIPE)       // Three licks
            groomTongue = std::max(0.0f, std::sin(2.0f * PI * (g - GROOM_LICK) / 0.45f));
        if (g >= GROOM_SECONDS) { m_groomTime = -1.0f; m_groomEat = false; m_groomCover = false; m_hasTreat = false; }
        m_kneadTime = std::min(m_kneadTime, 0.0f);
    }
    // Reaching up toward something (the clock, when time's up): up, a few taps, back down
    constexpr float REACH_SECONDS = 1.9f;
    if (m_reachTime >= 0.0f) {
        m_reachTime += dt;
        if (m_reachTime >= REACH_SECONDS || m_held > 0.05f) m_reachTime = -1.0f;
    }
    const float groomSide = (m_groomSide == 0) ? -1.0f : 1.0f;

    // Yawns: now and then while dozing off, and on waking (with the stretch).
    // Open wide, hold, close; eyes shut, head lifts, ears go back a little
    m_yawnTimer -= dt;
    if (m_yawnTimer <= 0.0f) {
        m_yawnTimer = uniform(7.0f, 14.0f);
        if (sleep > 0.2f && sleep < 0.85f && m_yawnTime < 0.0f) m_yawnTime = 0.0f;
        else if (in.lateNight && sleep < 0.2f && m_yawnTime < 0.0f && uniform(0.0f, 1.0f) < 0.12f) m_yawnTime = 0.0f;   // Late: yawns now and then even awake
    }
    float yawn = 0.0f;
    if (m_yawnTime >= 0.0f) {
        m_yawnTime += dt;
        const float y = m_yawnTime;
        if (y < 0.9f)      yawn = smoothstep(y / 0.9f);
        else if (y < 1.7f) yawn = 1.0f;
        else if (y < 2.4f) yawn = 1.0f - smoothstep((y - 1.7f) / 0.7f);
        else               m_yawnTime = -1.0f;
    }

    // Beats: a little hop through the whole cat (springs turn kicks into bounces)
    if (in.beat) {
        m_squash.kick(-1.4f);
        m_headBob.kick(12.0f);           // Just a touch of punch; the bob itself keeps time below
        m_earLeft.kick(-70.0f);
        m_earRight.kick(70.0f);
        m_whisker[0].kick(40.0f);        // Whiskers bounce up
        m_whisker[1].kick(-40.0f);       // (The tail keeps time with the groove below, not with kicks)
    }

    for (auto& pose : m_pose) pose = Pose{};

    // Body: breathing shaped like a real breath (in, a longer out, a short
    // pause) at a pace that drifts; slower and deeper asleep, and every so
    // often one deep sigh
    const float breathPeriod = (3.4f + 1.8f * sleep) * (1.0f + 0.08f * std::sin(t * 0.13f));
    m_breathPhase += dt / breathPeriod;
    if (m_breathPhase >= 1.0f) {
        m_breathPhase -= 1.0f;
        m_sighTimer -= breathPeriod;
        m_sighBreath = m_sighTimer <= 0.0f;
        if (m_sighBreath) m_sighTimer = uniform(20.0f, 40.0f);
    }
    auto smooth = [](float x) { x = std::clamp(x, 0.0f, 1.0f); return x * x * (3.0f - 2.0f * x); };
    const float p = m_breathPhase;
    const float lungs = (p < 0.38f) ? smooth(p / 0.38f)                        // Breathe in
                      : (p < 0.85f) ? 1.0f - smooth((p - 0.38f) / 0.47f)        // Breathe out, slower
                                    : 0.0f;                                     // Pause
    const float breath = (2.0f * lungs - 1.0f) * (m_sighBreath ? 2.0f : 1.0f);

    // Waking up from a nap: one big stretch, up tall and back down
    if (sleep > 0.8f) m_wasAsleep = true;
    if (m_wasAsleep && sleep < 0.4f) { m_wasAsleep = false; m_stretchTime = 0.0f; m_yawnTime = 0.0f; }
    float stretch = 0.0f;
    if (m_stretchTime >= 0.0f) {
        m_stretchTime += dt;
        constexpr float STRETCH_SECONDS = 2.2f;
        if (m_stretchTime >= STRETCH_SECONDS) m_stretchTime = -1.0f;
        else stretch = std::pow(std::sin(PI * m_stretchTime / STRETCH_SECONDS), 2.0f);
    }

    m_squash.update(0.0f, 170.0f, 7.5f, dt);
    const float squash = std::clamp(m_squash.value, -0.25f, 0.25f);
    m_pose[Body].scale = {1.0f - 0.006f * breath - 0.7f * squash - 0.035f * stretch,
                          1.0f + (0.016f + 0.014f * sleep) * breath + squash + 0.07f * stretch};
    m_pose[Body].scale.x *= 1.0f + 0.04f * crouch;   // Crouching low (or, mid-pounce, stretched tall)
    m_pose[Body].scale.y *= (1.0f - 0.08f * crouch) * (1.0f - 0.06f * roll);
    m_pose[Body].scale.x *= 1.0f + 0.16f * curled;    // Curled up: a low, round, chubby loaf
    m_pose[Body].scale.y *= 1.0f - 0.13f * curled;
    m_pose[Body].scale.x *= (1.0f - 0.04f * held) * (1.0f + 0.09f * puff);   // Dangling: stretched long. Puffed up: bigger all over
    m_pose[Body].scale.y *= 1.0f + 0.06f * puff;
    m_pose[Body].scale.y *= 1.0f + 0.07f * held;
    m_pose[Body].offset   = {1.2f * wiggle + rollShift, -hop + 10.0f * roll - DANGLE_LIFT * held};   // Rolling over, it sinks and shifts to stay in view

    // What holds its attention: a moving cursor first; with the cursor idle,
    // whatever it's been given to watch (a floating music note); otherwise
    // the cursor's last spot, while interest in it fades
    const bool cursorNow = in.cursorActive && in.lookAt;
    const bool watching  = !cursorNow && in.watchPoint && sleep < 0.5f;
    const std::optional<sf::Vector2f> focus = watching ? in.watchPoint : in.lookAt;

    // Where that is relative to the head, -1..1 each way
    sf::Vector2f cursorDir;
    if (focus && m_parts[Head].loaded) {
        const sf::Vector2f headCenter = worldTransform(Head).transformPoint(m_parts[Head].pivot);
        cursorDir = {std::clamp((focus->x - headCenter.x) / 260.0f, -1.0f, 1.0f),
                     std::clamp((focus->y - headCenter.y + 120.0f) / 260.0f, -1.0f, 1.0f)};
    }

    // Attention: a moving cursor catches its eye at once, a note a moment
    // later; interest fades a few seconds after, and the cat goes back to
    // looking around
    m_attention = approach(m_attention, (cursorNow || watching) ? 1.0f : 0.0f,
                           cursorNow ? 6.0f : watching ? 3.0f : 0.35f, dt);

    // Looking around: glance somewhere, hold it a while, glance again. Now and
    // then a curious head tilt (not under the umbrella, where the ears would poke it)
    m_glanceTimer -= dt;
    if (m_glanceTimer <= 0.0f) {
        m_glanceTimer = uniform(1.5f, 5.0f);
        const float pick = uniform(0.0f, 1.0f);
        const sf::Vector2f previous = m_glance;
        m_glance = (pick < 0.3f) ? sf::Vector2f{uniform(-0.15f, 0.15f), uniform(-0.1f, 0.1f)}   // Back to front
                                 : sf::Vector2f{uniform(-1.0f, 1.0f), uniform(-0.6f, 0.5f)};

        // A big change of gaze often comes with a blink, as in real animals
        const sf::Vector2f shift = m_glance - previous;
        if (std::hypot(shift.x, shift.y) > 0.8f && m_attention < 0.5f && uniform(0.0f, 1.0f) < 0.55f)
            m_blinkTimer = 0.0f;
        m_curiousTilt = (!in.raining && uniform(0.0f, 1.0f) < 0.2f)
                            ? ((uniform(0.0f, 1.0f) < 0.5f) ? -1.0f : 1.0f) * uniform(9.0f, 13.0f)
                            : uniform(-2.5f, 2.5f);
    }
    const sf::Vector2f look = m_glance + (cursorDir - m_glance) * m_attention;
    const float curious = m_curiousTilt * (1.0f - m_attention);

    // Music: it keeps time. Detected beats come unevenly (some missed, some
    // extra), so instead of jolting on each one it picks up the tempo from
    // them and runs its own steady pulse, nudged into line by every beat.
    // The head dips on the beat and eases back up (every other beat when the
    // song is fast, like a relaxed listener), and sways side to side over two
    // beats. It grooves in as it locks on, and fades out when the beat stops
    m_sinceBeat += dt;
    m_beatPhase += dt / m_beatPeriod;
    while (m_beatPhase >= 1.0f) { m_beatPhase -= 1.0f; ++m_beatCount; }
    if (in.beat) {
        float interval = m_sinceBeat;
        m_sinceBeat = 0.0f;
        while (interval > m_beatPeriod * 1.5f && interval > 0.7f) interval *= 0.5f;   // Missed beats in between
        if (interval >= 0.3f && interval <= 1.1f) {
            m_beatIntervals[m_beatIntervalCount % m_beatIntervals.size()] = interval;
            ++m_beatIntervalCount;
            const int n = std::min<int>(m_beatIntervalCount, static_cast<int>(m_beatIntervals.size()));
            std::array<float, 8> sorted = m_beatIntervals;
            std::sort(sorted.begin(), sorted.begin() + n);
            const float tempo = sorted[n / 2];                       // Median: ignores the odd stray beat
            m_beatPeriod += (tempo - m_beatPeriod) * 0.3f;
        }
        // Pull the pulse toward the beat it just heard, softly
        const float error = (m_beatPhase > 0.5f) ? m_beatPhase - 1.0f : m_beatPhase;   // -0.5..0.5 beats
        m_beatPhase -= error * 0.35f;
        if (m_beatPhase < 0.0f) { m_beatPhase += 1.0f; --m_beatCount; }
        m_beatLock = std::min(1.0f, m_beatLock + 0.2f);
    }
    if (m_sinceBeat > 2.5f * m_beatPeriod) m_beatLock = std::max(0.0f, m_beatLock - 0.6f * dt);
    m_groove = approach(m_groove, (in.musicActive && sleep < 0.5f) ? m_beatLock : 0.0f, 1.5f, dt);

    const bool halfTime  = m_beatPeriod < 0.42f;
    const float bobPhase = halfTime ? ((m_beatCount & 1) + m_beatPhase) * 0.5f : m_beatPhase;
    const float dip      = std::pow(0.5f + 0.5f * std::cos(2.0f * PI * bobPhase), 2.5f);   // 1 on the beat
    const float grooveBob  = m_groove * (3.0f + 6.0f * energy) * dip;                                   // Art px, down
    const float groovePhase = PI * ((m_beatCount & 1) + m_beatPhase);   // Once round every two beats
    const float grooveSway  = m_groove * (2.0f + 4.0f * energy) * std::cos(groovePhase);   // Degrees
    const float groove = grooveSway;

    // Dozing off: the head sinks, and now and then nods down and catches itself
    m_nodTimer -= dt;
    if (m_nodTimer <= 0.0f) {
        m_nodTimer = uniform(4.0f, 9.0f);
        if (sleep > 0.15f && sleep < 0.9f) m_headBob.kick(110.0f);
    }

    // Head: turns toward where it looks (tilt plus a little lean), dips to look
    // down and lifts to look up, rides the breath. Slightly springy, so turns
    // ease in and settle like a real head instead of sliding
    const float tiltTarget = awake * (6.0f * look.x + curious)
                           + sleep * 8.0f + 5.0f * curled * sunk
                           + (m_petTimer > 0.0f ? 6.0f : 0.0f)
                           + 4.0f * m_content;   // Leans into it, purring
    m_headTilt.update(tiltTarget, 55.0f, 10.0f, dt);
    m_headSide.update(awake * 7.0f * look.x, 40.0f, 9.0f, dt);
    m_headBob.update(12.0f * sleep + 24.0f * curled * sunk + 6.0f * crouch + 4.0f * m_windSquint + groomLick * (5.0f + 3.0f * groomTongue) + 3.0f * chew + awake * 6.0f * look.y + 1.2f * breath - 10.0f * stretch - 8.0f * yawn
                     - 4.0f * std::clamp(in.voice, 0.0f, 1.0f)    // Chin lifts as it meows
                     - 5.0f * m_bask,                             // ...and basking, into the sun
                     160.0f, 10.0f, dt);
    // The groove goes on top, in time (not through the springs, which would lag it)
    m_pose[Head].rotation = m_headTilt.value + grooveSway + m_rollSide * 8.0f * roll   // Lying on its side, the cheek goes further down
                          + groomSide * (5.0f * groomLick + 13.0f * groomWipe)          // Grooming: leans into the paw
                          + 5.0f * windAway                                           // Turning from a gust
                          + shake;                                                    // Shaking itself off after being set down
    m_pose[Head].offset   = {m_headSide.value + 0.6f * grooveSway,
                             std::clamp(m_headBob.value + grooveBob, -12.0f, 22.0f + 26.0f * curled)};

    // Batting at a note: the swiping paw follows the swipe's curve, the body
    // leans into it and the other paw takes the weight
    float batOut = 0.0f;
    if (m_batSide >= 0) {
        m_batTime += dt;
        if (m_batTime >= BAT_SECONDS) {
            if (m_eatScoop && m_hasTreat && m_held < 0.05f) {   // Got a treat: up to the mouth with it
                m_groomTime = 0.0f;
                m_groomSide = m_batSide;
                m_groomEat  = true;
                m_groomTimer = std::max(m_groomTimer, 10.0f);
            } else if (m_eatScoop) {
                m_hasTreat = false;
            }
            m_eatScoop = false;
            m_batSide = -1;
            m_batPaw  = {0.0f, 0.0f};
        } else {
            float drawnIn = 0.0f;
            batOut = batCurve(m_batTime, drawnIn);
            const float side = (m_batSide == 0) ? -1.0f : 1.0f;
            m_batPaw = m_batReach * batOut + sf::Vector2f{-side * 22.0f * drawnIn, 0.0f};        }
    }
    const float batSide = (m_batSide == 0) ? -1.0f : 1.0f;

    // Body lean, around the feet: now and then it shifts its weight and settles
    // with a little wiggle; it turns a touch after the head toward where it
    // looks, and rocks along with the head's beat sway
    m_shiftTimer -= dt;
    if (m_shiftTimer <= 0.0f) {
        m_shiftTimer = uniform(5.0f, 13.0f);
        if (sleep < 0.5f) {
            m_shiftLean = uniform(-2.0f, 1.2f);   // Leaning right swings the tail toward the window edge
            m_squash.kick(-0.6f);
            m_pawFidgetTimer = std::min(m_pawFidgetTimer, 0.3f);   // ...and resettles a paw
        }
    }
    const float leanTarget = awake * (m_shiftLean + 1.5f * look.x) + 0.35f * groove + batSide * 2.5f * batOut;
    m_bodyLean.update(std::clamp(leanTarget, -3.5f, 1.8f), 14.0f, 5.0f, dt);
    m_pose[Body].rotation = m_bodyLean.value + wiggle + happySway + rollAngle   // (haunch wiggle, happy wiggle, flopped over)
                          + zoomLean                                          // (running about)
                          + 0.3f * shake;                                     // (shaking itself off)

    // Front paws stand on the ground on their own, so they stay put while the
    // body breathes, and move a little:
    //  - kneading ("making biscuits"): pressing left, right, left... after a
    //    pet, in bouts while it purrs, and now and then when it's content
    //  - tapping along to music, alternating paws on the beat
    //  - now and then lifting one to set it down a little differently, often
    //    just after shifting its weight
    //  - spreading out in the wake-up stretch, tucking in close asleep
    //  - the paw on the side it leans toward takes a little more weight
    m_kneadTimer -= dt;
    if (m_kneadTimer <= 0.0f) {
        m_kneadTimer = uniform(40.0f, 90.0f);
        if (sleep < 0.3f && !in.musicActive && m_attention < 0.5f) m_kneadTime = uniform(1.8f, 3.0f);
    }
    float knead = 0.0f;
    if (m_kneadTime > 0.0f) {
        m_kneadTime -= dt;
        m_kneadPhase += dt * (1.7f + 0.2f * std::sin(m_time * 0.9f));   // Presses per second, per paw; the rhythm drifts a little
        knead = std::clamp(m_kneadTime / 0.4f, 0.0f, 1.0f) * awake;   // Eases off at the end
    }
    if (in.beat && energy > 0.3f && awake > 0.5f) {
        m_pawHold[m_pawTapSide] = {0.11f, 4.0f + 3.0f * energy};   // Up for a moment, then down
        m_pawTapSide = 1 - m_pawTapSide;
    }
    m_pawFidgetTimer -= dt;
    if (m_pawFidgetTimer <= 0.0f) {
        m_pawFidgetTimer = uniform(7.0f, 16.0f);
        if (sleep < 0.5f && m_kneadTime <= 0.0f) {
            const int e = (uniform(0.0f, 1.0f) < 0.5f) ? 0 : 1;
            m_pawHold[e] = {0.2f, uniform(4.0f, 6.0f)};
            m_pawRest[e] = uniform(-2.5f, 2.5f);
        }
    }
    const float bodyWiden = m_pose[Body].scale.x - 1.0f;
    for (int e = 0; e < 2; ++e) {
        const float outward = (e == 0) ? -1.0f : 1.0f;
        const float press   = std::sin(2.0f * PI * m_kneadPhase + e * PI);   // Paws take turns
        m_pawHold[e].x -= dt;
        const float liftTarget = ((m_pawHold[e].x > 0.0f) ? m_pawHold[e].y : 0.0f)
                               + knead * (6.0f * std::max(press, 0.0f) - 2.0f * std::max(-press, 0.0f))
                               - 1.5f * stretch
                               - 0.25f * std::max(0.0f, outward * m_bodyLean.value)    // Weight on the leaning side
                               - ((m_batSide >= 0 && m_batSide != e) ? 2.5f * batOut : 0.0f);   // Holds it up while the other swipes
        m_pawLift[e].update(liftTarget, 320.0f, 16.0f, dt);
        const float slideTarget = awake * m_pawRest[e] - outward * 3.0f * sleep + outward * 5.0f * stretch;
        m_pawSlide[e].update(slideTarget, 120.0f, 14.0f, dt);

        const Part part = (e == 0) ? PawLeft : PawRight;
        const float lift = std::clamp(m_pawLift[e].value, -4.0f, 12.0f);
        Pose& pose = m_pose[part];
        pose.offset   = {m_pawSlide[e].value + outward * 31.0f * bodyWiden - outward * pawIn, -std::max(lift, 0.0f) - hop - pawUp};
        if (held > 0.001f) {   // Dangling: hanging below the lifted body, paddling the air a little
            const float paddle = std::sin(m_time * 2.4f + e * PI);
            pose.offset   += sf::Vector2f{held * (-outward * 4.0f + 3.0f * paddle), -held * (DANGLE_LIFT - DANGLE_PAWS - 4.0f * paddle)};
            pose.rotation += held * 7.0f * paddle;
        }
        pose.rotation = -outward * 1.5f * std::max(lift, 0.0f);    // Toes tip inward as it lifts
        if (roll > 0.001f) {   // On its side: the paws go over with the body, curled up, kneading the air
            const sf::Vector2f rest{outward * 31.0f, 2.0f};
            const float a = rollAngle * PI / 180.0f;
            const sf::Vector2f turned{rest.x * std::cos(a) - rest.y * std::sin(a), rest.x * std::sin(a) + rest.y * std::cos(a)};
            pose.offset   += turned - rest + sf::Vector2f{rollShift + outward * 7.0f * roll, 10.0f * roll}
                           - sf::Vector2f{0.0f, roll * (14.0f + 6.0f * std::max(0.0f, std::sin(m_time * 6.0f + e * PI)))};
            pose.rotation += rollAngle - outward * 18.0f * roll;
        }
        pose.scale = (lift < 0.0f) ? sf::Vector2f{1.0f - 0.03f * lift, 1.0f + 0.05f * lift} : sf::Vector2f{1.0f, 1.0f};   // Pressing down squishes it
        pose.scale.y *= 1.0f - 0.22f * curled;   // Curled up: tucked in under the chest
        pose.offset.y -= 4.0f * curled;          // ...drawn up off the ground, behind the tail
        if (e == m_groomSide) {
            // Grooming paw: up to just under the mouth to be licked, then wiping
            // from behind the ear down over the cheek; spots on the head, so the
            // paw stays with it as it tilts and bobs
            sf::Vector2f target{0.0f, 0.0f};
            if (m_groomTime >= 0.0f && m_groomTime < GROOM_DOWN) {
                const sf::Transform head = worldTransform(Head);
                const float s = groomSide;
                const sf::Vector2f lickSpot = head.transformPoint({145.0f + s * 18.0f, 208.0f});
                sf::Vector2f spot = lickSpot;
                if (m_groomCover) spot = head.transformPoint({145.0f + s * 92.0f, 104.0f});   // Over the ear's base
                if (m_groomTime >= GROOM_WIPE && !m_groomCover) {
                    const float w = std::fmod((m_groomTime - GROOM_WIPE) / ((GROOM_DOWN - GROOM_WIPE) / 2.0f), 1.0f);
                    const sf::Vector2f ear{145.0f + s * 98.0f, 82.0f}, cheek{145.0f + s * 48.0f, 172.0f};
                    sf::Vector2f p;
                    if (w < 0.38f) {                         // Back up behind the ear
                        const float u = smoothstep(w / 0.38f);
                        p = cheek + (ear - cheek) * u + sf::Vector2f{s * 22.0f * std::sin(PI * u), 0.0f};
                    } else {                                 // ...and down over the cheek, pressing in
                        const float u = smoothstep((w - 0.38f) / 0.62f);
                        p = ear + (cheek - ear) * u - sf::Vector2f{s * 14.0f * std::sin(PI * u), 0.0f};
                    }
                    spot = head.transformPoint(p);
                }
                target = spot - pawRestCentre(e);
            } else if (m_reachTime >= 0.0f && m_reachTime < 1.45f) {
                // Reaching: up that way, then tap-tap-tap at it
                const float r = m_reachTime;
                const float tap = (r > 0.4f) ? 0.5f - 0.5f * std::cos(2.0f * PI * 2.6f * (r - 0.4f)) : 0.0f;
                target = m_reachDir * (150.0f + 30.0f * tap);
            }
            m_groomX.update(target.x, 230.0f, 22.0f, dt);
            m_groomY.update(target.y, 230.0f, 22.0f, dt);
            const float raised = std::min(1.0f, std::hypot(m_groomX.value, m_groomY.value) / 60.0f);
            pose.offset   += sf::Vector2f{m_groomX.value, m_groomY.value};
            pose.rotation += -groomSide * 25.0f * raised;      // Pads turned in toward the face
        }
        if (m_batSide == e) {   // Swiping: up and out, the toes turned toward the note
            pose.offset   += m_batPaw;
            pose.rotation += outward * 22.0f * batOut;
            pose.scale     = {1.0f, 1.0f};
        }
    }

    // Tail: a wave rolls from base to tip, so it swishes in an S. What makes it
    // feel alive rather than mechanical:
    //  - the sway speed drifts, so the rhythm is never quite regular
    //  - the base moves lazily and little; each joint further out lags more and
    //    swings more, so the end trails behind and whips
    //  - joints further out are softer, bouncier springs (follow-through)
    //  - the tip has a life of its own: its hook slowly curls and uncurls, and
    //    now and then it gives a quick flick (more often to music)
    const float tailAmp = (1.0f - 0.8f * sleep) * (1.0f - 0.6f * curled) * (1.0f - 0.6f * held);
    m_tailPhase += dt * (1.35f + 0.35f * std::sin(t * 0.23f) + 0.15f * std::sin(t * 0.61f)) * (1.0f - 0.5f * sleep);
    const float ph = m_tailPhase;

    m_tipFlickTimer -= dt;
    if (m_tipFlickTimer <= 0.0f) {
        m_tipFlickTimer = in.musicActive ? uniform(1.2f, 3.0f) : uniform(2.5f, 7.0f);
        if (sleep < 0.5f) {
            float bent = 0.0f;   // How far it already leans toward the head (negative)
            for (const Spring& joint : m_tail) bent += joint.value;
            const float dir = (bent < -12.0f || uniform(0.0f, 1.0f) < 0.5f) ? 1.0f : -1.0f;   // Never further into the head
            const float soft = 1.0f - 0.6f * m_groove;   // Smaller while it swishes to the beat
            // Flick the end, spread over its last few joints so it curves rather than kinks...
            const float flick = dir * soft * uniform(75.0f, 105.0f);
            const float spread[4] = {1.0f, 0.8f, 0.55f, 0.3f};
            for (int j = 0; j < 4; ++j) m_tail[TAIL_SEGMENTS - 1 - j].kick(flick * spread[j]);
            m_tail[TAIL_SEGMENTS - 6].kick(-dir * soft * uniform(50.0f, 80.0f));   // ...with a small counter-bend
        }
    }
    // A new song: for its first few seconds the tip flicks on every beat, side to side
    if (m_songTime >= 0.0f) {
        m_songTime += dt;
        if (m_songTime > 8.0f) m_songTime = -1.0f;
        else if (in.beat && m_songTime > 0.3f && sleep < 0.5f && m_held < 0.5f) {
            m_songFlickDir = -m_songFlickDir;
            const float spread[3] = {1.0f, 0.7f, 0.4f};
            for (int j = 0; j < 3; ++j) m_tail[TAIL_SEGMENTS - 1 - j].kick(m_songFlickDir * 80.0f * spread[j]);
        }
    }
    const float curl = tailAmp * 2.2f * std::sin(t * 0.37f + 1.0f);          // Slow curl of the hook, per joint

    // Per-joint motion is scaled for the joint count, so more (shorter) pieces
    // give the same overall swing, just a smoother curve
    const float perJoint = 7.0f / (TAIL_SEGMENTS - 1);
    float carried = 0.0f;   // Bend of pieces a rig.ini tail doesn't have, passed on to the next
    float towardHead = 0.0f; // Target bend so far, base out (negative = toward the head)
    for (int i = 0; i < TAIL_SEGMENTS; ++i) {
        const float k      = static_cast<float>(i) / (TAIL_SEGMENTS - 1);   // 0 at the base .. 1 at the tip
        const float lag    = 4.6f * k + 3.4f * k * k;                       // Further out, later: more bends along it
        const float amp    = (i == 0) ? 5.0f : (2.8f + 5.0f * k * k) * perJoint;
        // To music it swishes in time: side to side over two beats with the
        // head's sway, as a wave from the base out, so the tip trails behind
        // in an S. The lazy idle sway quietens while it grooves
        const float swish  = ((i == 0) ? 3.5f : (1.4f + 2.4f * k) * perJoint) * (0.7f + 0.8f * energy);
        const float target = tailAmp * (1.0f - 0.55f * m_groove)
                               * (amp * std::sin(ph - lag) + amp * 0.35f * std::sin(ph * 1.83f - lag * 1.3f + 0.7f))
                           + curl * smoothstep((k - 0.4f) / 0.6f)       // Ramps in along the outer half
                           + m_groove * swish * std::cos(groovePhase - 1.7f * k)
                           + m_hunt * 7.0f * std::sin(t * 13.0f - 3.0f * k) * smoothstep((k - 0.55f) / 0.45f)   // Twitchy tip, hunting
                           + (m_builtIn ? smoothstep((m_curl - 0.7f * (1.0f - k)) / 0.3f) * TAIL_CURL[i] : 0.0f)    // Wrapped round its paws, tip first (the built-in tail)
                           + (m_builtIn ? held * TAIL_HANG[i] : 0.0f)   // Dangling, drooped (the built-in tail)
                           - held * 0.06f * m_swing.value;               // ...and hanging straighter than the body swings
        // Never folding back over the head: the bend toward it, added up from
        // the base, is held at a limit (it gently stops there instead)
        const float bent = std::max(target, -34.0f - 60.0f * m_held - towardHead);   // (Hanging, it may hook back further)
        towardHead += bent;
        m_tail[i].update(bent, 30.0f - 16.0f * k, (6.0f - 3.6f * k) * (1.0f + 1.5f * m_held), dt);   // (Hanging, it sways less)

        const Part part = TAIL_PARTS[i];
        if (!m_parts[part].loaded) { carried += m_tail[i].value; continue; }
        m_pose[part].rotation = m_tail[i].value + carried;
        carried = 0.0f;
    }
    if (m_builtIn) {
        m_pose[Tail].offset = {TAIL_CURL_OUT * m_curl, -TAIL_CURL_RAISE * m_curl};   // (Hidden behind the body)
        // Sweeping round toward you, it looks shorter (and so clears the ground)
        const float foreshorten = 1.0f - 0.3f * std::sin(PI * m_curl);
        for (Part part : TAIL_PARTS) m_pose[part].scale = {1.0f, foreshorten};
    }

    // Ears. "Outward" is negative rotation for the left ear, positive for the right.
    //  - Each ear listens on its own: swivels to a new angle, holds, swivels back
    //  - Twitches, often a quick flick-flick; a sleeping cat still twitches now and then
    //  - Watching the cursor: both perk up and turn toward it
    //  - They lag a little behind quick head turns, then catch up
    //  - Perk up to music, turn out a little in the rain, droop asleep
    Spring* ears[2] = {&m_earLeft, &m_earRight};
    const float outward[2] = {-1.0f, 1.0f};

    m_earTimer -= dt;
    if (m_earTimer <= 0.0f) {
        m_earTimer = uniform(3.0f, 9.0f);
        if (sleep < 0.5f || uniform(0.0f, 1.0f) < 0.3f) {
            const int e = (uniform(0.0f, 1.0f) < 0.5f) ? 0 : 1;
            const float strength = (sleep < 0.5f) ? 1.0f : 0.6f;
            ears[e]->kick(outward[e] * 420.0f * strength);
            if (uniform(0.0f, 1.0f) < 0.45f) m_earSecondFlick[e] = 0.13f;
        }
    }

    const float earBase = 12.0f * sleep + awake * ((in.raining ? 7.0f : 0.0f) - 4.0f * energy - 3.0f * m_attention - 4.0f * m_hunt) + 6.0f * yawn + 16.0f * grumpy + 9.0f * m_windSquint + 15.0f * dripFlat + 22.0f * m_loud
                        + 5.0f * m_content    // Relaxed, a little out to the sides
                        + 24.0f * m_puff;     // Puffed up: flat back
    const float headDrag = -0.05f * m_headTilt.velocity;   // Ears trail quick head turns
    for (int e = 0; e < 2; ++e) {
        m_earListenTimer[e] -= dt;
        if (m_earListenTimer[e] <= 0.0f) {
            m_earListenTimer[e] = uniform(1.5f, 7.0f);
            m_earListen[e] = (uniform(0.0f, 1.0f) < 0.35f) ? 0.0f : uniform(-6.0f, 9.0f);
        }
        if (m_earSecondFlick[e] >= 0.0f) {
            m_earSecondFlick[e] -= dt;
            if (m_earSecondFlick[e] < 0.0f) ears[e]->kick(outward[e] * 280.0f);
        }
        const float target = outward[e] * (earBase + awake * (1.0f - m_attention) * m_earListen[e])
                           + awake * 5.0f * look.x * m_attention
                           + std::clamp(headDrag, -6.0f, 6.0f);
        ears[e]->update(target, 260.0f, 9.0f, dt);
    }
    m_pose[EarLeft].rotation  = std::clamp(m_earLeft.value, -35.0f, 35.0f);
    m_pose[EarRight].rotation = std::clamp(m_earRight.value, -35.0f, 35.0f);

    // Whiskers ("up" = tips up; that's + rotation on the left, - on the right):
    //  - rest: ride the breath, perk up when curious or watching, droop sleepy
    //  - now and then a sniff: a quick burst of tiny twitches on both sides
    //  - a side twitches on its own once in a while
    //  - trail quick head turns a little; bounce on beats, spread when petted
    m_sniffTimer -= dt;
    if (m_sniffTimer <= 0.0f) {
        m_sniffTimer = uniform(4.0f, 11.0f);
        if (sleep < 0.3f) m_sniffTime = 0.0f;
    }
    float sniff = 0.0f;
    if (m_sniffTime >= 0.0f) {
        m_sniffTime += dt;
        constexpr float SNIFF_SECONDS = 0.6f;
        if (m_sniffTime >= SNIFF_SECONDS) {
            m_sniffTime = -1.0f;
            if (uniform(0.0f, 1.0f) < 0.35f) m_lickTime = 0.0f;   // Sometimes a quick lick after
        }
        else sniff = 7.0f * std::sin(m_sniffTime * 2.0f * PI * 7.0f) * std::sin(PI * m_sniffTime / SNIFF_SECONDS);
    }
    m_whiskerTwitchTimer -= dt;
    if (m_whiskerTwitchTimer <= 0.0f) {
        m_whiskerTwitchTimer = uniform(3.0f, 10.0f);
        if (sleep < 0.6f) m_whisker[(uniform(0.0f, 1.0f) < 0.5f) ? 0 : 1].kick(uniform(0.0f, 1.0f) < 0.5f ? uniform(-320.0f, -200.0f) : uniform(200.0f, 320.0f));
    }
    const float whiskerUp = awake * (6.0f * std::max(m_attention, std::abs(curious) / 12.0f) + 3.0f * energy)
                          - 9.0f * sleep + 1.5f * breath + sniff;
    const float whiskerDrag = std::clamp(-0.03f * m_headTilt.velocity, -4.0f, 4.0f);
    const float whiskerSide[2] = {1.0f, -1.0f};   // "Up" as a rotation, per side
    for (int e = 0; e < 2; ++e) {
        m_whisker[e].update(whiskerSide[e] * whiskerUp + whiskerDrag, 300.0f, 12.0f, dt);
    }
    m_pose[WhiskersLeft].rotation  = std::clamp(m_whisker[0].value, -20.0f, 20.0f);
    m_pose[WhiskersRight].rotation = std::clamp(m_whisker[1].value, -20.0f, 20.0f);

    // Mouth: yawns open it wide; a pet gets a little meow; some beats a little
    // "singing" open; now and then a blep (the tongue tip poking out for a
    // moment), and sometimes a quick lick after a sniff
    if (in.beat && energy > 0.25f && uniform(0.0f, 1.0f) < 0.35f) m_mouth.kick(7.0f);
    m_blepTimer -= dt;
    if (m_blepTimer <= 0.0f) {
        m_blepTimer = uniform(25.0f, 70.0f);
        if (sleep < 0.2f && m_attention < 0.3f && !in.musicActive) m_blepTime = uniform(1.2f, 2.5f);
    }
    float tongueTarget = 0.0f;
    if (m_blepTime >= 0.0f) {
        m_blepTime -= dt;
        tongueTarget = 1.0f;
        if (m_blepTime < 0.0f) m_blepTime = -1.0f;
    }
    float lickOpen = 0.0f;
    if (m_lickTime >= 0.0f) {
        m_lickTime += dt;
        constexpr float LICK_SECONDS = 0.45f;
        if (m_lickTime >= LICK_SECONDS) m_lickTime = -1.0f;
        else {
            const float s = std::sin(PI * m_lickTime / LICK_SECONDS);
            tongueTarget = std::max(tongueTarget, s);
            lickOpen = 0.15f * s;
        }
    }
    // Meowing: the mouth follows the sound, opening on the loud part
    const float voice = std::clamp(in.voice, 0.0f, 1.0f);
    tongueTarget = std::max(tongueTarget, groomTongue);   // Licking its paw
    lickOpen     = std::max(lickOpen, 0.15f * groomTongue);
    m_mouth.update(std::max({yawn + lickOpen, 0.8f * voice, 0.35f * chew}), 200.0f, 18.0f, dt);
    m_tongue.update(tongueTarget, 260.0f, 22.0f, dt);
    const float open   = std::clamp(m_mouth.value, 0.0f, 1.1f);
    const float tongue = std::clamp(m_tongue.value, 0.0f, 1.1f);
    m_pose[MouthOpen].visible = open > 0.04f;
    m_pose[MouthOpen].scale   = {0.8f + 0.2f * open, std::max(open, 0.04f)};
    m_pose[Tongue].visible    = tongue > 0.05f && open < 0.3f;
    m_pose[Tongue].scale      = {1.0f, tongue};

    // Eyes: quick blinks (sometimes double), and now and then the slow,
    // contented "cat kiss" blink. Closed while asleep or just petted.
    enum { Open, Half, Closed } eyes = Open;
    m_blinkTimer -= dt;
    if (m_hunt > 0.3f || m_puff > 0.3f) m_blinkTimer = std::max(m_blinkTimer, 0.4f);   // Never takes its eyes off prey (or the storm)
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
        if (sleep < 0.1f && energy < 0.1f && m_hunt < 0.1f) m_slowBlinkPhase = 0.0f;
    }
    if (m_slowBlinkPhase >= 0.0f) {
        m_slowBlinkPhase += dt;
        const float p = m_slowBlinkPhase;
        eyes = (p < 0.35f || (p >= 1.1f && p < 1.45f)) ? Half : (p < 1.1f ? Closed : eyes);
        if (p >= 1.45f) m_slowBlinkPhase = -1.0f;
    }

    bool squinting = false;
    if (sleep > 0.65f || yawn > 0.4f || m_bliss > 0.8f || m_happyWiggle >= 0.0f || roll > 0.5f || groomWipe > 0.5f || groomLick > 0.5f) eyes = Closed;   // (squeezed shut, happy)
    else if (m_windSquint > 0.5f) { eyes = Half; squinting = true; }   // Squinting into the wind (its own art)
    else if (grumpy > 0.3f) eyes = Half;   // Narrowed, unimpressed
    else if (m_bliss > 0.6f) eyes = Half;   // A moment on the way shut (or open), like a slow blink
    else if (sleep > 0.3f) eyes = Half;
    if (eyes == Half && !m_parts[EyesHalf].loaded) eyes = Closed;
    if (eyes == Closed && !m_parts[EyesClosed].loaded) eyes = Open;

    m_pose[Eyes].visible       = eyes == Open;
    m_pose[Pupils].visible     = eyes == Open;
    m_pose[EyesHalf].visible   = eyes == Half;
    m_pose[EyesClosed].visible = eyes == Closed;
    m_squinting = squinting && eyes == Half && m_squintTexture.getSize().x > 0;

    // Pupils: look where the cat is glancing, or at the cursor (or the note it's watching) while it holds
    // their attention. They move faster than the head, so the eyes lead a turn
    const sf::Vector2f glanceEyes{m_glance.x * 8.0f, m_glance.y * 6.0f};
    sf::Vector2f lookTarget = glanceEyes;
    if (focus && m_parts[Eyes].loaded && m_attention > 0.01f) {
        const sf::Vector2f eyesCenter = worldTransform(Eyes).transformPoint(m_parts[Eyes].pivot);
        const sf::Vector2f d = *focus - eyesCenter;
        const float len = std::hypot(d.x, d.y);
        if (len > 1.0f) {
            constexpr float MAX_LOOK = 9.0f;
            const float reach = std::min(1.0f, len / 60.0f) * MAX_LOOK;
            const sf::Vector2f cursorEyes{d.x / len * reach, d.y / len * reach * 0.6f};
            lookTarget = glanceEyes + (cursorEyes - glanceEyes) * m_attention;
        }
    }
    // Tiny flicks while holding a look keep the eyes alive (not while dozing)
    m_microTimer -= dt;
    if (m_microTimer <= 0.0f) {
        m_microTimer = uniform(0.25f, 0.9f);
        m_microFlick = sf::Vector2f{uniform(-0.8f, 0.8f), uniform(-0.5f, 0.5f)} * awake;
    }
    lookTarget += m_microFlick;

    // A stiff, slightly bouncy spring: a new look is reached in one quick jump
    // with a hint of overshoot, then the eyes hold still, the way real eyes
    // move. A moving cursor is followed smoothly, with a quick catch-up when
    // it gets ahead
    m_eyeX.update(lookTarget.x, 900.0f, 37.0f, dt);
    m_eyeY.update(lookTarget.y, 900.0f, 37.0f, dt);
    m_pose[Pupils].offset = sf::Vector2f{std::clamp(m_eyeX.value, -11.0f, 11.0f), std::clamp(m_eyeY.value, -7.0f, 7.0f)}
                          * (1.0f - 0.45f * m_dilate);   // Big pupils have less room to move

    updateTag(dt);

    if (!m_builtIn) {
        // Umbrella: gentle sway in the wind
        m_pose[Umbrella].visible = in.raining;
        m_umbrellaSway.update(-5.0f + 2.0f * std::sin(t * 1.1f) + 1.0f * std::sin(t * 2.3f), 25.0f, 5.0f, dt);
        m_pose[Umbrella].rotation = m_umbrellaSway.value;
        return;
    }
    updateBuiltInLeaf(dt, in.raining);
}

/**
 *  The built-in rain plant. It grows up out of the ground when the rain
 * starts, the leaf still folded up along the stem, then opens out over the
 * cat; when the rain stops it folds and sinks back. While it's up:
 *  - the wind comes in slow gusts: the stem bends lazily, and the leaf turns
 *    where it meets the stem a moment later, with a little bounce
 *  - drops landing on the leaf push its tip down, and it springs back
 *  - in a gust the leaf flutters
 */
void CatRig::updateBuiltInLeaf(float dt, bool raining) {
    auto uniform = [this](float lo, float hi) { return std::uniform_real_distribution<float>(lo, hi)(m_rng); };
    const float t = m_time;

    m_leafGrow.update(raining ? 1.0f : 0.0f, 40.0f, 9.0f, dt);
    const float grow = std::clamp(m_leafGrow.value, 0.0f, 1.04f);
    m_pose[Umbrella].visible = grow > 0.01f;
    if (!m_pose[Umbrella].visible) return;

    m_gustTimer -= dt;
    if (m_gustTimer <= 0.0f) {
        m_gustTimer  = uniform(2.0f, 6.0f);
        m_gustTarget = (uniform(0.0f, 1.0f) < 0.35f) ? 0.0f : uniform(-1.0f, 1.0f);
    }
    m_gust = approach(m_gust, m_gustTarget, 0.9f, dt);
    const float wind = m_gust + 0.2f * std::sin(t * 0.7f);

    m_leafDripTimer -= dt;
    if (raining && m_leafDripTimer <= 0.0f) {
        m_leafDripTimer = uniform(0.2f, 0.8f);
        m_leafDroop.kick(uniform(40.0f, 120.0f));   // A drop lands: the tip dips
        m_leafTilt.kick(uniform(4.0f, 10.0f));
    }
    m_umbrellaSway.update(3.0f * wind, 16.0f, 3.2f, dt);                              // Stem: slow and lazy
    m_leafTilt.update(4.0f * wind + 0.6f * m_umbrellaSway.value, 45.0f, 3.5f, dt);  // Leaf: follows, bouncier
    const float flutter = 1.6f * std::abs(m_gust) * std::sin(t * 9.0f) * std::sin(t * 2.3f);
    m_leafDroop.update(3.0f + 3.0f * std::max(wind, 0.0f) + flutter, 70.0f, 5.0f, dt);

    // Shape, in canvas px, scaled up out of the root as it grows. The leaf
    // opens once the stem is most of the way up
    const sf::Vector2f root = m_ground + m_parts[Umbrella].attach;
    auto rotate = [](sf::Vector2f p, sf::Vector2f around, float degrees) {
        const float a = degrees * PI / 180.0f, c = std::cos(a), s = std::sin(a);
        const sf::Vector2f d = p - around;
        return around + sf::Vector2f{d.x * c - d.y * s, d.x * s + d.y * c};
    };
    auto bezier = [](sf::Vector2f a, sf::Vector2f c, sf::Vector2f b, float u) {
        return a * ((1 - u) * (1 - u)) + c * (2 * u * (1 - u)) + b * (u * u);
    };
    const float unfurl = smoothstep((grow - 0.35f) / 0.6f);
    const float sway   = std::clamp(m_umbrellaSway.value, -4.0f, 4.0f);
    auto place = [&](sf::Vector2f restOffset) { return root + restOffset * grow; };

    const sf::Vector2f stemTop  = rotate(place({30, -408}), root, sway);
    const sf::Vector2f stemBend = rotate(place({-30, -210}), root, sway * 0.5f);   // So the stem curves as it bends
    m_stem.clear();
    for (int i = 0; i <= 24; ++i) m_stem.push_back(bezier(root, stemBend, stemTop, i / 24.0f));

    // The big leaf turns at the stem top: with the stem, its own tilt, and
    // folded up along the stem until it opens
    const float turn = sway + std::clamp(m_leafTilt.value, -8.0f, 8.0f) - 62.0f * (1.0f - unfurl);
    const float droop = std::clamp(m_leafDroop.value, -4.0f, 16.0f) * unfurl;
    constexpr float LEAF_SIZE = 1.15f;   // The big leaf's size (1 = the original)
    sf::Vector2f ctrl = rotate(stemTop + sf::Vector2f{172, -116} * (grow * LEAF_SIZE), stemTop, turn);
    sf::Vector2f tip  = rotate(stemTop + sf::Vector2f{350, 66} * (grow * LEAF_SIZE), stemTop, turn);
    ctrl.y += droop * 0.35f;
    tip.y  += droop;
    m_leaves[2] = leafShape(stemTop, ctrl, tip, 92.0f * LEAF_SIZE * grow * (0.25f + 0.75f * unfurl));

    const float small = std::min(grow * 2.0f, 1.0f);   // The little root leaves pop out first
    const float nod   = 3.0f * wind;
    m_leaves[0] = leafShape(root + sf::Vector2f{0, -4}, rotate(root + sf::Vector2f{-22, -4} * small, root, nod),
                            rotate(root + sf::Vector2f{-42, -42} * small, root, nod), 13.0f * small);
    m_leaves[1] = leafShape(root + sf::Vector2f{2, -4}, rotate(root + sf::Vector2f{28, -6} * small, root, nod),
                            rotate(root + sf::Vector2f{46, -34} * small, root, nod), 11.0f * small);
}

CatRig::LeafShape CatRig::leafShape(sf::Vector2f base, sf::Vector2f ctrl, sf::Vector2f tip, float width) {
    constexpr int N = 48;
    LeafShape leaf;
    for (int i = 0; i <= N; ++i) {
        const float u = static_cast<float>(i) / N;
        const sf::Vector2f p = base * ((1 - u) * (1 - u)) + ctrl * (2 * u * (1 - u)) + tip * (u * u);
        const sf::Vector2f d = (ctrl - base) * (2 * (1 - u)) + (tip - ctrl) * (2 * u);
        const float len = std::max(std::hypot(d.x, d.y), 0.001f);
        const sf::Vector2f n{d.y / len, -d.x / len};   // Upper side of the midrib
        // Rounded at the base, widest a third of the way, pointed at the tip
        const float w = width * std::pow(std::sin(PI * (0.06f + 0.94f * u)), 0.8f) * (1.0f - 0.3f * u);
        leaf.mid.push_back(p);
        leaf.up.push_back(p + n * w);
        leaf.down.push_back(p - n * (w * 0.8f));
        leaf.half.push_back(w);
    }
    return leaf;
}

void CatRig::drawBuiltInLeaf(sf::RenderTarget& target, const sf::Transform& base) const {
    const sf::Color LEAF{118, 190, 88}, LEAF_LIGHT{156, 212, 108}, LEAF_VEIN{82, 148, 66};
    sf::RenderStates states;
    states.transform = base;
    const float o = LINE * 0.86f;

    // A round-capped thick line through points
    auto stroke = [&](const std::vector<sf::Vector2f>& pts, float width, sf::Color color) {
        const float r = width / 2.0f;
        sf::CircleShape dot(r, 20);
        dot.setOrigin({r, r});
        dot.setFillColor(color);
        sf::VertexArray quads(sf::PrimitiveType::Triangles);
        for (size_t i = 0; i < pts.size(); ++i) {
            dot.setPosition(pts[i]);
            target.draw(dot, states);
            if (i == 0) continue;
            const sf::Vector2f d = pts[i] - pts[i - 1];
            const float len = std::hypot(d.x, d.y);
            if (len < 0.01f) continue;
            const sf::Vector2f n = sf::Vector2f{-d.y, d.x} / len * r;
            for (sf::Vector2f v : {pts[i - 1] + n, pts[i - 1] - n, pts[i] + n, pts[i] + n, pts[i - 1] - n, pts[i] - n})
                quads.append(sf::Vertex{v, color});
        }
        target.draw(quads, states);
    };
    // The band between two of a leaf's edge lines, `grow` px wider on each side
    auto band = [&](const LeafShape& leaf, const std::vector<sf::Vector2f>& a,
                    const std::vector<sf::Vector2f>& b, float grow, sf::Color color) {
        sf::VertexArray v(sf::PrimitiveType::TriangleStrip);
        for (size_t i = 0; i < leaf.mid.size(); ++i) {
            const sf::Vector2f da = a[i] - leaf.mid[i], db = b[i] - leaf.mid[i];
            const float la = std::max(std::hypot(da.x, da.y), 0.01f), lb = std::max(std::hypot(db.x, db.y), 0.01f);
            v.append(sf::Vertex{a[i] + da / la * grow, color});
            v.append(sf::Vertex{b[i] + db / lb * grow, color});
        }
        target.draw(v, states);
    };

    // All the outlines first, so the stem and leaves read as one plant
    stroke(m_stem, 13.0f + 2.0f * o, OUTLINE);
    for (const LeafShape& leaf : m_leaves) {
        band(leaf, leaf.up, leaf.down, o, OUTLINE);
        stroke({leaf.mid.front()}, 2.0f * o, OUTLINE);
        stroke({leaf.mid.back()}, 2.0f * o, OUTLINE);
    }
    stroke(m_stem, 13.0f, LEAF);
    for (const LeafShape& leaf : m_leaves) {
        band(leaf, leaf.mid, leaf.up, 0.0f, LEAF_LIGHT);
        band(leaf, leaf.mid, leaf.down, 0.0f, LEAF);
    }

    // Veins on the big leaf: the midrib, and side veins swept toward the tip
    const LeafShape& big = m_leaves[2];
    if (big.half[16] < 20.0f) return;   // Still folded
    stroke(std::vector<sf::Vector2f>(big.mid.begin(), big.mid.end() - 3), 5.0f, LEAF_VEIN);
    for (int i = 8; i <= 38; i += 6) {
        for (float side : {1.0f, -0.8f}) {
            const int j = i + 5;
            const sf::Vector2f n = (big.up[j] - big.mid[j]) / std::max(big.half[j], 0.01f);
            const sf::Vector2f n2 = (big.up[i + 2] - big.mid[i + 2]) / std::max(big.half[i + 2], 0.01f);
            stroke({big.mid[i], big.mid[i + 2] + n2 * big.half[i + 2] * side * 0.35f,
                    big.mid[j] + n * big.half[j] * side * 0.75f}, 3.5f, LEAF_VEIN);
        }
    }
}

// =============================================================================
// Geometry & Drawing
// =============================================================================

sf::Transform CatRig::worldTransform(int part) const {
    const PartDef& def = m_parts[part];
    const Pose& pose   = m_pose[part];

    sf::Transform t;
    if (def.parent < 0) {
        t.translate(m_ground + m_dash + def.attach + pose.offset);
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

/**
 *  Draws the built-in tail as one smooth tapered tube through the tail's joints:
 * a curve through every joint, then the outline, the orange fill, the cream
 * end and the stripes along it. Drawn piece by piece, the tail showed small
 * notches at each joint, most of all where the cream begins.
 */
void CatRig::drawBuiltInTail(sf::RenderTarget& target, const sf::Transform& base, float from, int firstStripe) const {
    auto norm = [](sf::Vector2f v) { const float l = std::hypot(v.x, v.y); return (l > 0.0f) ? v / l : v; };

    // Joints in rig space: the base pivot, then the top joint of every piece
    std::array<sf::Vector2f, TAIL_SEGMENTS + 1> joint;
    for (int i = 0; i < TAIL_SEGMENTS; ++i) {
        const PartDef& def = m_parts[TAIL_PARTS[i]];
        const sf::Transform t = worldTransform(TAIL_PARTS[i]);
        if (i == 0) joint[0] = t.transformPoint(def.pivot);
        joint[i + 1] = t.transformPoint({def.pivot.x, TAIL_JOINT_Y});
    }

    // Smooth curve through the joints: Hermite pieces, each joint's tangent
    // halfway between the pieces on either side
    std::array<sf::Vector2f, TAIL_SEGMENTS + 1> dir;
    for (int j = 0; j <= TAIL_SEGMENTS; ++j) {
        const sf::Vector2f in  = norm(joint[std::max(j, 1)] - joint[std::max(j, 1) - 1]);
        const sf::Vector2f out = (j < TAIL_SEGMENTS) ? norm(joint[j + 1] - joint[j]) : in;
        dir[j] = norm(in + out);
    }
    struct Sample { sf::Vector2f p, n; float w; };
    constexpr int SUB = 10;   // Samples per piece
    std::vector<Sample> pts;
    for (int i = 0; i < TAIL_SEGMENTS; ++i) {
        const sf::Vector2f a = joint[i], b = joint[i + 1];
        const float len = std::hypot(b.x - a.x, b.y - a.y);
        const sf::Vector2f ta = dir[i] * len, tb = dir[i + 1] * len;
        for (int s = (i == 0) ? 0 : 1; s <= SUB; ++s) {
            const float u = static_cast<float>(s) / SUB, u2 = u * u, u3 = u2 * u;
            const sf::Vector2f p = a * (2 * u3 - 3 * u2 + 1) + ta * (u3 - 2 * u2 + u)
                                 + b * (-2 * u3 + 3 * u2) + tb * (u3 - u2);
            pts.push_back({p, {}, (36.0f - 14.0f * (i + u) / TAIL_SEGMENTS) * (1.0f + 0.55f * m_puff)});   // Same 36 -> 22 taper as the pieces; fluffed up when puffed
        }
    }
    for (size_t k = 0; k < pts.size(); ++k) {   // Normals from the drawn curve itself
        const sf::Vector2f d = norm(pts[std::min(k + 1, pts.size() - 1)].p - pts[(k > 0) ? k - 1 : 0].p);
        pts[k].n = {-d.y, d.x};
    }
    auto at = [&](float j) {   // The curve at j pieces from the base
        const float f = j * SUB;
        const size_t k = std::min(static_cast<size_t>(f), pts.size() - 2);
        const float u = f - static_cast<float>(k);
        return Sample{pts[k].p + (pts[k + 1].p - pts[k].p) * u,
                      norm(pts[k].n + (pts[k + 1].n - pts[k].n) * u),
                      pts[k].w + (pts[k + 1].w - pts[k].w) * u};
    };

    sf::RenderStates states;
    states.transform = base;
    // The tube from `from` to the tip, `extra` wider than the tail, with a round tip
    // (and a round start when asked)
    auto tube = [&](float from, float extra, sf::Color color, bool roundStart) {
        std::vector<Sample> run{at(from)};
        for (size_t k = static_cast<size_t>(from * SUB) + 1; k < pts.size(); ++k) run.push_back(pts[k]);
        sf::VertexArray strip(sf::PrimitiveType::TriangleStrip);
        for (const Sample& s : run) {
            const float r = (s.w + extra) / 2.0f;
            strip.append(sf::Vertex{s.p + s.n * r, color});
            strip.append(sf::Vertex{s.p - s.n * r, color});
        }
        target.draw(strip, states);
        for (const Sample* s : {roundStart ? &run.front() : nullptr, &run.back()}) {
            if (!s) continue;
            const float r = (s->w + extra) / 2.0f;
            sf::CircleShape cap(r, 40);
            cap.setOrigin({r, r});
            cap.setPosition(s->p);
            cap.setFillColor(color);
            target.draw(cap, states);
        }
    };
    // (Drawn from a joint out, it starts cut straight across: the whole tail,
    // drawn first behind, carries on under that end)
    tube(from, 2.0f * LINE * 0.86f, m_coat.line, from <= 0.0f);
    tube(from, 0.0f, m_coat.tail, from <= 0.0f);
    if (m_coat.tailTip) tube(std::max(from, TAIL_CREAM_START), 0.0f, m_coat.light, false);   // Cream end, cut straight across

    for (int i : TAIL_STRIPE_SEGMENTS) {               // Stripes: bands around the middle of their piece
        if (!m_coat.tailStripes) break;
        if (i < from || i < firstStripe) continue;
        const float mid = i + 0.5f, half = 4.0f / std::hypot(joint[i + 1].x - joint[i].x, joint[i + 1].y - joint[i].y);
        sf::VertexArray band(sf::PrimitiveType::TriangleStrip);
        for (int s = 0; s <= 4; ++s) {
            const Sample p = at(mid - half + 2.0f * half * s / 4.0f);
            const float r = p.w / 2.0f - 2.0f;
            band.append(sf::Vertex{p.p + p.n * r, m_coat.stripe});
            band.append(sf::Vertex{p.p - p.n * r, m_coat.stripe});
        }
        target.draw(band, states);
    }
}

void CatRig::draw(sf::RenderTarget& target, sf::RenderStates states) const {
    // Carried, the whole cat swings from where it's held
    sf::Transform swing;
    if (std::abs(m_swing.value) > 0.01f) swing.rotate(sf::degrees(m_swing.value), m_hangPivot);
    const sf::Transform base = states.transform * swing;
    auto drawable = [this](int part) { return m_parts[part].loaded && m_pose[part].visible; };
    // Layered parts (the tail) draw as a group: all outline layers, then all
    // main textures, then all detail layers, so the pieces read as one shape
    auto drawLayers = [&](std::optional<sf::Texture> PartDef::*layer) {
        for (int other : m_drawOrder) {
            if (!drawable(other) || !(m_parts[other].*layer)) continue;
            states.transform = base * worldTransform(other);
            target.draw(sf::Sprite(*(m_parts[other].*layer)), states);
        }
    };
    bool outlinesDrawn = false, detailsDrawn = false;
    for (int part : m_drawOrder) {
        if (!drawable(part)) continue;
        const bool layered = m_parts[part].outlineLayer.has_value();

        // The built-in tail is drawn as one continuous tube along its joints,
        // so it has no seams or corners where the pieces meet
        if (part == Umbrella && m_builtIn) { drawBuiltInLeaf(target, base); continue; }
        // Curled up: round the outside of the hip and over the front of its paws, so that part is
        // drawn again on top of them (under the head). As it settles, it slides out tip first
        if (part == Head && m_builtIn && m_curl > TAIL_FRONT_CURL) {
            const float out = smoothstep((m_curl - TAIL_FRONT_CURL) / (1.0f - TAIL_FRONT_CURL));
            drawBuiltInTail(target, base, TAIL_FRONT_FROM + (TAIL_SEGMENTS - 1 - TAIL_FRONT_FROM) * (1.0f - out), TAIL_FRONT_STRIPES);
        }
        if (part == Body && m_builtIn) drawBatLeg(target, base);   // A swiping foreleg comes out from behind the body
        if ((part == PawLeft || part == PawRight) && m_builtIn && (part == PawLeft ? 0 : 1) == m_groomSide
            && std::hypot(m_groomX.value, m_groomY.value) > 1.0f) continue;   // Grooming: drawn last, over the face
        if (layered && m_builtIn) {
            if (!outlinesDrawn) {   // (Curled, the stripe nearest the base would pinch on its sharp bend)
                drawBuiltInTail(target, base, 0.0f, m_curl > 0.5f ? TAIL_FRONT_STRIPES : 0);
                outlinesDrawn = detailsDrawn = true;
            }
            continue;
        }
        if (layered && !outlinesDrawn) { drawLayers(&PartDef::outlineLayer); outlinesDrawn = true; }
        if (!layered && outlinesDrawn && !detailsDrawn) { drawLayers(&PartDef::detailLayer); detailsDrawn = true; }

        if (part == EyesHalf && m_squinting) {   // Squinting: its own narrow eyes in place of the half-closed ones
            states.transform = base * worldTransform(part);
            target.draw(sf::Sprite(m_squintTexture), states);
            continue;
        }
        // Excited pupils grow, each around its own centre (the picture holds both)
        if (part == Pupils && m_builtIn && m_dilate > 0.01f) {
            const sf::Vector2u size = m_parts[Pupils].texture.getSize();
            const float s = 1.0f + 0.28f * m_dilate;
            for (int e = 0; e < 2; ++e) {
                const int half = static_cast<int>(size.x / 2);
                sf::Sprite sprite(m_parts[Pupils].texture, sf::IntRect({e * half, 0}, {half, static_cast<int>(size.y)}));
                sprite.setPosition({static_cast<float>(e * half), 0.0f});
                sf::Transform grow;
                grow.translate(m_pupilCentre[e]).scale({s, s}).translate(-m_pupilCentre[e]);
                states.transform = base * worldTransform(part) * grow;
                target.draw(sprite, states);
            }
            continue;
        }
        states.transform = base * worldTransform(part);
        target.draw(sf::Sprite(m_parts[part].texture), states);
        if (part == Body && m_scarfTexture) {   // A scarf round its neck (the tag hangs over it)
            states.transform = base * worldTransform(Body);
            target.draw(sf::Sprite(*m_scarfTexture), states);
        }
        if (part == Body) drawTag(target, base);   // On its chest, under the chin
    }
    if (outlinesDrawn && !detailsDrawn) drawLayers(&PartDef::detailLayer);
    if (m_hatTexture && drawable(Head)) {   // A hat (or flower crown) on its head
        states.transform = base * worldTransform(Head);
        if (m_hat == Accessory::SantaHat || m_hat == Accessory::WitchHat) {
            // Small, sitting straight up between the ears
            const sf::Vector2f brim{145.0f, 40.0f};
            states.transform.translate(brim + sf::Vector2f{0.0f, 4.0f}).scale({0.74f, 0.74f}).translate(-brim);
        }
        states.transform.translate(HAT_OFFSET);
        target.draw(sf::Sprite(*m_hatTexture), states);
    }
    if (m_builtIn && std::hypot(m_groomX.value, m_groomY.value) > 1.0f) drawGroomPaw(target, base);   // In front of the face
}

std::optional<float> CatRig::rainSurfaceY(float x) const {
    // The built-in leaf: its upper edge where it is right now, once it has grown
    // most of the way; where it doesn't reach, rain falls on to the head
    const std::vector<sf::Vector2f>& top = m_leaves[2].up;
    if (m_builtIn && m_pose[Umbrella].visible && m_leafGrow.value > 0.75f && top.size() > 1) {
        sf::Vector2f prev = top.front();
        for (size_t i = 1; i < top.size(); ++i) {
            const sf::Vector2f p = top[i];
            const float lo = std::min(prev.x, p.x), hi = std::max(prev.x, p.x);
            if (x >= lo && x <= hi && hi > lo) return prev.y + (p.y - prev.y) * (x - prev.x) / (p.x - prev.x);
            prev = p;
        }
    }
    const bool umbrella = !m_builtIn && m_pose[Umbrella].visible && m_parts[Umbrella].loaded;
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

sf::Vector2f CatRig::snoozePoint() const {
    if (!m_parts[Head].loaded) return {m_ground.x + 60.0f, m_ground.y - 300.0f};
    const sf::Vector2f size(m_parts[Head].texture.getSize());
    return worldTransform(Head).transformPoint({size.x * 0.98f, size.y * -0.02f});   // Head moves, so the z's start from where it is
}

sf::FloatRect CatRig::headBounds() const {
    std::optional<sf::FloatRect> box;
    for (int part : {Head, EarLeft, EarRight}) {
        if (!m_parts[part].loaded) continue;
        const sf::FloatRect r = worldBounds(part);
        if (!box) { box = r; continue; }
        const sf::Vector2f lo{std::min(box->position.x, r.position.x), std::min(box->position.y, r.position.y)};
        const sf::Vector2f hi{std::max(box->position.x + box->size.x, r.position.x + r.size.x),
                              std::max(box->position.y + box->size.y, r.position.y + r.size.y)};
        box = sf::FloatRect(lo, hi - lo);
    }
    return box.value_or(sf::FloatRect({0.0f, 0.0f}, m_canvas));
}

std::optional<sf::Vector2f> CatRig::leafTip() const {
    if (!m_builtIn || !m_pose[Umbrella].visible || m_leafGrow.value < 0.85f || m_leaves[2].mid.empty())
        return std::nullopt;
    return m_leaves[2].mid.back();
}

sf::Vector2f CatRig::pawRestCentre(int side) const {
    // Paws stand on the ground at x -+31; the bean's centre is 21 px above its pivot
    return m_ground + sf::Vector2f{(side == 0) ? -31.0f : 31.0f, 2.0f - 21.0f};
}

bool CatRig::canReach(sf::Vector2f point) const {
    if (!m_builtIn || !m_parts[PawLeft].loaded || !m_parts[PawRight].loaded) return false;
    const int side = (point.x < m_ground.x) ? 0 : 1;
    const sf::Vector2f d = point - pawRestCentre(side);
    // Up and out in front of it: not down at the ground, not far overhead
    return d.y < -25.0f && std::hypot(d.x, d.y) < BAT_REACH + 15.0f;
}

bool CatRig::bat(sf::Vector2f target) {
    if (m_zoomTime >= 0.0f || m_batSide >= 0 || m_rollTime >= 0.0f || m_sleepAmount > 0.2f || m_curl > 0.3f || m_reachTime >= 0.0f || !canReach(target)) return false;   // (Not from a loaf)
    m_batSide  = (target.x < m_ground.x) ? 0 : 1;
    m_batTime  = 0.0f;
    m_batReach = target - pawRestCentre(m_batSide);
    const float len = std::hypot(m_batReach.x, m_batReach.y);
    if (len > BAT_REACH) m_batReach *= BAT_REACH / len;
    m_kneadTime = std::min(m_kneadTime, 0.0f);   // Stops kneading to swipe
    return true;
}

bool CatRig::canSwat(sf::Vector2f point) const {
    if (!m_builtIn || !m_parts[PawLeft].loaded || !m_parts[PawRight].loaded) return false;
    const int side = (point.x < m_ground.x) ? 0 : 1;
    const sf::Vector2f d = point - pawRestCentre(side);
    // Out to the side, down near the ground (not in under its own paws)
    return std::abs(d.x) > 20.0f && d.y > -70.0f && std::hypot(d.x, d.y) < BAT_REACH + 15.0f;
}

bool CatRig::swat(sf::Vector2f target) {
    if (m_zoomTime >= 0.0f || m_batSide >= 0 || m_rollTime >= 0.0f || m_sleepAmount > 0.2f || m_curl > 0.3f || m_reachTime >= 0.0f ||
        m_held > 0.05f || m_groomTime >= 0.0f || !canSwat(target)) return false;
    m_batSide  = (target.x < m_ground.x) ? 0 : 1;
    m_batTime  = 0.0f;
    m_batReach = target - pawRestCentre(m_batSide);
    m_batReach.y = std::min(m_batReach.y, 0.0f);   // (Never down through the ground)
    const float len = std::hypot(m_batReach.x, m_batReach.y);
    if (len > BAT_REACH) m_batReach *= BAT_REACH / len;
    m_kneadTime = std::min(m_kneadTime, 0.0f);
    return true;
}

void CatRig::noticeSong() {
    auto uniform = [this](float lo, float hi) { return std::uniform_real_distribution<float>(lo, hi)(m_rng); };
    m_songTime = 0.0f;
    // Ears prick up to it (one twitches after), whiskers perk
    m_earLeft.kick(380.0f);    // (Inward: upright and forward)
    m_earRight.kick(-380.0f);
    m_earSecondFlick[(uniform(0.0f, 1.0f) < 0.5f) ? 0 : 1] = 0.35f;
    m_whisker[0].kick(220.0f);
    m_whisker[1].kick(220.0f);
    // ...and a glance off to one side with a curious tilt, as if to see where it's coming from
    const float side = (uniform(0.0f, 1.0f) < 0.5f) ? -1.0f : 1.0f;
    m_glance       = {side * uniform(0.75f, 1.0f), uniform(-0.45f, -0.2f)};
    m_glanceTimer  = uniform(1.3f, 1.8f);
    m_curiousTilt  = side * uniform(9.0f, 12.0f);
}

bool CatRig::reachToward(sf::Vector2f point) {
    if (!m_builtIn || m_batSide >= 0 || m_groomTime >= 0.0f || m_rollTime >= 0.0f || m_reachTime >= 0.0f || m_held > 0.05f)
        return false;
    const int side = (point.x < m_ground.x) ? 0 : 1;
    sf::Vector2f dir = point - pawRestCentre(side);
    const float len = std::hypot(dir.x, dir.y);
    dir = (len > 1.0f) ? dir / len : sf::Vector2f{0.0f, -1.0f};
    if (dir.y > -0.75f) {   // Up, however low or far to the side it is
        dir.y = -0.75f;
        dir.x = std::copysign(std::sqrt(1.0f - dir.y * dir.y), (dir.x != 0.0f) ? dir.x : (side == 0 ? -1.0f : 1.0f));
    }
    m_groomSide = side;     // The raised paw is drawn like the grooming one, in front, pads out
    m_reachDir  = dir;
    m_reachTime = 0.0f;
    m_kneadTime = std::min(m_kneadTime, 0.0f);
    return true;
}

std::optional<std::pair<sf::Vector2f, float>> CatRig::batStrike() const {
    if (m_batSide < 0 || m_batTime < BAT_HIT_FROM || m_batTime > BAT_HIT_TO) return std::nullopt;
    return std::make_pair(worldTransform(m_batSide == 0 ? PawLeft : PawRight).transformPoint({32.0f, 28.0f}), PAW_RADIUS);
}

void CatRig::drawBatLeg(sf::RenderTarget& target, const sf::Transform& base) const {
    // Picked up, both forelegs show between the body and the hanging paws
    for (int e = 0; e < 2; ++e)
        if (m_held > 0.05f && e != m_batSide) drawForeleg(target, base, e, {115.0f + (e == 0 ? -38.0f : 38.0f), 150.0f});
    if (m_batSide < 0) return;
    const float side = (m_batSide == 0) ? -1.0f : 1.0f;
    drawForeleg(target, base, m_batSide, {115.0f + side * 45.0f, 135.0f});
}

void CatRig::drawForeleg(sf::RenderTarget& target, const sf::Transform& base, int e, sf::Vector2f shoulderLocal) const {
    const sf::Vector2f paw = worldTransform(e == 0 ? PawLeft : PawRight).transformPoint({32.0f, 28.0f});
    // Drawn behind the body from a shoulder well inside it, so the leg comes
    // out from the body's edge (and hides behind it while the paw is low)
    const sf::Vector2f shoulder = worldTransform(Body).transformPoint(shoulderLocal);
    sf::Vector2f along = shoulder - paw;
    const float len = std::hypot(along.x, along.y);
    if (len < 1.0f) return;
    along /= len;
    const sf::RenderStates states(base);

    // A round-capped tube: outline, then the fur over it
    auto tube = [&](float width, sf::Color color) {
        sf::RectangleShape body({len, width});
        body.setOrigin({0.0f, width / 2});
        body.setPosition(paw);
        body.setRotation(sf::radians(std::atan2(along.y, along.x)));
        body.setFillColor(color);
        target.draw(body, states);
        for (sf::Vector2f end : {paw, shoulder}) {
            sf::CircleShape cap(width / 2);
            cap.setOrigin({width / 2, width / 2});
            cap.setPosition(end);
            cap.setFillColor(color);
            target.draw(cap, states);
        }
    };
    constexpr float FILL = 30.0f;
    tube(FILL + 2.0f * LINE * 0.86f, m_coat.line);
    tube(FILL, m_coat.legs);
}

void CatRig::thunder() {
    m_puffTime = 0.0f;
    m_squash.kick(1.6f);             // Jolts up tall
    m_blinkPhase = -1.0f;            // Eyes snap open
    m_baskClosed = m_blissClosed = false;
}

bool CatRig::shakeOff() {
    if (m_sleepAmount > 0.5f || m_held > 0.05f || m_shakeTime >= 0.0f) return false;
    m_shakeTime = 0.25f;             // Straight into the shake (no landing first)
    return true;
}

bool CatRig::isOverHead(sf::Vector2f point) const {
    for (int part : {Head, EarLeft, EarRight}) {
        const PartDef& def = m_parts[part];
        if (!def.loaded || def.mask.getSize().x == 0) continue;
        const sf::Vector2f local = worldTransform(part).getInverse().transformPoint(point);
        if (local.x < 0.0f || local.y < 0.0f) continue;
        const sf::Vector2u pixel(static_cast<unsigned>(local.x), static_cast<unsigned>(local.y));
        if (pixel.x < def.mask.getSize().x && pixel.y < def.mask.getSize().y && def.mask.getPixel(pixel).a > 128)
            return true;
    }
    return false;
}

bool CatRig::isOver(sf::Vector2f point) const {
    for (int part = 0; part < PartCount; ++part) {
        const PartDef& def = m_parts[part];
        if (part == Umbrella || !def.loaded || !m_pose[part].visible || def.mask.getSize().x == 0) continue;
        const sf::Vector2f local = worldTransform(part).getInverse().transformPoint(point);
        if (local.x < 0.0f || local.y < 0.0f) continue;
        const sf::Vector2u pixel(static_cast<unsigned>(local.x), static_cast<unsigned>(local.y));
        if (pixel.x < def.mask.getSize().x && pixel.y < def.mask.getSize().y && def.mask.getPixel(pixel).a > 128)
            return true;
    }
    return false;
}

// The grooming paw, raised in front of the chest to the face: its foreleg
// rises from where the paw sits on the ground, then the paw; while it licks,
// the tongue shows over the paw
void CatRig::drawGroomPaw(sf::RenderTarget& target, const sf::Transform& base) const {
    const Part paw = (m_groomSide == 0) ? PawLeft : PawRight;
    const sf::RenderStates states(base);
    // From the elbow, on the chest at that side
    const float side = (m_groomSide == 0) ? -1.0f : 1.0f;
    const sf::Vector2f from = worldTransform(Body).transformPoint({115.0f + side * 46.0f, 132.0f});
    const sf::Vector2f to   = worldTransform(paw).transformPoint({32.0f, 28.0f});
    sf::Vector2f along = to - from;
    const float len = std::hypot(along.x, along.y);
    if (len > 8.0f) {
        along /= len;
        auto tube = [&](float width, sf::Color color) {
            sf::RectangleShape leg({len, width});
            leg.setOrigin({0.0f, width / 2});
            leg.setPosition(from);
            leg.setRotation(sf::radians(std::atan2(along.y, along.x)));
            leg.setFillColor(color);
            target.draw(leg, states);
            for (sf::Vector2f end : {from, to}) {
                sf::CircleShape cap(width / 2);
                cap.setOrigin({width / 2, width / 2});
                cap.setPosition(end);
                cap.setFillColor(color);
                target.draw(cap, states);
            }
        };
        constexpr float FILL = 30.0f;
        tube(FILL + 2.0f * LINE * 0.86f, m_coat.line);
        tube(FILL, m_coat.legs);
    }
    // Once it's up, the paw turns to show its pads, toes up toward the face;
    // lifting off and setting down it's still the ordinary front view
    const float raised = std::hypot(m_groomX.value, m_groomY.value) / 60.0f;
    if (raised > 0.3f && m_padTexture.getSize().x > 0) {
        sf::Transform t = base;
        t.translate(to).rotate(sf::degrees(m_pose[paw].rotation)).translate({-32.0f, -34.0f});
        target.draw(sf::Sprite(m_padTexture), sf::RenderStates(t));
    } else {
        sf::RenderStates pawStates(base * worldTransform(paw));
        target.draw(sf::Sprite(m_parts[paw].texture), pawStates);
    }
    if (m_pose[Tongue].visible && m_parts[Tongue].loaded) {
        sf::RenderStates tongueStates(base * worldTransform(Tongue));
        target.draw(sf::Sprite(m_parts[Tongue].texture), tongueStates);
    }
}

// A heavy drip from the leaf plopped down right beside it: the ears go flat
// at once (and stay back a moment), with a blink and a little duck
void CatRig::dripStartle() {
    if (m_sleepAmount > 0.8f) return;                 // Sleeps through it
    if (m_time - m_dripStartleAt < 10.0f) return;     // Just had one: used to it for a while
    m_dripStartleAt = m_time;
    m_dripTime = 1.3f;
    m_earLeft.kick(-520.0f);
    m_earRight.kick(520.0f);
    m_headBob.kick(55.0f);
    m_squash.kick(-0.8f);
    m_blinkTimer = 0.0f;
    m_whisker[0].kick(-160.0f);
    m_whisker[1].kick(160.0f);
}

// =============================================================================
// Collar Name Tag
// =============================================================================

/**
 *  The name tag hangs from the front of the collar like a little pendulum. Where
 * the collar goes (breathing, a squash from a pet, a swipe, a pounce, the
 * swing as it's carried) pushes it about: sideways jerks swing it, and a bump
 * up or down sets it wobbling; then it swings back and settles.
 */
void CatRig::updateTag(float dt) {
    if (!m_builtIn || !m_collar || dt <= 0.0f) { m_tagFrames = 0; return; }
    // Where the collar's front is, as drawn (including the swing while carried)
    sf::Vector2f p = worldTransform(Body).transformPoint({115.0f, COLLAR_Y + 4.0f});
    if (std::abs(m_swing.value) > 0.001f) {
        sf::Transform swing;
        swing.rotate(sf::degrees(m_swing.value), m_hangPivot);
        p = swing.transformPoint(p);
    }
    const sf::Vector2f vel = (m_tagFrames > 0) ? (p - m_tagPrevPos) / dt : sf::Vector2f{};
    const sf::Vector2f acc = (m_tagFrames > 1) ? (vel - m_tagPrevVel) / dt : sf::Vector2f{};
    m_tagPrevPos = p;
    m_tagPrevVel = vel;
    m_tagFrames  = std::min(m_tagFrames + 1, 2);

    // Swings back from its collar's sideways jerks (and hangs down again); a bump
    // up or down sets it wobbling one way or the other
    const float wobble = (std::sin(37.0f * m_time) < 0.0f) ? -1.0f : 1.0f;
    m_tagSwing.kick((-acc.x * 1.5f + wobble * std::abs(acc.y) * 0.15f) * dt);
    m_tagSwing.update(0.0f, 90.0f, 3.2f, dt);
    m_tagSwing.value = std::clamp(m_tagSwing.value, -70.0f, 70.0f);

}

void CatRig::setName(const sf::Font* font, const std::string& name) {
    m_tagFont = font;
    m_tagText.reset();
    const sf::String text = sf::String::fromUtf8(name.begin(), name.end());
    for (char32_t ch : text) {                       // Its first letter, as a capital
        if (ch == U' ' || ch == U'\t') continue;
        if (!font) break;
        if (ch < 0x10000) ch = static_cast<char32_t>(std::towupper(static_cast<wint_t>(ch)));
        // Drawn large and scaled down, so the letter stays crisp; built once, here
        constexpr unsigned SIZE = 64;
        m_tagText.emplace(*font, sf::String(ch), SIZE);
        m_tagText->setStyle(sf::Text::Bold);
        m_tagText->setFillColor(m_collar ? ShapeArt::opposite(*m_collar, 0.24f) : sf::Color{150, 98, 34});   // The collar's opposite colour
        const sf::FloatRect box = m_tagText->getLocalBounds();
        const float fit = (TAG_RADIUS * 1.15f) / std::max(box.size.x, box.size.y);
        m_tagText->setOrigin(box.position + box.size / 2.0f);
        m_tagText->setScale({fit, fit});
        m_tagText->setPosition({0.0f, TAG_RADIUS + 4.0f});
        break;
    }
}

/**
 *  A round gold name tag on a little ring, engraved with the cat's initial
 * (or a paw print), hanging from the collar's front (it keeps hanging down
 * as the body tilts).
 */
void CatRig::drawTag(sf::RenderTarget& target, const sf::Transform& base) const {
    if (!m_builtIn || !m_collar) return;
    const float bodyTurn = m_parts[Body].restRotation + m_pose[Body].rotation;
    sf::Transform t = base * worldTransform(Body);
    t.translate({115.0f, COLLAR_Y + 4.0f});
    t.rotate(sf::degrees(m_tagSwing.value - bodyTurn));
    const sf::Color line = m_coat.line, gold{246, 198, 72}, rim{226, 168, 54}, engraving{150, 98, 34}, shine{255, 240, 190};
    Mesh& mesh = m_tagMesh;
    mesh.clear();
    const sf::Vector2f centre{0.0f, TAG_RADIUS + 4.0f};
    mesh.circle({0.0f, 1.0f}, 5.5f, line, 40);                       // The ring it hangs from
    mesh.circle({0.0f, 1.0f}, 2.5f, *m_collar, 40);
    mesh.circle(centre, TAG_RADIUS + 3.5f, line, 40);
    mesh.circle(centre, TAG_RADIUS, rim, 40);
    mesh.circle(centre, TAG_RADIUS - 2.5f, gold, 40);
    if (!m_tagText) {                                                 // No name: a paw print
        mesh.circle(centre + sf::Vector2f{0.0f, 2.5f}, 4.6f, engraving, 40);
        for (sf::Vector2f toe : {sf::Vector2f{-5.2f, -3.0f}, sf::Vector2f{-1.8f, -6.0f}, sf::Vector2f{1.8f, -6.0f}, sf::Vector2f{5.2f, -3.0f}})
            mesh.circle(centre + toe, 1.9f, engraving, 40);
    }
    mesh.draw(target, sf::RenderStates(t));
    mesh.clear();
    if (m_tagText) target.draw(*m_tagText, sf::RenderStates(t));
    mesh.circle(centre + sf::Vector2f{-TAG_RADIUS * 0.55f, -TAG_RADIUS * 0.5f}, 2.2f, shine, 40);
    mesh.draw(target, sf::RenderStates(t));
}

bool CatRig::eat(sf::Vector2f target) {
    if (m_groomTime >= 0.0f || m_eatScoop || !swat(target)) return false;
    m_eatScoop = true;
    m_hasTreat = false;
    return true;
}

bool CatRig::takeTreat() {
    if (!m_eatScoop || m_hasTreat || m_batSide < 0) return false;
    m_hasTreat = true;
    return true;
}

std::optional<sf::Vector2f> CatRig::treatPoint() const {
    if (!m_hasTreat) return std::nullopt;
    const int side = m_groomEat ? m_groomSide : m_batSide;
    if (side < 0) return std::nullopt;
    return worldTransform(side == 0 ? PawLeft : PawRight).transformPoint({32.0f, 24.0f});
}

bool CatRig::zoomies() {
    if (!m_builtIn || m_zoomTime >= 0.0f || m_sleepAmount > 0.2f || m_held > 0.05f || m_batSide >= 0 ||
        m_groomTime >= 0.0f || m_rollTime >= 0.0f || m_reachTime >= 0.0f || m_curl > 0.05f) return false;
    m_zoomTime = 0.0f;
    thunder();   // Puffed up, ears back, eyes wide
    m_kneadTime = std::min(m_kneadTime, 0.0f);
    return true;
}

void CatRig::hearTyping() {
    if (m_sleepAmount > 0.3f || m_held > 0.05f) return;
    auto uniform = [this](float lo, float hi) { return std::uniform_real_distribution<float>(lo, hi)(m_rng); };
    if (uniform(0.0f, 1.0f) < 0.5f) m_earLeft.kick(uniform(260.0f, 360.0f));    // (Inward: pricked toward the sound)
    else                            m_earRight.kick(-uniform(260.0f, 360.0f));
    if (m_attention < 0.3f && uniform(0.0f, 1.0f) < 0.6f) {                     // A glance down at the keys
        m_glance      = {uniform(-0.25f, 0.25f), uniform(0.6f, 0.9f)};
        m_glanceTimer = uniform(0.8f, 1.6f);
    }
}

// =============================================================================
// Seasonal Accessories
// =============================================================================

namespace {
    // A tapering tube along a curve (quadratic Bezier a-ctrl-b), widths from w0 at a
    // to w1 at b, as convex quads: outlines of all of them first, then all the
    // fills, so the pieces read as one smooth shape
    void drawTaper(sf::RenderTarget& rt, sf::Vector2f a, sf::Vector2f ctrl, sf::Vector2f b, float w0, float w1, sf::Color fill) {
        constexpr int N = 14;
        std::vector<sf::Vector2f> left, right;
        for (int i = 0; i <= N; ++i) {
            const float t = static_cast<float>(i) / N, u = 1.0f - t;
            const sf::Vector2f p = a * (u * u) + ctrl * (2.0f * u * t) + b * (t * t);
            sf::Vector2f d = (ctrl - a) * (2.0f * u) + (b - ctrl) * (2.0f * t);
            const float len = std::max(1e-4f, std::hypot(d.x, d.y));
            const sf::Vector2f n{-d.y / len, d.x / len};
            const float w = (w0 + (w1 - w0) * t) / 2.0f;
            left.push_back(p + n * w);
            right.push_back(p - n * w);
        }
        for (int pass = 0; pass < 2; ++pass)
            for (int i = 0; i < N; ++i)
                drawConvex(rt, {left[i], left[i + 1], right[i + 1], right[i]}, fill, pass == 0 ? LINE : 0.0f);
    }

    // A little five-petal flower
    void drawFlower(sf::RenderTarget& rt, sf::Vector2f c, float r, sf::Color petals, float turn) {
        for (int k = 0; k < 5; ++k) {
            const float a = turn + 2.0f * PI * k / 5.0f;
            drawEllipse(rt, c + r * sf::Vector2f{std::cos(a), std::sin(a)}, {r * 0.75f, r * 0.75f}, petals, 3.5f);
        }
        drawEllipse(rt, c, {r * 0.55f, r * 0.55f}, {255, 210, 90}, 3.0f);
    }

}

/**
 *  Draws the chosen hat and scarf once, into textures (in the coat's outline
 * colour), for draw() to put on the head and round the neck.
 */
void CatRig::buildAccessories() {
    m_hatTexture.reset();
    m_scarfTexture.reset();
    if (!m_builtIn) return;
    const sf::Color savedEdge = edgeColor;
    edgeColor = m_coat.line;
    auto at = [](float x, float y) { return sf::Vector2f{x, y} - HAT_OFFSET; };   // Head art px -> texture px

    if (m_hat != Accessory::None) {
        sf::Texture tex;
        const bool ok = render(HAT_SIZE, tex, [&](sf::RenderTarget& rt) {
            switch (m_hat) {
            case Accessory::SantaHat: {
                // A red cap flopping over to the right, a fluffy white brim, and a pom-pom
                const sf::Color red{214, 50, 58}, fur{252, 249, 242};
                // Two convex pieces (outlines of both, then both fills, so they read as one): the cap, and its floppy end
                std::vector<sf::Vector2f> cap, flop;
                for (int i = 0; i <= 32; ++i) {   // A dome leaning to the right
                    const float a = PI + PI * i / 32.0f;
                    const float y = 44.0f + 94.0f * std::sin(a);
                    cap.push_back(at(145.0f + 62.0f * std::cos(a) + 0.3f * (44.0f - y), y));
                }
                const float tilt = 18.0f * PI / 180.0f;
                for (int i = 0; i < 36; ++i) {   // ...and its end flopping over, down to the pom-pom
                    const float a = 2.0f * PI * i / 36.0f;
                    const sf::Vector2f e{40.0f * std::cos(a), 16.0f * std::sin(a)};
                    flop.push_back(at(190.0f + e.x * std::cos(tilt) - e.y * std::sin(tilt), -40.0f + e.x * std::sin(tilt) + e.y * std::cos(tilt)));
                }
                for (int pass = 0; pass < 2; ++pass) {
                    drawConvex(rt, cap, red, pass == 0 ? LINE : 0.0f);
                    drawConvex(rt, flop, red, pass == 0 ? LINE : 0.0f);
                }
                drawEllipse(rt, at(228, -28), {24, 24}, fur);
                drawRoundedRect(rt, at(80, 22), {130, 36}, 18.0f, fur);
                break;
            }
            case Accessory::WitchHat: {
                // A wide brim, a tall pointed crown bending back a little, an orange band
                const sf::Color hat{78, 56, 112}, band{242, 142, 52}, buckle{255, 214, 90};
                drawEllipse(rt, at(145, 42), {96, 18}, hat);
                drawTaper(rt, at(145, 40), at(142, -30), at(178, -100), 98.0f, 12.0f, hat);
                drawConvex(rt, {at(98, 38), at(192, 38), at(189, 18), at(101, 18)}, band, LINE);
                drawRoundedRect(rt, at(136, 18), {20, 20}, 4.0f, buckle);
                break;
            }
            case Accessory::FlowerCrown: {
                // Flowers and leaves round the top of its head, from ear to ear
                const sf::Color leaf{112, 178, 92};
                const sf::Color colours[] = {{255, 172, 192}, {255, 250, 240}, {204, 176, 244}};
                for (int i = 0; i < 8; ++i) {   // Leaves first, peeking out between the flowers
                    const float a = (200.0f + 140.0f * (i + 0.5f) / 7.0f) * PI / 180.0f;
                    const sf::Vector2f p = at(145 + 118 * std::cos(a), 132 + 94 * std::sin(a));
                    const sf::Vector2f along{-std::sin(a), std::cos(a)}, out{std::cos(a), std::sin(a)};
                    drawConvex(rt, {p - along * 13.0f, p + out * 7.0f, p + along * 13.0f, p - out * 7.0f}, leaf, 3.5f);
                }
                for (int i = 0; i < 7; ++i) {
                    const float a = (200.0f + 140.0f * i / 6.0f) * PI / 180.0f;
                    drawFlower(rt, at(145 + 118 * std::cos(a), 132 + 94 * std::sin(a)), 11.0f, colours[i % 3], 0.4f * i);
                }
                break;
            }
            case Accessory::None: break;
            }
        });
        if (ok) m_hatTexture = std::move(tex);
    }

    if (m_scarf) {
        // A knitted scarf round its neck, over the collar, in the collar's colour (red without
        // one), striped, one end hanging down its chest with a fringe
        const sf::Color wool = m_collar.value_or(sf::Color{214, 50, 58});
        const sf::Color stripe = ShapeArt::luminance(wool) > 0.6f ? sf::Color{120, 90, 80} : sf::Color{252, 249, 242};
        sf::Texture tex;
        const bool ok = render(m_parts[Body].texture.getSize(), tex, [&](sf::RenderTarget& rt) {
            std::vector<sf::Vector2f> band;
            for (int i = 0; i <= 24; ++i) {
                const float u = -1.0f + 2.0f * i / 24.0f;
                band.push_back({115.0f + 56.0f * u, COLLAR_Y + 4.0f - 13.0f * u * u});
            }
            // The hanging end, under the wrap
            drawTaper(rt, {146, 64}, {154, 100}, {150, 132}, 30.0f, 28.0f, wool);
            for (float y : {84.0f, 104.0f}) drawStroke(rt, {{137, y}, {164, y + 1.0f}}, 5.0f, stripe);
            for (float x : {139.0f, 146.0f, 153.0f, 160.0f}) drawStroke(rt, {{x, 146}, {x, 156}}, 4.0f, wool);
            // The wrap round the neck, with a few knit stripes across it
            drawStroke(rt, band, 34.0f, m_coat.line);
            drawStroke(rt, band, 27.0f, wool);
            for (float u : {-0.6f, -0.2f, 0.2f, 0.6f}) {
                const float x = 115.0f + 56.0f * u, y = COLLAR_Y + 4.0f - 13.0f * u * u;
                drawStroke(rt, {{x - 2.0f * u, y - 9.0f}, {x + 2.0f * u, y + 9.0f}}, 4.5f, stripe);
            }
        });
        if (ok) m_scarfTexture = std::move(tex);
    }
    edgeColor = savedEdge;
}

void CatRig::setAccessories(Accessory hat, bool scarf) {
    if (hat == m_hat && scarf == m_scarf) return;
    m_hat   = hat;
    m_scarf = scarf;
    buildAccessories();
}
