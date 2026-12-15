#pragma once
#include <SFML/Audio/SoundBuffer.hpp>
#include <string>

// ============================================================================
// PurrSound: the cat's purr, from a recording, or made in code without one
// (and the jingle of its collar bell, made in code).
// ============================================================================
namespace PurrSound {
    // Loads a recorded purr and readies it for looping: the quiet lead-in and
    // tail are trimmed, the end is crossfaded into the start so the loop has
    // no seam, and the level is evened out. False if the file can't be read
    bool load(const std::string& path, sf::SoundBuffer& out);

    // Fills the buffer with two breaths of purring (in, out, in, out), about
    // 3.9 seconds, starting and ending in a pause so it loops seamlessly
    bool make(sf::SoundBuffer& out);

    // Fills the buffer with the jingle of a little collar bell (about 0.45 s):
    // the ball inside hits the shell a few times, each ringing bright partials
    bool makeBell(sf::SoundBuffer& out);
}
