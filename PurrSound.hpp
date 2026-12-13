#pragma once
#include <SFML/Audio/SoundBuffer.hpp>

// ============================================================================
// PurrSound: the cat's purr, made in code (no sound file needed).
// ============================================================================
namespace PurrSound {
    // Fills the buffer with two breaths of purring (in, out, in, out), about
    // 3.7 seconds, starting and ending in a pause so it loops seamlessly
    bool make(sf::SoundBuffer& out);
}
