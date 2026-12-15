#pragma once
#include <SFML/Audio/SoundBuffer.hpp>
#include <string>

// ============================================================================
// PurrSound: the cat's purr, from a recording, or made in code without one.
// ============================================================================
namespace PurrSound {
    // Loads a recorded purr and readies it for looping: the quiet lead-in and
    // tail are trimmed, the end is crossfaded into the start so the loop has
    // no seam, and the level is evened out. False if the file can't be read
    bool load(const std::string& path, sf::SoundBuffer& out);

    // Fills the buffer with two breaths of purring (in, out, in, out), about
    // 3.9 seconds, starting and ending in a pause so it loops seamlessly
    bool make(sf::SoundBuffer& out);

    // Chewing a crunchy treat: four crunches in time with the cat's chews (the
    // first about a quarter second in, then every 0.34 s)
    bool makeCrunch(sf::SoundBuffer& out);
}
