#include "Utils.hpp"
#include <windows.h>
#include <wininet.h>
#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <iterator>
#include <vector>

std::string getCurrentTimeString() {
    auto now = std::chrono::system_clock::now();
    std::time_t nowTime = std::chrono::system_clock::to_time_t(now);
    std::tm localTime;
    localtime_s(&localTime, &nowTime);

    std::ostringstream ss;
    ss << std::put_time(&localTime, "%I:%M %p");
    return ss.str();
}

std::string urlEncode(const std::string& value) {
    static const char HEX[] = "0123456789ABCDEF";
    std::string encoded;
    for (unsigned char c : value) {
        if (std::isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
            encoded += static_cast<char>(c);
        } else {
            encoded += '%';
            encoded += HEX[c >> 4];
            encoded += HEX[c & 0x0F];
        }
    }
    return encoded;
}

std::string fetchURL(const std::string& host, const std::string& path) {
    HINTERNET hInternet = ::InternetOpenA("Purrlody/1.0", INTERNET_OPEN_TYPE_PRECONFIG, NULL, NULL, 0);
    if (!hInternet) return "";

    HINTERNET hConnect = ::InternetConnectA(hInternet, host.c_str(), INTERNET_DEFAULT_HTTPS_PORT, NULL, NULL, INTERNET_SERVICE_HTTP, 0, 0);
    if (!hConnect) { ::InternetCloseHandle(hInternet); return ""; }

    HINTERNET hRequest = ::HttpOpenRequestA(hConnect, "GET", path.c_str(), NULL, NULL, NULL, INTERNET_FLAG_SECURE | INTERNET_FLAG_RELOAD, 0);
    if (!hRequest) { ::InternetCloseHandle(hConnect); ::InternetCloseHandle(hInternet); return ""; }

    std::string response;
    if (::HttpSendRequestA(hRequest, NULL, 0, NULL, 0)) {
        char buffer[4096];
        DWORD bytesRead = 0;
        while (::InternetReadFile(hRequest, buffer, sizeof(buffer), &bytesRead) && bytesRead > 0) {
            response.append(buffer, bytesRead);
        }
    }

    ::InternetCloseHandle(hRequest);
    ::InternetCloseHandle(hConnect);
    ::InternetCloseHandle(hInternet);
    return response;
}

namespace {
    std::string trimmed(const std::string& s) {
        const auto first = s.find_first_not_of(" \t");
        if (first == std::string::npos) return "";
        return s.substr(first, s.find_last_not_of(" \t") - first + 1);
    }

    bool sameText(const std::string& a, const std::string& b) {
        return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](unsigned char x, unsigned char y) {
                   return std::tolower(x) == std::tolower(y); });
    }

    // The raw value of "key": in a flat JSON object (quotes stripped from strings); empty if absent
    std::string jsonField(const std::string& object, const std::string& key) {
        const std::string tag = "\"" + key + "\":";
        const size_t pos = object.find(tag);
        if (pos == std::string::npos) return "";
        size_t start = pos + tag.size();
        while (start < object.size() && object[start] == ' ') ++start;
        if (start < object.size() && object[start] == '"') {
            const size_t end = object.find('"', start + 1);
            return end == std::string::npos ? "" : object.substr(start + 1, end - start - 1);
        }
        const size_t end = object.find_first_of(",}]", start);
        return trimmed(object.substr(start, end == std::string::npos ? std::string::npos : end - start));
    }

    std::optional<double> jsonNumber(const std::string& object, const std::string& key) {
        try {
            const std::string text = jsonField(object, key);
            if (!text.empty()) return std::stod(text);
        } catch (...) {}
        return std::nullopt;
    }

    std::string coordinate(double value) {
        std::ostringstream out;
        out << std::fixed << std::setprecision(4) << value;
        return out.str();
    }
}

std::optional<GeoPoint> geocodeCity(const std::string& city, bool* notFound) {
    if (notFound) *notFound = false;
    // "Name, Country code or region": the name is searched, the rest picks among the matches
    const size_t comma = city.find(',');
    const std::string name   = trimmed(city.substr(0, comma));
    const std::string region = comma == std::string::npos ? "" : trimmed(city.substr(comma + 1));
    if (name.empty()) { if (notFound) *notFound = true; return std::nullopt; }

    const std::string json = fetchURL("geocoding-api.open-meteo.com",
                                      "/v1/search?name=" + urlEncode(name) + "&count=10&language=en&format=json");
    if (json.find("\"generationtime_ms\"") == std::string::npos) return std::nullopt;   // No answer (offline...)

    std::optional<GeoPoint> first, matched;
    for (size_t pos = json.find("{\"id\":"); pos != std::string::npos;) {
        const size_t next = json.find("{\"id\":", pos + 1);
        const std::string place = json.substr(pos, next == std::string::npos ? std::string::npos : next - pos);
        pos = next;
        const auto lat = jsonNumber(place, "latitude"), lon = jsonNumber(place, "longitude");
        if (!lat || !lon) continue;
        const GeoPoint point{*lat, *lon};
        if (!first) first = point;
        if (!region.empty() && !matched &&
            (sameText(region, jsonField(place, "country_code")) || sameText(region, jsonField(place, "country")) ||
             sameText(region, jsonField(place, "admin1"))))
            matched = point;
    }
    if (!first && notFound) *notFound = true;
    return matched ? matched : first;   // (A region that matches none: the best match for the name)
}

std::optional<WeatherReading> fetchWeather(GeoPoint where, bool metric) {
    const std::string json = fetchURL("api.open-meteo.com",
        "/v1/forecast?latitude=" + coordinate(where.latitude) + "&longitude=" + coordinate(where.longitude) +
        "&current=temperature_2m,weather_code,is_day&temperature_unit=" + (metric ? "celsius" : "fahrenheit"));
    const size_t pos = json.find("\"current\":{");
    if (pos == std::string::npos) return std::nullopt;
    const std::string current = json.substr(pos + 10, json.find('}', pos) - pos - 9);

    const auto temp = jsonNumber(current, "temperature_2m");
    const auto code = jsonNumber(current, "weather_code");
    if (!temp || !code) return std::nullopt;

    WeatherReading w;
    w.temp  = static_cast<float>(*temp);
    w.isDay = jsonNumber(current, "is_day").value_or(1.0) != 0.0;
    // WMO weather codes
    const int c = static_cast<int>(*code);
    if      (c <= 1)                                       w.condition = w.isDay ? "Sunny" : "Clear";
    else if (c <= 3)                                       w.condition = "Clouds";
    else if (c == 45 || c == 48)                           w.condition = "Fog";
    else if (c >= 51 && c <= 57)                           w.condition = "Drizzle";
    else if ((c >= 61 && c <= 67) || (c >= 80 && c <= 82)) w.condition = "Rain";
    else if ((c >= 71 && c <= 77) || c == 85 || c == 86)   w.condition = "Snow";
    else if (c >= 95)                                      w.condition = "Thunderstorm";
    else                                                   w.condition = "Clouds";
    w.isRaining = w.condition == "Drizzle" || w.condition == "Rain" || w.condition == "Thunderstorm";
    return w;
}

void sendMediaKey(MediaKey key) {
    WORD vk = VK_MEDIA_PLAY_PAUSE;
    if (key == MediaKey::Next)     vk = VK_MEDIA_NEXT_TRACK;
    if (key == MediaKey::Previous) vk = VK_MEDIA_PREV_TRACK;

    INPUT inputs[2] = {};
    inputs[0].type   = INPUT_KEYBOARD;
    inputs[0].ki.wVk = vk;
    inputs[1]            = inputs[0];
    inputs[1].ki.dwFlags = KEYEVENTF_KEYUP;
    SendInput(2, inputs, sizeof(INPUT));
}

namespace {
    std::string toUtf8(const std::wstring& wide) {
        if (wide.empty()) return "";
        int size = WideCharToMultiByte(CP_UTF8, 0, wide.c_str(), static_cast<int>(wide.size()), nullptr, 0, nullptr, nullptr);
        std::string utf8(size, '\0');
        WideCharToMultiByte(CP_UTF8, 0, wide.c_str(), static_cast<int>(wide.size()), utf8.data(), size, nullptr, nullptr);
        return utf8;
    }

    std::wstring processExeName(HWND hwnd) {
        DWORD pid = 0;
        GetWindowThreadProcessId(hwnd, &pid);
        HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
        if (!process) return L"";

        wchar_t path[MAX_PATH];
        DWORD length = MAX_PATH;
        std::wstring name;
        if (QueryFullProcessImageNameW(process, 0, path, &length)) {
            name.assign(path, length);
            name = name.substr(name.find_last_of(L"\\/") + 1);
        }
        CloseHandle(process);
        return name;
    }

    struct NowPlayingSearch {
        std::wstring spotify;    // Highest priority: the Spotify app
        std::wstring spotifyWeb; // open.spotify.com in a browser
        std::wstring youtube;
    };

    bool isBrowser(HWND hwnd) {
        static const wchar_t* const browsers[] = {
            L"chrome.exe", L"msedge.exe", L"brave.exe", L"firefox.exe",
            L"opera.exe", L"vivaldi.exe", L"arc.exe"};
        const std::wstring exe = processExeName(hwnd);
        for (const wchar_t* name : browsers)
            if (_wcsicmp(exe.c_str(), name) == 0) return true;
        return false;
    }

    // Spotify's web player titles its tab "Song • Artist" while playing
    // ("Spotify - Web Player..." when paused); the browser appends
    // " - Brave", " - Personal - Microsoft Edge", " — Mozilla Firefox"...
    std::wstring spotifyWebTitle(const std::wstring& title) {
        const std::size_t bullet = title.find(L" • ");
        if (bullet == std::wstring::npos || bullet == 0) return L"";

        std::size_t end = title.size();
        for (const wchar_t* separator : {L" - ", L" — ", L" – "})
            end = std::min(end, title.find(separator, bullet + 3));

        // Edge: "Song • Artist and 3 more pages - ..."
        std::wstring song = title.substr(0, end);
        auto endsWith = [&song](const std::wstring& tail) {
            return song.size() >= tail.size() && song.compare(song.size() - tail.size(), tail.size(), tail) == 0;
        };
        const std::size_t more = song.rfind(L" and ");
        if (more != std::wstring::npos && more > bullet && (endsWith(L" more pages") || endsWith(L" more page")))
            song.erase(more);
        return song;
    }

    BOOL CALLBACK collectNowPlaying(HWND hwnd, LPARAM param) {
        auto* search = reinterpret_cast<NowPlayingSearch*>(param);
        if (!IsWindowVisible(hwnd)) return TRUE;

        wchar_t buffer[512];
        int length = GetWindowTextW(hwnd, buffer, static_cast<int>(std::size(buffer)));
        if (length <= 0) return TRUE;
        const std::wstring title(buffer, length);

        // Browser tab: "Song - YouTube - Google Chrome" / "Song - YouTube Music - ..."
        const std::size_t youtubePos = title.find(L" - YouTube");
        if (search->youtube.empty() && youtubePos != std::wstring::npos && youtubePos > 0) {
            search->youtube = title.substr(0, youtubePos);
            return TRUE;
        }

        // Spotify shows "Artist - Song" while playing and "Spotify ..." when paused
        if (search->spotify.empty() && title.rfind(L"Spotify", 0) != 0 &&
            _wcsicmp(processExeName(hwnd).c_str(), L"Spotify.exe") == 0) {
            search->spotify = title;
            return TRUE;
        }

        if (search->spotifyWeb.empty()) {
            std::wstring song = spotifyWebTitle(title);
            if (!song.empty() && isBrowser(hwnd)) search->spotifyWeb = std::move(song);
        }
        return TRUE;
    }
}

std::string getNowPlayingTitle() {
    NowPlayingSearch search;
    EnumWindows(collectNowPlaying, reinterpret_cast<LPARAM>(&search));
    if (!search.spotify.empty())    return toUtf8(search.spotify);
    if (!search.spotifyWeb.empty()) return toUtf8(search.spotifyWeb);
    return toUtf8(search.youtube);
}

void enablePerMonitorDpiAwareness() {
    // Windows 10 1703+: Per-Monitor v2 (DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2 = -4)
    using SetContextFn = BOOL(WINAPI*)(HANDLE);
    auto setContext = reinterpret_cast<SetContextFn>(reinterpret_cast<void*>(
        GetProcAddress(GetModuleHandleW(L"user32.dll"), "SetProcessDpiAwarenessContext")));
    if (setContext && setContext(reinterpret_cast<HANDLE>(static_cast<INT_PTR>(-4)))) return;

    // Windows 8.1+: Per-Monitor v1 (PROCESS_PER_MONITOR_DPI_AWARE = 2)
    if (HMODULE shcore = LoadLibraryW(L"shcore.dll")) {
        using SetAwarenessFn = HRESULT(WINAPI*)(int);
        auto setAwareness = reinterpret_cast<SetAwarenessFn>(reinterpret_cast<void*>(
            GetProcAddress(shcore, "SetProcessDpiAwareness")));
        const bool ok = setAwareness && SUCCEEDED(setAwareness(2));
        FreeLibrary(shcore);
        if (ok) return;
    }

    SetProcessDPIAware(); // Vista+: system DPI aware
}

unsigned int getDpiForPoint(sf::Vector2i screenPoint) {
    // GetDpiForMonitor lives in shcore.dll (Windows 8.1+); loaded once, kept loaded
    using GetDpiFn = HRESULT(WINAPI*)(HMONITOR, int, UINT*, UINT*);
    static const GetDpiFn getDpiForMonitor = [] {
        HMODULE shcore = LoadLibraryW(L"shcore.dll");
        return shcore ? reinterpret_cast<GetDpiFn>(reinterpret_cast<void*>(GetProcAddress(shcore, "GetDpiForMonitor")))
                      : nullptr;
    }();

    if (getDpiForMonitor) {
        HMONITOR monitor = MonitorFromPoint({screenPoint.x, screenPoint.y}, MONITOR_DEFAULTTONEAREST);
        UINT dpiX = 0, dpiY = 0;
        if (SUCCEEDED(getDpiForMonitor(monitor, 0 /* MDT_EFFECTIVE_DPI */, &dpiX, &dpiY)) && dpiX > 0) {
            return dpiX;
        }
    }

    HDC screen = GetDC(nullptr);
    const int dpi = GetDeviceCaps(screen, LOGPIXELSX);
    ReleaseDC(nullptr, screen);
    return dpi > 0 ? static_cast<unsigned int>(dpi) : 96u;
}

sf::IntRect getWorkAreaAt(sf::Vector2i screenPoint) {
    MONITORINFO info{};
    info.cbSize = sizeof(info);
    HMONITOR monitor = MonitorFromPoint({screenPoint.x, screenPoint.y}, MONITOR_DEFAULTTONEAREST);
    if (!GetMonitorInfoW(monitor, &info)) {
        SystemParametersInfoW(SPI_GETWORKAREA, 0, &info.rcWork, 0);
    }
    const RECT& r = info.rcWork;
    return sf::IntRect({r.left, r.top}, {r.right - r.left, r.bottom - r.top});
}

void applyWin32TransparentStyle(sf::WindowHandle handle, sf::Color keyColor) {
    HWND hwnd = static_cast<HWND>(handle);

    LONG_PTR style = GetWindowLongPtr(hwnd, GWL_STYLE);
    SetWindowLongPtr(hwnd, GWL_STYLE, style | WS_POPUP);

    LONG_PTR exStyle = GetWindowLongPtr(hwnd, GWL_EXSTYLE);
    SetWindowLongPtr(hwnd, GWL_EXSTYLE, exStyle | WS_EX_LAYERED | WS_EX_TOPMOST);

    COLORREF chromaKey = RGB(keyColor.r, keyColor.g, keyColor.b);
    SetLayeredWindowAttributes(hwnd, chromaKey, 0, LWA_COLORKEY);

    SetWindowPos(hwnd, HWND_TOPMOST, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_FRAMECHANGED | SWP_SHOWWINDOW);
}

void setWindowTopmost(sf::WindowHandle handle, bool topmost) {
    SetWindowPos(static_cast<HWND>(handle), topmost ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}
