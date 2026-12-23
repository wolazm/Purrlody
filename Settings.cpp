#include "Settings.hpp"
#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <map>
#include <sstream>
#include <thread>

namespace fs = std::filesystem;

namespace {
    std::string trim(const std::string& text) {
        const auto first = text.find_first_not_of(" \t\r\n");
        if (first == std::string::npos) return "";
        const auto last = text.find_last_not_of(" \t\r\n");
        return text.substr(first, last - first + 1);
    }

    std::string toLower(std::string text) {
        std::transform(text.begin(), text.end(), text.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return text;
    }

    void warn(const std::string& key, const std::string& value) {
        std::cerr << "[Warning] settings.ini: invalid value for '" << key << "': \"" << value
                  << "\" (keeping the default)" << std::endl;
    }

    bool parseBool(const std::string& key, const std::string& value, bool& out) {
        const std::string v = toLower(value);
        if (v == "true" || v == "yes" || v == "on" || v == "1")  { out = true;  return true; }
        if (v == "false" || v == "no" || v == "off" || v == "0") { out = false; return true; }
        warn(key, value);
        return false;
    }

    void parseInt(const std::string& key, const std::string& value, int minValue, int maxValue, int& out) {
        try {
            std::size_t used = 0;
            const int parsed = std::stoi(value, &used);
            if (used == value.size()) {
                out = std::clamp(parsed, minValue, maxValue);
                return;
            }
        } catch (...) {}
        warn(key, value);
    }

    void parseFloat(const std::string& key, const std::string& value, float minValue, float maxValue, float& out) {
        try {
            std::size_t used = 0;
            const float parsed = std::stof(value, &used);
            if (used == value.size()) {
                out = std::clamp(parsed, minValue, maxValue);
                return;
            }
        } catch (...) {}
        warn(key, value);
    }

    // "P" -> 'P', "none"/"" -> 0 (disabled)
    void parseHotkey(const std::string& key, const std::string& value, unsigned int& out) {
        const std::string v = toLower(value);
        if (v.empty() || v == "none" || v == "off") { out = 0; return; }
        if (v.size() == 1 && std::isalnum(static_cast<unsigned char>(v[0]))) {
            out = static_cast<unsigned int>(std::toupper(static_cast<unsigned char>(v[0])));
            return;
        }
        warn(key, value);
    }

    // "x, y" -> position; "" -> unset (default spot)
    void parsePosition(const std::string& key, const std::string& value, std::optional<sf::Vector2i>& out) {
        if (value.empty()) { out.reset(); return; }
        const auto comma = value.find(',');
        if (comma != std::string::npos) {
            try {
                out = sf::Vector2i{std::stoi(trim(value.substr(0, comma))),
                                   std::stoi(trim(value.substr(comma + 1)))};
                return;
            } catch (...) {}
        }
        warn(key, value);
    }

    std::string hotkeyText(unsigned int key) {
        return key ? std::string(1, static_cast<char>(key)) : std::string("none");
    }

    std::string positionText(const std::optional<sf::Vector2i>& pos) {
        return pos ? std::to_string(pos->x) + ", " + std::to_string(pos->y) : std::string();
    }
}

fs::path Settings::defaultPath() {
    if (const wchar_t* appData = _wgetenv(L"APPDATA"); appData && *appData) {
        return fs::path(appData) / L"Purrlody" / L"settings.ini";
    }
    return fs::path(L"settings.ini"); // Next to the exe (working directory)
}

Settings Settings::load(const fs::path& path) {
    std::ifstream file(path);
    if (!file) return Settings{};
    return parse(file);
}

Settings Settings::parse(std::istream& file) {
    Settings s;
    std::string line;
    bool firstLine = true;
    while (std::getline(file, line)) {
        // Some editors prepend a UTF-8 byte order mark
        if (firstLine && line.rfind("\xEF\xBB\xBF", 0) == 0) line.erase(0, 3);
        firstLine = false;

        line = trim(line);
        if (line.empty() || line[0] == '#' || line[0] == ';' || line[0] == '[') continue;

        const auto eq = line.find('=');
        if (eq == std::string::npos) continue;

        const std::string key = toLower(trim(line.substr(0, eq)));
        std::string value     = trim(line.substr(eq + 1));
        if (value.size() >= 2 && value.front() == '"' && value.back() == '"') {
            value = value.substr(1, value.size() - 2);
        }

        if      (key == "city")                   s.city = value;
        else if (key == "display_city")           s.displayCity = value;
        else if (key == "api_key")                {}   // (Older files: weather no longer needs a key)
        else if (key == "units") {
            const std::string v = toLower(value);
            if (v == "metric" || v == "imperial") s.metric = (v == "metric");
            else warn(key, value);
        }
        else if (key == "update_minutes")         parseInt(key, value, 5, 24 * 60, s.weatherUpdateMinutes);
        else if (key == "source") {
            const std::string v = toLower(value);
            if (v == "system" || v == "local") s.musicSource = (v == "local") ? MusicSource::Local : MusicSource::System;
            else warn(key, value);
        }
        else if (key == "folder")                 { if (!value.empty()) s.musicFolder = value; }
        else if (key == "audio_threshold")        parseFloat(key, value, 0.0005f, 0.5f, s.audioThreshold);
        else if (key == "purr")                   parseBool(key, value, s.purrSound);
        else if (key == "purr_volume")            parseInt(key, value, 0, 100, s.purrVolume);
        else if (key == "meow")                   parseBool(key, value, s.meowSound);
        else if (key == "music_notes")            parseBool(key, value, s.musicNotes);
        else if (key == "yarn_ball")              parseBool(key, value, s.yarnBall);
        else if (key == "food_bowl")              parseBool(key, value, s.foodBowl);
        else if (key == "seasonal_outfits")       parseBool(key, value, s.seasonalOutfits);
        else if (key == "hide_in_fullscreen")     parseBool(key, value, s.hideInFullscreen);
        else if (key == "name")                   s.name = value;
        else if (key == "collar") {
            const std::string v = toLower(value);
            if (v == "none" || v == "red" || v == "blue" || v == "green" || v == "pink" || v == "purple" || v == "yellow") s.collar = v;
            else warn(key, value);
        }
        else if (key == "coat") {
            const std::string v = toLower(value);
            if (v == "tabby" || v == "black" || v == "calico" || v == "tuxedo" || v == "torbie") s.coat = v;
            else warn(key, value);
        }
        else if (key == "size") {
            const std::string v = toLower(value);
            if (v == "small" || v == "medium" || v == "large") s.size = (v == "small") ? 0 : (v == "large") ? 2 : 1;
            else warn(key, value);
        }
        else if (key == "sleep_after_minutes")    parseInt(key, value, 0, 240, s.sleepAfterMinutes);
        else if (key == "typing_break_minutes")   parseInt(key, value, 0, 600, s.typingBreakMinutes);
        else if (key == "meow_volume")            parseInt(key, value, 0, 100, s.meowVolume);
        else if (key == "play_pause")             parseHotkey(key, value, s.hotkeyPlayPause);
        else if (key == "next")                   parseHotkey(key, value, s.hotkeyNext);
        else if (key == "previous")               parseHotkey(key, value, s.hotkeyPrevious);
        else if (key == "toggle_source")          parseHotkey(key, value, s.hotkeyToggleSource);
        else if (key == "nap")                    parseHotkey(key, value, s.hotkeyNap);
        else if (key == "weather")                parseHotkey(key, value, s.hotkeyWeather);
        else if (key == "focus_minutes")          parseInt(key, value, 1, 240, s.focusMinutes);
        else if (key == "break_minutes")          parseInt(key, value, 1, 120, s.breakMinutes);
        else if (key == "show_cat")               parseBool(key, value, s.showCat);
        else if (key == "show_clock")             parseBool(key, value, s.showClock);
        else if (key == "always_on_top")          parseBool(key, value, s.alwaysOnTop);
        else if (key == "cat_position")           parsePosition(key, value, s.catPosition);
        else if (key == "clock_position")         {}   // No longer saved (older files): the clock starts above the cat
        else std::cerr << "[Warning] settings.ini: unknown setting '" << key << "'" << std::endl;
    }
    return s;
}

std::string Settings::toText() const {
    std::ostringstream out;
    out << "# Purrlody settings\n"
           "# Saved changes are picked up automatically while the app is running.\n"
           "\n"
           "[weather]\n"
           "# City for the weather, e.g. \"London\", \"London,GB\" or \"New York,US\" (from Open-Meteo, no key needed)\n"
           "city = " << city << "\n"
           "# Label shown in the marquee (empty = same as city)\n"
           "display_city = " << displayCity << "\n"
           "# imperial (F) or metric (C)\n"
           "units = " << (metric ? "metric" : "imperial") << "\n"
           "update_minutes = " << weatherUpdateMinutes << "\n"
           "\n"
           "[music]\n"
           "# system = control whatever app is playing (Spotify, YouTube...); local = built-in player\n"
           "source = " << (musicSource == MusicSource::Local ? "local" : "system") << "\n"
           "# Folder for the local player (.mp3 .wav .ogg .flac); relative to the app folder\n"
           "folder = " << musicFolder << "\n"
           "# Raise if background noise counts as music, lower if quiet music isn't detected\n"
           "audio_threshold = " << audioThreshold << "\n"
           "\n"
           "[cat]\n"
           "# Purr sound while the mouse is over the cat (false: it still purrs, silently)\n"
           "purr = " << (purrSound ? "true" : "false") << "\n"
           "# How loud the cat purrs while the mouse is over it, 0-100 (0 = silent)\n"
           "purr_volume = " << purrVolume << "\n"
           "# Meow sound when you click (pet) the cat (false: petting is silent)\n"
           "meow = " << (meowSound ? "true" : "false") << "\n"
           "# How loud it meows when you click (pet) it, 0-100 (0 = silent)\n"
           "meow_volume = " << meowVolume << "\n"
           "# Music notes that float up to the beat while music plays (the cat bats at them)\n"
           "music_notes = " << (musicNotes ? "true" : "false") << "\n"
           "# A ball of yarn beside the cat: toss it with the mouse and the cat bats it about\n"
           "yarn_ball = " << (yarnBall ? "true" : "false") << "\n"
           "# A food bowl with the cat's name on it: click it to drop in a treat\n"
           "food_bowl = " << (foodBowl ? "true" : "false") << "\n"
           "# Seasonal outfits: a Santa hat in December, a witch hat in October, a flower crown in April and May,\n"
           "# and a scarf in January, February and whenever it snows\n"
           "seasonal_outfits = " << (seasonalOutfits ? "true" : "false") << "\n"
           "# Hide the cat and clock while a game, video or presentation is full screen on their monitor\n"
           "hide_in_fullscreen = " << (hideInFullscreen ? "true" : "false") << "\n"
           "# How big the cat and clock are: small, medium or large\n"
           "size = " << (size == 0 ? "small" : size == 2 ? "large" : "medium") << "\n"
           "# The cat's coat: tabby (orange), black, calico, tuxedo or torbie (brown tabby with ginger patches)\n"
           "coat = " << coat << "\n"
           "# A collar with a name tag: none, red, blue, green, pink, purple or yellow\n"
           "collar = " << collar << "\n"
           "# Your cat's name: its initial goes on the collar tag, the whole name on the food bowl (empty = a paw print)\n"
           "name = " << name << "\n"
           "# Minutes with no keyboard or mouse input before it curls up for a nap (0 = never)\n"
           "sleep_after_minutes = " << sleepAfterMinutes << "\n"
           "# After this many minutes of typing with no 5-minute break, the cat asks you to take one (0 = never)\n"
           "typing_break_minutes = " << typingBreakMinutes << "\n"
           "\n"
           "[hotkeys]\n"
           "# Ctrl+Alt+<key>, works from any app. A letter or digit, or none to disable.\n"
           "play_pause = " << hotkeyText(hotkeyPlayPause) << "\n"
           "next = " << hotkeyText(hotkeyNext) << "\n"
           "previous = " << hotkeyText(hotkeyPrevious) << "\n"
           "toggle_source = " << hotkeyText(hotkeyToggleSource) << "\n"
           "# Ctrl+Alt + this key sends the cat off for a nap; press it again (or pet it) to wake it\n"
           "nap = " << hotkeyText(hotkeyNap) << "\n"
           "# Ctrl+Alt + this key changes the weather: the real weather, then rain, then snow, then back\n"
           "weather = " << hotkeyText(hotkeyWeather) << "\n"
           "\n"
           "[pomodoro]\n"
           "focus_minutes = " << focusMinutes << "\n"
           "break_minutes = " << breakMinutes << "\n"
           "\n"
           "[windows]\n"
           "show_cat = " << (showCat ? "true" : "false") << "\n"
           "show_clock = " << (showClock ? "true" : "false") << "\n"
           "# Keep the cat and clock above other windows (false: they sit among them like any window)\n"
           "always_on_top = " << (alwaysOnTop ? "true" : "false") << "\n"
           "# The cat's screen position \"x, y\"; empty = bottom-right corner. Updated when you drag it.\n"
           "# (The clock always starts centred above the cat.)\n"
           "cat_position = " << positionText(catPosition) << "\n";
    return out.str();
}

Settings Settings::merge(const Settings& base, const Settings& mine, const Settings& theirs) {
    // Compared as "key = value" lines of the saved file, so every setting is covered
    auto values = [](const Settings& s) {
        std::map<std::string, std::string> map;
        std::istringstream in(s.toText());
        std::string line;
        while (std::getline(in, line)) {
            const auto eq = line.find('=');
            if (line.empty() || line[0] == '#' || line[0] == '[' || eq == std::string::npos) continue;
            map[trim(line.substr(0, eq))] = line;
        }
        return map;
    };
    const auto baseValues = values(base), mineValues = values(mine);
    std::istringstream theirsText(theirs.toText());
    std::ostringstream merged;
    std::string line;
    while (std::getline(theirsText, line)) {
        const auto eq = line.find('=');
        if (!line.empty() && line[0] != '#' && line[0] != '[' && eq != std::string::npos) {
            const std::string key = trim(line.substr(0, eq));
            const auto b = baseValues.find(key), m = mineValues.find(key);
            if (b != baseValues.end() && m != mineValues.end() && b->second != m->second) line = m->second;
        }
        merged << line << '\n';
    }
    std::istringstream in(merged.str());
    Settings result = parse(in);
    result.clockPosition = mine.clockPosition;   // (Session only: not in the file)
    return result;
}

bool Settings::save(const fs::path& path) const {
    std::error_code ec;
    if (path.has_parent_path()) fs::create_directories(path.parent_path(), ec);
    const std::string text = toText();

    // Write to a temp file and swap it in, so a crash never leaves a half-written file.
    // Per-thread name: the settings window (tray thread) and main thread both save.
    fs::path temp = path;
    temp += ".tmp" + std::to_string(std::hash<std::thread::id>{}(std::this_thread::get_id()));
    {
        std::ofstream file(temp, std::ios::binary | std::ios::trunc);
        if (!file) return false;
        file << text;
        if (!file.flush()) return false;
    }
    fs::rename(temp, path, ec);
    if (ec) {
        std::cerr << "[Warning] Could not save settings to " << path.u8string() << ": " << ec.message() << std::endl;
        fs::remove(temp, ec);
        return false;
    }
    return true;
}
