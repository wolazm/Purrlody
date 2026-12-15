#pragma once
#include <SFML/Graphics.hpp>
#include <array>
#include <optional>
#include <random>
#include <string>
#include <vector>
#include "Mesh.hpp"

// ============================================================================
// CatRig: the cat as separate parts (body, head, ears, eyes, tail...) moved by
// code every frame, instead of a sprite sheet of fixed poses.
//
// Custom art can come from assets/cat/rig.ini (+ one transparent PNG per part). Without
// that file (the normal case), the built-in cat is drawn in code from shapes.
// Rig coordinates are art pixels; the rig is shown at Config::SCALE_FACTOR.
// ============================================================================
class CatRig {
public:
    enum Part {
        Tail, TailMid, TailMid2, TailMid3, TailMid4, TailMid5, TailMid6,
        TailMid7, TailMid8, TailMid9, TailMid10, TailTip,
        Body, PawLeft, PawRight, Head, EarLeft, EarRight, WhiskersLeft, WhiskersRight,
        Mouth, MouthOpen, Tongue,
        Eyes, Pupils, EyesHalf, EyesClosed, Umbrella,
        PartCount
    };

    // The tail's pieces from base to tip (a rig.ini tail may use just tail and tail_tip)
    static constexpr int  TAIL_SEGMENTS = 12;
    static constexpr Part TAIL_PARTS[TAIL_SEGMENTS] = {
        Tail, TailMid, TailMid2, TailMid3, TailMid4, TailMid5, TailMid6,
        TailMid7, TailMid8, TailMid9, TailMid10, TailTip};

    // What the cat reacts to, gathered by DesktopCompanion each frame
    struct Inputs {
        bool  musicActive = false;
        float audioEnergy = 0.0f;           // Smoothed loudness, roughly 0..0.3
        bool  beat        = false;          // A beat was detected this frame
        bool  raining     = false;
        bool  sleepy      = false;          // User idle, no music
        std::optional<sf::Vector2f> lookAt; // Cursor in rig coordinates (art px)
        bool  cursorActive = false;         // The cursor moved recently (catches the cat's attention)
        std::optional<sf::Vector2f> watchPoint; // Something to watch while the cursor is idle (a music note), rig coordinates
        bool  purring     = false;          // Purring (the mouse is over it): eyes close happily
        float voice       = 0.0f;           // Meowing: how open the mouth is, 0..1, following the sound
        float jitter      = 0.0f;           // 0..1 how fast and zig-zaggy the cursor is moving (prey!)
        bool  held        = false;          // Picked up and being carried (its window dragged)
        sf::Vector2f carryVelocity;         // How fast it is being carried, window px/s
        std::optional<sf::Vector2f> grabPoint; // Where it is held, rig coordinates (it swings from there)
        bool  loaf        = false;          // Settled in a loaf, paws tucked and tail wrapped, but awake (keeping you company while you focus)
        bool  basking     = false;          // A sunny day: eyes drift shut contentedly, chin up, ears soft
        bool  loud        = false;          // Music playing very loud: ears flat, and now and then a paw over an ear
        bool  lateNight   = false;          // Late at night: it yawns now and then even awake
    };

    // Loads custom art from a folder's rig.ini, or draws the built-in cat when there is none.
    // Returns false only when a rig.ini exists but is unusable.
    bool load(const std::string& folder);

    // Fur colours of the built-in cat
    struct Coat {
        struct Patch { sf::Vector2f centre, radii; sf::Color color; };   // A patch of colour (calico), in its part's art px
        sf::Color body, head, earLeft, earRight, tail, legs;   // Main fur of each part
        sf::Color light;                                       // Paws, and the chest, muzzle and tail tip where they show
        bool      chest = true, muzzle = true, tailTip = true;
        sf::Color stripe;
        bool      headStripes = false, tailStripes = false;
        sf::Color line;                                        // Outlines
        sf::Color eyeLine, whisker, mouth, toe;                // Lines drawn over the fur (light ones on dark fur)
        std::vector<Patch> bodyPatches, headPatches;
        bool      bodyStripes = false;                         // Tabby stripes down its sides
        sf::Color eyes = sf::Color::White;                     // Colour of the eyes around the pupils
    };
    // tabby (orange, the default), black, calico, tuxedo or torbie (brown tabby with ginger patches)
    static Coat coatNamed(const std::string& name);
    // Changes the built-in cat's coat, redrawing it (custom art keeps its own)
    void setCoat(const Coat& coat);
    const Coat& coat() const { return m_coat; }
    // A collar (built-in cat), with a name tag hanging at the front that swings as
    // it moves; nullopt = no collar
    void setCollar(std::optional<sf::Color> color);
    // The name on its tag (UTF-8): the tag shows its initial, or a paw print with no
    // name (or no font). The font must outlive the rig
    void setName(const sf::Font* font, const std::string& name);
    // Seasonal outfits (built-in cat): a hat, and a scarf round its neck
    enum class Accessory { None, SantaHat, WitchHat, FlowerCrown };
    void setAccessories(Accessory hat, bool scarf);

    void update(float dt, const Inputs& in);
    void draw(sf::RenderTarget& target, sf::RenderStates states) const;

    // Click reaction: squash, head tilt, and a little meow of the mouth
    // (unless a meow sound plays: then Inputs::voice moves it). Clicks in a
    // row make it more and more pleased (a happy wiggle, kneading, flopping
    // on its side); too many and it gets grumpy: then it returns false (no
    // meow, no purr for a moment)
    bool pet(bool withVoice = false);

    // 0..1 how pleased it is from a streak of pets (louder, slower purr)
    float pleased() const { return m_pleased; }
    // Seconds more it's in a grumpy mood (from being over-petted)
    float grumpy() const { return m_grumpyTime; }

    // 0 = wide awake, 1 = fully asleep (eases between the two)
    float sleepAmount() const { return m_sleepAmount; }
    // 0..1 curled up in a deep sleep (lower, tail wrapped round its paws)
    float curl() const { return m_curl; }
    // Just above its right ear, rig coordinates: where its sleepy "z"s rise from
    sf::Vector2f snoozePoint() const;

    // Canvas in art pixels; the ground point is where the body pivot stands
    sf::Vector2f canvasSize() const { return m_canvas; }
    sf::Vector2f groundPoint() const { return m_ground; }
    bool usingBuiltInArt() const { return m_builtIn; }

    // Top surface hit by rain at canvas x (umbrella while raining, else head)
    std::optional<float> rainSurfaceY(float x) const;

    // Head and ears at their current pose, canvas art px (for placing UI over the head)
    sf::FloatRect headBounds() const;

    // Whether a point (canvas art px) is on the cat itself: its drawn pixels,
    // not the empty space around it or the rain leaf
    bool isOver(sf::Vector2f point) const;

    // Batting at things (music notes) with a front paw, built-in cat only.
    // canReach: whether a point (canvas art px) is within a paw's swipe.
    // bat: swipes at it (false if busy, sleepy or out of reach).
    // batStrike: while the swipe can hit, the paw's centre and radius (art px)
    bool canReach(sf::Vector2f point) const;
    // Still in the middle of something that moves on its own (a swipe, a pounce, big pupils)
    bool busy() const {
        return m_batSide >= 0 || m_pounceTime >= 0.0f || m_dilate > 0.01f || m_hunt > 0.01f ||
               m_rollTime >= 0.0f || m_happyWiggle >= 0.0f || m_grumpyTime > 0.0f || m_groomTime >= 0.0f ||
               m_dripTime > 0.0f || m_held > 0.001f || m_shakeTime >= 0.0f || m_reachTime >= 0.0f || m_puffTime >= 0.0f || m_zoomTime >= 0.0f || std::abs(m_swing.value) > 0.05f;
    }
    bool bat(sf::Vector2f target);
    // The same swipe low along the ground (at a ball of yarn): canSwat says whether
    // a point (canvas art px) is down by its paws and within a swipe
    bool canSwat(sf::Vector2f point) const;
    bool swat(sf::Vector2f target);
    // Fishing a treat out of its bowl: the same low swipe at it (false if it can't
    // right now); takeTreat() as the paw gets there (true if this was that swipe),
    // and it brings the treat up to its mouth and eats it. While it holds it,
    // treatPoint() is the paw's pad, rig coordinates
    bool eat(sf::Vector2f target);
    bool takeTreat();
    std::optional<sf::Vector2f> treatPoint() const;
    bool eating() const { return m_eatScoop || m_groomEat; }
    // True once, as a treat goes into its mouth (the chewing starts)
    bool takeAte() { const bool ate = m_justAte; m_justAte = false; return ate; }
    // Reaches a front paw up toward a point (however far: it only shows the way) and taps
    // at it a few times, pads out; false if it's busy with its paws
    bool reachToward(sf::Vector2f point);
    // Evening zoomies: a crouch, then a mad dash left and right across its window
    // and back, puffed up with its ears back; false if it's busy or sleepy
    bool zoomies();
    // Hears you typing fast: an ear flicks and it glances down toward the keyboard
    void hearTyping();
    // A big stretch, up tall and back down, with a yawn
    void stretch() { m_stretchTime = 0.0f; m_yawnTime = 0.0f; }
    // A new song came on: ears flick, a curious glance and head tilt, and for a
    // few seconds the tail tip flicks on the beat
    void noticeSong();
    // A thunderclap: it puffs up (fur and tail fluffed, ears flat, eyes wide) for a few seconds
    void thunder();
    // Shakes its head (snow on its ears); false if asleep, carried or already shaking
    bool shakeOff();
    // The head's transform, rig coordinates (things resting on its head move with it)
    sf::Transform headTransform() const { return worldTransform(Head); }
    // Whether a point (rig coordinates) is on its head or ears
    bool isOverHead(sf::Vector2f point) const;
    std::optional<std::pair<sf::Vector2f, float>> batStrike() const;

    // A heavy drip from the leaf plopped down right beside it: ears flatten
    void dripStartle();

    // The wind blowing the built-in rain plant, -1..1 (+ = toward the right; 0 for custom art)
    float wind() const { return m_gust; }
    // Tip of the built-in rain leaf, canvas art px, while it is up (drops run off it)
    std::optional<sf::Vector2f> leafTip() const;

private:
    struct PartDef {
        sf::Texture  texture;
        bool         loaded = false;
        int          parent = -1;      // Part index, -1 = canvas ground
        sf::Vector2f attach;           // Point in the parent's image (or canvas offset from ground)
        sf::Vector2f pivot;            // Point in this image placed on the attach point
        float        restRotation = 0.0f; // Degrees; the pose the motion sways around
        int          z = 0;            // Draw order, low first
        // Optional layer drawn beneath every part's main texture in its group: all
        // outline layers go down first, so chained parts (the tail) read as one shape
        std::optional<sf::Texture> outlineLayer;
        // Optional layer drawn after the whole group's main textures (the tail's
        // stripes, which the next piece's rounded end would otherwise cover)
        std::optional<sf::Texture> detailLayer;
        sf::Image    mask;             // Copy of the texture, for "is the mouse over the cat"
    };

    struct Pose {                      // Animated offsets, recomputed every update
        float        rotation = 0.0f;  // Degrees
        sf::Vector2f scale{1.0f, 1.0f};
        sf::Vector2f offset;           // Art px, in the parent's space
        bool         visible = true;
    };

    bool loadFromFile(const std::string& folder);
    void buildBuiltInCat();
    void refreshMasks();   // Copies of the textures, for "is the mouse over the cat"
    sf::Transform worldTransform(int part) const;
    sf::FloatRect worldBounds(int part) const;
    void drawBuiltInTail(sf::RenderTarget& target, const sf::Transform& base, float from = 0.0f,
                         int firstStripe = 0) const;   // from > 0: only from that joint out; stripes from that piece on

    // A leaf of the built-in rain plant, in canvas art px
    struct LeafShape {
        std::vector<sf::Vector2f> mid, up, down;   // Midrib, upper and lower edges, base to tip
        std::vector<float>        half;            // Half-width along the midrib
    };
    static LeafShape leafShape(sf::Vector2f base, sf::Vector2f ctrl, sf::Vector2f tip, float width);
    void updateBuiltInLeaf(float dt, bool raining);
    void drawBuiltInLeaf(sf::RenderTarget& target, const sf::Transform& base) const;

    std::array<PartDef, PartCount> m_parts;
    std::array<Pose, PartCount>    m_pose;
    std::array<int, PartCount>     m_drawOrder{};

    sf::Vector2f m_canvas{520.0f, 480.0f};
    sf::Vector2f m_ground{260.0f, 470.0f};
    bool         m_builtIn = false;
    Coat         m_coat    = coatNamed("tabby");
    std::optional<sf::Color> m_collar;
    const sf::Font*          m_tagFont = nullptr;
    std::optional<sf::Text>  m_tagText;         // Its initial, engraved on the tag (none: a paw print)
    mutable Mesh             m_tagMesh;         // Reused to draw the tag
    Accessory                m_hat   = Accessory::None;
    bool                     m_scarf = false;
    std::optional<sf::Texture> m_hatTexture, m_scarfTexture;   // Drawn once by buildAccessories

    // A damped spring: chases its target with a little overshoot and settle,
    // which is what makes the motion feel soft and alive. kick() adds a push.
    struct Spring {
        float value    = 0.0f;
        float velocity = 0.0f;
        void update(float target, float stiffness, float damping, float dt);
        void kick(float push) { velocity += push; }
    };

    // Motion state
    std::mt19937 m_rng{std::random_device{}()};
    float m_time          = 0.0f;
    float m_blinkTimer    = 3.0f;      // Until the next blink starts
    float m_blinkPhase    = -1.0f;     // <0 = eyes open; else seconds into the blink
    bool  m_doubleBlink   = false;
    float m_slowBlinkTimer = 20.0f;    // Until the next contented slow blink
    float m_slowBlinkPhase = -1.0f;
    float m_earTimer      = 5.0f;      // Until the next ear twitch
    float m_earListen[2]      = {0.0f, 0.0f};   // Degrees each ear has swivelled outward to listen
    float m_earListenTimer[2] = {2.0f, 4.5f};   // Until each ear swivels again
    float m_earSecondFlick[2] = {-1.0f, -1.0f}; // Seconds until a double twitch's second flick, <0 = none
    float m_tailPhase     = 0.0f;      // Sway phase; advances at a drifting speed
    float m_attention     = 0.0f;      // 1 = watching the cursor, 0 = looking around on its own
    sf::Vector2f m_glance;             // Where it's looking on its own, -1..1 each way
    float m_glanceTimer   = 2.0f;      // Until it glances somewhere new
    float m_curiousTilt   = 0.0f;      // Degrees; the occasional cute head tilt
    // Keeping time: a steady pulse locked to the detected beats
    float m_beatPeriod    = 0.55f;     // Seconds per beat (the tempo it has picked up)
    float m_beatPhase     = 0.0f;      // 0..1 through the current beat, 0 = on the beat
    int   m_beatCount     = 0;         // Beats counted (for the two-beat sway and half-time bob)
    float m_sinceBeat     = 10.0f;     // Seconds since the last detected beat
    float m_beatLock      = 0.0f;      // 0..1 how sure it is of the beat
    float m_groove        = 0.0f;      // 0..1 how much it is grooving (eases in and out)
    std::array<float, 8> m_beatIntervals{};
    int   m_beatIntervalCount = 0;
    float m_nodTimer      = 6.0f;      // Until the next nod while dozing off
    float m_breathPhase   = 0.0f;      // 0..1 through the current breath
    bool  m_sighBreath    = false;     // This breath is a deep sigh
    float m_sighTimer     = 25.0f;     // Until the next sigh
    float m_shiftTimer    = 6.0f;      // Until it shifts its weight
    float m_shiftLean     = 0.0f;      // Degrees it's settled leaning
    float m_stretchTime   = -1.0f;     // Seconds into a wake-up stretch, -1 = none
    bool  m_wasAsleep     = false;
    float m_tipFlickTimer = 4.0f;      // Until the tail tip's next little flick
    float m_petTimer      = 0.0f;      // Happy head tilt after a pet
    float m_bliss         = 0.0f;      // 0..1 how blissed out it is while purring
    float m_purringFor    = 0.0f;      // Seconds it has been purring
    float m_content       = 0.0f;      // 0..1 relaxed posture (tilt, ears) for the whole purr
    float m_blissTimer    = 0.0f;      // Until the eyes next drift shut or open while purring
    bool  m_blissClosed   = false;     // In a closed-eyes stretch of the purr
    int   m_petStreak     = 0;         // Clicks in a row (each soon after the last)
    float m_lastPetAt     = -10.0f;    // m_time of the last pet
    float m_pleased       = 0.0f;      // 0..1 built up by a streak of pets, fades after
    float m_grumpyTime    = 0.0f;      // Seconds left of being grumpy
    float m_happyWiggle   = -1.0f;     // Seconds into a happy wiggle, <0 = none
    float m_rollTime      = -1.0f;     // Seconds into flopping on its side, <0 = none
    float m_rollSide      = -1.0f;     // Which side it flops onto: -1 left, +1 right
    float m_windSquint    = 0.0f;      // 0..1 squinting into a strong gust
    float m_prevGust      = 0.0f;      // Last frame's wind, to catch a gust picking up
    float m_dripTime      = 0.0f;      // Seconds left of ears flat from a drip's plop
    float m_dripStartleAt = -100.0f;   // m_time of the last drip startle
    float m_hunt          = 0.0f;      // 0..1 worked up by a jittery cursor: crouched, watching it
    float m_dilate        = 0.0f;      // 0..1 how big the pupils are (excited)
    float m_stalkTime     = 0.0f;      // Seconds it has been crouched, wiggling, before the pounce
    float m_stalkNeed     = 1.2f;      // How long this wiggle lasts before it pounces
    float m_pounceTime    = -1.0f;     // Seconds into a pounce, <0 = none
    float m_pounceRest    = 0.0f;      // Until it may pounce again
    std::array<sf::Vector2f, 2> m_pupilCentre{};   // Each pupil's centre in the pupils image (it dilates around it)
    float m_energy        = 0.0f;      // Music energy, eased so changes blend in
    float m_sleepAmount   = 0.0f;      // Eases 0 (awake) .. 1 (asleep)
    float m_asleepFor     = 0.0f;      // Seconds it has been fully asleep
    float m_curl          = 0.0f;      // 0..1 curled up in a loaf, tail wrapped round its paws (deep asleep)
    float m_reachTime     = -1.0f;     // Seconds into reaching up and tapping toward something, <0 = none
    float m_songTime      = -1.0f;     // Seconds since a new song came on (flicks its tail tip on the beat for a while), <0 = none
    float m_songFlickDir  = 1.0f;      // Alternates each beat
    float m_bask          = 0.0f;      // 0..1 basking in the sun
    bool  m_baskClosed    = false;     // In an eyes-shut spell of it
    float m_baskTimer     = 2.0f;
    float m_puffTime      = -1.0f;     // Seconds since a thunderclap made it puff up, <0 = none
    float m_puff          = 0.0f;      // 0..1 how puffed up it is (the tail is drawn thicker)
    float m_zoomTime      = -1.0f;     // Seconds into a burst of zoomies, <0 = none
    sf::Vector2f m_dash;               // How far it has run from its spot (zoomies), art px
    sf::Vector2f m_reachDir;           // Which way it reaches (unit, up)
    float m_held          = 0.0f;      // 0..1 dangling, picked up
    bool  m_wasHeld       = false;
    float m_shakeTime     = -1.0f;     // Seconds since it was set down (lands, then shakes itself), <0 = none
    sf::Vector2f m_hangPivot;          // Where it hangs from while carried, rig coordinates
    Spring m_swing;                    // Degrees it swings from there, trailing behind the way it is carried
    // The collar's name tag: a little pendulum (degrees from hanging straight down) pushed
    // about by how its collar moves
    Spring       m_tagSwing;
    sf::Vector2f m_tagPrevPos, m_tagPrevVel;
    int          m_tagFrames   = 0;      // Frames of history (none yet: no jolt from a standing start)
    sf::Vector2f m_microFlick;         // Tiny gaze offset while holding a look, art px
    float m_microTimer    = 0.5f;      // Until the next tiny flick

    Spring m_squash;                   // Body squash (-) / stretch (+)
    Spring m_headBob;                  // Head dip, art px (+ = down)
    Spring m_headTilt;                 // Degrees
    Spring m_headSide;                 // Sideways lean toward where it looks, art px
    Spring m_eyeX, m_eyeY;             // Pupil offset, art px: quick jumps that settle
    Spring m_whisker[2];               // Degrees, + = tips up (left, right)
    float  m_whiskerTwitchTimer = 3.0f;
    float  m_sniffTimer = 5.0f;        // Until the next sniff
    float  m_sniffTime  = -1.0f;       // Seconds into a sniff, -1 = none
    Spring m_mouth;                    // How open the mouth is, 0..1
    Spring m_tongue;                   // How far the tongue is out, 0..1
    float  m_yawnTimer  = 8.0f;        // Until the next yawn while drowsy
    float  m_yawnTime   = -1.0f;       // Seconds into a yawn, -1 = none
    float  m_blepTimer  = 40.0f;       // Until the tongue next pokes out
    float  m_blepTime   = -1.0f;       // Seconds left with the tongue out, -1 = none
    float  m_lickTime   = -1.0f;       // Seconds into a quick lick, -1 = none
    float  m_groomTimer = 12.0f;       // Until it next grooms (licks a paw, wipes its face)
    float  m_groomTime  = -1.0f;       // Seconds into grooming, <0 = none
    int    m_groomSide  = 0;           // Paw it grooms with (0 left, 1 right)
    bool   m_groomEat   = false;       // This time it's a treat on its paw: chewing, not licking
    bool   m_groomCover = false;       // This time it's a paw held over an ear (loud music)
    float  m_loud       = 0.0f;        // 0..1 bothered by loud music
    float  m_coverTimer = 3.0f;        // Until it next covers an ear while it's loud
    bool   m_eatScoop   = false;       // The swipe going is to fish out a treat
    bool   m_hasTreat   = false;       // Holding a treat on its paw
    bool   m_justAte    = false;       // A treat just went in (for takeAte)
    Spring m_groomX, m_groomY;         // That paw's offset from its resting spot, art px
    bool   groomingPaw(int side) const { return m_groomTime >= 0.0f && m_groomSide == side; }
    void   drawGroomPaw(sf::RenderTarget& target, const sf::Transform& base) const;
    Spring m_bodyLean;                 // Degrees, around the feet
    Spring m_pawLift[2];               // Front paws, art px off the ground (- = pressing down)
    Spring m_pawSlide[2];              // Front paws, art px sideways from their spot
    float  m_pawRest[2] = {0.0f, 0.0f}; // Where each paw was last set down, art px sideways
    int    m_pawTapSide     = 0;       // Paw that taps the next beat
    sf::Vector2f m_pawHold[2];         // Lifting a paw: seconds left held up, and how high (art px)
    float  m_pawFidgetTimer = 9.0f;    // Until a paw is next lifted and set down again
    float  m_kneadTimer     = 50.0f;   // Until it next kneads on its own
    float  m_kneadTime      = -1.0f;   // Seconds of kneading left, <= 0 = none
    float  m_kneadPhase     = 0.0f;
    float  m_kneadRest      = 0.0f;    // While purring: until the next bout of kneading may start
    int          m_batSide  = -1;      // Paw swiping (0 left, 1 right), -1 = none
    float        m_batTime  = 0.0f;    // Seconds into the swipe
    sf::Vector2f m_batReach;           // Where the swipe goes, from the paw's resting centre (art px)
    sf::Vector2f m_batPaw;             // Paw's offset from rest right now (art px)
    sf::Texture  m_padTexture;         // Built-in paw seen from underneath (pads), for grooming
    sf::Texture  m_squintTexture;      // Built-in eyes squeezed narrow (into the wind), drawn in place of the half-closed eyes
    bool         m_squinting = false;
    sf::Vector2f pawRestCentre(int side) const;
    void drawBatLeg(sf::RenderTarget& target, const sf::Transform& base) const;
    // A foreleg from a shoulder inside the body (body coordinates) down to that side's paw, drawn behind the body
    void drawForeleg(sf::RenderTarget& target, const sf::Transform& base, int side, sf::Vector2f shoulderLocal) const;
    void buildAccessories();
    void updateTag(float dt);
    void drawTag(sf::RenderTarget& target, const sf::Transform& base) const;
    Spring m_earLeft, m_earRight;      // Degrees
    std::array<Spring, TAIL_SEGMENTS> m_tail;   // Bend at each tail joint, degrees
    Spring m_umbrellaSway;             // Degrees (built-in leaf plant: how far the stem bends)

    // Built-in rain plant
    Spring m_leafGrow;                 // 0 = under the ground, 1 = fully grown
    Spring m_leafTilt;                 // Degrees the leaf turns where it meets the stem
    Spring m_leafDroop;                // Art px the leaf's tip hangs down
    float  m_leafDripTimer = 0.5f;     // Until a drop next lands on the leaf
    float  m_gust = 0.0f, m_gustTarget = 0.0f;   // Wind, -1..1 (+ = toward the right)
    float  m_gustTimer = 3.0f;         // Until the wind changes
    std::vector<sf::Vector2f> m_stem;  // Current shape, canvas art px: the stem, root to top...
    std::array<LeafShape, 3>  m_leaves;   // ...two small leaves at the root, then the big leaf
};
