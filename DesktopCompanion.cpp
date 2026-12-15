/**
 * @file DesktopCompanion.cpp
 *  Implementation of the DesktopCompanion main application controller.
 *
 * Manages the dual-window lifecycle (Cat Main Window & Standalone Clock Window),
 * Win32 borderless transparent window integration, OpenWeatherMap background worker,
 * SFML 3 event processing, dynamic audio-reactive visuals, and particle systems.
 */

#include "DesktopCompanion.hpp"
#include "Utils.hpp"
#include "ShapeArt.hpp"
#include "PurrSound.hpp"
#include <windows.h>
#include <iostream>
#include <cmath>
#include <algorithm>
#include <iomanip>
#include <sstream>
#include <filesystem>
#include <chrono>

namespace fs = std::filesystem;

namespace {
    constexpr float PI = 3.14159265f;
    constexpr unsigned int CLOCK_TEXT_SIZE = 24; // Chalk lettering on the clock sign
    constexpr unsigned int TRACK_TEXT_SIZE = 22; // Song title marquee above the cat
    constexpr float        TRACK_TEXT_Y    = 4.0f;

    TrayController::Hotkeys hotkeysFrom(const Settings& settings) {
        TrayController::Hotkeys keys;
        keys.playPause    = settings.hotkeyPlayPause;
        keys.next         = settings.hotkeyNext;
        keys.previous     = settings.hotkeyPrevious;
        keys.toggleSource = settings.hotkeyToggleSource;
        keys.laser        = settings.hotkeyLaser;
        return keys;
    }

    // True if a window at pos would be at least partly visible on some monitor
    // (a saved position can point at a monitor that has since been unplugged)
    // Physical window size for a logical size at a display scale
    sf::Vector2u scaledSize(sf::Vector2f logical, float scale) {
        return {static_cast<unsigned int>(std::lround(logical.x * scale)),
                static_cast<unsigned int>(std::lround(logical.y * scale))};
    }

    bool isOnAnyMonitor(sf::Vector2i pos, sf::Vector2u size) {
        RECT rect{pos.x, pos.y, pos.x + static_cast<LONG>(size.x), pos.y + static_cast<LONG>(size.y)};
        return MonitorFromRect(&rect, MONITOR_DEFAULTTONULL) != nullptr;
    }

    // Removes every element matching pred (single O(n) pass instead of repeated erase)
    template <typename T, typename Pred>
    void eraseIf(std::vector<T>& vec, Pred pred) {
        vec.erase(std::remove_if(vec.begin(), vec.end(), pred), vec.end());
    }

    bool isAudioExtension(const fs::path& path) {
        std::string ext = path.extension().string();
        std::transform(ext.begin(), ext.end(), ext.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return ext == ".mp3" || ext == ".wav" || ext == ".ogg" || ext == ".flac";
    }

    void styleButtonBg(sf::CircleShape& bg, float radius, float outline, sf::Vector2f pos) {
        bg.setRadius(radius);
        bg.setOrigin({radius, radius});
        bg.setFillColor(sf::Color(0, 0, 0, 200));
        bg.setOutlineColor(sf::Color::White);
        bg.setOutlineThickness(outline);
        bg.setPosition(pos);
    }

    void styleTriangle(sf::ConvexShape& tri, sf::Vector2f p0, sf::Vector2f p1, sf::Vector2f p2,
                       sf::Vector2f origin, sf::Vector2f pos) {
        tri.setPointCount(3);
        tri.setPoint(0, p0);
        tri.setPoint(1, p1);
        tri.setPoint(2, p2);
        tri.setOrigin(origin);
        tri.setFillColor(sf::Color::White);
        tri.setPosition(pos);
    }

    void styleBar(sf::RectangleShape& bar, sf::Vector2f size, sf::Vector2f pos) {
        bar.setSize(size);
        bar.setFillColor(sf::Color::White);
        bar.setOrigin({size.x / 2.0f, size.y / 2.0f});
        bar.setPosition(pos);
    }
}

// =============================================================================
// Lifecycle & Destructor
// =============================================================================

/**
 *  Destructor for DesktopCompanion.
 * Wakes and joins the weather worker, then removes the tray icon and hotkeys.
 */
// The cat window's move hook. Dragging uses Windows' own move loop, which
// blocks run(), but the window still receives its move messages, so the
// clock can follow live. SFML owns GWLP_USERDATA, hence the statics.
static DesktopCompanion* s_catMoveOwner = nullptr;
static WNDPROC           s_sfmlCatProc  = nullptr;

static LRESULT CALLBACK catMoveHookProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_WINDOWPOSCHANGED && s_catMoveOwner) {
        const auto* pos = reinterpret_cast<const WINDOWPOS*>(lParam);
        if (!(pos->flags & SWP_NOMOVE))
            s_catMoveOwner->onCatWindowMoved({pos->x, pos->y});
    }
    return CallWindowProcW(s_sfmlCatProc, hwnd, msg, wParam, lParam);
}

DesktopCompanion::~DesktopCompanion() {
    if (s_catMoveOwner == this && m_window.isOpen()) {
        SetWindowLongPtrW(static_cast<HWND>(m_window.getNativeHandle()), GWLP_WNDPROC,
                          reinterpret_cast<LONG_PTR>(s_sfmlCatProc));
        s_catMoveOwner = nullptr;
    }
    if (m_laserWindow) DestroyWindow(static_cast<HWND>(m_laserWindow));
    stopWeatherWorker();
    m_tray.stop();
}

// =============================================================================
// Initialization Pipeline
// =============================================================================

/**
 *  Initializer for textures, windows, audio tracks, and UI controls.
 * @return True if essential assets and window creation succeed, false otherwise.
 */
bool DesktopCompanion::initialize() {
    // Load settings first; saving straight back creates the file on first run
    // and fills in any keys added by newer versions
    m_settingsPath = Settings::defaultPath();
    m_settings     = Settings::load(m_settingsPath);
    saveSettings();
    std::cout << "[Info] Settings: " << m_settingsPath.u8string() << std::endl;

    // -------------------------------------------------------------------------
    // 1. Load the Cat Rig (the built-in cat, or custom art from assets/cat/rig.ini)
    // -------------------------------------------------------------------------
    m_cat.setCoat(CatRig::coatNamed(m_settings.coat));   // (Used as it draws itself)
    m_cat.setCollar(collarColor(m_settings.collar));
    if (!m_cat.load(Config::CAT_RIG_FOLDER)) {
        std::cerr << "[Error] Failed to load the cat from " << Config::CAT_RIG_FOLDER << "/rig.ini" << std::endl;
        return false;
    }
    if (!m_cat.usingBuiltInArt()) {
        std::cout << "[Info] Using custom cat art from " << Config::CAT_RIG_FOLDER << "/rig.ini" << std::endl;
    }

    // Keeps rotated, smoothly scaled parts from leaving semi-transparent edge
    // pixels, which colour-key transparency would show as a pink fringe
    if (sf::Shader::isAvailable()) {
        static const char* EDGE_SHADER = R"(
            uniform sampler2D texture;
            void main() {
                vec4 c = texture2D(texture, gl_TexCoord[0].xy);
                if (c.a < 0.5) discard;
                gl_FragColor = vec4(c.rgb / c.a, 1.0);
            })";
        m_hasEdgeShader = m_edgeShader.loadFromMemory(EDGE_SHADER, sf::Shader::Type::Fragment);
        if (m_hasEdgeShader) m_edgeShader.setUniform("texture", sf::Shader::CurrentTexture);
    }

    // Populate local playlist from audio directories
    scanPlaylist();

    // Window = the cat's canvas at display scale, plus top padding for the
    // floating UI/Marquee. Logical units; the real window is this times the display scale.
    const sf::Vector2f catSize = m_cat.canvasSize() * Config::SCALE_FACTOR;
    const float windowWidth  = catSize.x + 2.0f * Config::SIDE_PADDING;
    const float windowHeight = catSize.y + Config::TOP_PADDING;
    m_mainLogicalSize = {windowWidth, windowHeight};

    // Size for the scale of the monitor it will appear on, so a saved position
    // isn't shifted by a resize right after placement
    const sf::IntRect primaryWork = getWorkAreaAt({0, 0});
    m_mainScale = getDpiForPoint(m_settings.catPosition.value_or(
                      primaryWork.position + primaryWork.size - sf::Vector2i{1, 1})) / 96.0f * m_settings.sizeScale();

    // Create primary borderless SFML window using SFML 3 Vector2u mode syntax
    m_window.create(sf::VideoMode(scaledSize(m_mainLogicalSize, m_mainScale)),
                    "Purrlody", sf::Style::None);
    m_window.setView(sf::View(sf::FloatRect({0.0f, 0.0f}, m_mainLogicalSize)));

    // Apply Win32 WS_EX_LAYERED style to make green background transparent
    applyWin32TransparentStyle(m_window.getNativeHandle(), Config::CHROMA_KEY);

    // Watch the cat's moves so the clock can follow it while it's dragged
    s_catMoveOwner = this;
    s_sfmlCatProc  = reinterpret_cast<WNDPROC>(SetWindowLongPtrW(
        static_cast<HWND>(m_window.getNativeHandle()), GWLP_WNDPROC,
        reinterpret_cast<LONG_PTR>(&catMoveHookProc)));

    // Load font and initialize text styles for the clock's chalkboard
    if (m_font.openFromFile(Config::FONT_PATH)) {
        m_hasFont = true;
        m_cat.setName(&m_font, m_settings.name);   // (Its initial, on the collar tag)
        m_clockText.emplace(m_font, "", CLOCK_TEXT_SIZE);
        m_clockText->setFillColor(sf::Color(246, 244, 232));   // Chalk
        m_clockText->setOutlineColor(sf::Color(34, 52, 46));   // Darker board
    }

    // -------------------------------------------------------------------------
    // 2. Initialize Standalone Clock Window (a cat-shaped sign drawn in code)
    // -------------------------------------------------------------------------
    sf::FloatRect signTextArea;
    if (ShapeArt::drawClockSign(m_clockTexture, signTextArea, clockEar(true), clockEar(false))) {
        const sf::Vector2u clockSize = m_clockTexture.getSize();
        float clockScale  = Config::CLOCK_STANDALONE_WIDTH / static_cast<float>(clockSize.x);
        float clockHeight = static_cast<float>(clockSize.y) * clockScale;

        m_clockTextArea    = sf::FloatRect(signTextArea.position * clockScale, signTextArea.size * clockScale);
        m_clockLogicalSize = {Config::CLOCK_STANDALONE_WIDTH, clockHeight};
        m_clockScale = getDpiForPoint(m_settings.clockPosition.value_or(
                           primaryWork.position + primaryWork.size - sf::Vector2i{1, 1})) / 96.0f * m_settings.sizeScale(); // Default: above the cat

        m_clockWindow.create(sf::VideoMode(scaledSize(m_clockLogicalSize, m_clockScale)),
                             "Purrlody Clock", sf::Style::None);
        m_clockWindow.setView(sf::View(sf::FloatRect({0.0f, 0.0f}, m_clockLogicalSize)));

        applyWin32TransparentStyle(m_clockWindow.getNativeHandle(), Config::CHROMA_KEY);

        m_clockSprite.emplace(m_clockTexture);
        m_clockSprite->setScale({clockScale, clockScale});
    }

    // Saved positions (or the default corners), then match each window to the
    // scale of the monitor it actually landed on
    placeWindows();
    applyAlwaysOnTop();   // (the transparent style starts them topmost)
    updateDpiScales();
    resizeSceneBuffer();
    resizeClockBuffer();
    refreshClockTextStyle();

    // Pick random initial track if playlist is non-empty
    if (!m_playlist.empty()) {
        loadTrack(randomTrackIndex(), false);
    }

    // -------------------------------------------------------------------------
    // 3. Media Controls UI & Reusable Particle Shapes
    // -------------------------------------------------------------------------
    setupMediaControls();
    m_starShape.setPointCount(12);

    // The purr: the recording, or one made in code; looped while petting, faded in and out
    if (PurrSound::load(Config::PURR_SOUND_PATH, m_purrBuffer) || PurrSound::make(m_purrBuffer)) {
        m_purr.emplace(m_purrBuffer);
        m_purr->setLooping(true);
        m_purr->setVolume(0.0f);
    }
    // Crunching a treat
    if (PurrSound::makeCrunch(m_crunchBuffer)) m_crunch.emplace(m_crunchBuffer);

    // Meows: every meow* sound in assets/sounds, one picked at random per pet.
    // Each one's loudness over time is measured here, so the mouth can follow it
    {
        namespace fs = std::filesystem;
        std::vector<fs::path> files;
        std::error_code ec;
        for (const auto& entry : fs::directory_iterator(Config::SOUNDS_FOLDER, ec)) {
            std::string name = entry.path().filename().string(), ext = entry.path().extension().string();
            std::transform(name.begin(), name.end(), name.begin(), ::tolower);
            std::transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
            if (name.rfind("meow", 0) == 0 && (ext == ".mp3" || ext == ".wav" || ext == ".ogg" || ext == ".flac"))
                files.push_back(entry.path());
        }
        std::sort(files.begin(), files.end());
        m_meowBuffers.reserve(files.size());   // Sounds point into this: no reallocation after
        for (const fs::path& file : files) {
            sf::SoundBuffer buffer;
            if (!buffer.loadFromFile(file)) continue;
            const std::int16_t* s = buffer.getSamples();
            const unsigned ch = buffer.getChannelCount(), rate = buffer.getSampleRate();
            const size_t frames = buffer.getSampleCount() / std::max(1u, ch), step = std::max(1u, rate / 100);
            std::vector<float> loudness;
            float peak = 1.0f;
            for (size_t f = 0; f + step <= frames; f += step) {
                double e = 0.0;
                for (size_t i = f * ch; i < (f + step) * ch; ++i) e += double(s[i]) * s[i];
                loudness.push_back(static_cast<float>(std::sqrt(e / (step * ch))));
                peak = std::max(peak, loudness.back());
            }
            for (float& l : loudness)   // 0..1, quiet hiss ignored, loud parts opening wide sooner
                l = std::pow(std::clamp((l / peak - 0.1f) / 0.9f, 0.0f, 1.0f), 0.6f);
            m_meowBuffers.push_back(std::move(buffer));
            size_t last = loudness.size();   // Where it falls silent (some files trail on quietly)
            while (last > 0 && loudness[last - 1] < 0.05f) --last;
            m_meowEnd.push_back(last / 100.0f + 0.1f);
            m_meowLoudness.push_back(std::move(loudness));
        }
        if (!m_meowBuffers.empty()) m_meow.emplace(m_meowBuffers.front());
    }

    // -------------------------------------------------------------------------
    // 4. Tray Icon, Hotkeys & Background Workers
    // -------------------------------------------------------------------------
    TrayController::refreshStartWithWindowsPath();

    // Tray icon: one still frame of the cat (the tray crops to it and shrinks it)
    sf::Image trayImage;
    {
        const sf::Vector2u canvas(m_cat.canvasSize());
        sf::RenderTexture snapshot;
        if (snapshot.resize(canvas)) {
            m_cat.update(0.0f, {});
            snapshot.clear(sf::Color::Transparent);
            m_cat.draw(snapshot, sf::RenderStates::Default);
            snapshot.display();
            trayImage = snapshot.getTexture().copyToImage();
        }
    }
    const bool hasTray = m_tray.start(trayImage, sf::IntRect({0, 0}, sf::Vector2i(trayImage.getSize())),
                                      Config::CHROMA_KEY, hotkeysFrom(m_settings), m_settingsPath);
    if (!hasTray) {
        m_settings.showCat = true; // Without a tray icon, the hidden cat couldn't be brought back
    }

    setCatVisible(m_settings.showCat);
    setClockVisible(m_settings.showClock);
    syncTrayMenu();

    startWeatherWorker();
    m_systemAudio.start();
    updateMarqueeText();

    return true;
}

// =============================================================================
// Settings, Tray & Window Management
// =============================================================================

/**
 *  Writes settings.ini and remembers its timestamp so our own write
 * isn't mistaken for a user edit.
 */
void DesktopCompanion::saveSettings() {
    if (!m_settings.save(m_settingsPath)) return;
    std::error_code ec;
    m_settingsWriteTime = fs::last_write_time(m_settingsPath, ec);
}

/**
 *  Reloads settings.ini once per second if it was edited (e.g. via "Edit settings...").
 */
void DesktopCompanion::checkSettingsFile(float dt) {
    m_settingsCheckTimer -= dt;
    if (m_settingsCheckTimer > 0.0f) return;
    m_settingsCheckTimer = Config::SETTINGS_POLL_SEC;

    // Same cadence: pick up changes to Windows' display Scale setting
    updateDpiScales();

    std::error_code ec;
    const auto writeTime = fs::last_write_time(m_settingsPath, ec);
    if (ec || writeTime == m_settingsWriteTime) return;
    m_settingsWriteTime = writeTime;

    const Settings previous = m_settings;
    m_settings = Settings::load(m_settingsPath);
    applySettings(previous);
    std::cout << "[Info] Settings reloaded" << std::endl;
}

/**
 *  Applies everything that differs from the previous settings. Expensive work
 * (weather restart, playlist rescan) only happens when its inputs changed.
 */
void DesktopCompanion::applySettings(const Settings& previous) {
    const Settings& s = m_settings;

    if (s.city != previous.city || s.weatherApiKey != previous.weatherApiKey ||
        s.metric != previous.metric || s.weatherUpdateMinutes != previous.weatherUpdateMinutes) {
        if (s.metric != previous.metric) {
            // Convert the shown reading until the next fetch arrives in the new units
            m_currentTemp = s.metric ? (m_currentTemp - 32.0f) * 5.0f / 9.0f
                                     : m_currentTemp * 9.0f / 5.0f + 32.0f;
        }
        stopWeatherWorker();
        startWeatherWorker();
    }

    if (s.musicFolder != previous.musicFolder) {
        m_music.stop();
        m_hasAudio   = false;
        m_wasPlaying = false;
        m_history.clear();
        m_localTrackName.clear();
        scanPlaylist();
        if (!m_playlist.empty()) loadTrack(randomTrackIndex(), false);
    }

    if (s.musicSource != previous.musicSource) {
        const MusicSource wanted = s.musicSource;
        m_settings.musicSource = previous.musicSource;
        setMusicSource(wanted, false); // Already in the file
    }

    m_tray.setHotkeys(hotkeysFrom(s));

    if (s.catPosition != previous.catPosition || s.clockPosition != previous.clockPosition) {
        placeWindows();
        updateDpiScales();
    }
    if (s.coat != previous.coat) applyCoat();
    if (s.collar != previous.collar) {
        m_cat.setCollar(collarColor(s.collar));
        m_mainDirty = true;
    }
    if (s.foodBowl != previous.foodBowl) m_mainDirty = true;
    if (s.name != previous.name) {
        m_cat.setName(m_hasFont ? &m_font : nullptr, s.name);
        m_mainDirty = true;
    }
    if (s.size != previous.size) {   // Bigger or smaller: resize in place and remember the new spots
        applySize();
        saveSettings();
    }
    setCatVisible(s.showCat);
    setClockVisible(s.showClock);
    if (s.alwaysOnTop != previous.alwaysOnTop) applyAlwaysOnTop();

    updateMarqueeText();
    syncTrayMenu();
}

/**
 *  Runs the actions chosen from the tray menu or via global hotkeys.
 */
void DesktopCompanion::handleTrayCommands() {
    const unsigned int commands = m_tray.takeCommands();
    if (commands == 0) return;

    if (commands & TrayController::CmdQuit) {
        quit();
        return;
    }

    if (commands & TrayController::CmdPlayPause)    mediaPlayPause();
    if (commands & TrayController::CmdNext)         mediaNext();
    if (commands & TrayController::CmdPrevious)     mediaPrevious();
    if (commands & TrayController::CmdToggleSource) toggleMusicSource();
    if (commands & TrayController::CmdSourceSystem) setMusicSource(MusicSource::System);
    if (commands & TrayController::CmdSourceLocal)  setMusicSource(MusicSource::Local);

    bool changed = false;
    if (commands & TrayController::CmdToggleCat) {
        setCatVisible(!m_settings.showCat);
        changed = true;
    }
    if (commands & TrayController::CmdToggleClock) {
        setClockVisible(!m_settings.showClock);
        changed = true;
    }
    if (commands & TrayController::CmdToggleOnTop) {
        m_settings.alwaysOnTop = !m_settings.alwaysOnTop;
        applyAlwaysOnTop();
        changed = true;
    }
    if (commands & TrayController::CmdTogglePurr) {
        m_settings.purrSound = !m_settings.purrSound;   // (The audio fades out on its own)
        changed = true;
    }
    if (commands & TrayController::CmdToggleMeow) {
        m_settings.meowSound = !m_settings.meowSound;
        changed = true;
    }
    if (commands & TrayController::CmdToggleNotes) {
        m_settings.musicNotes = !m_settings.musicNotes;
        changed = true;
    }
    for (const auto& [bit, size] : {std::pair{TrayController::CmdSizeSmall, 0}, std::pair{TrayController::CmdSizeMedium, 1},
                                   std::pair{TrayController::CmdSizeLarge, 2}}) {
        if ((commands & bit) && m_settings.size != size) {
            m_settings.size = size;
            applySize();
            changed = true;
        }
    }
    if (commands & TrayController::CmdGiveTreat) dropTreat();
    if ((commands & TrayController::CmdLaser) && catShown()) m_laserTime = 0.6f;   // Kept up by the key's auto-repeat while held
    if (commands & TrayController::CmdToggleYarn) {
        m_settings.yarnBall = !m_settings.yarnBall;
        changed = true;
    }
    if (commands & TrayController::CmdResetPositions) {
        m_settings.catPosition.reset();
        m_settings.clockPosition.reset();
        placeWindows();
        updateDpiScales();
        changed = true;
    }
    if (changed) saveSettings();

    syncTrayMenu();
}

/**
 *  Mirrors state shown as checkmarks in the tray menu.
 */
void DesktopCompanion::syncTrayMenu() {
    m_tray.setMenuState(m_settings.musicSource == MusicSource::Local,
                        m_settings.showCat,
                        m_settings.showClock && m_clockWindow.isOpen(),
                        m_settings.alwaysOnTop,
                        m_settings.purrSound,
                        m_settings.meowSound,
                        m_settings.musicNotes,
                        m_settings.yarnBall,
                        m_settings.size);
}

/**
 *  Keeps the cat and clock windows above all others, or lets them sit among
 * them like any window (per the always_on_top setting).
 */
void DesktopCompanion::applyAlwaysOnTop() {
    setWindowTopmost(m_window.getNativeHandle(), m_settings.alwaysOnTop);
    if (m_clockWindow.isOpen()) setWindowTopmost(m_clockWindow.getNativeHandle(), m_settings.alwaysOnTop);
}

void DesktopCompanion::setCatVisible(bool visible) {
    m_settings.showCat = visible;
    m_window.setVisible(visible && !m_fsHideCat);
    if (visible) m_mainDirty = true;
}

void DesktopCompanion::setClockVisible(bool visible) {
    m_settings.showClock = visible;
    if (!m_clockWindow.isOpen()) return;
    m_clockWindow.setVisible(visible && !m_fsHideClock);
    if (visible) m_clockDirty = true;
}

/**
 *  Moves both windows to their saved positions, or to their defaults when unset
 * or no longer on any monitor: the cat at the bottom-right of the work area
 * (above the taskbar), the clock just above the cat.
 */
void DesktopCompanion::placeWindows() {
    // Desktop work area (screen minus taskbar); falls back to the full primary screen
    RECT workArea{0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)};
    SystemParametersInfo(SPI_GETWORKAREA, 0, &workArea, 0);

    auto place = [](sf::RenderWindow& window, const std::optional<sf::Vector2i>& saved, sf::Vector2i fallback) {
        const sf::Vector2i size = sf::Vector2i(window.getSize());
        if (!saved || !isOnAnyMonitor(*saved, window.getSize())) {
            window.setPosition(fallback);
            return;
        }

        // Pull it fully onto that monitor: the window may now be bigger than when the
        // spot was saved (display scale raised) or the resolution may have dropped
        const sf::IntRect work = getWorkAreaAt(*saved + size / 2);
        window.setPosition({
            std::clamp(saved->x, work.position.x, std::max(work.position.x, work.position.x + work.size.x - size.x)),
            std::clamp(saved->y, work.position.y, std::max(work.position.y, work.position.y + work.size.y - size.y))});
    };

    const sf::Vector2u mainSize = m_window.getSize();
    place(m_window, m_settings.catPosition,
          {workArea.right - static_cast<int>(mainSize.x), workArea.bottom - static_cast<int>(mainSize.y)});

    // Clock: by default just above the cat, centred on it (kept on the cat's
    // monitor, e.g. if the cat sits at the very top of the screen)
    if (m_clockWindow.isOpen()) {
        const sf::Vector2i catPos    = m_window.getPosition();
        const sf::Vector2i catSize   = sf::Vector2i(mainSize);
        const sf::Vector2i clockSize = sf::Vector2i(m_clockWindow.getSize());
        const sf::IntRect  work      = getWorkAreaAt(catPos + catSize / 2);

        const sf::Vector2i aboveCat{
            std::clamp(catPos.x + (catSize.x - clockSize.x) / 2,
                       work.position.x, std::max(work.position.x, work.position.x + work.size.x - clockSize.x)),
            std::max(work.position.y, catPos.y - clockSize.y)};
        place(m_clockWindow, m_settings.clockPosition, aboveCat);
    }
}

/**
 *  Hands a left-button drag to Windows (borderless windows have no title bar) and
 * saves the new position once the drag ends. WM_NCLBUTTONDOWN on HTCAPTION runs
 * the system move loop, so SendMessage returns only after the mouse is released.
 */
void DesktopCompanion::dragWindow(sf::RenderWindow& window, std::optional<sf::Vector2i>& saved) {
    const sf::Vector2i before = window.getPosition();

    // Dragging the cat carries the clock along, keeping their offset;
    // dragging the clock on its own changes that offset
    const bool carryClock = (&window == &m_window) && m_clockWindow.isOpen();
    if (carryClock) {
        m_dragCatStart   = before;
        m_dragClockStart = m_clockWindow.getPosition();
        m_draggingCat    = true;
    }

    HWND hwnd = static_cast<HWND>(window.getNativeHandle());
    ReleaseCapture();
    SendMessage(hwnd, WM_NCLBUTTONDOWN, HTCAPTION, 0);   // Returns when the mouse is released
    m_draggingCat = false;
    rememberDrop(window, before, saved, carryClock);
}

/**
 *  After a drag: refits to the new monitor's scaling and saves where the window
 * (and the clock, if it was carried along) ended up.
 */
void DesktopCompanion::rememberDrop(sf::RenderWindow& window, sf::Vector2i before,
                                    std::optional<sf::Vector2i>& saved, bool carryClock) {
    // Dropped on a monitor with different scaling: resize before saving the spot
    updateDpiScales();

    const sf::Vector2i after = window.getPosition();
    if (after == before) return;
    saved = after;

    if (carryClock) {
        // Keep the clock fully on screen, then remember it too (unless it
        // was still on its default spot, which already follows the cat)
        const sf::Vector2i clockSize(m_clockWindow.getSize());
        const sf::Vector2i clockPos = m_clockWindow.getPosition();
        const sf::IntRect  work     = getWorkAreaAt(clockPos + clockSize / 2);
        const sf::Vector2i clamped{
            std::clamp(clockPos.x, work.position.x,
                       std::max(work.position.x, work.position.x + work.size.x - clockSize.x)),
            std::clamp(clockPos.y, work.position.y,
                       std::max(work.position.y, work.position.y + work.size.y - clockSize.y))};
        if (clamped != clockPos) m_clockWindow.setPosition(clamped);
        if (m_settings.clockPosition) m_settings.clockPosition = clamped;
    }
    saveSettings();
}

/**
 *  Picks the cat up: from here the window follows the mouse every frame (not
 * Windows' move loop, which would freeze the cat), so it can dangle and swing
 * while it's carried. A press that doesn't move is just a pet.
 */
void DesktopCompanion::beginCatDrag(sf::Vector2f clickPos) {
    POINT cursor{};
    if (!GetCursorPos(&cursor)) return;
    const sf::Vector2i pos = m_window.getPosition();
    m_catGrabbed  = true;
    m_carrying    = false;
    m_grabOffset  = sf::Vector2i{cursor.x, cursor.y} - pos;
    m_grabStart   = pos;
    m_prevCatPos  = pos;
    m_carryVel    = {0.0f, 0.0f};
    m_grabRig     = (clickPos - sf::Vector2f(Config::SIDE_PADDING, Config::TOP_PADDING)) / Config::SCALE_FACTOR;
    // Carrying the cat carries the clock along, keeping their offset
    m_draggingCat = m_clockWindow.isOpen();
    if (m_draggingCat) {
        m_dragCatStart   = pos;
        m_dragClockStart = m_clockWindow.getPosition();
    }
    SetCapture(static_cast<HWND>(m_window.getNativeHandle()));   // Keep the mouse when it leaves the window
}

/**
 *  Each frame while the cat is held: follows the mouse (once it has moved a
 * few pixels), tracks how fast it's carried, and sets it down when the
 * button comes up.
 */
void DesktopCompanion::updateCatDrag(float dt) {
    if (!m_catGrabbed) return;
    const int button = GetSystemMetrics(SM_SWAPBUTTON) ? VK_RBUTTON : VK_LBUTTON;
    POINT cursor{};
    if (!(GetAsyncKeyState(button) & 0x8000) || !GetCursorPos(&cursor)) {
        ReleaseCapture();
        m_catGrabbed  = false;
        m_draggingCat = false;
        m_carryVel    = {0.0f, 0.0f};
        if (m_carrying) {
            m_carrying = false;
            rememberDrop(m_window, m_grabStart, m_settings.catPosition, m_clockWindow.isOpen());
        }
        return;
    }
    const sf::Vector2i target = sf::Vector2i{cursor.x, cursor.y} - m_grabOffset;
    if (!m_carrying && (std::abs(target.x - m_grabStart.x) > 4 || std::abs(target.y - m_grabStart.y) > 4))
        m_carrying = true;
    if (!m_carrying) return;
    if (target != m_window.getPosition()) {
        // (The move hook brings the clock along)
        SetWindowPos(static_cast<HWND>(m_window.getNativeHandle()), nullptr, target.x, target.y, 0, 0,
                     SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    }
    // How fast it's carried, in window units per second, smoothed a little
    if (dt > 0.0f) {
        const sf::Vector2f raw = sf::Vector2f(target - m_prevCatPos) / (dt * m_mainScale);
        m_carryVel += (raw - m_carryVel) * std::min(1.0f, 14.0f * dt);
    }
    m_prevCatPos = target;
}

/**
 *  Moves the clock with the cat during a drag, keeping the offset it had
 * when the drag began. Runs inside Windows' move loop, so it only moves.
 */
void DesktopCompanion::onCatWindowMoved(sf::Vector2i catPos) {
    if (!m_draggingCat || !m_clockWindow.isOpen()) return;
    const sf::Vector2i clockPos = m_dragClockStart + (catPos - m_dragCatStart);
    SetWindowPos(static_cast<HWND>(m_clockWindow.getNativeHandle()), nullptr,
                 clockPos.x, clockPos.y, 0, 0,
                 SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
}

std::optional<sf::Color> DesktopCompanion::collarColor(const std::string& name) {
    if (name == "red")    return sf::Color(214, 54, 64);
    if (name == "blue")   return sf::Color(58, 118, 212);
    if (name == "green")  return sf::Color(58, 166, 104);
    if (name == "pink")   return sf::Color(236, 104, 160);
    if (name == "purple") return sf::Color(140, 88, 200);
    if (name == "yellow") return sf::Color(244, 196, 48);
    return std::nullopt;   // "none"
}

sf::Color DesktopCompanion::clockEar(bool left) const {
    if (!m_cat.usingBuiltInArt()) return ShapeArt::FUR;
    return left ? m_cat.coat().earLeft : m_cat.coat().earRight;
}

/**
 *  The coat setting changed: the cat redraws itself in its new colours, and
 * the clock sign's ears follow.
 */
void DesktopCompanion::applyCoat() {
    m_cat.setCoat(CatRig::coatNamed(m_settings.coat));
    sf::FloatRect textArea;
    if (m_clockSprite && ShapeArt::drawClockSign(m_clockTexture, textArea, clockEar(true), clockEar(false)))
        m_clockDirty = true;
    m_mainDirty = true;
}

/**
 *  The size setting changed: both windows grow or shrink (the cat staying
 * sat on the same spot), and their saved positions follow.
 */
void DesktopCompanion::applySize() {
    updateDpiScales(true);
    if (m_settings.catPosition) m_settings.catPosition = m_window.getPosition();
    if (m_settings.clockPosition && m_clockWindow.isOpen()) m_settings.clockPosition = m_clockWindow.getPosition();
}

/**
 *  Re-fits both windows to their monitors' display scaling (after a drag, a
 * placement change, or the user changing Windows' Scale setting).
 */
void DesktopCompanion::updateDpiScales(bool keepCatBottom) {
    if (fitWindowToDpi(m_window, m_mainLogicalSize, m_mainScale, keepCatBottom)) {
        updateMarqueeText();     // Re-rasterize text at the new size
        resizeSceneBuffer();       // Re-render the scene at the new resolution
        m_mainDirty = true;
    }
    if (m_clockWindow.isOpen() && fitWindowToDpi(m_clockWindow, m_clockLogicalSize, m_clockScale)) {
        resizeClockBuffer();
        refreshClockTextStyle();
    }
}

/**
 *  Resizes a window to logicalSize x the scale of the monitor under its center.
 * Keeps the center in place (so the monitor, and therefore the scale, can't flip
 * back and forth), keeps it against any work-area edge it was touching (so the
 * default corners stay corners), and keeps it inside that monitor's work area.
 * With keepBottom (a size change, on the same monitor) its bottom edge stays put instead.
 * @return True if the scale changed.
 */
bool DesktopCompanion::fitWindowToDpi(sf::RenderWindow& window, sf::Vector2f logicalSize, float& scale, bool keepBottom) {
    const sf::Vector2i pos    = window.getPosition();
    const sf::Vector2i size   = sf::Vector2i(window.getSize());
    const sf::Vector2i center = pos + size / 2;

    const float newScale = getDpiForPoint(center) / 96.0f * m_settings.sizeScale();   // (Times the size setting)
    if (std::abs(newScale - scale) < 0.01f) return false;
    scale = newScale;

    const sf::Vector2u newSizeU = scaledSize(logicalSize, newScale);
    const sf::Vector2i newSize  = sf::Vector2i(newSizeU);
    const sf::IntRect  work     = getWorkAreaAt(center);
    const int workRight  = work.position.x + work.size.x;
    const int workBottom = work.position.y + work.size.y;
    constexpr int EDGE_SNAP = 2;

    sf::Vector2i newPos = center - newSize / 2;
    if (keepBottom) newPos.y = pos.y + size.y - newSize.y;   // Resized in place: still sitting on the same spot
    if (std::abs(pos.x - work.position.x) <= EDGE_SNAP)        newPos.x = work.position.x;
    else if (std::abs(pos.x + size.x - workRight) <= EDGE_SNAP) newPos.x = workRight - newSize.x;
    if (std::abs(pos.y - work.position.y) <= EDGE_SNAP)         newPos.y = work.position.y;
    else if (std::abs(pos.y + size.y - workBottom) <= EDGE_SNAP) newPos.y = workBottom - newSize.y;

    newPos.x = std::clamp(newPos.x, work.position.x, std::max(work.position.x, workRight - newSize.x));
    newPos.y = std::clamp(newPos.y, work.position.y, std::max(work.position.y, workBottom - newSize.y));

    window.setSize(newSizeU);
    window.setPosition(newPos);
    window.setView(sf::View(sf::FloatRect({0.0f, 0.0f}, logicalSize)));
    return true;
}

/**
 *  Text is rasterized at its character size, so a view scale-up would blur it.
 * Render glyphs at the physical size instead and undo the view scale on the text.
 */
void DesktopCompanion::styleTextForScale(sf::Text& text, unsigned int baseSize, float outline, float scale) {
    text.setCharacterSize(static_cast<unsigned int>(std::lround(baseSize * scale)));
    text.setOutlineThickness(outline * scale);
    text.setScale({1.0f / scale, 1.0f / scale});
}

void DesktopCompanion::refreshClockTextStyle() {
    if (!m_clockText) return;
    styleTextForScale(*m_clockText, CLOCK_TEXT_SIZE, 1.5f, m_clockScale);
    m_clockSignString.clear(); // Force a re-layout on the next update
    m_clockDirty = true;
}

/**
 *  Clock -> Focus -> Break -> Clock, using the configured session lengths.
 */
void DesktopCompanion::cyclePomodoro() {
    if (m_pomodoroMode == PomodoroMode::Clock) {
        m_pomodoroMode = PomodoroMode::Focus;
        m_pomodoroTimeRemaining = m_settings.focusMinutes * 60.0f;
        m_pomodoroRunning = true;
    } else if (m_pomodoroMode == PomodoroMode::Focus) {
        m_pomodoroMode = PomodoroMode::Break;
        m_pomodoroTimeRemaining = m_settings.breakMinutes * 60.0f;
        m_pomodoroRunning = true;
        m_cat.stretch();   // Break time: up out of its loaf with a big stretch and a yawn
    } else {
        m_pomodoroMode = PomodoroMode::Clock;
        m_pomodoroRunning = false;
    }
    m_nudgesLeft = 0;      // You've seen to it: no more pawing at the clock
}

/**
 *  The clock window's centre in the cat's rig coordinates (where to paw and
 * look), if the clock is showing.
 */
std::optional<sf::Vector2f> DesktopCompanion::clockInRig() const {
    if (!m_clockWindow.isOpen() || !m_settings.showClock) return std::nullopt;
    const sf::Vector2f centre = sf::Vector2f(m_clockWindow.getPosition()) + sf::Vector2f(m_clockWindow.getSize()) * 0.5f;
    const sf::Vector2f inCatWindow = (centre - sf::Vector2f(m_window.getPosition())) / m_mainScale;   // Logical units
    return (inCatWindow - sf::Vector2f(Config::SIDE_PADDING, Config::TOP_PADDING)) / Config::SCALE_FACTOR;
}

/**
 *  A song title from either music source: if it's a different song from the
 * last one (not a pause, which empties the title, nor a browser tab's
 * "(3) " notification count), the cat perks up at it.
 */
void DesktopCompanion::noticeSong(const std::string& title) {
    std::string song = title;
    if (song.size() > 3 && song[0] == '(') {   // "(3) Song - YouTube"
        const std::size_t close = song.find(") ");
        if (close != std::string::npos && close > 1 &&
            song.find_first_not_of("0123456789+", 1) == close)
            song.erase(0, close + 2);
    }
    if (song.empty() || song == m_lastSong) return;
    m_lastSong = song;
    if (m_settings.showCat) m_cat.noticeSong();
}

/**
 *  Time's up: a meow, and a paw reached up tapping toward the clock (straight up when the
 * clock is hidden).
 */
void DesktopCompanion::nudgeClock() {
    if (!m_settings.showCat || m_carrying) return;
    meow(0.75f);
    const sf::Vector2f ground = m_cat.groundPoint();
    m_cat.reachToward(clockInRig().value_or(ground + sf::Vector2f{60.0f, -400.0f}));
}

void DesktopCompanion::quit() {
    if (m_clockWindow.isOpen()) m_clockWindow.close();
    m_window.close();
}

/**
 *  Builds the hover media controls (Prev, Play/Pause, Next) as one compact bar
 * centered over the cat's head, just above the ear tips.
 */
void DesktopCompanion::setupMediaControls() {
    // Head and ears in window units (the cat is drawn at SCALE_FACTOR below TOP_PADDING)
    const sf::FloatRect head = m_cat.headBounds();
    const float headCenterX  = Config::SIDE_PADDING + (head.position.x + head.size.x / 2.0f) * Config::SCALE_FACTOR;
    const float earTopY      = Config::TOP_PADDING + head.position.y * Config::SCALE_FACTOR;

    const float k         = 1.3f;    // Overall button size
    const float barHalfH  = 16.0f * k;
    const float barHalfW  = 52.0f * k;
    const float spacing   = 34.0f * k;  // Play center to Prev/Next center
    const float centerX   = std::round(headCenterX);
    const float centerY   = std::round(std::max(barHalfH + 2.0f, earTopY - barHalfH - 6.0f));
    const float prevX     = centerX - spacing;
    const float nextX     = centerX + spacing;

    // Rounded pill behind all three buttons, in the cat's colours
    constexpr int arcPoints = 12;
    m_controlBar.setPointCount(arcPoints * 2);
    for (int i = 0; i < arcPoints; ++i) {
        const float a = 3.14159265f * (0.5f + static_cast<float>(i) / (arcPoints - 1));   // Left end, top to bottom
        m_controlBar.setPoint(i, {-(barHalfW - barHalfH) + barHalfH * std::cos(a), -barHalfH * std::sin(a)});
        m_controlBar.setPoint(i + arcPoints, {(barHalfW - barHalfH) - barHalfH * std::cos(a), barHalfH * std::sin(a)});
    }
    m_controlBar.setFillColor(ShapeArt::OUTLINE);
    m_controlBar.setOutlineColor(ShapeArt::FUR);
    m_controlBar.setOutlineThickness(2.0f * k);
    m_controlBar.setPosition({centerX, centerY});

    // Play/Pause: a cream disc with a dark icon
    styleButtonBg(m_playBg, 12.0f * k, 0.0f, {centerX, centerY});
    m_playBg.setFillColor(ShapeArt::FUR_LIGHT);
    styleTriangle(m_playIcon, {0.0f, -6.0f * k}, {0.0f, 6.0f * k}, {10.0f * k, 0.0f}, {3.5f * k, 0.0f}, {centerX, centerY});
    styleBar(m_pauseBar1, {3.0f * k, 11.0f * k}, {centerX - 3.0f * k, centerY});
    styleBar(m_pauseBar2, {3.0f * k, 11.0f * k}, {centerX + 3.0f * k, centerY});
    for (sf::Shape* s : std::initializer_list<sf::Shape*>{&m_playIcon, &m_pauseBar1, &m_pauseBar2})
        s->setFillColor(ShapeArt::OUTLINE);

    // Previous / Next: cream icons straight on the bar (the discs are click areas)
    styleButtonBg(m_prevBg, 14.0f * k, 0.0f, {prevX, centerY});
    m_prevBg.setFillColor(ShapeArt::OUTLINE);
    styleTriangle(m_prevTriangle, {0.0f, -5.5f * k}, {0.0f, 5.5f * k}, {-8.0f * k, 0.0f}, {-2.0f * k, 0.0f}, {prevX, centerY});
    styleBar(m_prevBar, {2.5f * k, 11.0f * k}, {prevX - 5.0f * k, centerY});

    styleButtonBg(m_nextBg, 14.0f * k, 0.0f, {nextX, centerY});
    m_nextBg.setFillColor(ShapeArt::OUTLINE);
    styleTriangle(m_nextTriangle, {0.0f, -5.5f * k}, {0.0f, 5.5f * k}, {8.0f * k, 0.0f}, {2.0f * k, 0.0f}, {nextX, centerY});
    styleBar(m_nextBar, {2.5f * k, 11.0f * k}, {nextX + 5.0f * k, centerY});
    for (sf::Shape* s : std::initializer_list<sf::Shape*>{&m_prevTriangle, &m_prevBar, &m_nextTriangle, &m_nextBar})
        s->setFillColor(ShapeArt::FUR_LIGHT);
}

// =============================================================================
// Application Loop
// =============================================================================

/**
 *  Core application execution loop. Runs delta clock and updates subsystems.
 * Paces itself: full frame rate while something is animating, a low tick rate
 * with no redraws while idle (redrawing layered windows is the main CPU cost).
 */
void DesktopCompanion::run() {
    sf::Clock deltaClock;
    sf::Clock frameClock;
    while (m_window.isOpen()) {
        float dt = deltaClock.restart().asSeconds();
        processEvents();
        updateCatDrag(dt);
        if (!m_window.isOpen()) break;
        checkSettingsFile(dt);
        updateFullscreen(dt);
        updateAnimation(dt);

        // The cat is always gently moving, so it redraws every tick while shown;
        // the tick rate drops when only calm idle motion is happening.
        // A hidden cat needs no frames; particles still advance at the idle rate
        const bool busy = catShown() && isMainWindowAnimating();
        render(catShown() || m_mainDirty);

        unsigned int fps = Config::IDLE_TICK_HZ;
        if (busy)                               fps = Config::TARGET_FPS;
        else if (catShown())                    fps = (m_cat.sleepAmount() > 0.95f) ? Config::CAT_SLEEP_FPS
                                                                                     : Config::CAT_IDLE_FPS;
        const float tickRate = static_cast<float>(fps);
        const sf::Time remaining = sf::seconds(1.0f / tickRate) - frameClock.getElapsedTime();
        if (remaining > sf::Time::Zero) sf::sleep(remaining);
        frameClock.restart();
    }
}

/**
 *  True while anything in the main window moves from frame to frame.
 */
bool DesktopCompanion::isMainWindowAnimating() const {
    return m_musicActive || m_isRaining || m_mouseMovedTimer > 0.0f ||
           (m_trackText && m_sourcePlaying) ||
           !m_flowers.empty() || !m_sparkles.empty() || !m_starBits.empty() || !m_sleepZs.empty() || isSnowing() || !m_snow.empty() || m_boltTime >= 0.0f ||
           !m_raindrops.empty() || !m_splashes.empty() || !m_ripples.empty() ||
           m_purrTime > 0.0f || m_purrLevel > 0.0f || (m_settings.showCat && m_cat.busy()) ||
           (yarnShown() && (m_yarnAwake > 0.0f || m_yarnHeld || !m_yarnPlaced)) ||
           (m_settings.showCat && (m_bowlBump > 0.0f || std::any_of(m_treats.begin(), m_treats.end(), [](const Treat& t) { return !t.settled; })));
}

// =============================================================================
// Text & UI Updating Logic
// =============================================================================

/**
 *  Rebuilds the scrolling marquee text string combining track name and weather details.
 */
void DesktopCompanion::updateMarqueeText() {
    if (!m_hasFont) return;

    const int temp = static_cast<int>(std::round(m_currentTemp));
    const std::string& city = m_settings.displayCity.empty() ? m_settings.city : m_settings.displayCity;

    std::string rawText = currentTrackLabel() + "   |   " + city + "  :  " + std::to_string(temp) +
                          "\xC2\xB0" + (m_settings.metric ? "C" : "F") +
                          (m_weatherCondition.empty() ? "" : "  " + m_weatherCondition);

    m_trackText.emplace(m_font, sf::String::fromUtf8(rawText.begin(), rawText.end()), TRACK_TEXT_SIZE);
    m_trackText->setFillColor(sf::Color::White);
    m_trackText->setOutlineColor(sf::Color::Black);
    styleTextForScale(*m_trackText, TRACK_TEXT_SIZE, 1.0f, m_mainScale);
}

/**
 *  Advances the Pomodoro countdown while a Focus/Break session is running.
 * @param dt Delta time in seconds since the last frame.
 */
void DesktopCompanion::updatePomodoro(float dt) {
    // Once a session runs out the cat lets you know: it gets up, meows and
    // paws at the clock, again every so often until you move the timer on
    m_pomodoroAlert = std::max(0.0f, m_pomodoroAlert - dt);
    if (m_nudgesLeft > 0) {
        m_pomodoroAlert = std::max(m_pomodoroAlert, 3.0f);   // Stays up, watching the clock
        m_nudgeTimer -= dt;
        if (m_nudgeTimer <= 0.0f) {
            nudgeClock();
            m_nudgeTimer = 15.0f;
            if (--m_nudgesLeft == 0) m_pomodoroAlert = 6.0f;
        }
    }

    if (m_pomodoroMode == PomodoroMode::Clock || !m_pomodoroRunning) return;

    m_pomodoroTimeRemaining -= dt;
    if (m_pomodoroTimeRemaining <= 0.0f) {
        m_pomodoroTimeRemaining = 0.0f;
        m_pomodoroRunning = false;
        m_nudgesLeft = 4;
        m_nudgeTimer = 1.5f;   // Time to get up out of its loaf (or wake) first
    }
}

/**
 *  Updates the clock sign string based on Pomodoro mode or clock time.
 * Text layout is only recomputed when the displayed string actually changes.
 */
void DesktopCompanion::updateClockSignText() {
    if (!m_clockText || !m_clockWindow.isOpen()) return;

    std::string displayText;

    if (m_pomodoroMode == PomodoroMode::Clock) {
        displayText = getCurrentTimeString();
    } else {
        int totalSec = static_cast<int>(std::ceil(m_pomodoroTimeRemaining));
        int mins = totalSec / 60;
        int secs = totalSec % 60;

        std::ostringstream ss;
        ss << ((m_pomodoroMode == PomodoroMode::Focus) ? "FOCUS " : "REST ")
           << std::setw(2) << std::setfill('0') << mins << ":"
           << std::setw(2) << std::setfill('0') << secs;
        displayText = ss.str();
    }

    if (displayText == m_clockSignString) return;
    m_clockSignString = displayText;
    m_clockDirty = true;

    m_clockText->setString(sf::String::fromUtf8(displayText.begin(), displayText.end()));

    // Center the visible glyphs on the chalkboard (local bounds start below
    // the line top, so include their offset)
    const sf::FloatRect textBounds = m_clockText->getLocalBounds();
    m_clockText->setOrigin(textBounds.position + textBounds.size / 2.0f);

    const sf::Vector2f center = m_clockTextArea.position + m_clockTextArea.size / 2.0f;
    // Snap to whole physical pixels so the chalk lettering stays crisp
    m_clockText->setPosition({std::round(center.x * m_clockScale) / m_clockScale,
                              std::round(center.y * m_clockScale) / m_clockScale});
}

// =============================================================================
// Helper Graphics & Effects
// =============================================================================

/**
 *  Draws a filled circle using the shared reusable brush shape.
 */
void DesktopCompanion::drawCircle(sf::Vector2f center, float radius, sf::Color color) {
    m_circleBrush.setRadius(radius);
    m_circleBrush.setOrigin({radius, radius});
    m_circleBrush.setPosition(center);
    m_circleBrush.setFillColor(color);
    m_target->draw(m_circleBrush);
}

/**
 *  Draws one layer of the rain. The far layer (drawn before the cat) is the
 * thin, faint streaks; the near layer is the brighter streaks, the drops
 * running off the leaf, the splash droplets and the ripples on the ground.
 */
void DesktopCompanion::drawRain(bool nearLayer) {
    // Streaks taper from a fine tail to a rounder head, along their motion
    m_rainVertices.clear();
    for (const RainDrop& drop : m_raindrops) {
        if (drop.drip || (drop.depth > 0.35f) != nearLayer) continue;
        const float speed = std::hypot(drop.velocity.x, drop.velocity.y);
        if (speed < 1.0f) continue;
        const sf::Vector2f dir = drop.velocity / speed, side{-dir.y, dir.x};
        const float head = 0.45f + 0.6f * drop.depth, tail = 0.15f;   // Half-widths, px
        const sf::Vector2f h = drop.position, t = drop.position - dir * drop.length;
        const float k = drop.depth;
        const sf::Color color(static_cast<std::uint8_t>(140 + 60 * k), static_cast<std::uint8_t>(165 + 57 * k), static_cast<std::uint8_t>(205 + 50 * k));
        for (sf::Vector2f v : {t + side * tail, t - side * tail, h + side * head,
                               h + side * head, t - side * tail, h - side * head})
            m_rainVertices.append(sf::Vertex{v, color});
    }
    if (m_rainVertices.getVertexCount() > 0) m_target->draw(m_rainVertices);
    if (!nearLayer) return;

    // Drops running off the leaf: round, with a short trail once they speed up
    const sf::Color dripColor(205, 228, 255);
    for (const RainDrop& drop : m_raindrops) {
        if (!drop.drip) continue;
        const float k     = drop.heavy ? 1.55f : 1.0f;   // Heavy drips are bigger
        const float trail = std::min(drop.velocity.y * 0.025f, 9.0f) * (drop.heavy ? 1.3f : 1.0f);
        sf::VertexArray streak(sf::PrimitiveType::Triangles);
        const sf::Vector2f p = drop.position;
        for (sf::Vector2f v : {p + sf::Vector2f{-0.2f * k, -trail}, p + sf::Vector2f{0.2f * k, -trail}, p + sf::Vector2f{1.3f * k, 0.0f},
                               p + sf::Vector2f{1.3f * k, 0.0f}, p + sf::Vector2f{-0.2f * k, -trail}, p + sf::Vector2f{-1.3f * k, 0.0f}})
            streak.append(sf::Vertex{v, dripColor});
        m_target->draw(streak);
        drawCircle(p, 1.6f * k, dripColor);
    }

    // Splash droplets shrink as they fly
    for (const RainSplash& splash : m_splashes) {
        const float life = std::clamp(splash.lifetime / splash.maxLifetime, 0.0f, 1.0f);
        drawCircle(splash.position, std::max(0.6f, splash.size * std::sqrt(life)), sf::Color(215, 235, 255));
    }

    // Ripples: a flat ring spreading out on the ground, thinning as it goes
    sf::CircleShape ring(1.0f, 24);
    ring.setFillColor(sf::Color::Transparent);
    for (const RainRipple& ripple : m_ripples) {
        const float u = ripple.age / ripple.life;
        const float r = 1.5f + ripple.radius * std::sqrt(u);
        ring.setRadius(r);
        ring.setOrigin({r, r});
        ring.setScale({1.0f, 0.3f});
        ring.setPosition(ripple.position);
        ring.setOutlineThickness(u < 0.6f ? 1.2f : 0.8f);
        ring.setOutlineColor(sf::Color(185, 210, 245));
        m_target->draw(ring);
    }
}

/**
 *  Procedurally renders a 5-petal flower particle for pet/click interactions.
 * @param flower FlowerParticle struct detailing position, scale, rot, and colors.
 */
void DesktopCompanion::drawFlower(const FlowerParticle& flower) {
    std::uint8_t a = static_cast<std::uint8_t>(std::clamp(flower.alpha, 0.0f, 255.0f));

    sf::Color petalCol = flower.petalColor;
    petalCol.a = a;

    sf::Color centerCol = flower.centerColor;
    centerCol.a = a;

    constexpr int PETAL_COUNT = 5;
    float petalDistance = 7.0f * flower.scale;
    float petalRadius   = 6.5f * flower.scale;
    float centerRadius  = 5.0f * flower.scale;

    // Draw surrounding petals
    for (int i = 0; i < PETAL_COUNT; ++i) {
        float angle = (i * 2.0f * PI / PETAL_COUNT) + (flower.rotation * PI / 180.0f);
        sf::Vector2f petalPos = flower.position + sf::Vector2f(std::cos(angle), std::sin(angle)) * petalDistance;
        drawCircle(petalPos, petalRadius, petalCol);
    }

    // Draw central flower core
    drawCircle(flower.position, centerRadius, centerCol);
}

/**
 *  Spawns rain splash particles when drops collide with leaf/head/ground.
 * @param hitPos Exact collision coordinate vector.
 * @param bounceDirX Horizontal deflection velocity multiplier based on curve offset.
 */
void DesktopCompanion::spawnRainSplash(sf::Vector2f hitPos, float bounceDirX, bool onGround) {
    auto uniform = [this](float lo, float hi) { return std::uniform_real_distribution<float>(lo, hi)(m_rng); };
    // A few droplets thrown up and out, a little more to the downhill side;
    // on the ground a small crown, with a ring spreading out
    const int count = std::uniform_int_distribution<int>(onGround ? 1 : 2, onGround ? 3 : 4)(m_rng);
    for (int i = 0; i < count; ++i) {
        RainSplash splash;
        splash.position    = hitPos;
        splash.velocity    = {uniform(-55.0f, 55.0f) + bounceDirX, onGround ? uniform(-75.0f, -35.0f) : uniform(-95.0f, -40.0f)};
        splash.size        = uniform(0.9f, 1.7f);
        splash.maxLifetime = splash.lifetime = uniform(0.22f, 0.38f);
        m_splashes.push_back(splash);
    }
    if (onGround) {
        RainRipple ripple;
        ripple.position = hitPos;
        ripple.radius   = uniform(4.0f, 7.0f);
        ripple.life     = uniform(0.28f, 0.42f);
        m_ripples.push_back(ripple);
    }
}

// =============================================================================
// Asynchronous Weather Fetching
// =============================================================================

/**
 *  Launches dedicated background thread for OpenWeatherMap HTTP API updates via WinINet.
 * The worker never touches UI state; it posts a WeatherReport that the main
 * thread picks up in applyPendingWeather().
 */
void DesktopCompanion::startWeatherWorker() {
    std::string apiKey = m_settings.weatherApiKey;
    if (apiKey.empty()) apiKey = loadWeatherApiKey(Config::WEATHER_API_KEY_FILE);
    if (apiKey.empty() || m_settings.city.empty()) {
        std::cout << "[Info] No OpenWeatherMap API key or city set (settings.ini, " << Config::WEATHER_API_KEY_FILE
                  << ", or OPENWEATHER_API_KEY); live weather disabled." << std::endl;
        return;
    }

    const std::string path = "/data/2.5/weather?q=" + urlEncode(m_settings.city) + "&appid=" + urlEncode(apiKey) +
                             "&units=" + (m_settings.metric ? "metric" : "imperial");
    const auto interval = std::chrono::minutes(m_settings.weatherUpdateMinutes);

    m_weatherThread = std::thread([this, path, interval]() {
        std::unique_lock<std::mutex> lock(m_weatherMutex);
        while (!m_stopWeatherThread) {
            lock.unlock();
            std::string json = fetchURL("api.openweathermap.org", path);
            lock.lock();

            // Only publish real readings; keep previous values on network/API errors
            if (json.find("\"temp\":") != std::string::npos) {
                m_pendingWeather = WeatherReport{ parseIsRaining(json),
                                                  parseTemperature(json),
                                                  parseWeatherCondition(json),
                                                  parseIsDaytime(json) };
            }

            // Sleep until the next poll, waking immediately on shutdown
            m_weatherCv.wait_for(lock, interval, [this] { return m_stopWeatherThread; });
        }
    });
}

/**
 *  Wakes and joins the weather worker (if running) and drops any unapplied
 * report, so it can be restarted with new settings.
 */
void DesktopCompanion::stopWeatherWorker() {
    {
        std::lock_guard<std::mutex> lock(m_weatherMutex);
        m_stopWeatherThread = true;
    }
    m_weatherCv.notify_all();
    if (m_weatherThread.joinable()) {
        m_weatherThread.join();
    }

    std::lock_guard<std::mutex> lock(m_weatherMutex);
    m_stopWeatherThread = false;
    m_pendingWeather.reset();
}

/**
 *  Applies the latest weather report posted by the worker thread (main thread only).
 */
void DesktopCompanion::applyPendingWeather() {
    std::optional<WeatherReport> report;
    {
        std::lock_guard<std::mutex> lock(m_weatherMutex);
        report.swap(m_pendingWeather);
    }
    if (!report) return;

    m_isRaining        = report->isRaining;
    m_currentTemp      = report->temp;
    m_weatherCondition = std::move(report->condition);
    m_isDaytime        = report->isDay;
    m_weatherKnown     = true;
    updateMarqueeText();
}

// =============================================================================
// Playlist & Audio Processing
// =============================================================================

/**
 *  Scans the configured music folder (then `assets/`, then a single fallback file)
 * for audio files. Paths stay as fs::path so non-ASCII file names work.
 */
void DesktopCompanion::scanPlaylist() {
    m_playlist.clear();

    auto collectFrom = [this](const fs::path& dir) {
        std::error_code ec;
        if (!fs::is_directory(dir, ec)) return;

        for (const auto& entry : fs::directory_iterator(dir, ec)) {
            if (entry.is_regular_file(ec) && isAudioExtension(entry.path())) {
                m_playlist.push_back(entry.path());
            }
        }
        std::sort(m_playlist.begin(), m_playlist.end());
    };

    collectFrom(fs::u8path(m_settings.musicFolder));
    if (m_playlist.empty()) collectFrom("assets/");

    if (m_playlist.empty() && fs::exists(Config::SINGLE_AUDIO_FALLBACK)) {
        m_playlist.push_back(Config::SINGLE_AUDIO_FALLBACK);
    }
}

/**
 *  Loads a music track by playlist index and attaches the beat-analysis tap.
 * @param index Playlist index.
 * @param startPlaying Immediate playback flag.
 * @return True if loaded successfully, false otherwise.
 */
bool DesktopCompanion::loadTrack(size_t index, bool startPlaying) {
    if (m_playlist.empty() || index >= m_playlist.size()) return false;

    m_music.stop();

    const fs::path& path = m_playlist[index];
    if (!m_music.openFromFile(path)) {
        std::cerr << "[Error] Failed to open track: " << path.u8string() << std::endl;
        return false;
    }

    // Measure RMS on the audio thread as samples stream through, instead of
    // decoding the whole file into a second buffer (hundreds of MB for long mixes)
    m_audioRms.store(0.0f, std::memory_order_relaxed);
    m_music.setEffectProcessor([this](const float* inputFrames, unsigned int& inputFrameCount,
                                      float* outputFrames, unsigned int& outputFrameCount,
                                      unsigned int frameChannelCount) {
        const unsigned int sampleCount = outputFrameCount * frameChannelCount;
        double sumSquare = 0.0;
        for (unsigned int i = 0; i < sampleCount; ++i) {
            const float sample = inputFrames ? inputFrames[i] : 0.0f; // Silence if no input
            outputFrames[i] = sample;                                // Pass-through
            sumSquare += static_cast<double>(sample) * sample;
        }
        inputFrameCount = outputFrameCount;

        if (sampleCount > 0) {
            m_audioRms.store(static_cast<float>(std::sqrt(sumSquare / sampleCount)), std::memory_order_relaxed);
        }
    });

    m_music.setLooping(false);

    m_hasAudio = true;
    m_currentTrackIndex = index;

    m_localTrackName = path.stem().u8string();
    if (startPlaying) noticeSong(m_localTrackName);
    updateMarqueeText();
    m_textXPos = m_mainLogicalSize.x;

    if (startPlaying) {
        m_music.play();
    }
    m_wasPlaying = startPlaying;

    return true;
}

/**
 *  Returns a uniformly random playlist index (playlist must be non-empty).
 */
size_t DesktopCompanion::randomTrackIndex() {
    std::uniform_int_distribution<size_t> dist(0, m_playlist.size() - 1);
    return dist(m_rng);
}

/**
 *  Triggers physical pet squish effect and flower bloom particle.
 * @param clickPos Mouse click coordinate relative to window.
 */
/**
 *  Whether the purr is heard: the sound is on, loud enough, and loaded.
 */
bool DesktopCompanion::purrAudible() const {
    return m_purr && m_settings.purrSound && m_settings.purrVolume > 0;
}

/**
 *  Keeps the cat purring for at least `seconds` more (the sound fades in if it
 * wasn't playing; with the purr sound off, it purrs silently).
 */
void DesktopCompanion::purr(float seconds) {
    if (m_cat.grumpy() > 0.0f) return;
    m_purrTime = std::max(m_purrTime, seconds);
    if (purrAudible() && m_purr->getStatus() != sf::Sound::Status::Playing) {   // From a random spot, so each purr differs
        const float length = m_purrBuffer.getDuration().asSeconds();
        m_purr->play();
        m_purr->setPlayingOffset(sf::seconds(std::uniform_real_distribution<float>(0.0f, length * 0.9f)(m_rng)));
    }
}

/**
 *  Plays one of the meows (not the same one twice running) at a random
 * loudness from minGain up, unless one is still going or the meow is off.
 * The cat's mouth follows the sound.
 */
bool DesktopCompanion::meow(float minGain) {
    if (!m_meow || !m_settings.meowSound || m_settings.meowVolume <= 0) return false;
    const bool meowing = m_meow->getStatus() == sf::Sound::Status::Playing && m_meowIndex >= 0
                      && m_meow->getPlayingOffset().asSeconds() < m_meowEnd[m_meowIndex];
    if (meowing) return false;
    const int count = static_cast<int>(m_meowBuffers.size());
    int pick = std::uniform_int_distribution<int>(0, count - 1)(m_rng);
    if (count > 1 && pick == m_meowIndex) pick = (pick + 1 + std::uniform_int_distribution<int>(0, count - 2)(m_rng)) % count;
    m_meowIndex = pick;
    m_meow->setBuffer(m_meowBuffers[pick]);
    m_meowGain = std::uniform_real_distribution<float>(minGain, 1.0f)(m_rng);   // Some soft, some loud
    m_meow->setVolume(m_meowGain * static_cast<float>(m_settings.meowVolume));
    m_meow->play();
    return true;
}

void DesktopCompanion::triggerPetEffect(sf::Vector2f clickPos) {
    // A meow, picked at random (not the same one twice running); a pet while
    // one is still going doesn't cut it off
    const bool canMeow = m_meow && m_settings.meowSound && m_settings.meowVolume > 0;   // (Off: no meow, mouth stays shut)
    // Over-petted: no meow, no flowers, and the purr stops for a moment
    if (!m_cat.pet(canMeow)) { m_purrTime = 0.0f; return; }
    meow(0.55f);

    static const sf::Color PETAL_PALETTE[] = {
        sf::Color(255, 183, 197),
        sf::Color(255, 209, 220),
        sf::Color(225, 200, 255),
        sf::Color(255, 255, 235),
        sf::Color(255, 218, 185)
    };

    std::uniform_int_distribution<size_t> colorDist(0, std::size(PETAL_PALETTE) - 1);
    std::uniform_real_distribution<float> rotDist(0.0f, 360.0f);
    std::uniform_real_distribution<float> scaleDist(0.85f, 1.25f);

    FlowerParticle flower;
    flower.position    = clickPos;
    flower.petalColor  = PETAL_PALETTE[colorDist(m_rng)];
    flower.centerColor = sf::Color(255, 225, 100);
    flower.rotation    = rotDist(m_rng);
    flower.maxScale    = scaleDist(m_rng);
    flower.lifetime    = 0.75f;
    flower.maxLifetime = 0.75f;

    m_flowers.push_back(flower);
}

/**
 *  Toggles music state between Play and Pause.
 */
void DesktopCompanion::toggleMusic() {
    if (!m_hasAudio && !m_playlist.empty()) {
        loadTrack(randomTrackIndex(), true);
        return;
    }

    if (m_music.getStatus() == sf::Music::Status::Playing) {
        m_music.pause();
        m_wasPlaying = false;
    } else {
        m_music.play();
        m_wasPlaying = true;
    }
}

/**
 *  Navigates to previous music track or pops track history stack.
 */
void DesktopCompanion::previousTrack() {
    if (m_playlist.empty()) return;

    bool shouldPlay = (m_music.getStatus() == sf::Music::Status::Playing) || m_wasPlaying;
    size_t prevIndex;

    if (!m_history.empty()) {
        prevIndex = m_history.back();
        m_history.pop_back();
    } else {
        prevIndex = (m_currentTrackIndex + m_playlist.size() - 1) % m_playlist.size();
    }

    loadTrack(prevIndex, shouldPlay || !m_hasAudio);
}

/**
 *  Picks a random non-repeating track and appends current track to history.
 */
void DesktopCompanion::nextTrack() {
    if (m_playlist.empty()) return;

    bool shouldPlay = (m_music.getStatus() == sf::Music::Status::Playing) || m_wasPlaying;

    m_history.push_back(m_currentTrackIndex);

    size_t nextIndex = m_currentTrackIndex;
    if (m_playlist.size() > 1) {
        do {
            nextIndex = randomTrackIndex();
        } while (nextIndex == m_currentTrackIndex);
    }

    loadTrack(nextIndex, shouldPlay || !m_hasAudio);
}

// =============================================================================
// Media Control Routing (System Apps vs Local Player)
// =============================================================================

/**
 *  Play/Pause for the active music source.
 */
void DesktopCompanion::mediaPlayPause() {
    if (m_settings.musicSource == MusicSource::System) {
        sendMediaKey(MediaKey::PlayPause);
    } else {
        toggleMusic();
    }
}

/**
 *  Next track for the active music source.
 */
void DesktopCompanion::mediaNext() {
    if (m_settings.musicSource == MusicSource::System) {
        sendMediaKey(MediaKey::Next);
    } else {
        nextTrack();
    }
}

/**
 *  Previous track for the active music source.
 */
void DesktopCompanion::mediaPrevious() {
    if (m_settings.musicSource == MusicSource::System) {
        sendMediaKey(MediaKey::Previous);
    } else {
        previousTrack();
    }
}

/**
 *  Switches controls between other apps (System) and the built-in playlist (Local).
 * Leaving Local pauses its playback so the two never play over each other.
 */
void DesktopCompanion::toggleMusicSource() {
    setMusicSource(m_settings.musicSource == MusicSource::Local ? MusicSource::System : MusicSource::Local);
}

/**
 *  Selects the music source, remembering it in settings.ini unless persist is false.
 */
void DesktopCompanion::setMusicSource(MusicSource source, bool persist) {
    if (source == m_settings.musicSource) return;
    m_settings.musicSource = source;

    if (source == MusicSource::System && m_isPlaying) {
        m_music.pause();
        m_wasPlaying = false;
    }

    std::cout << "[Info] Music source: "
              << (source == MusicSource::System ? "System (Spotify/YouTube/any app)" : "Local playlist")
              << std::endl;
    updateMarqueeText();
    syncTrayMenu();
    if (persist) saveSettings();
}

/**
 *  Marquee label for the active source's current track.
 */
std::string DesktopCompanion::currentTrackLabel() const {
    if (m_settings.musicSource == MusicSource::Local) return m_localTrackName;
    return m_nowPlayingTitle.empty() ? std::string("Now Playing") : m_nowPlayingTitle;
}

/**
 *  Tracks whether any app is producing sound and polls the now-playing title.
 * Requires ~0.4 s of sustained sound so notification blips don't count as music,
 * and ~1.5 s of silence before treating playback as stopped.
 * @param dt Delta time in seconds since last frame.
 */
void DesktopCompanion::updateSystemAudio(float dt) {
    // The purr: fades in quickly when petted, keeps going a few seconds after
    // the last pet, then fades out and stops
    m_purrTime = std::max(0.0f, m_purrTime - dt);   // (With the sound off it still purrs, silently)
    if (m_purr) {
        const bool purring = m_purrTime > 0.0f && purrAudible();
        m_purrLevel += ((purring ? 1.0f : 0.0f) - m_purrLevel) * std::min(1.0f, (purring ? 8.0f : 1.8f) * dt);
        const bool playing = m_purr->getStatus() == sf::Sound::Status::Playing;
        if (!purring && m_purrLevel < 0.01f) {
            m_purrLevel = 0.0f;
            if (playing) m_purr->stop();
        }
        // A streak of pets makes it louder, and slower and deeper
        const float pleased = m_cat.pleased();
        m_purr->setVolume(std::min(100.0f, m_purrLevel * static_cast<float>(m_settings.purrVolume) * (1.0f + 0.7f * pleased)));
        m_purr->setPitch(1.0f - 0.14f * pleased);
        if (playing) m_purrQuiet = 0.6f;   // Covers the tail end still in the loopback
        else         m_purrQuiet = std::max(0.0f, m_purrQuiet - dt);
    }
    if (m_meow && m_meow->getStatus() == sf::Sound::Status::Playing) m_purrQuiet = std::max(m_purrQuiet, 0.6f);
    // The loopback hears everything played, our purr and meows too: while they play,
    // hold the music detection where it was, so they aren't taken for music
    if (m_purrQuiet > 0.0f) {
        m_systemAudioActive = m_systemSoundTime > 0.4f;
        return;
    }

    if (m_systemAudio.rms() > m_settings.audioThreshold) {
        m_systemSoundTime  += dt;
        m_systemSilenceTime = 0.0f;
    } else {
        m_systemSilenceTime += dt;
        if (m_systemSilenceTime > 1.5f) m_systemSoundTime = 0.0f;
    }
    m_systemAudioActive = m_systemSoundTime > 0.4f;

    if (m_settings.musicSource != MusicSource::System) return;

    m_nowPlayingTimer -= dt;
    if (m_nowPlayingTimer <= 0.0f) {
        m_nowPlayingTimer = Config::NOW_PLAYING_POLL_SEC;
        std::string title = getNowPlayingTitle();
        if (title != m_nowPlayingTitle) {
            noticeSong(title);
            m_nowPlayingTitle = std::move(title);
            updateMarqueeText();
        }
    }
}

// =============================================================================
// State & Physics Animation Update Engine
// =============================================================================

/**
 *  Comprehensive animation and physics update pipeline executed every frame.
 * @param dt Delta time in seconds since last frame.
 */
void DesktopCompanion::updateAnimation(float dt) {
    applyPendingWeather();
    updatePomodoro(dt);
    updateClockSignText();

    // Auto-advance playlist when playing track reaches end
    if (m_hasAudio && m_wasPlaying && m_music.getStatus() == sf::Music::Status::Stopped) {
        nextTrack();
    }

    // Query the audio device once per frame; reused by update and render
    m_isPlaying = m_hasAudio && m_music.getStatus() == sf::Music::Status::Playing;

    updateSystemAudio(dt);
    m_sourcePlaying = (m_settings.musicSource == MusicSource::Local) ? m_isPlaying : m_systemAudioActive;
    m_musicActive   = m_isPlaying || m_systemAudioActive;

    const float windowWidth  = m_mainLogicalSize.x;
    const float windowHeight = m_mainLogicalSize.y;
    const float catCenterX   = Config::SIDE_PADDING + m_cat.groundPoint().x * Config::SCALE_FACTOR;

    // -------------------------------------------------------------------------
    // Raindrop Physics & Collision Detection
    // -------------------------------------------------------------------------
    // Rain falls at a steady rate (not per frame), in showers that come
    // heavier and lighter. Each drop gets a depth: far ones are thin, short,
    // slow and fall behind the cat; near ones are longer and faster and land
    // on the leaf or the cat. All slant with the same wind that blows the leaf.
    const float wind = m_cat.wind();
    if (m_isRaining) {
        auto uniform = [this](float lo, float hi) { return std::uniform_real_distribution<float>(lo, hi)(m_rng); };
        m_rainHeavyTimer -= dt;
        if (m_rainHeavyTimer <= 0.0f) {
            m_rainHeavyTimer  = uniform(4.0f, 10.0f);
            m_rainHeavyTarget = uniform(0.45f, 1.0f);
        }
        m_rainHeaviness += (m_rainHeavyTarget - m_rainHeaviness) * std::min(1.0f, 0.5f * dt);

        m_rainSpawn += dt * 130.0f * m_rainHeaviness;
        for (; m_rainSpawn >= 1.0f; m_rainSpawn -= 1.0f) {
            RainDrop drop;
            drop.depth    = uniform(0.0f, 1.0f);
            const float speed = 330.0f + 260.0f * drop.depth + uniform(-30.0f, 30.0f);
            drop.velocity = {speed * (-0.07f + 0.16f * wind), speed};
            drop.length   = 7.0f + 11.0f * drop.depth + uniform(-1.5f, 1.5f);
            drop.position = {uniform(-30.0f, windowWidth + 40.0f), uniform(-40.0f, -5.0f)};
            m_raindrops.push_back(drop);
        }

        // Now and then a drop gathers at the leaf tip and runs off
        m_leafDripTimer -= dt;
        if (m_leafDripTimer <= 0.0f) {
            m_leafDripTimer = uniform(0.5f, 1.6f);
            if (const auto tip = m_cat.leafTip()) {
                RainDrop drip;
                drip.drip     = true;
                drip.position = {Config::SIDE_PADDING + tip->x * Config::SCALE_FACTOR, Config::TOP_PADDING + tip->y * Config::SCALE_FACTOR + 2.0f};
                drip.velocity = {0.0f, 15.0f};
                drip.heavy    = uniform(0.0f, 1.0f) < 0.15f;
                m_raindrops.push_back(drip);
            }
        }
    } else {
        m_rainSpawn = 0.0f;
    }

    const float floorY = windowHeight - 6.0f;
    eraseIf(m_raindrops, [&](RainDrop& drop) {
        if (drop.drip) drop.velocity.y += 900.0f * dt;   // Falls from rest
        else           drop.velocity.x += ((-0.07f + 0.16f * wind) * drop.velocity.y - drop.velocity.x) * std::min(1.0f, 2.0f * dt);
        drop.position += drop.velocity * dt;

        // Near drops land on the leaf (while it's up) or the cat's head, where
        // those are right now, and splash off toward the downhill side
        if (!drop.drip && drop.depth > 0.35f) {
            if (const auto surface = m_cat.rainSurfaceY((drop.position.x - Config::SIDE_PADDING) / Config::SCALE_FACTOR)) {
                const float surfaceY = Config::TOP_PADDING + *surface * Config::SCALE_FACTOR;
                if (drop.position.y >= surfaceY && drop.position.y <= surfaceY + 30.0f) {
                    spawnRainSplash({drop.position.x, surfaceY}, (drop.position.x - catCenterX) * 0.8f);
                    return true;
                }
            }
        }

        // The ground: far drops land a little further back (higher up)
        const float groundY = floorY - (drop.drip ? 0.0f : 5.0f * (1.0f - drop.depth));
        if (drop.position.y >= groundY) {
            if (drop.drip || drop.depth > 0.35f) spawnRainSplash({drop.position.x, groundY}, 0.0f, true);
            if (drop.heavy) {   // A big plop right beside it: ears go flat
                spawnRainSplash({drop.position.x, groundY}, 0.0f, true);
                if (std::abs(drop.position.x - catCenterX) < 170.0f) m_cat.dripStartle();
            }
            return true;
        }
        return false;
    });

    // Splash droplets arc up and fall back, shrinking away; ripples spread
    eraseIf(m_splashes, [dt](RainSplash& splash) {
        splash.position   += splash.velocity * dt;
        splash.velocity.y += 520.0f * dt; // Gravity
        splash.lifetime   -= dt;
        return splash.lifetime <= 0.0f;
    });
    eraseIf(m_ripples, [dt](RainRipple& ripple) {
        ripple.age += dt;
        return ripple.age >= ripple.life;
    });

    // -------------------------------------------------------------------------
    // Audio RMS Beat Detection (Sparkle Spawning)
    // -------------------------------------------------------------------------
    m_beatThisFrame = false;
    if (m_musicActive) {
        // Loopback hears every app (including our own player); fall back to the
        // local player's tap if system capture is unavailable
        const float rms = m_systemAudio.isCapturing() ? m_systemAudio.rms()
                                                      : m_audioRms.load(std::memory_order_relaxed);
        m_audioEnergy = m_audioEnergy * 0.7f + rms * 0.3f; // Smooth energy transition

        m_beatCooldown -= dt;
        if (rms > 0.04f && rms > m_audioEnergy * 1.1f && m_beatCooldown <= 0.0f) {
            m_beatCooldown = 0.28f;
            m_beatThisFrame = true;

            // A colour wheel of soft, bright colours. The notes of one beat
            // take neighbouring colours, so each burst looks like a chord
            static const sf::Color NOTE_PALETTE[] = {
                sf::Color(255, 138, 170),   // Pink
                sf::Color(255, 158, 120),   // Coral
                sf::Color(255, 202, 105),   // Apricot
                sf::Color(250, 232, 120),   // Lemon
                sf::Color(170, 230, 130),   // Lime
                sf::Color(120, 222, 170),   // Mint
                sf::Color(110, 210, 225),   // Aqua
                sf::Color(125, 180, 250),   // Sky
                sf::Color(160, 160, 250),   // Periwinkle
                sf::Color(200, 150, 245),   // Lavender
                sf::Color(245, 150, 220),   // Orchid
            };
            constexpr int PALETTE_SIZE = static_cast<int>(std::size(NOTE_PALETTE));
            auto uniform = [this](float lo, float hi) { return std::uniform_real_distribution<float>(lo, hi)(m_rng); };
            auto pick    = [this](int lo, int hi) { return std::uniform_int_distribution<int>(lo, hi)(m_rng); };

            const int chord = pick(0, PALETTE_SIZE - 1);
            const int toSpawn = m_settings.musicNotes ? pick(1, 3) : 0;   // (Off: it still bobs to the beat)
            for (int i = 0; i < toSpawn; ++i) {
                Sparkle note;
                note.position    = {uniform(15.0f, windowWidth - 15.0f), windowHeight - uniform(8.0f, 30.0f)};
                note.velocity    = {uniform(-35.0f, 35.0f), uniform(-150.0f, -95.0f)};   // A little pop up...
                note.riseSpeed   = uniform(28.0f, 48.0f);                                 // ...then floats up
                note.size        = uniform(7.0f, 12.0f);
                note.maxLifetime = note.lifetime = uniform(2.3f, 3.3f);
                note.wigglePhase = uniform(0.0f, 2.0f * PI);
                note.swayFreq    = uniform(0.5f, 1.1f);
                note.swayAmp     = uniform(12.0f, 30.0f);
                note.kind        = (pick(0, 9) < 4) ? 0 : pick(1, 3);                     // Mostly single eighths
                note.id          = ++m_nextNoteId;
                note.starColor   = (pick(0, 9) == 0) ? sf::Color::White
                                                     : NOTE_PALETTE[(chord + pick(-1, 1) + PALETTE_SIZE) % PALETTE_SIZE];
                m_sparkles.push_back(note);
            }
            // The notes already floating hop to the beat
            for (Sparkle& note : m_sparkles) {
                note.velocity.y -= 28.0f;
                note.scaleVel   += 3.0f;
            }
        }
    } else {
        m_audioEnergy = 0.0f;
    }

    // Notes: the pop up eases into a gentle float upward; each sways side to
    // side at its own pace (leaning into the sway) and drifts with the wind
    // that blows the rain and the leaf; the size springs in with an overshoot
    const float noteWind = m_cat.wind();
    eraseIf(m_sparkles, [dt, noteWind](Sparkle& note) {
        note.wigglePhase += 2.0f * PI * note.swayFreq * dt;
        const float driftX = note.swayAmp * std::cos(note.wigglePhase) + 25.0f * noteWind;
        note.velocity.x += (driftX - note.velocity.x) * std::min(1.0f, 2.5f * dt);
        note.velocity.y += (-note.riseSpeed - note.velocity.y) * std::min(1.0f, 1.8f * dt);
        note.position   += note.velocity * dt;
        if (note.knocked) {   // Spins off, slowing
            note.tilt += note.spin * dt;
            note.spin *= std::exp(-2.5f * dt);
        } else {
            note.tilt += (std::clamp(note.velocity.x * 0.012f, -0.45f, 0.45f) - note.tilt) * std::min(1.0f, 6.0f * dt);
        }
        note.scaleVel   += ((1.0f - note.scale) * 170.0f - note.scaleVel * 11.0f) * dt;
        note.scale      += note.scaleVel * dt;
        note.lifetime   -= dt;
        return note.lifetime <= 0.0f;
    });

    // Glints from batted notes: fly out, slow down quickly, drift down a touch
    eraseIf(m_starBits, [dt](StarBit& bit) {
        bit.age      += dt;
        bit.velocity *= std::exp(-3.5f * dt);
        bit.velocity.y += 25.0f * dt;
        bit.position += bit.velocity * dt;
        bit.rotation += bit.spin * dt;
        return bit.age >= bit.life;
    });

    // Fast asleep: a "z" now and then, rising from above its ear, small and
    // big in turn
    if (m_settings.showCat && m_cat.sleepAmount() > 0.95f) {
        m_sleepZTimer -= dt;
        if (m_sleepZTimer <= 0.0f) {
            m_sleepZTimer = std::uniform_real_distribution<float>(1.6f, 2.4f)(m_rng);
            SleepZ z;
            const sf::Vector2f catOrigin(Config::SIDE_PADDING, Config::TOP_PADDING);
            z.position = catOrigin + m_cat.snoozePoint() * Config::SCALE_FACTOR;
            m_sleepZBig = !m_sleepZBig;
            z.size     = m_sleepZBig ? 17.0f : 12.0f;
            z.phase    = std::uniform_real_distribution<float>(0.0f, 2.0f * PI)(m_rng);
            m_sleepZs.push_back(z);
        }
    } else {
        m_sleepZTimer = 1.0f;   // The first comes soon after it drops off
    }
    eraseIf(m_sleepZs, [dt](SleepZ& z) {
        z.age += dt;
        z.position += sf::Vector2f{9.0f + 7.0f * std::sin(z.phase + z.age * 2.2f), -15.0f} * dt;   // Up and away, swaying
        return z.age >= z.life;
    });
    updateWeatherMoods(dt);
    updateYarn(dt);
    updateBowl(dt);

    // -------------------------------------------------------------------------
    // Marquee Scrolling & UI Hover Fading
    // -------------------------------------------------------------------------
    if (m_trackText && m_sourcePlaying) {
        m_textXPos -= Config::SCROLL_SPEED * dt;
        float textWidth = m_trackText->getGlobalBounds().size.x; // After the 1/scale text scale
        if (m_textXPos < -textWidth) {
            m_textXPos = windowWidth;
        }
        // Snap to whole physical pixels so glyphs stay crisp while scrolling
        m_trackText->setPosition({std::round(m_textXPos * m_mainScale) / m_mainScale, TRACK_TEXT_Y});
    } else {
        m_textXPos = windowWidth;
    }

    if (m_hoverTimer > 0.0f) {
        m_hoverTimer -= dt;
        m_isHovered = true;
    } else {
        // Physical pixels on both sides of the comparison
        const sf::Vector2i mousePos = sf::Mouse::getPosition(m_window);
        const sf::Vector2u physical = m_window.getSize();
        if (mousePos.x < 0 || mousePos.y < 0 ||
            mousePos.x >= static_cast<int>(physical.x) ||
            mousePos.y >= static_cast<int>(physical.y)) {
            m_isHovered = false;
        }
    }
    if (m_carrying) {   // No media buttons popping up while it's carried about
        m_isHovered  = false;
        m_hoverTimer = 0.0f;
    }

    // -------------------------------------------------------------------------
    // Cat Motion (breathing, tail, blinks, grooving, looking at the cursor...)
    // -------------------------------------------------------------------------
    if (m_settings.showCat) {
        CatRig::Inputs in;
        in.musicActive = m_musicActive;
        in.audioEnergy = m_audioEnergy;
        // Very loud: music turned up (the output at 80% or more) and not a quiet passage
        m_loudEnergy += ((m_musicActive ? m_audioEnergy : 0.0f) - m_loudEnergy) * std::min(1.0f, dt / 2.0f);
        in.loud        = m_musicActive && m_systemAudio.volume() >= 0.8f && m_loudEnergy >= 0.012f;
        in.beat        = m_beatThisFrame;
        in.raining     = m_isRaining;
        in.sleepy      = !m_musicActive && isUserIdle() && m_pomodoroAlert <= 0.0f;   // (Time's up: it stays awake to tell you)
        in.loaf        = m_pomodoroMode == PomodoroMode::Focus && m_pomodoroRunning;   // Keeps you company while you focus
        updateRoutine(in);
        updateTyping(dt);
        updateLaser(dt);
        in.basking     = m_weatherKnown && m_weatherCondition == "Sunny" && m_isDaytime && !m_isRaining && !m_musicActive;   // Sunbathing
        in.held          = m_carrying;            // Picked up: dangles and swings
        in.carryVelocity = m_carryVel;
        in.grabPoint     = m_grabRig;

        // Cursor anywhere on screen, in the cat's art coordinates
        const sf::Vector2i mousePixel = sf::Mouse::getPosition();
        if (mousePixel != m_lastMouse) { m_lastMouse = mousePixel; m_mouseMovedTimer = 1.5f; }
        m_mouseMovedTimer = std::max(0.0f, m_mouseMovedTimer - dt);
        const sf::Vector2f mouse = m_window.mapPixelToCoords(sf::Mouse::getPosition(m_window));
        in.lookAt = (mouse - sf::Vector2f(Config::SIDE_PADDING, Config::TOP_PADDING)) / Config::SCALE_FACTOR;
        in.cursorActive = m_mouseMovedTimer > 0.0f;

        // A cursor darting fast and changing direction a lot (wiggled, like a
        // toy) is prey: how much it moved lately, and how often it turned back
        {
            const sf::Vector2f move(mousePixel - m_prevMousePixel);
            m_prevMousePixel = mousePixel;
            const float dist = std::hypot(move.x, move.y);
            m_cursorBuzz = m_cursorBuzz * std::exp(-4.0f * dt) + std::min(dist, 400.0f);
            if (dist > 3.0f) {
                const sf::Vector2f dir = move / dist;
                if (dir.x * m_lastMoveDir.x + dir.y * m_lastMoveDir.y < -0.3f) m_cursorZigzag += 1.0f;
                m_lastMoveDir = dir;
            }
            m_cursorZigzag *= std::exp(-1.5f * dt);
            if (m_catGrabbed) m_cursorBuzz = m_cursorZigzag = 0.0f;   // Carrying it about is not a toy to chase
            // Only when it's near enough for the cat to care (its window's centre)
            const sf::Vector2f catCentre = sf::Vector2f(m_window.getPosition()) + sf::Vector2f(m_window.getSize()) * 0.5f;
            const sf::Vector2f off = sf::Vector2f(mousePixel) - catCentre;
            auto ramp = [](float x) { x = std::clamp(x, 0.0f, 1.0f); return x * x * (3.0f - 2.0f * x); };
            in.jitter = (std::hypot(off.x, off.y) < 900.0f)
                            ? ramp((m_cursorBuzz - 150.0f) / 350.0f) * ramp((m_cursorZigzag - 1.5f) / 2.5f)
                            : 0.0f;
            // The laser dot: anything but a slow drift is prey, from much further off
            if (laserOn() && std::hypot(off.x, off.y) < 1800.0f) {
                in.cursorActive = true;
                in.jitter = std::max(in.jitter, ramp((m_cursorBuzz - 40.0f) / 220.0f));
            }
        }

        // Purrs while the mouse is over it: on the cat itself (not the space
        // around it), and only if no other window is on top of it there
        if (m_settings.showCat && !m_carrying && m_cat.isOver(*in.lookAt)) {   // (Not while it dangles)
            const HWND under = WindowFromPoint(POINT{mousePixel.x, mousePixel.y});
            if (under && GetAncestor(under, GA_ROOT) == m_window.getNativeHandle()) {
                purr(1.0f);
                in.purring = m_purrTime > 0.0f;   // (Heard or not: the purr sound can be off)
            }
        }

        // With the mouse idle, the cat watches the music notes: it follows one
        // for a second or two, then another, and now and then looks away
        if (!in.cursorActive) {
            auto uniform = [this](float lo, float hi) { return std::uniform_real_distribution<float>(lo, hi)(m_rng); };
            auto watchable = [](const Sparkle& note) {   // Not about to twinkle out
                return note.lifetime / note.maxLifetime > 0.3f;
            };
            const auto watched = std::find_if(m_sparkles.begin(), m_sparkles.end(),
                                              [this](const Sparkle& note) { return note.id == m_watchNoteId; });
            m_watchTimer -= dt;
            if (m_watchTimer <= 0.0f || (m_watchNoteId != 0 && (watched == m_sparkles.end() || !watchable(*watched)))) {
                m_watchNoteId = 0;
                std::vector<unsigned> candidates;
                for (const Sparkle& note : m_sparkles) if (watchable(note)) candidates.push_back(note.id);
                if (!candidates.empty() && uniform(0.0f, 1.0f) < 0.8f) {
                    m_watchNoteId = candidates[std::uniform_int_distribution<size_t>(0, candidates.size() - 1)(m_rng)];
                    m_watchTimer  = uniform(1.2f, 3.0f);
                } else {
                    m_watchTimer = uniform(0.6f, 1.8f);   // A moment looking elsewhere
                }
            }
            for (const Sparkle& note : m_sparkles) {
                if (note.id == m_watchNoteId && m_watchNoteId != 0) {
                    in.watchPoint = (note.position - sf::Vector2f(Config::SIDE_PADDING, Config::TOP_PADDING)) / Config::SCALE_FACTOR;
                    break;
                }
            }
        } else {
            m_watchNoteId = 0;
            m_watchTimer  = 0.0f;
        }

        // Meowing: the mouth follows the meow's loudness, read a little ahead
        // so the mouth (which eases open) keeps up with the sound
        if (m_meow && m_meowIndex >= 0 && m_meow->getStatus() == sf::Sound::Status::Playing) {
            const std::vector<float>& loudness = m_meowLoudness[m_meowIndex];
            const size_t step = static_cast<size_t>((m_meow->getPlayingOffset().asSeconds() + 0.05f) * 100.0f);
            if (step < loudness.size()) in.voice = loudness[step] * (0.5f + 0.5f * m_meowGain);   // A soft meow opens less
        }

        // Batting at notes: now and then, when a note floats within reach of
        // a front paw, it swipes at where the note is about to be (watching
        // it as it does); a note the paw hits is knocked spinning away and
        // twinkles out
        const sf::Vector2f catOrigin(Config::SIDE_PADDING, Config::TOP_PADDING);
        auto toRig = [&](sf::Vector2f p) { return (p - catOrigin) / Config::SCALE_FACTOR; };
        m_batCooldown -= dt;
        if (m_batCooldown <= 0.0f && !in.purring) {
            auto uniform = [this](float lo, float hi) { return std::uniform_real_distribution<float>(lo, hi)(m_rng); };
            std::vector<const Sparkle*> inReach;
            for (const Sparkle& note : m_sparkles)
                if (!note.knocked && note.scale > 0.6f && note.lifetime / note.maxLifetime > 0.35f &&
                    m_cat.canReach(toRig(note.position + note.velocity * 0.25f)))
                    inReach.push_back(&note);
            if (inReach.empty()) {
                m_batCooldown = 0.25f;                       // Keeps an eye out
            } else if (uniform(0.0f, 1.0f) < 0.45f) {
                const Sparkle& note = *inReach[std::uniform_int_distribution<size_t>(0, inReach.size() - 1)(m_rng)];
                // Aims at where it will be at the strike; about one swipe in four misses
                const float miss = (uniform(0.0f, 1.0f) < 0.25f) ? uniform(55.0f, 70.0f) : 0.0f;
                const float missAngle = uniform(0.0f, 2.0f * PI);
                const sf::Vector2f aim = toRig(note.position + note.velocity * 0.25f)
                                       + sf::Vector2f{std::cos(missAngle), std::sin(missAngle)} * miss;
                if (m_cat.bat(aim)) {
                    m_batNoteId   = note.id;
                    m_batWatch    = 0.9f;
                    m_batCooldown = uniform(3.0f, 8.0f);
                }
            } else {
                m_batCooldown = uniform(0.6f, 1.6f);         // Lets this one go by
            }
        }
        if (m_batNoteId != 0) {
            for (const Sparkle& note : m_sparkles)
                if (note.id == m_batNoteId) { in.watchPoint = toRig(note.position); break; }
        }
        // Time's up: it keeps its eyes on the clock (unless you move the mouse)
        if (m_pomodoroAlert > 0.0f && !in.cursorActive) {
            if (const auto clock = clockInRig()) in.watchPoint = *clock;
        }

        yarnCatInputs(dt, in);
        bowlCatInputs(dt, in);
        laserCatInputs(dt, in);

        m_cat.update(dt, in);
        if (m_cat.takeAte()) {   // A treat: crunch, crunch, and a happy purr
            if (m_crunch && m_settings.meowSound && m_settings.meowVolume > 0) {
                m_crunch->setVolume(0.8f * static_cast<float>(m_settings.meowVolume));
                m_crunch->play();
                m_purrQuiet = std::max(m_purrQuiet, 1.6f);
            }
            purr(3.5f);
        }
        yarnStrike();
        bowlStrike();

        if (const auto strike = m_cat.batStrike()) {
            auto uniform = [this](float lo, float hi) { return std::uniform_real_distribution<float>(lo, hi)(m_rng); };
            for (Sparkle& note : m_sparkles) {
                if (note.knocked) continue;
                const sf::Vector2f d = toRig(note.position) - strike->first;
                const float dist = std::hypot(d.x, d.y);
                if (dist > strike->second + note.size * note.scale / Config::SCALE_FACTOR) continue;
                // Pops into sparkles: a flash where it was, and a burst of
                // glints in its colour (and white) flying out, mostly away
                // from the paw
                const sf::Vector2f away = (dist > 0.1f) ? d / dist : sf::Vector2f{0.0f, -1.0f};
                note.knocked  = true;
                note.lifetime = 0.0f;                        // Gone (erased next update)
                StarBit flash;
                flash.position = note.position;
                flash.size     = note.size * 1.3f;
                flash.life     = 0.22f;
                flash.spin     = uniform(-3.0f, 3.0f);
                flash.flash    = true;
                flash.color    = note.starColor;
                m_starBits.push_back(flash);
                const int count = std::uniform_int_distribution<int>(8, 12)(m_rng);
                for (int i = 0; i < count; ++i) {
                    StarBit bit;
                    const float angle = uniform(0.0f, 2.0f * PI);
                    const sf::Vector2f dir{std::cos(angle), std::sin(angle)};
                    bit.position = note.position + dir * uniform(0.0f, 3.0f);
                    bit.velocity = dir * uniform(45.0f, 130.0f) + away * uniform(30.0f, 70.0f) + sf::Vector2f{0.0f, -20.0f};
                    bit.size     = uniform(3.5f, 6.5f);
                    bit.life     = uniform(0.45f, 0.85f);
                    bit.twinkle  = uniform(0.0f, 2.0f * PI);
                    bit.rotation = uniform(0.0f, PI);
                    bit.spin     = uniform(-4.0f, 4.0f);
                    bit.color    = (i % 3 == 0) ? sf::Color::White : note.starColor;
                    m_starBits.push_back(bit);
                }
            }
        }
        m_batWatch -= dt;
        if (m_batWatch <= 0.0f) m_batNoteId = 0;   // Swipe's over: back to its usual watching
    }

    // Flower particle lifecycle & blooming
    eraseIf(m_flowers, [dt](FlowerParticle& flower) {
        flower.lifetime -= dt;
        float progress = 1.0f - (flower.lifetime / flower.maxLifetime);

        flower.scale       = flower.maxScale * std::sin(progress * PI);
        flower.position.y -= 28.0f * dt;
        flower.rotation   += 35.0f * dt;

        // No alpha fade: the window has no partial transparency, so the flower
        // shrinks away instead (the sine scale above reaches zero at the end)
        return flower.lifetime <= 0.0f;
    });

    // One-off UI changes that need a redraw even while nothing is animating
    if (m_isHovered != m_prevHovered || m_sourcePlaying != m_prevSourcePlaying) {
        m_mainDirty = true;
    }
    m_prevHovered       = m_isHovered;
    m_prevSourcePlaying = m_sourcePlaying;
}

// =============================================================================
// Sprite Rendering & Frame Calculations
// =============================================================================

/**
 *  Sizes the main window's offscreen buffer to its physical resolution, so
 * everything renders at full sharpness at any display scale. The buffer uses
 * the same logical-unit view as the window, so drawing code works on either.
 */
void DesktopCompanion::resizeSceneBuffer() {
    if (resizeBuffer(m_sceneBuffer, m_mainLogicalSize, m_mainScale)) m_mainDirty = true;
}

void DesktopCompanion::resizeClockBuffer() {
    if (!m_clockWindow.isOpen()) return;
    if (resizeBuffer(m_clockBuffer, m_clockLogicalSize, m_clockScale)) m_clockDirty = true;
}

/**
 *  Sizes an offscreen buffer to a window's physical resolution, with the same
 * logical-unit view as the window. Returns true if it changed.
 */
bool DesktopCompanion::resizeBuffer(sf::RenderTexture& buffer, sf::Vector2f logicalSize, float scale) {
    const sf::Vector2u physical = scaledSize(logicalSize, scale);
    if (buffer.getSize() == physical) return false;

    if (!buffer.resize(physical)) {
        std::cerr << "[Error] Couldn't create a render buffer; edges may show a pink fringe" << std::endl;
        return false;
    }
    buffer.setSmooth(false); // Copied 1:1 into the window
    buffer.setView(sf::View(sf::FloatRect({0.0f, 0.0f}, logicalSize)));
    return true;
}

/**
 *  Copies a finished buffer into its window through the edge shader: every
 * pixel ends up either fully opaque or exactly the transparency key, so soft
 * edges can't tint pink. The caller still calls window.display().
 */
void DesktopCompanion::presentBuffer(sf::RenderTexture& buffer, sf::RenderWindow& window, sf::Vector2f logicalSize) {
    buffer.display();
    window.clear(Config::CHROMA_KEY);

    const sf::Vector2u size = buffer.getSize();
    sf::Sprite frame(buffer.getTexture());
    frame.setScale({logicalSize.x / static_cast<float>(size.x), logicalSize.y / static_cast<float>(size.y)});
    if (m_hasEdgeShader) {
        window.draw(frame, sf::RenderStates(&m_edgeShader));
    } else {
        window.draw(frame);
    }
}

/**
 *  Draws the cat (art pixels at SCALE_FACTOR, below the top padding).
 */
void DesktopCompanion::drawCat() {
    sf::RenderStates states;
    states.transform.translate({Config::SIDE_PADDING, Config::TOP_PADDING}).scale({Config::SCALE_FACTOR, Config::SCALE_FACTOR});
    m_cat.draw(*m_target, states);
}

/**
 *  True when there has been no keyboard or mouse input for a while (the cat dozes off).
 */
bool DesktopCompanion::isUserIdle() const {
    LASTINPUTINFO info{};
    info.cbSize = sizeof(info);
    if (!GetLastInputInfo(&info)) return false;
    const DWORD idleMs = GetTickCount() - info.dwTime;
    if (m_settings.sleepAfterMinutes <= 0) return false;   // Never naps
    DWORD after = static_cast<DWORD>(m_settings.sleepAfterMinutes) * 60u * 1000u;
    SYSTEMTIME now;
    GetLocalTime(&now);
    if (now.wHour >= 23 || now.wHour < 5) after = std::max<DWORD>(60u * 1000u, after / 2);   // Sleepier late at night
    return idleMs >= after;
}

/**
 *  Draws a glint from a batted note: a four-point star that pops in, twinkles
 * and shrinks away (the burst's flash just swells and fades).
 */
void DesktopCompanion::drawStarBit(const StarBit& bit) {
    const float u = std::clamp(bit.age / bit.life, 0.0f, 1.0f);
    const bool flash = bit.flash;
    float size;
    if (flash) {
        size = bit.size * std::sin(PI * u);
    } else {
        const float popIn   = std::min(1.0f, bit.age / 0.06f);
        const float twinkle = 0.65f + 0.35f * std::sin(bit.twinkle + bit.age * 30.0f);
        size = bit.size * popIn * std::sqrt(1.0f - u) * twinkle;
    }
    if (size < 0.4f) return;

    // Solid colours only: the window's transparency is a colour key, so
    // anything see-through would fringe. A glint fades by shrinking away
    auto drawStar = [&](float r, sf::Color color, float outline) {
        sf::ConvexShape star(8);
        for (int i = 0; i < 8; ++i) {
            const float angle = bit.rotation + i * PI / 4.0f;
            const float radius = (i % 2 == 0) ? r : r * 0.42f;
            star.setPoint(i, {std::cos(angle) * radius, std::sin(angle) * radius});
        }
        star.setPosition(bit.position);
        star.setFillColor(color);
        if (outline > 0.0f) {   // A darker edge, so the glint shows on light backgrounds too
            star.setOutlineColor(sf::Color(static_cast<std::uint8_t>(bit.color.r * 0.45f + 19),
                                           static_cast<std::uint8_t>(bit.color.g * 0.45f + 12),
                                           static_cast<std::uint8_t>(bit.color.b * 0.45f + 10)));
            star.setOutlineThickness(outline);
        }
        m_target->draw(star);
    };
    drawStar(size, bit.color, 1.0f);
    if (size > 2.0f) drawStar(size * 0.45f, sf::Color::White, 0.0f);   // Bright core
}

/**
 *  Weather moods: snow falls (and settles on the cat's head until it shakes
 * it off), and in a thunderstorm a thunderclap now and then makes it puff up,
 * with a flash of lightning in the corner.
 */
void DesktopCompanion::updateWeatherMoods(float dt) {
    auto uniform = [this](float lo, float hi) { return std::uniform_real_distribution<float>(lo, hi)(m_rng); };
    const sf::Vector2f catOrigin(Config::SIDE_PADDING, Config::TOP_PADDING);
    const sf::Vector2f windowSize = m_mainLogicalSize;
    const float groundY = Config::TOP_PADDING + m_cat.groundPoint().y * Config::SCALE_FACTOR;
    const sf::Transform head = m_cat.headTransform();

    // Snow: soft and slow, near flakes bigger and quicker
    if (isSnowing()) {
        m_snowSpawn += dt * 16.0f;
        for (; m_snowSpawn >= 1.0f; m_snowSpawn -= 1.0f) {
            SnowFlake flake;
            flake.depth    = uniform(0.0f, 1.0f);
            flake.size     = 1.3f + 1.7f * flake.depth + uniform(-0.2f, 0.2f);
            flake.velocity = {uniform(-4.0f, 6.0f), 20.0f + 24.0f * flake.depth + uniform(-3.0f, 3.0f)};
            flake.position = {uniform(-10.0f, windowSize.x + 10.0f), uniform(-12.0f, -3.0f)};
            flake.phase    = uniform(0.0f, 2.0f * PI);
            m_snow.push_back(flake);
        }
    }

    // Picked up, it loses what was on its head
    const bool catHere = m_settings.showCat && !m_carrying;
    int onHead = 0;
    for (SnowFlake& flake : m_snow) {
        if (!flake.onHead) continue;
        if (!catHere) {
            flake.position = catOrigin + head.transformPoint(flake.position) * Config::SCALE_FACTOR;
            flake.onHead = false;
            flake.flying = flake.checked = true;
            flake.velocity = {uniform(-30.0f, 30.0f), 0.0f};
        } else {
            ++onHead;
        }
    }
    // Enough on its head: a good shake, and off they fly
    if (onHead >= m_shakeAt && m_cat.shakeOff()) {
        m_shakeAt = static_cast<int>(uniform(4.0f, 7.99f));
        const sf::Vector2f centre = head.transformPoint({145.0f, 125.0f});
        for (SnowFlake& flake : m_snow) {
            if (!flake.onHead) continue;
            const float side = (flake.position.x < centre.x) ? -1.0f : 1.0f;
            flake.position = catOrigin + head.transformPoint(flake.position) * Config::SCALE_FACTOR;
            flake.onHead   = false;
            flake.flying   = flake.checked = true;
            flake.velocity = {side * uniform(45.0f, 110.0f), -uniform(35.0f, 85.0f)};
        }
    }

    m_weatherTime += dt;
    const float t = m_weatherTime;
    eraseIf(m_snow, [&](SnowFlake& flake) {
        if (flake.onHead) {                    // Melts slowly where it sits
            flake.age += dt;
            return flake.age > 30.0f;
        }
        if (flake.melting) {                   // On the ground: gone in a moment
            flake.age += dt;
            return flake.age > 1.4f;
        }
        if (flake.flying) flake.velocity.y = std::min(flake.velocity.y + 140.0f * dt, 45.0f);
        const float sway = flake.flying ? 0.0f : 12.0f * std::sin(flake.phase + t * 1.4f);
        flake.position += sf::Vector2f{flake.velocity.x + sway, flake.velocity.y} * dt;

        // A near one coming down on its head may settle there
        if (catHere && !flake.checked && flake.depth > 0.45f) {
            const sf::Vector2f rig = (flake.position - catOrigin) / Config::SCALE_FACTOR;
            if (m_cat.isOverHead(rig)) {
                flake.checked = true;
                if (uniform(0.0f, 1.0f) < 0.5f) {
                    flake.onHead   = true;
                    flake.age      = 0.0f;
                    flake.position = head.getInverse().transformPoint(rig);
                    return false;
                }
            }
        }
        // Far ones settle a little higher up the ground, behind the cat
        if (flake.position.y >= groundY - 6.0f * (1.0f - flake.depth)) {
            flake.melting = true;
            flake.age = 0.0f;
        }
        return flake.position.y > windowSize.y + 6.0f || flake.position.x < -20.0f || flake.position.x > windowSize.x + 20.0f;
    });

    // Thunderstorm: now and then a clap of thunder and a flash of lightning
    if (isStormy()) {
        m_thunderTimer -= dt;
        if (m_thunderTimer <= 0.0f) {
            m_thunderTimer = uniform(10.0f, 28.0f);
            if (m_settings.showCat) m_cat.thunder();
            m_boltTime = 0.0f;
            const bool left = uniform(0.0f, 1.0f) < 0.5f;
            m_boltPos  = {left ? uniform(30.0f, 80.0f) : windowSize.x - uniform(30.0f, 80.0f), 4.0f};
            m_boltSeed = static_cast<unsigned>(uniform(0.0f, 1.0e6f));
        }
    } else {
        m_thunderTimer = std::uniform_real_distribution<float>(3.0f, 8.0f)(m_rng);   // The first comes soon after it starts
    }
    if (m_boltTime >= 0.0f) {
        m_boltTime += dt;
        if (m_boltTime > 0.45f) m_boltTime = -1.0f;
    }
}

/**
 *  Snowflakes: far ones behind the cat, near ones (and those on its head) in
 * front. White with a cool grey edge, so they show on light backgrounds too;
 * solid colours only, so melting ones shrink away.
 */
void DesktopCompanion::drawSnow(bool nearLayer) {
    const sf::Vector2f catOrigin(Config::SIDE_PADDING, Config::TOP_PADDING);
    const sf::Transform head = m_cat.headTransform();
    sf::CircleShape dot(1.0f, 12);
    dot.setFillColor(sf::Color(252, 253, 255));
    dot.setOutlineColor(sf::Color(150, 165, 190));
    for (const SnowFlake& flake : m_snow) {
        const bool front = flake.onHead || flake.depth > 0.45f;
        if (front != nearLayer) continue;
        float r = flake.size;
        if (flake.melting)                   r *= 1.0f - flake.age / 1.4f;
        else if (flake.onHead && flake.age > 24.0f) r *= 1.0f - (flake.age - 24.0f) / 6.0f;
        if (r < 0.5f) continue;
        const sf::Vector2f p = flake.onHead ? catOrigin + head.transformPoint(flake.position) * Config::SCALE_FACTOR
                                            : flake.position;
        dot.setRadius(r);
        dot.setOrigin({r, r});
        dot.setOutlineThickness(r > 1.6f ? 0.8f : 0.0f);
        dot.setPosition(p);
        m_target->draw(dot);
    }
}

/**
 *  A lightning bolt in the corner of the sky, flashing in and narrowing away.
 */
void DesktopCompanion::drawBolt() {
    if (m_boltTime < 0.0f) return;
    const float u = m_boltTime / 0.45f;
    const float width = 6.5f * ((u < 0.1f) ? u / 0.1f : 1.0f - (u - 0.1f) / 0.9f);
    if (width < 0.6f) return;
    std::mt19937 shape(m_boltSeed);   // Same zigzag every frame of this flash
    std::uniform_real_distribution<float> jag(-1.0f, 1.0f);
    std::vector<sf::Vector2f> pts{m_boltPos};
    for (int i = 0; i < 5; ++i)
        pts.push_back(pts.back() + sf::Vector2f{((i % 2) ? 1.0f : -1.0f) * (9.0f + 5.0f * jag(shape)), 16.0f + 4.0f * jag(shape)});
    auto stroke = [&](float w, sf::Color color) {
        for (size_t i = 0; i + 1 < pts.size(); ++i) {
            const sf::Vector2f d = pts[i + 1] - pts[i];
            const float taper = 1.0f - 0.12f * i;   // Thins toward its end
            sf::RectangleShape bar({std::hypot(d.x, d.y), w * taper});
            bar.setOrigin({0.0f, w * taper / 2.0f});
            bar.setPosition(pts[i]);
            bar.setRotation(sf::radians(std::atan2(d.y, d.x)));
            bar.setFillColor(color);
            m_target->draw(bar);
            sf::CircleShape joint(w * taper / 2.0f, 10);
            joint.setOrigin({w * taper / 2.0f, w * taper / 2.0f});
            joint.setPosition(pts[i + 1]);
            joint.setFillColor(color);
            m_target->draw(joint);
        }
    };
    stroke(width + 3.0f, ShapeArt::OUTLINE);
    stroke(width, sf::Color(255, 236, 120));
}

/**
 *  Draws a sleepy "z": three thick strokes, cream with the cat's dark outline.
 * Solid colours only (the window's transparency is a colour key), so it grows
 * in and shrinks away instead of fading.
 */
void DesktopCompanion::drawSleepZ(const SleepZ& z) {
    const float u = std::clamp(z.age / z.life, 0.0f, 1.0f);
    auto ease = [](float x) { x = std::clamp(x, 0.0f, 1.0f); return x * x * (3.0f - 2.0f * x); };
    const float grow = (u < 0.2f) ? ease(u / 0.2f) : (u > 0.65f) ? 1.0f - ease((u - 0.65f) / 0.35f) : 1.0f;
    const float h = z.size * grow;
    if (h < 1.5f) return;

    const float tilt = (-12.0f + 8.0f * std::sin(z.phase + z.age * 1.7f)) * PI / 180.0f;   // Rocks a little as it rises
    auto at = [&](float x, float y) {   // Z shape (-0.5..0.5 square) to the window, tilted
        const sf::Vector2f p{x * h * 0.9f, y * h};
        return z.position + sf::Vector2f{p.x * std::cos(tilt) - p.y * std::sin(tilt), p.x * std::sin(tilt) + p.y * std::cos(tilt)};
    };
    const sf::Vector2f pts[4] = {at(-0.5f, -0.5f), at(0.5f, -0.5f), at(-0.5f, 0.5f), at(0.5f, 0.5f)};

    const float stroke = std::max(1.5f, h * 0.2f);
    auto pen = [&](float width, sf::Color color) {   // Round-jointed strokes along the Z
        sf::CircleShape dot(width / 2.0f, 16);
        dot.setOrigin({width / 2.0f, width / 2.0f});
        dot.setFillColor(color);
        for (int s = 0; s < 3; ++s) {
            const sf::Vector2f a = pts[s], b = pts[s + 1], d = b - a;
            const float len = std::hypot(d.x, d.y);
            sf::RectangleShape bar({len, width});
            bar.setOrigin({0.0f, width / 2.0f});
            bar.setPosition(a);
            bar.setRotation(sf::radians(std::atan2(d.y, d.x)));
            bar.setFillColor(color);
            m_target->draw(bar);
        }
        for (const sf::Vector2f& p : pts) { dot.setPosition(p); m_target->draw(dot); }
    };
    pen(stroke + 3.0f, ShapeArt::OUTLINE);
    pen(stroke, sf::Color(255, 246, 228));
}

/**
 *  Draws a music note (eighth, beamed pair, quarter or sixteenth) with a darker
 * outline, springing in, leaning into its sway, then twinkling out as a star.
 * @param sparkle Active Sparkle particle state reference.
 */
void DesktopCompanion::drawSparkle(const Sparkle& sparkle) {
    const float progress = 1.0f - sparkle.lifetime / sparkle.maxLifetime;
    const sf::Color fill = sparkle.starColor;
    const sf::Color edge(static_cast<std::uint8_t>(fill.r * 0.45f + 76 * 0.25f),
                         static_cast<std::uint8_t>(fill.g * 0.45f + 46 * 0.25f),
                         static_cast<std::uint8_t>(fill.b * 0.45f + 38 * 0.25f));   // Darker shade, toward the cat's outline brown
    constexpr float EDGE = 1.3f;

    // Near the end the note shrinks away as a little star twinkles out of it
    constexpr float POP = 0.78f;
    const float popU  = std::clamp((progress - POP) / (1.0f - POP), 0.0f, 1.0f);
    const float scale = std::max(sparkle.scale, 0.0f) * (1.0f - popU) * (1.0f - popU);

    if (scale > 0.05f) {
        sf::Transform tf;
        tf.translate(sparkle.position).rotate(sf::radians(sparkle.tilt)).scale({scale, scale});
        sf::RenderStates states(tf);

        // Pieces in the note's own space, head centre at (0, 0), stems up and to the right
        const float s = sparkle.size;
        const float headR = s * 0.55f, stemW = std::max(1.6f, s * 0.17f), stemH = s * 2.1f;
        struct Head { sf::Vector2f c; };
        struct Bar  { sf::Vector2f pos, size; float angle; };   // Rectangle from pos, rotated about pos
        std::vector<Head> heads;
        std::vector<Bar>  bars;
        auto stemFor = [&](sf::Vector2f c, float extra) {
            const sf::Vector2f base = c + sf::Vector2f(headR * 1.05f - stemW, -headR * 0.15f);
            bars.push_back({base - sf::Vector2f(0.0f, stemH + extra), {stemW, stemH + extra}, 0.0f});
            return base - sf::Vector2f(0.0f, stemH + extra);   // Top of the stem (left edge)
        };
        auto flag = [&](sf::Vector2f top, float drop) {   // A flag curling down and out, in two pieces
            bars.push_back({top + sf::Vector2f(stemW * 0.5f, drop), {s * 0.55f, stemW * 1.3f}, 0.75f});
            bars.push_back({top + sf::Vector2f(stemW * 0.5f + s * 0.38f, drop + s * 0.4f), {s * 0.42f, stemW * 1.2f}, 1.35f});
        };
        switch (sparkle.kind) {
            case 1: {   // Two eighths joined by a slanted beam
                const sf::Vector2f c2{s * 1.35f, -s * 0.35f};
                heads.push_back({{0, 0}}); heads.push_back({c2});
                const sf::Vector2f t1 = stemFor({0, 0}, 0.0f), t2 = stemFor(c2, 0.0f);
                const sf::Vector2f d = t2 - t1;
                bars.push_back({t1, {std::hypot(d.x, d.y) + stemW, stemW * 1.7f}, std::atan2(d.y, d.x)});
                break;
            }
            case 2:     // Quarter
                heads.push_back({{0, 0}});
                stemFor({0, 0}, 0.0f);
                break;
            case 3: {   // Sixteenth: two flags
                heads.push_back({{0, 0}});
                const sf::Vector2f top = stemFor({0, 0}, s * 0.2f);
                flag(top, 0.0f);
                flag(top, s * 0.45f);
                break;
            }
            default: {  // Eighth
                heads.push_back({{0, 0}});
                flag(stemFor({0, 0}, 0.0f), 0.0f);
                break;
            }
        }

        // Outline pass first, then the fills, so the pieces join cleanly
        for (int pass = 0; pass < 2; ++pass) {
            const float grow = (pass == 0) ? EDGE : 0.0f;
            const sf::Color color = (pass == 0) ? edge : fill;
            for (const Head& h : heads) {
                sf::CircleShape oval(headR + grow, 20);
                oval.setOrigin({headR + grow, headR + grow});
                oval.setScale({1.25f, 0.88f});
                oval.setRotation(sf::radians(-0.4f));
                oval.setPosition(h.c);
                oval.setFillColor(color);
                m_target->draw(oval, states);
            }
            for (const Bar& b : bars) {
                sf::RectangleShape rect(b.size + sf::Vector2f(2 * grow, 2 * grow));
                rect.setOrigin({grow, grow});
                rect.setPosition(b.pos);
                rect.setRotation(sf::radians(b.angle));
                rect.setFillColor(color);
                m_target->draw(rect, states);
            }
        }
        // A tiny shine on each head
        for (const Head& h : heads) {
            const sf::Color shine(static_cast<std::uint8_t>(std::min(255, fill.r + 60)),
                                  static_cast<std::uint8_t>(std::min(255, fill.g + 60)),
                                  static_cast<std::uint8_t>(std::min(255, fill.b + 60)));
            sf::CircleShape dot(headR * 0.28f, 10);
            dot.setOrigin({headR * 0.28f, headR * 0.28f});
            dot.setPosition(h.c + sf::Vector2f(-headR * 0.4f, -headR * 0.3f));
            dot.setFillColor(shine);
            m_target->draw(dot, states);
        }
    }

    // The star: grows quickly, twinkles, shrinks to nothing while spinning
    if (popU > 0.0f) {
        const float starSize = sparkle.size * 1.05f * std::sin(PI * std::pow(popU, 0.7f));
        if (starSize <= 0.5f) return;
        const std::size_t pointCount = m_starShape.getPointCount();
        for (std::size_t i = 0; i < pointCount; ++i) {
            const float angle = i * PI / 6.0f - PI / 2.0f;
            const float r     = (i % 2 == 0) ? starSize * 1.15f : starSize * 0.55f;
            m_starShape.setPoint(i, {std::cos(angle) * r, std::sin(angle) * r});
        }
        m_starShape.setPosition(sparkle.position);
        m_starShape.setRotation(sf::radians(sparkle.tilt + popU * 2.5f));
        m_starShape.setFillColor(fill);
        m_starShape.setOutlineColor(edge);
        m_starShape.setOutlineThickness(EDGE);
        m_target->draw(m_starShape);
        m_starShape.setOutlineThickness(0.0f);
    }
}

// =============================================================================
// SFML 3 & Win32 Event Processing
// =============================================================================

/**
 *  Handles SFML 3 std::optional event loop and Win32 borderless drag messages.
 */
void DesktopCompanion::processEvents() {
    // -------------------------------------------------------------------------
    // Tray Menu & Global Hotkeys (queued by the tray thread)
    // -------------------------------------------------------------------------
    handleTrayCommands();
    if (!m_window.isOpen()) return;

    // -------------------------------------------------------------------------
    // Purrlody Clock Window Event Loop
    // -------------------------------------------------------------------------
    if (m_clockWindow.isOpen()) {
        while (const auto event = m_clockWindow.pollEvent()) {
            // Alt+F4 on the Clock hides it; the tray menu brings it back
            if (event->is<sf::Event::Closed>()) {
                setClockVisible(false);
                saveSettings();
                syncTrayMenu();
                break;
            }

            if (const auto* mousePressed = event->getIf<sf::Event::MouseButtonPressed>()) {
                if (mousePressed->button == sf::Mouse::Button::Left) {
                    // Event positions are physical pixels; the scene is laid out in logical units
                    const sf::Vector2f clickPos = m_clockWindow.mapPixelToCoords(mousePressed->position);

                    // A double-click on the chalkboard switches the Pomodoro mode; a
                    // single press just picks the clock up (so dragging it never does)
                    if (m_clockTextArea.contains(clickPos)) {
                        POINT cursor{};
                        GetCursorPos(&cursor);
                        const unsigned long now = GetTickCount();
                        const bool second = m_clockClickArmed && now - m_clockClickTime <= GetDoubleClickTime() &&
                                            std::abs(cursor.x - m_clockClickPoint.x) <= GetSystemMetrics(SM_CXDOUBLECLK) &&
                                            std::abs(cursor.y - m_clockClickPoint.y) <= GetSystemMetrics(SM_CYDOUBLECLK);
                        if (second) {
                            cyclePomodoro();
                            m_clockClickArmed = false;
                        } else {
                            m_clockClickArmed = true;
                            m_clockClickTime  = now;
                            m_clockClickPoint = {cursor.x, cursor.y};
                        }
                    } else {
                        m_clockClickArmed = false;
                    }

                    const sf::Vector2i before = m_clockWindow.getPosition();
                    dragWindow(m_clockWindow, m_settings.clockPosition);
                    if (m_clockWindow.getPosition() != before) m_clockClickArmed = false;   // That was a drag, not a click
                }
            }
        }
    }

    // -------------------------------------------------------------------------
    // Main Purrlody Window Event Loop
    // -------------------------------------------------------------------------
    while (const auto event = m_window.pollEvent()) {
        if (event->is<sf::Event::Closed>()) {
            quit();
            return;
        }

        // SFML 3 modern typed key event checking using getIf<T>()
        if (const auto* keyPressed = event->getIf<sf::Event::KeyPressed>()) {
            switch (keyPressed->scancode) {
                case sf::Keyboard::Scan::Escape:
                    quit();
                    return;

                // Media keys while the cat is focused
                case sf::Keyboard::Scan::Space:
                    mediaPlayPause();
                    break;
                case sf::Keyboard::Scan::Right:
                    mediaNext();
                    break;
                case sf::Keyboard::Scan::Left:
                    mediaPrevious();
                    break;
                case sf::Keyboard::Scan::M:
                    toggleMusicSource();
                    break;

                // Debug key 'R': toggle manual rain simulation
                case sf::Keyboard::Scan::R:
                    m_isRaining = !m_isRaining;
                    m_weatherCondition = m_isRaining ? "Rain" : "Sunny";
                    m_weatherKnown = true;
                    updateMarqueeText();
                    std::cout << "[Debug] Rain toggled: " << (m_isRaining ? "ON" : "OFF") << std::endl;
                    break;

                // Debug key 'W': cycle the weather moods (sunny day, snow, thunderstorm, cloudy)
                case sf::Keyboard::Scan::W: {
                    static const char* moods[] = {"Sunny", "Snow", "Thunderstorm", "Clouds"};
                    int next = 0;
                    for (int i = 0; i < 4; ++i) if (m_weatherCondition == moods[i]) next = (i + 1) % 4;
                    m_weatherCondition = moods[next];
                    m_weatherKnown = true;
                    m_isRaining = m_weatherCondition == "Thunderstorm";
                    m_isDaytime = true;
                    if (m_isRaining) m_thunderTimer = 1.0f;   // Thunder right away, to see it
                    updateMarqueeText();
                    std::cout << "[Debug] Weather: " << m_weatherCondition << std::endl;
                    break;
                }

                // Debug keys 'T' / 'Y': decrement / increment temperature readout
                case sf::Keyboard::Scan::T:
                case sf::Keyboard::Scan::Y:
                    m_currentTemp += (keyPressed->scancode == sf::Keyboard::Scan::Y) ? 10.0f : -10.0f;
                    updateMarqueeText();
                    std::cout << "[Debug] Temp set to: " << m_currentTemp << (m_settings.metric ? "C" : "F") << std::endl;
                    break;

                default:
                    break;
            }
        }

        // Mouse hover tracking
        if (event->is<sf::Event::MouseEntered>()) {
            m_isHovered  = true;
            m_hoverTimer = 0.5f;
        }
        if (event->is<sf::Event::MouseLeft>()) {
            m_hoverTimer = 0.2f;
        }

        // Mouse click routing (UI buttons vs pet interaction vs Win32 drag)
        if (const auto* mousePressed = event->getIf<sf::Event::MouseButtonPressed>()) {
            if (mousePressed->button == sf::Mouse::Button::Left) {
                // Event positions are physical pixels; buttons are laid out in logical units
                const sf::Vector2f clickPos = m_window.mapPixelToCoords(mousePressed->position);

                m_hoverTimer = 0.5f;

                if (m_playBg.getGlobalBounds().contains(clickPos)) {
                    mediaPlayPause();
                }
                else if (m_prevBg.getGlobalBounds().contains(clickPos)) {
                    mediaPrevious();
                }
                else if (m_nextBg.getGlobalBounds().contains(clickPos)) {
                    mediaNext();
                }
                else if (m_trackText && m_sourcePlaying &&
                         m_trackText->getGlobalBounds().contains(clickPos)) {
                    // Ignore clicks directly on scrolling text body
                }
                else if (grabYarn(clickPos)) {
                    // Picked up the ball of yarn (not a pet)
                }
                else if (clickBowl(clickPos)) {
                    // A treat into the bowl
                }
                else {
                    triggerPetEffect(clickPos);
                    beginCatDrag(clickPos);
                }
            }
        }
    }
}

// =============================================================================
// Rendering Pipeline
// =============================================================================

/**
 *  Renders the windows whose contents changed. Layered windows keep their last
 * frame on screen, so skipping a redraw is invisible to the user.
 * @param redrawMain Whether the Cat window needs a new frame.
 */
void DesktopCompanion::render(bool redrawMain) {
    if (!m_window.isOpen()) return;

    // -------------------------------------------------------------------------
    // 1. Render Clock Window (only when the sign text changes)
    // -------------------------------------------------------------------------
    if (m_clockWindow.isOpen() && m_settings.showClock && !m_fsHideClock && m_clockDirty) {
        m_clockDirty = false;

        // Same clean-edge path as the main window (see below)
        const bool buffered = m_clockBuffer.getSize().x > 0 && m_clockBuffer.getSize().y > 0;
        sf::RenderTarget& target = buffered ? static_cast<sf::RenderTarget&>(m_clockBuffer) : m_clockWindow;
        target.clear(buffered ? sf::Color::Transparent : Config::CHROMA_KEY);
        if (m_clockSprite) {
            target.draw(*m_clockSprite);
        }
        if (m_clockText) {
            target.draw(*m_clockText);
        }
        if (buffered) {
            presentBuffer(m_clockBuffer, m_clockWindow, m_clockLogicalSize);
        }
        m_clockWindow.display();
    }

    // -------------------------------------------------------------------------
    // 2. Render Primary Purrlody Window
    // -------------------------------------------------------------------------
    if (!redrawMain || !catShown()) return;
    m_mainDirty = false;

    // Everything is drawn smoothly into the scene buffer, then copied into the
    // window through the edge shader: every pixel ends up either fully opaque
    // or exactly the transparency key, so soft edges can't tint pink
    const bool buffered = m_sceneBuffer.getSize().x > 0 && m_sceneBuffer.getSize().y > 0;
    if (buffered) {
        m_target = &m_sceneBuffer;
        m_sceneBuffer.clear(sf::Color::Transparent);
    } else {
        m_target = &m_window;
        m_window.clear(Config::CHROMA_KEY);
    }

    // Far rain behind the cat, then the cat, then near rain in front
    drawRain(false);
    drawSnow(false);
    drawBowl();
    drawYarn();
    drawCat();
    drawHeldTreat();
    drawRain(true);
    drawSnow(true);
    drawBolt();

    // Draw audio-reactive Sparkles (music notes / stars)
    for (const auto& sparkle : m_sparkles) {
        drawSparkle(sparkle);
    }
    for (const StarBit& bit : m_starBits) drawStarBit(bit);
    for (const SleepZ& z : m_sleepZs) drawSleepZ(z);

    // Draw marquee music/weather ticker text
    if (m_trackText && m_sourcePlaying) {
        m_target->draw(*m_trackText);
    }

    // Draw pet blooming flower particles
    for (const auto& flower : m_flowers) {
        drawFlower(flower);
    }

    // Draw hovering media controls UI on mouse-over
    if (m_isHovered) {
        m_target->draw(m_controlBar);
        m_target->draw(m_prevBg);
        m_target->draw(m_prevTriangle);
        m_target->draw(m_prevBar);

        m_target->draw(m_playBg);
        if (m_sourcePlaying) {
            m_target->draw(m_pauseBar1);
            m_target->draw(m_pauseBar2);
        } else {
            m_target->draw(m_playIcon);
        }

        m_target->draw(m_nextBg);
        m_target->draw(m_nextTriangle);
        m_target->draw(m_nextBar);
    }

    if (buffered) {
        presentBuffer(m_sceneBuffer, m_window, m_mainLogicalSize);
        m_target = &m_window;
    }
    m_window.display();
}

// =============================================================================
// Yarn Ball
// =============================================================================

namespace {
    constexpr float YARN_RADIUS   = 11.0f;   // Window units
    constexpr int   STRAND_POINTS = 10;
    constexpr float STRAND_STEP   = 4.5f;    // Between strand points
    const sf::Color YARN_FILL{104, 164, 224};
    const sf::Color YARN_WRAP{62, 114, 182};
    const sf::Color YARN_SHINE{170, 210, 245};

    // A line of round-jointed bars through the points (solid colour: no soft edges for the colour key)
    void drawPolyline(sf::RenderTarget& target, const std::vector<sf::Vector2f>& pts, float width, sf::Color color) {
        for (size_t i = 0; i < pts.size(); ++i) {
            sf::CircleShape joint(width / 2.0f, 10);
            joint.setOrigin({width / 2.0f, width / 2.0f});
            joint.setPosition(pts[i]);
            joint.setFillColor(color);
            target.draw(joint);
            if (i + 1 == pts.size()) break;
            const sf::Vector2f d = pts[i + 1] - pts[i];
            const float len = std::hypot(d.x, d.y);
            if (len < 0.01f) continue;
            sf::RectangleShape bar({len, width});
            bar.setOrigin({0.0f, width / 2.0f});
            bar.setPosition(pts[i]);
            bar.setRotation(sf::radians(std::atan2(d.y, d.x)));
            bar.setFillColor(color);
            target.draw(bar);
        }
    }
}

/**
 *  A press on the ball picks it up: it follows the mouse until the button
 * comes up, and is thrown with the mouse's speed.
 */
bool DesktopCompanion::grabYarn(sf::Vector2f clickPos) {
    if (!yarnShown() || !m_yarnPlaced) return false;
    const sf::Vector2f d = clickPos - m_yarnPos;
    if (std::hypot(d.x, d.y) > YARN_RADIUS + 4.0f) return false;
    m_yarnHeld       = true;
    m_yarnGrabOffset = m_yarnPos - clickPos;
    m_yarnAwake      = 2.0f;
    SetCapture(static_cast<HWND>(m_window.getNativeHandle()));   // Keep the mouse when it leaves the window
    return true;
}

/**
 *  The ball's motion: carried by the mouse, or falling, bouncing and rolling
 * along the ground (spinning as it rolls), off the window's sides and the
 * cat; when the cat is carried about, it rolls the other way, left behind.
 * Its loose end trails behind it and lies along the ground.
 */
void DesktopCompanion::updateYarn(float dt) {
    if (!yarnShown()) {
        m_yarnPlaced = m_yarnHeld = false;
        return;
    }
    const sf::Vector2f catOrigin(Config::SIDE_PADDING, Config::TOP_PADDING);
    const sf::Vector2f catGround = catOrigin + m_cat.groundPoint() * Config::SCALE_FACTOR;
    const float floorY = catGround.y - YARN_RADIUS;
    const float width  = m_mainLogicalSize.x;
    auto anchor = [this] {   // Where the strand leaves the ball: a point on it that turns as it rolls
        return m_yarnPos + YARN_RADIUS * 0.85f * sf::Vector2f{std::cos(m_yarnAngle + 2.3f), std::sin(m_yarnAngle + 2.3f)};
    };
    if (!m_yarnPlaced) {     // Sits on the ground to the cat's left, its end trailing off
        m_yarnPlaced = true;
        m_yarnPos    = {catGround.x - (bowlShown() ? 122.0f : 95.0f), floorY};
        m_yarnVel    = {0.0f, 0.0f};
        m_yarnSpin   = 0.0f;
        m_yarnAngle  = 0.0f;
        m_strand.assign(STRAND_POINTS, anchor());
        for (int i = 0; i < STRAND_POINTS; ++i) m_strand[i] = {m_strand[0].x - STRAND_STEP * i, catGround.y - 1.5f};
        m_strand[0]  = anchor();
        m_strandPrev = m_strand;
        m_yarnAwake  = 1.0f;
    }
    if (dt <= 0.0f) return;

    if (m_yarnHeld) {
        const int button = GetSystemMetrics(SM_SWAPBUTTON) ? VK_RBUTTON : VK_LBUTTON;
        const sf::Vector2f mouse = m_window.mapPixelToCoords(sf::Mouse::getPosition(m_window));
        const sf::Vector2f target{std::clamp(mouse.x + m_yarnGrabOffset.x, YARN_RADIUS, width - YARN_RADIUS),
                                  std::clamp(mouse.y + m_yarnGrabOffset.y, YARN_RADIUS, floorY)};
        // Its speed (for the throw), smoothed a little
        m_yarnVel += ((target - m_yarnPos) / dt - m_yarnVel) * std::min(1.0f, 18.0f * dt);
        m_yarnSpin = m_yarnVel.x / YARN_RADIUS * 0.4f;
        m_yarnPos  = target;
        if (!(GetAsyncKeyState(button) & 0x8000)) {   // Let go: thrown
            m_yarnHeld = false;
            ReleaseCapture();
            const float speed = std::hypot(m_yarnVel.x, m_yarnVel.y);
            if (speed > 1300.0f) m_yarnVel *= 1300.0f / speed;
        }
        m_yarnAwake = 2.0f;
    } else {
        m_yarnVel.y += 950.0f * dt;
        // Carrying the cat about leaves the ball behind: it rolls off the other way
        if (m_carrying) m_yarnVel -= (m_carryVel - m_prevCarryVel) * 0.6f;
        m_yarnPos += m_yarnVel * dt;

        if (m_yarnPos.y >= floorY) {                  // The ground: bounces, then rolls
            m_yarnPos.y = floorY;
            m_yarnVel.y = (m_yarnVel.y > 70.0f) ? -0.42f * m_yarnVel.y : 0.0f;
        }
        const bool onGround = m_yarnPos.y >= floorY - 0.5f && std::abs(m_yarnVel.y) < 1.0f;
        if (onGround) {
            m_yarnVel.x *= std::exp(-1.5f * dt);
            if (std::abs(m_yarnVel.x) < 6.0f) m_yarnVel.x *= std::exp(-6.0f * dt);
            if (std::abs(m_yarnVel.x) < 0.5f) m_yarnVel.x = 0.0f;
            m_yarnSpin = m_yarnVel.x / YARN_RADIUS;    // Rolling, not sliding
        } else {
            m_yarnSpin *= std::exp(-0.4f * dt);
        }
        if (m_yarnPos.x < YARN_RADIUS || m_yarnPos.x > width - YARN_RADIUS) {   // The window's sides
            m_yarnPos.x = std::clamp(m_yarnPos.x, YARN_RADIUS, width - YARN_RADIUS);
            m_yarnVel.x = (m_yarnPos.x < width / 2.0f ? 1.0f : -1.0f) * 0.5f * std::abs(m_yarnVel.x);
        }
        if (m_yarnPos.y < YARN_RADIUS) {
            m_yarnPos.y = YARN_RADIUS;
            m_yarnVel.y = 0.4f * std::abs(m_yarnVel.y);
        }
        // Bumps off the food bowl (a box, its rim a little lower than its rounded edge)
        if (bowlShown()) {
            const sf::FloatRect bowl = bowlRect();
            const sf::Vector2f nearest{std::clamp(m_yarnPos.x, bowl.position.x, bowl.position.x + bowl.size.x),
                                       std::clamp(m_yarnPos.y, bowl.position.y + 2.0f, bowl.position.y + bowl.size.y)};
            const sf::Vector2f d = m_yarnPos - nearest;
            const float dist = std::hypot(d.x, d.y);
            if (dist < YARN_RADIUS) {
                const sf::Vector2f n = (dist > 0.01f) ? d / dist : sf::Vector2f{0.0f, -1.0f};
                m_yarnPos = nearest + n * YARN_RADIUS;
                const float into = m_yarnVel.x * n.x + m_yarnVel.y * n.y;
                if (into < 0.0f) m_yarnVel -= 1.5f * into * n;
            }
        }
        // Bumps off the cat (a round body, about where it sits; not while it's up in the air, carried)
        if (!m_carrying) {
            const sf::Vector2f body{catGround.x, catGround.y - 38.0f};
            const sf::Vector2f d = m_yarnPos - body;
            const float dist = std::hypot(d.x, d.y), reach = 46.0f + YARN_RADIUS;
            if (dist < reach && dist > 0.01f) {
                const sf::Vector2f n = d / dist;
                m_yarnPos = body + n * reach;
                const float into = m_yarnVel.x * n.x + m_yarnVel.y * n.y;
                if (into < 0.0f) m_yarnVel -= 1.5f * into * n;
            }
        }
        if (std::hypot(m_yarnVel.x, m_yarnVel.y) > 2.0f || !onGround) m_yarnAwake = 1.5f;
    }
    m_prevCarryVel = m_carrying ? m_carryVel : sf::Vector2f{0.0f, 0.0f};
    m_yarnAngle += m_yarnSpin * dt;

    // The loose end: a chain of points pulled after the ball (Verlet), falling
    // and lying along the ground
    const float strandFloor = catGround.y - 1.5f;
    for (size_t i = 1; i < m_strand.size(); ++i) {
        const sf::Vector2f p = m_strand[i];
        sf::Vector2f v = p - m_strandPrev[i];
        if (p.y >= strandFloor - 0.1f) v.x *= 0.8f;   // Drags on the ground
        m_strandPrev[i] = p;
        m_strand[i] = p + v * 0.98f + sf::Vector2f{0.0f, 950.0f * dt * dt};
    }
    m_strand[0] = anchor();
    for (int pass = 0; pass < 6; ++pass) {
        for (size_t i = 0; i + 1 < m_strand.size(); ++i) {
            sf::Vector2f d = m_strand[i + 1] - m_strand[i];
            const float len = std::hypot(d.x, d.y);
            if (len < 0.001f) continue;
            const sf::Vector2f fix = d * ((len - STRAND_STEP) / len);
            if (i == 0) m_strand[i + 1] -= fix;
            else { m_strand[i] += fix * 0.5f; m_strand[i + 1] -= fix * 0.5f; }
        }
        for (size_t i = 1; i < m_strand.size(); ++i) {
            m_strand[i].y = std::min(m_strand[i].y, strandFloor);
            m_strand[i].x = std::clamp(m_strand[i].x, 1.0f, width - 1.0f);
        }
    }
    m_yarnAwake      -= dt;
    m_yarnHitCooldown = std::max(0.0f, m_yarnHitCooldown - dt);
}

/**
 *  The cat and the ball: while it moves, the cat watches it (a fast one is
 * prey: big pupils, a crouch, maybe a pounce); when it rolls into reach,
 * the cat swats at where it's about to be; and now and then, when it's
 * lying close by, the cat gives it a bat on its own.
 */
void DesktopCompanion::yarnCatInputs(float dt, CatRig::Inputs& in) {
    if (!yarnShown() || !m_yarnPlaced || in.held) return;
    auto uniform = [this](float lo, float hi) { return std::uniform_real_distribution<float>(lo, hi)(m_rng); };
    const sf::Vector2f catOrigin(Config::SIDE_PADDING, Config::TOP_PADDING);
    auto toRig = [&](sf::Vector2f p) { return (p - catOrigin) / Config::SCALE_FACTOR; };
    const float speed = std::hypot(m_yarnVel.x, m_yarnVel.y);
    const bool moving = m_yarnHeld || speed > 25.0f;
    if (moving && m_cat.sleepAmount() < 0.5f) {
        in.lookAt       = toRig(m_yarnPos);
        in.cursorActive = true;
        if (!m_yarnHeld) in.jitter = std::max(in.jitter, std::clamp((speed - 250.0f) / 400.0f, 0.0f, 0.6f));
    }
    if (m_yarnHeld) return;

    const sf::Vector2f catX = catOrigin + m_cat.groundPoint() * Config::SCALE_FACTOR;
    const sf::Vector2f soon = toRig(m_yarnPos + m_yarnVel * 0.22f);   // Where it will be as the paw comes down
    m_yarnSwatCooldown -= dt;
    m_yarnPlayTimer    -= dt;
    if (m_yarnSwatCooldown > 0.0f || in.purring) return;
    if (moving) {
        const bool coming = m_yarnVel.x * (catX.x - m_yarnPos.x) > 0.0f;
        bool swiped = false;
        if (m_cat.canSwat(soon) && (coming || speed < 120.0f)) swiped = m_cat.swat(soon);
        else if (m_cat.canReach(soon))                         swiped = m_cat.bat(soon);   // In the air
        m_yarnSwatCooldown = swiped ? uniform(0.8f, 1.4f) : 0.1f;
        if (swiped) m_yarnPlayTimer = std::max(m_yarnPlayTimer, uniform(8.0f, 15.0f));
    } else if (m_yarnPlayTimer <= 0.0f) {
        // Lying still close by: once in a while it can't resist
        const bool swiped = m_cat.canSwat(soon) && m_cat.sleepAmount() < 0.1f && !in.loaf && m_cat.swat(soon);
        m_yarnPlayTimer = swiped ? uniform(25.0f, 60.0f) : uniform(4.0f, 9.0f);
    }
}

/**
 *  While a swipe can hit: a paw that touches the ball sends it rolling (and
 * bouncing) away from the cat.
 */
void DesktopCompanion::yarnStrike() {
    if (!yarnShown() || !m_yarnPlaced || m_yarnHeld || m_yarnHitCooldown > 0.0f) return;
    const auto strike = m_cat.batStrike();
    if (!strike) return;
    const sf::Vector2f catOrigin(Config::SIDE_PADDING, Config::TOP_PADDING);
    const sf::Vector2f paw = catOrigin + strike->first * Config::SCALE_FACTOR;
    const sf::Vector2f d = m_yarnPos - paw;
    if (std::hypot(d.x, d.y) > strike->second * Config::SCALE_FACTOR + YARN_RADIUS + 3.0f) return;
    auto uniform = [this](float lo, float hi) { return std::uniform_real_distribution<float>(lo, hi)(m_rng); };
    const float catX = catOrigin.x + m_cat.groundPoint().x * Config::SCALE_FACTOR;
    const float away = (m_yarnPos.x < catX) ? -1.0f : 1.0f;
    m_yarnVel  = {away * uniform(230.0f, 400.0f), -uniform(120.0f, 300.0f)};
    m_yarnSpin = m_yarnVel.x / YARN_RADIUS;
    m_yarnHitCooldown = 0.5f;
    m_yarnAwake = 1.5f;
}

/**
 *  The ball of yarn: its loose end, then the ball, wound round with strands
 * that turn as it rolls, and a little shine.
 */
void DesktopCompanion::drawYarn() {
    if (!yarnShown() || !m_yarnPlaced) return;
    drawPolyline(*m_target, m_strand, 3.4f, ShapeArt::OUTLINE);
    drawPolyline(*m_target, m_strand, 1.6f, YARN_FILL);

    sf::CircleShape edge(YARN_RADIUS + 1.6f, 32);
    edge.setOrigin({YARN_RADIUS + 1.6f, YARN_RADIUS + 1.6f});
    edge.setPosition(m_yarnPos);
    edge.setFillColor(ShapeArt::OUTLINE);
    m_target->draw(edge);
    sf::CircleShape ball(YARN_RADIUS, 32);
    ball.setOrigin({YARN_RADIUS, YARN_RADIUS});
    ball.setPosition(m_yarnPos);
    ball.setFillColor(YARN_FILL);
    m_target->draw(ball);

    // Wound strands: half-ellipses at different slants, all turning with the ball
    static const float SLANT[] = {0.0f, 0.75f, 1.6f, 2.45f};
    static const float FLAT[]  = {0.35f, 0.6f, 0.25f, 0.5f};
    for (int k = 0; k < 4; ++k) {
        const float rot = m_yarnAngle + SLANT[k];
        const float c = std::cos(rot), s = std::sin(rot);
        const float a = YARN_RADIUS * 0.82f, b = a * FLAT[k];
        std::vector<sf::Vector2f> arc;
        for (int i = 0; i <= 10; ++i) {
            const float t = PI * i / 10.0f;
            const sf::Vector2f p{a * std::cos(t), b * std::sin(t)};
            arc.push_back(m_yarnPos + sf::Vector2f{p.x * c - p.y * s, p.x * s + p.y * c});
        }
        drawPolyline(*m_target, arc, 1.3f, YARN_WRAP);
    }
    sf::CircleShape shine(2.0f, 12);
    shine.setOrigin({2.0f, 2.0f});
    shine.setPosition(m_yarnPos + sf::Vector2f{-4.5f, -4.5f});
    shine.setFillColor(YARN_SHINE);
    m_target->draw(shine);
}

// =============================================================================
// Food Bowl
// =============================================================================

namespace {
    constexpr float BOWL_HALF_TOP = 26.0f;   // Window units
    constexpr float BOWL_HALF_BOT = 20.0f;
    constexpr float BOWL_HEIGHT   = 22.0f;
    constexpr float BOWL_RIM      = 4.5f;    // Half-height of the rim's ellipse
    constexpr float BOWL_GAP      = 62.0f;   // Its centre, left of where the cat stands
    constexpr int   MAX_TREATS    = 5;
    const sf::Color BOWL_PLAIN{104, 164, 224};   // With no collar to match
    const sf::Color TREAT_FILL{214, 142, 74};
    const sf::Color TREAT_DARK{168, 100, 48};
    const sf::Color BOWL_LETTERS{255, 247, 232};

    sf::Color mix(sf::Color a, sf::Color b, float t) {
        auto m = [t](std::uint8_t x, std::uint8_t y) { return static_cast<std::uint8_t>(x + (y - x) * t); };
        return {m(a.r, b.r), m(a.g, b.g), m(a.b, b.b)};
    }
    std::vector<sf::Vector2f> ellipsePoints(sf::Vector2f c, sf::Vector2f r, float a0, float a1, int n) {
        std::vector<sf::Vector2f> pts;
        for (int i = 0; i <= n; ++i) {
            const float a = a0 + (a1 - a0) * i / n;
            pts.push_back(c + sf::Vector2f{r.x * std::cos(a), r.y * std::sin(a)});
        }
        return pts;
    }
    void fillPolygon(sf::RenderTarget& target, const std::vector<sf::Vector2f>& pts, sf::Color color, float outline = 0.0f,
                     const sf::RenderStates& states = sf::RenderStates::Default) {
        sf::ConvexShape shape(pts.size());
        for (size_t i = 0; i < pts.size(); ++i) shape.setPoint(i, pts[i]);
        shape.setFillColor(color);
        if (outline > 0.0f) {
            shape.setOutlineThickness(outline);
            shape.setOutlineColor(ShapeArt::OUTLINE);
        }
        target.draw(shape, states);
    }
}

sf::FloatRect DesktopCompanion::bowlRect() const {
    const sf::Vector2f catGround = sf::Vector2f(Config::SIDE_PADDING, Config::TOP_PADDING) + m_cat.groundPoint() * Config::SCALE_FACTOR;
    const float cx = catGround.x - BOWL_GAP;
    return {{cx - BOWL_HALF_TOP, catGround.y - BOWL_HEIGHT}, {2.0f * BOWL_HALF_TOP, BOWL_HEIGHT}};
}

/**
 *  A click on the bowl drops a treat in from above (up to a handful waiting).
 */
bool DesktopCompanion::clickBowl(sf::Vector2f clickPos) {
    if (!bowlShown()) return false;
    sf::FloatRect hit = bowlRect();
    hit.position -= {2.0f, 2.0f + BOWL_RIM};
    hit.size     += {4.0f, 4.0f + BOWL_RIM};
    if (!hit.contains(clickPos)) return false;
    m_bowlBump = 1.0f;
    dropTreat();
    m_mainDirty = true;
    return true;
}

/**
 *  A treat drops in from above: into the bowl, or onto the ground where the
 * bowl would be when it's turned off (up to a handful waiting).
 */
void DesktopCompanion::dropTreat() {
    if (!m_settings.showCat || static_cast<int>(m_treats.size()) >= MAX_TREATS) return;
    auto uniform = [this](float lo, float hi) { return std::uniform_real_distribution<float>(lo, hi)(m_rng); };
    const sf::FloatRect r = bowlRect();
    const float floor = bowlShown() ? r.position.y + 2.0f : r.position.y + r.size.y - 2.5f;
    Treat t;
    t.pos   = {r.position.x + BOWL_HALF_TOP + uniform(-9.0f, 9.0f), r.position.y - 95.0f};
    t.vel   = {uniform(-8.0f, 8.0f), 0.0f};
    t.angle = uniform(-3.0f, 3.0f);
    t.spin  = uniform(-7.0f, 7.0f);
    t.restY = floor - 2.4f * static_cast<float>(m_treats.size());   // A little heap
    m_treats.push_back(t);
    m_mainDirty = true;
}

/**
 *  Treats tumble down into the bowl, bounce once and settle in a heap.
 */
void DesktopCompanion::updateBowl(float dt) {
    if (!m_settings.showCat) { m_treats.clear(); return; }
    m_bowlBump = std::max(0.0f, m_bowlBump - 3.5f * dt);
    for (Treat& t : m_treats) {
        t.age += dt;
        if (t.settled) continue;
        t.vel.y += 900.0f * dt;
        t.pos   += t.vel * dt;
        t.angle += t.spin * dt;
        if (t.pos.y >= t.restY && t.vel.y > 0.0f) {
            t.pos.y = t.restY;
            if (t.vel.y > 160.0f) {                        // A little bounce off the bottom
                t.vel  = {t.vel.x * 0.5f, -0.25f * t.vel.y};
                t.spin *= 0.5f;
            } else {                                       // ...and it lies there, on its side
                t.settled = true;
                t.angle = (std::cos(t.angle) > 0.0f ? 0.0f : PI) + 0.2f * std::sin(t.angle);
            }
        }
    }
}

/**
 *  Treats in the bowl: the cat watches one fall in, then fishes it out with
 * a low swipe of its paw (it has to be awake and not busy).
 */
void DesktopCompanion::bowlCatInputs(float dt, CatRig::Inputs& in) {
    if (!m_settings.showCat || m_treats.empty() || in.held) return;
    const sf::Vector2f catOrigin(Config::SIDE_PADDING, Config::TOP_PADDING);
    auto toRig = [&](sf::Vector2f p) { return (p - catOrigin) / Config::SCALE_FACTOR; };
    const Treat& t = m_treats.back();
    if (m_cat.sleepAmount() < 0.5f && !m_cat.eating()) {
        in.lookAt       = toRig(t.pos);
        in.cursorActive = true;
        in.sleepy       = false;
    }
    m_eatTry -= dt;
    if (!t.settled || m_eatTry > 0.0f || m_cat.eating()) return;
    m_eatTry = m_cat.eat(toRig(t.pos)) ? 0.6f : 0.25f;
}

/**
 *  The paw dipping into the bowl comes out with the top treat.
 */
void DesktopCompanion::bowlStrike() {
    if (!m_settings.showCat || m_treats.empty() || !m_cat.eating() || !m_cat.batStrike()) return;
    if (!m_treats.back().settled || !m_cat.takeTreat()) return;
    m_treats.pop_back();
}

/**
 *  A little fish-shaped biscuit.
 */
void DesktopCompanion::drawTreat(sf::Vector2f pos, float angle, float scale) {
    sf::Transform tf;
    tf.translate(pos).rotate(sf::radians(angle)).scale({scale, scale});
    sf::RenderStates states(tf);
    sf::ConvexShape tail(3);
    tail.setPoint(0, {2.0f, 0.0f});
    tail.setPoint(1, {6.5f, -3.0f});
    tail.setPoint(2, {6.5f, 3.0f});
    tail.setFillColor(TREAT_DARK);
    tail.setOutlineThickness(0.9f);
    tail.setOutlineColor(ShapeArt::OUTLINE);
    m_target->draw(tail, states);
    sf::CircleShape body(3.0f, 20);
    body.setOrigin({3.0f, 3.0f});
    body.setScale({1.45f, 0.95f});
    body.setPosition({-1.0f, 0.0f});
    body.setFillColor(TREAT_FILL);
    body.setOutlineThickness(0.7f);
    body.setOutlineColor(ShapeArt::OUTLINE);
    m_target->draw(body, states);
    sf::CircleShape eye(0.6f, 8);
    eye.setOrigin({0.6f, 0.6f});
    eye.setPosition({-3.0f, -0.4f});
    eye.setFillColor(ShapeArt::OUTLINE);
    m_target->draw(eye, states);
}

/**
 *  The bowl: in the collar's colour, the treats waiting inside, the cat's
 * name in big letters on the front (or a paw print with no name). A click
 * jiggles it.
 */
void DesktopCompanion::drawBowl() {
    if (!bowlShown()) {   // Off: just any treats lying on the ground
        for (const Treat& t : m_treats) drawTreat(t.pos, t.angle, std::min(1.0f, t.age / 0.12f));
        return;
    }
    const sf::FloatRect r = bowlRect();
    const float cx = r.position.x + BOWL_HALF_TOP, bottom = r.position.y + BOWL_HEIGHT;
    const float rimY = r.position.y + BOWL_RIM;
    const sf::Color base   = collarColor(m_settings.collar).value_or(BOWL_PLAIN);
    const sf::Color light  = mix(base, sf::Color::White, 0.35f);
    const sf::Color inside = mix(base, ShapeArt::OUTLINE, 0.55f);

    // A jiggle when clicked: squashes down and springs back
    const float squash = 0.08f * m_bowlBump * std::sin(m_bowlBump * 22.0f);
    sf::Transform tf;
    tf.translate({cx, bottom}).scale({1.0f + squash, 1.0f - squash}).translate({-cx, -bottom});
    const sf::RenderStates states(tf);
    sf::RenderTarget& target = *m_target;

    // Body: a bowl shape from the rim down, round at the foot
    std::vector<sf::Vector2f> body{{cx - BOWL_HALF_TOP, rimY}, {cx + BOWL_HALF_TOP, rimY}};
    for (const sf::Vector2f& p : ellipsePoints({cx, bottom - 3.0f}, {BOWL_HALF_BOT, 3.0f}, 0.0f, PI, 10)) body.push_back(p);
    sf::ConvexShape bodyShape(body.size());
    for (size_t i = 0; i < body.size(); ++i) bodyShape.setPoint(i, body[i]);
    bodyShape.setFillColor(base);
    bodyShape.setOutlineThickness(1.6f);
    bodyShape.setOutlineColor(ShapeArt::OUTLINE);
    target.draw(bodyShape, states);

    // Rim and the hollow inside, then the treats, then the rim's front lip over them
    std::vector<sf::Vector2f> rim = ellipsePoints({cx, rimY}, {BOWL_HALF_TOP, BOWL_RIM}, 0.0f, 2.0f * PI, 40);
    rim.pop_back();
    fillPolygon(target, rim, light, 1.6f, states);
    const sf::Vector2f hollow{BOWL_HALF_TOP - 3.5f, BOWL_RIM - 1.6f};
    std::vector<sf::Vector2f> in = ellipsePoints({cx, rimY}, hollow, 0.0f, 2.0f * PI, 32);
    in.pop_back();
    fillPolygon(target, in, inside, 0.0f, states);
    for (const Treat& t : m_treats) {
        sf::Vector2f p = t.pos;
        p = tf.transformPoint(p);
        drawTreat(p, t.angle, std::min(1.0f, t.age / 0.12f));
    }
    sf::VertexArray lip(sf::PrimitiveType::TriangleStrip);
    const auto outer = ellipsePoints({cx, rimY}, {BOWL_HALF_TOP, BOWL_RIM}, 0.0f, PI, 24);
    const auto inner = ellipsePoints({cx, rimY}, hollow, 0.0f, PI, 24);
    for (size_t i = 0; i < outer.size(); ++i) {
        lip.append(sf::Vertex{outer[i], light});
        lip.append(sf::Vertex{inner[i], light});
    }
    target.draw(lip, states);

    // The name on the front, written large and scaled down so it stays crisp
    const sf::Vector2f label{cx, rimY + BOWL_RIM + (bottom - rimY - BOWL_RIM) * 0.5f - 1.0f};
    if (m_hasFont && !m_settings.name.empty()) {
        sf::Text text(m_font, sf::String::fromUtf8(m_settings.name.begin(), m_settings.name.end()), 64);
        text.setStyle(sf::Text::Bold);
        text.setFillColor(BOWL_LETTERS);
        const sf::FloatRect b = text.getLocalBounds();
        const float fit = std::min(2.0f * BOWL_HALF_BOT * 0.8f / b.size.x, 9.0f / b.size.y);
        text.setOrigin(b.position + b.size * 0.5f);
        text.setScale({fit, fit});
        text.setPosition(label);
        target.draw(text, states);
    } else {   // A paw print
        auto dot = [&](sf::Vector2f c, sf::Vector2f radii) {
            sf::CircleShape s(1.0f, 16);
            s.setOrigin({1.0f, 1.0f});
            s.setScale(radii);
            s.setPosition(c);
            s.setFillColor(BOWL_LETTERS);
            target.draw(s, states);
        };
        dot(label + sf::Vector2f{0.0f, 1.6f}, {2.6f, 2.1f});
        dot(label + sf::Vector2f{-3.1f, -1.2f}, {1.0f, 1.2f});
        dot(label + sf::Vector2f{-1.1f, -2.9f}, {1.0f, 1.2f});
        dot(label + sf::Vector2f{1.1f, -2.9f}, {1.0f, 1.2f});
        dot(label + sf::Vector2f{3.1f, -1.2f}, {1.0f, 1.2f});
    }
}

/**
 *  The treat the cat fished out, on its paw on the way up to its mouth.
 */
void DesktopCompanion::drawHeldTreat() {
    if (!catShown()) return;
    const auto p = m_cat.treatPoint();
    if (!p) return;
    drawTreat(sf::Vector2f(Config::SIDE_PADDING, Config::TOP_PADDING) + *p * Config::SCALE_FACTOR, 0.0f, 1.0f);
}

// =============================================================================
// Full Screen
// =============================================================================

/**
 *  Steps aside for full screen: twice a second, checks whether the window in
 * front fills its whole monitor (a game, a full-screen video, a slideshow),
 * and hides the cat and the clock if they're on that monitor, bringing them
 * back when it's gone. A maximised window with a title bar doesn't count,
 * even with an auto-hidden taskbar, and neither does the desktop.
 */
void DesktopCompanion::updateFullscreen(float dt) {
    m_fsTimer -= dt;
    if (m_fsTimer > 0.0f) return;
    m_fsTimer = 0.5f;

    HMONITOR fullMonitor = nullptr;   // The monitor something fills, if any
    const HWND cat   = static_cast<HWND>(m_window.getNativeHandle());
    const HWND clock = m_clockWindow.isOpen() ? static_cast<HWND>(m_clockWindow.getNativeHandle()) : nullptr;
    const HWND front = GetForegroundWindow();
    if (m_settings.hideInFullscreen && front && front != cat && front != clock && IsWindowVisible(front) && !IsIconic(front)) {
        wchar_t cls[64] = {};
        GetClassNameW(front, cls, 64);
        const std::wstring name(cls);
        const bool desktop = name == L"Progman" || name == L"WorkerW" || name == L"Shell_TrayWnd" || name == L"Shell_SecondaryTrayWnd";
        const HMONITOR monitor = MonitorFromWindow(front, MONITOR_DEFAULTTONULL);
        MONITORINFO info{};
        info.cbSize = sizeof(info);
        RECT rect{};
        if (!desktop && monitor && GetMonitorInfoW(monitor, &info) && GetWindowRect(front, &rect)) {
            const RECT& m = info.rcMonitor;
            const bool covers = rect.left <= m.left && rect.top <= m.top && rect.right >= m.right && rect.bottom >= m.bottom;
            const bool framedMaximised = IsZoomed(front) && (GetWindowLongW(front, GWL_STYLE) & WS_CAPTION) == WS_CAPTION;
            QUERY_USER_NOTIFICATION_STATE state{};
            const bool exclusive = SUCCEEDED(SHQueryUserNotificationState(&state)) &&
                                   (state == QUNS_RUNNING_D3D_FULL_SCREEN || state == QUNS_PRESENTATION_MODE);
            if ((covers && !framedMaximised) || exclusive) fullMonitor = monitor;
        }
    }

    auto onIt = [fullMonitor](HWND window) {
        return fullMonitor && window && MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST) == fullMonitor;
    };
    const bool hideCat   = onIt(cat) && !m_catGrabbed;   // (Not out from under the mouse)
    const bool hideClock = onIt(clock);
    if (hideCat != m_fsHideCat) {
        m_fsHideCat = hideCat;
        if (hideCat && m_yarnHeld) { m_yarnHeld = false; ReleaseCapture(); }
        m_window.setVisible(m_settings.showCat && !hideCat);
        if (!hideCat) m_mainDirty = true;
        std::cout << "[Info] Full screen: cat " << (hideCat ? "steps aside" : "is back") << std::endl;
    }
    if (hideClock != m_fsHideClock && m_clockWindow.isOpen()) {
        m_fsHideClock = hideClock;
        m_clockWindow.setVisible(m_settings.showClock && !hideClock);
        if (!hideClock) m_clockDirty = true;
    }
}

// =============================================================================
// Daily Routine
// =============================================================================

/**
 *  Its day, by the clock: the first time it's up and about in the morning it
 * has a big stretch; once each evening, at a random moment between 6 and 10,
 * it gets the zoomies; late at night (11 till 5) it yawns now and then and
 * dozes off sooner (see isUserIdle).
 */
void DesktopCompanion::updateRoutine(CatRig::Inputs& in) {
    SYSTEMTIME now;
    GetLocalTime(&now);
    const int today   = now.wYear * 10000 + now.wMonth * 100 + now.wDay;
    const int minutes = now.wHour * 60 + now.wMinute;
    in.lateNight = now.wHour >= 23 || now.wHour < 5;

    const bool free = m_cat.sleepAmount() < 0.1f && !m_cat.busy() && !in.held && !in.purring && !m_cat.eating();
    if (now.wHour >= 5 && now.wHour < 11 && m_stretchDay != today && free) {
        m_cat.stretch();
        m_stretchDay = today;
    }
    if (m_zoomDay != today) {
        m_zoomDay  = today;
        m_zoomAt   = 18 * 60 + std::uniform_int_distribution<int>(0, 240)(m_rng);
        m_zoomDone = false;
    }
    if (!m_zoomDone && minutes >= m_zoomAt && minutes < 22 * 60 + 30 && free && m_cat.zoomies()) {
        m_zoomDone = true;
        std::cout << "[Info] Evening zoomies!" << std::endl;
    }
}

// =============================================================================
// Typing
// =============================================================================

/**
 *  Typing, from a count of key presses (never which keys): fast typing makes
 * an ear flick toward the keyboard now and then, with a glance down at it.
 * Typing on and off with no 5-minute break adds up; after typing_break_minutes
 * of it the cat asks for a break: it stretches, meows, and a notification
 * says so. It asks again if you carry on for half as long again.
 */
void DesktopCompanion::updateTyping(float dt) {
    if (dt <= 0.0f) return;
    const unsigned int keys = TrayController::takeKeyPresses();
    m_typeRate += (static_cast<float>(keys) / dt - m_typeRate) * std::min(1.0f, dt / 1.5f);
    m_sinceKey = keys > 0 ? 0.0f : m_sinceKey + dt;

    m_typeFlick -= dt;
    if (m_typeRate > 4.0f && m_typeFlick <= 0.0f) {
        m_typeFlick = std::uniform_real_distribution<float>(2.5f, 6.0f)(m_rng);
        m_cat.hearTyping();
    }

    if (m_sinceKey >= 5.0f * 60.0f) m_typingFor = 0.0f;   // Took a break
    else if (m_sinceKey < 60.0f) m_typingFor += dt;        // (Short pauses still count)
    const float limit = static_cast<float>(m_settings.typingBreakMinutes) * 60.0f;
    if (limit > 0.0f && m_typingFor >= limit && m_cat.sleepAmount() < 0.5f && !m_cat.busy()) {
        m_typingFor = limit * 0.5f;                        // Asks again after half as long
        m_cat.stretch();
        meow(0.8f);
        const std::string& name = m_settings.name;
        const std::wstring who = name.empty() ? L"Your cat" : sf::String::fromUtf8(name.begin(), name.end()).toWideString();
        m_tray.notify(who + L" thinks it's time for a break",
                      L"You've been typing for " + std::to_wstring(m_settings.typingBreakMinutes) +
                      L" minutes. Stand up and have a stretch too!");
        std::cout << "[Info] Typing break reminder" << std::endl;
    }
}

// =============================================================================
// Laser Pointer
// =============================================================================

namespace {
    /**
     *  The dot's window: small, always on top, click-through, never focused;
     * a red dot with a white-hot centre and a soft glow, drawn once.
     */
    HWND createLaserWindow(int& size) {
        static bool registered = false;
        HINSTANCE instance = GetModuleHandleW(nullptr);
        if (!registered) {
            WNDCLASSEXW cls{};
            cls.cbSize        = sizeof(cls);
            cls.lpfnWndProc   = DefWindowProcW;
            cls.hInstance     = instance;
            cls.lpszClassName = L"PurrlodyLaser";
            RegisterClassExW(&cls);
            registered = true;
        }
        HWND hwnd = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
                                    L"PurrlodyLaser", L"", WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, instance, nullptr);
        if (!hwnd) return nullptr;

        HDC probe = GetDC(nullptr);
        const float scale = GetDeviceCaps(probe, LOGPIXELSX) / 96.0f;
        ReleaseDC(nullptr, probe);
        size = std::max(16, static_cast<int>(std::lround(28.0f * scale)));
        BITMAPINFO info{};
        info.bmiHeader.biSize        = sizeof(info.bmiHeader);
        info.bmiHeader.biWidth       = size;
        info.bmiHeader.biHeight      = -size;
        info.bmiHeader.biPlanes      = 1;
        info.bmiHeader.biBitCount    = 32;
        info.bmiHeader.biCompression = BI_RGB;
        void* bits = nullptr;
        HDC screen = GetDC(nullptr);
        HDC memory = CreateCompatibleDC(screen);
        HBITMAP bitmap = CreateDIBSection(screen, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
        if (!bitmap) { DeleteDC(memory); ReleaseDC(nullptr, screen); DestroyWindow(hwnd); return nullptr; }
        auto* px = static_cast<std::uint32_t*>(bits);
        const float c = (size - 1) / 2.0f, core = 2.2f * scale, dot = 4.2f * scale, glow = 13.0f * scale;
        for (int y = 0; y < size; ++y) {
            for (int x = 0; x < size; ++x) {
                const float d = std::hypot(x - c, y - c);
                float r, g, b, a;
                if (d <= dot) {                                   // The dot, hot white in the middle
                    const float w = std::clamp(1.0f - (d - core) / (dot - core), 0.0f, 1.0f);
                    r = 1.0f; g = 0.12f + 0.8f * w; b = 0.12f + 0.8f * w;
                    a = std::clamp(dot + 0.5f - d, 0.0f, 1.0f);
                    const float t = std::clamp((d - dot + 0.5f), 0.0f, 1.0f);   // Blends into the glow at the edge
                    const float ga = 0.6f;
                    r = r * (1 - t) + 1.0f * t; g = g * (1 - t) + 0.1f * t; b = b * (1 - t) + 0.1f * t;
                    a = std::max(a, ga * t);
                } else {                                          // Soft red glow
                    const float u = std::clamp(1.0f - (d - dot) / (glow - dot), 0.0f, 1.0f);
                    r = 1.0f; g = 0.1f; b = 0.1f; a = 0.6f * u * u;
                }
                const auto ch = [&](float v) { return static_cast<std::uint32_t>(std::lround(std::clamp(v * a, 0.0f, 1.0f) * 255.0f)); };
                px[y * size + x] = (static_cast<std::uint32_t>(std::lround(a * 255.0f)) << 24) | (ch(r) << 16) | (ch(g) << 8) | ch(b);
            }
        }
        HGDIOBJ old = SelectObject(memory, bitmap);
        SIZE sz{size, size};
        POINT from{0, 0}, at{-1000, -1000};
        BLENDFUNCTION blend{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
        UpdateLayeredWindow(hwnd, screen, &at, &sz, memory, &from, 0, &blend, ULW_ALPHA);
        SelectObject(memory, old);
        DeleteObject(bitmap);
        DeleteDC(memory);
        ReleaseDC(nullptr, screen);
        return hwnd;
    }
}

/**
 *  While the laser key is held (its auto-repeat keeps renewing m_laserTime),
 * the dot sits on the mouse pointer; let go and it vanishes.
 */
void DesktopCompanion::updateLaser(float dt) {
    m_laserTime = std::max(0.0f, m_laserTime - dt);
    m_laserSwat = std::max(0.0f, m_laserSwat - dt);
    const bool on = laserOn() && catShown();
    if (on && !m_laserWindow) m_laserWindow = createLaserWindow(m_laserSize);
    HWND hwnd = static_cast<HWND>(m_laserWindow);
    if (!hwnd) return;
    if (on) {
        POINT cursor;
        GetCursorPos(&cursor);
        SetWindowPos(hwnd, HWND_TOPMOST, cursor.x - m_laserSize / 2, cursor.y - m_laserSize / 2, 0, 0,
                     SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
        m_mouseMovedTimer = std::max(m_mouseMovedTimer, 0.3f);   // (Keeps the frames coming)
    } else if (m_laserShown) {
        ShowWindow(hwnd, SW_HIDE);
    }
    m_laserShown = on;
}

/**
 *  The dot within reach: a swipe at it, low along the ground or up in the air.
 * (Stalking, the wiggle and the pounce come from the dot being prey: see jitter.)
 */
void DesktopCompanion::laserCatInputs(float dt, CatRig::Inputs& in) {
    (void)dt;
    if (!laserOn() || in.held || !in.lookAt || m_laserSwat > 0.0f || in.purring) return;
    const sf::Vector2f dot = *in.lookAt;
    bool swiped = false;
    if (m_cat.canSwat(dot))       swiped = m_cat.swat(dot);
    else if (m_cat.canReach(dot)) swiped = m_cat.bat(dot);
    m_laserSwat = swiped ? std::uniform_real_distribution<float>(0.5f, 1.1f)(m_rng) : 0.15f;
}
