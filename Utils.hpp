#pragma once
#include <SFML/Graphics.hpp>
#include <optional>
#include <string>

// Formats the current local system time into "hh:mm AM/PM"
std::string getCurrentTimeString();

// Percent-encodes a query-string value ("New York,US" -> "New%20York%2CUS")
std::string urlEncode(const std::string& value);

// WinINet HTTPS network query helper
std::string fetchURL(const std::string& host, const std::string& path);

// ---------------------------------------------------------------------------
// Weather from Open-Meteo (open-meteo.com): free, no API key
// ---------------------------------------------------------------------------
struct GeoPoint { double latitude = 0.0, longitude = 0.0; };

// "London", "London,GB" or "Portland, Oregon": the best match's location.
// nullopt if offline or there's no such place (notFound tells which)
std::optional<GeoPoint> geocodeCity(const std::string& city, bool* notFound = nullptr);

struct WeatherReading {
    bool        isRaining = false;   // Rain, drizzle or a thunderstorm (snow falls as snow)
    float       temp      = 0.0f;    // In the units asked for
    std::string condition;           // Sunny (Clear at night), Clouds, Fog, Drizzle, Rain, Snow, Thunderstorm
    bool        isDay     = true;
};
// The current weather there; nullopt if the request failed
std::optional<WeatherReading> fetchWeather(GeoPoint where, bool metric);

// Media playback in other apps (Spotify, browsers...)
enum class MediaKey { PlayPause, Next, Previous };
void sendMediaKey(MediaKey key);

// UTF-8 "Artist - Song" from Spotify's window or a YouTube tab title; empty if none found
std::string getNowPlayingTitle();

// ---------------------------------------------------------------------------
// High DPI (display scaling). Coordinates are physical screen pixels.
// ---------------------------------------------------------------------------
// Opts the process into Per-Monitor v2 DPI awareness. Must run before the first
// window is created (otherwise SFML picks the older per-monitor v1 mode).
void enablePerMonitorDpiAwareness();

// Effective DPI of the monitor containing (or nearest to) a screen point; 96 = 100%
unsigned int getDpiForPoint(sf::Vector2i screenPoint);

// Work area (monitor minus taskbar) of the monitor containing (or nearest to) a point
sf::IntRect getWorkAreaAt(sf::Vector2i screenPoint);

// Win32 API window styling to enable borderless layered transparency
void applyWin32TransparentStyle(sf::WindowHandle handle, sf::Color keyColor);

// Keeps a window above all others (true) or lets it sit among them (false)
void setWindowTopmost(sf::WindowHandle handle, bool topmost);
