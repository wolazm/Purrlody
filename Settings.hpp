#pragma once
#include <SFML/System/Vector2.hpp>
#include <filesystem>
#include <iosfwd>
#include <optional>
#include <string>

#include "Config.hpp"

// ============================================================================
// User Settings (persisted as an editable INI file in %APPDATA%\Purrlody)
// ============================================================================
struct Settings {
    // Weather
    std::string city                 = "Austin,US";  // "City" or "City,CountryCode" (looked up with Open-Meteo)
    std::string displayCity          = "Austin, TX"; // Marquee label; empty = use city
    bool        metric               = false;        // Celsius instead of Fahrenheit
    int         weatherUpdateMinutes = 15;

    // Music
    MusicSource musicSource    = MusicSource::System;
    std::string musicFolder    = "assets/music";     // UTF-8; relative to the app folder
    float       audioThreshold = 0.01f;              // System audio RMS counted as sound

    // Cat
    bool        purrSound      = true;               // Purr sound on/off (off: it still purrs, silently)
    int         purrVolume     = 60;                 // Purr while the mouse is over the cat, 0..100; 0 = silent
    int         meowVolume     = 70;                 // Meow when petted, 0..100; 0 = silent
    bool        meowSound      = true;               // Meow sound on/off (off: petting is silent)
    bool        musicNotes     = true;               // Notes float up to the beat while music plays
    bool        yarnBall       = true;               // A ball of yarn to play with, beside the cat
    bool        foodBowl       = true;               // A food bowl with its name on it: click it to drop in a treat
    bool        seasonalOutfits = true;              // Dresses up: a Santa hat in December, a witch hat in October, flowers in spring, a scarf in the cold
    bool        hideInFullscreen = true;             // Steps aside while a game, video or presentation is full screen on its monitor
    int         size           = 1;                  // 0 small, 1 medium, 2 large (cat and clock)
    std::string coat           = "tabby";            // The built-in cat's colours: tabby, black, calico, tuxedo or torbie
    std::string collar         = "red";              // Collar (with a name tag) colour: none, red, blue, green, pink, purple or yellow
    std::string name;                                // The cat's name (its initial goes on the collar tag; empty = a paw print)
    float sizeScale() const { return size == 0 ? 0.75f : size == 2 ? 1.5f : 1.0f; }
    int         sleepAfterMinutes = 5;               // Naps after this long with no keyboard or mouse input; 0 = never
    int         typingBreakMinutes = 50;             // After this long typing with no real break, it asks you to take one; 0 = never

    // Global hotkeys: Ctrl+Alt+<key>, uppercase letter or digit; 0 = disabled
    unsigned int hotkeyPlayPause    = 'P';
    unsigned int hotkeyNext         = 'N';
    unsigned int hotkeyPrevious     = 'B';
    unsigned int hotkeyToggleSource = 'M';
    unsigned int hotkeyNap          = 'Z';     // Sends the cat off for a nap (again: wakes it)
    unsigned int hotkeyWeather      = 'W';     // Changes the weather: real -> rain -> snow -> real

    // Pomodoro
    int focusMinutes = 25;
    int breakMinutes = 5;

    // Windows
    bool showCat = true;
    bool showClock = true;
    bool alwaysOnTop = true;                      // Cat and clock stay above other windows
    std::optional<sf::Vector2i> catPosition;      // Unset = default corner
    // Where the clock was dragged this session (never saved: each launch it starts
    // centred above the cat). Unset = above the cat.
    std::optional<sf::Vector2i> clockPosition;

    // %APPDATA%\Purrlody\settings.ini (created on first run)
    static std::filesystem::path defaultPath();

    // Reads the file; missing or invalid entries keep their defaults
    static Settings load(const std::filesystem::path& path);
    static Settings parse(std::istream& in);
    bool save(const std::filesystem::path& path) const;
    std::string toText() const;   // The file's contents

    // Three-way merge for two writers of one file: each setting that `mine` changed
    // from `base` comes from mine, everything else from `theirs` (what's on disk)
    static Settings merge(const Settings& base, const Settings& mine, const Settings& theirs);
};
