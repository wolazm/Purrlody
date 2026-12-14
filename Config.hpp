#pragma once
#include <SFML/Graphics.hpp>
#include <string>

// ============================================================================
// Application Constants (fixed at build time)
// User-adjustable options live in Settings (settings.ini), not here.
// ============================================================================
namespace Config {
    const std::string CAT_RIG_FOLDER          = "assets/cat"; // Optional custom art (rig.ini + part PNGs); built-in cat if absent

    const std::string SINGLE_AUDIO_FALLBACK   = "assets/music.mp3";
    const std::string FONT_PATH               = "assets/fonts/Comfortaa.ttf";
    const std::string PURR_SOUND_PATH         = "assets/sounds/purr.mp3";   // Recorded purr; a synthesized one if missing
    const std::string SOUNDS_FOLDER           = "assets/sounds";            // meow*.mp3/.wav/.ogg/.flac: one at random per pet
    const sf::Color CHROMA_KEY                = sf::Color(255, 0, 255); // Magenta transparency key

    // Fallback OpenWeatherMap key sources when settings.ini has no api_key:
    // this file (gitignored, next to the exe) or the OPENWEATHER_API_KEY env var
    const std::string WEATHER_API_KEY_FILE    = "weather_api_key.txt";

    constexpr float SCALE_FACTOR              = 0.5f; // Cat art is drawn at 2x and shown at half size
    constexpr float TOP_PADDING               = 76.0f;
    constexpr float SIDE_PADDING              = 50.0f; // Room each side of the cat for music notes and rain
    constexpr unsigned int TARGET_FPS         = 60; // Music, rain, petting, particles
    constexpr unsigned int CAT_IDLE_FPS       = 30; // Calm idle motion (breathing, tail, blinks)
    constexpr unsigned int CAT_SLEEP_FPS      = 12; // Asleep: only slow breathing
    constexpr unsigned int IDLE_TICK_HZ       = 30; // Input/audio polling rate while the cat is hidden
    constexpr float SLEEP_AFTER_SEC           = 300.0f; // No keyboard/mouse input this long -> the cat dozes off
    constexpr float SCROLL_SPEED              = 45.0f;
    constexpr float CLOCK_STANDALONE_WIDTH    = 260.0f;

    constexpr float NOW_PLAYING_POLL_SEC      = 1.0f;
    constexpr float SETTINGS_POLL_SEC         = 1.0f; // How often settings.ini is checked for edits
}

// Where music controls are routed
enum class MusicSource {
    System, // Media keys to whatever app is playing (Spotify, YouTube...)
    Local   // Built-in player for files in the music folder
};

// State enum for the Clock Pomodoro Clock
enum class PomodoroMode {
    Clock,
    Focus,
    Break
};
