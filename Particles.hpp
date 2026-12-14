#pragma once
#include <SFML/Graphics.hpp>

// ============================================================================
// Particle Structures
// ============================================================================

// Blooming flower particle spawned when clicking on the cat
struct FlowerParticle {
    sf::Vector2f position;
    float scale       = 0.1f;
    float maxScale    = 1.0f;
    float rotation    = 0.0f;
    float alpha       = 255.0f;
    float lifetime    = 0.75f;
    float maxLifetime = 0.75f;
    sf::Color petalColor{255, 182, 193};
    sf::Color centerColor{255, 225, 100};
};

// A glint from a music note the cat batted: a tiny four-point star that flies
// out, slows, twinkles and fades (the first of a burst is a bigger flash
// that stays put)
struct StarBit {
    sf::Vector2f position;
    sf::Vector2f velocity;
    float size     = 4.0f;          // Half-width at full size, px
    float age      = 0.0f;
    float life     = 0.6f;
    float twinkle  = 0.0f;          // Phase, so the burst doesn't flicker in step
    float rotation = 0.0f;          // Radians
    float spin     = 0.0f;          // Radians per second
    sf::Color color{255, 255, 255};
    bool  flash    = false;         // The burst's first: swells and fades where the note was
};

// Sparkle (music note -> star) particle triggered by music beat detection
struct Sparkle {
    sf::Vector2f position;
    sf::Vector2f velocity;
    float size        = 10.0f;
    float lifetime    = 1.8f;
    float maxLifetime = 1.8f;
    float wigglePhase = 0.0f;           // Sway phase, radians
    sf::Color starColor{255, 255, 255};
    int   kind        = 0;              // 0 eighth, 1 beamed pair, 2 quarter, 3 sixteenth
    float swayFreq    = 1.0f;           // Sways per second
    float swayAmp     = 20.0f;          // Sideways drift speed, px/s
    float riseSpeed   = 38.0f;          // Settles to floating up at this speed, px/s
    float tilt        = 0.0f;           // Radians, leans into its sway
    float scale       = 0.0f;           // Pops in from 0 with a springy overshoot
    float scaleVel    = 0.0f;
    unsigned id       = 0;              // So the cat can keep watching the same note
    bool  knocked     = false;          // Batted by the cat's paw: flies off spinning
    float spin        = 0.0f;           // Radians per second, while knocked
};

// A raindrop: a thin streak falling along its velocity. Far drops (depth near
// 0) are thinner, shorter, slower and fainter, and fall behind the cat
struct RainDrop {
    sf::Vector2f position;          // Bottom (leading) end of the streak
    sf::Vector2f velocity;
    float length = 12.0f;
    float depth  = 1.0f;            // 0 = far .. 1 = near
    bool  drip   = false;           // Runs off the leaf tip: round, falls from rest under gravity
    bool  heavy  = false;           // A big drip: bigger, and it plops loud enough to startle the cat
};

// A droplet thrown up where a drop lands; arcs and shrinks away
struct RainSplash {
    sf::Vector2f position;
    sf::Vector2f velocity;
    float lifetime    = 0.3f;
    float maxLifetime = 0.3f;
    float size        = 1.5f;
};

// A ring spreading on the ground where a drop lands
struct RainRipple {
    sf::Vector2f position;
    float age    = 0.0f;
    float life   = 0.35f;
    float radius = 6.0f;            // Final half-width
};

// A "z" floating up from the sleeping cat: grows in, drifts up and away with a
// gentle sway, then shrinks to nothing
struct SleepZ {
    sf::Vector2f position;
    float size  = 10.0f;            // Height at full size, px
    float age   = 0.0f;
    float life  = 3.4f;
    float phase = 0.0f;             // Sway phase, radians
};

// A snowflake: drifts down swaying. Near ones may land on the cat's head and
// stay there (riding along as it moves) until it shakes them off; on the
// ground they melt away
struct SnowFlake {
    sf::Vector2f position;          // Window units (while on the head: head-local rig coordinates)
    sf::Vector2f velocity;
    float size    = 2.0f;           // Radius, px
    float depth   = 0.5f;           // 0 far (behind the cat) .. 1 near
    float phase   = 0.0f;           // Sway phase, radians
    float age     = 0.0f;           // Seconds since it landed (on the head or the ground)
    bool  onHead  = false;
    bool  melting = false;          // Landed on the ground
    bool  flying  = false;          // Shaken off: thrown, then falls (doesn't land on the head again)
    bool  checked = false;          // Already passed over the head (and didn't stick)
};
