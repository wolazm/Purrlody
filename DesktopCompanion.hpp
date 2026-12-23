#pragma once
#include <SFML/Graphics.hpp>
#include <SFML/Audio.hpp>
#include <array>
#include <vector>
#include <string>
#include <optional>
#include <random>
#include <thread>
#include <atomic>
#include <mutex>
#include <condition_variable>
#include <filesystem>

#include "Config.hpp"
#include "Particles.hpp"
#include "AudioMonitor.hpp"
#include "Settings.hpp"
#include "Tray.hpp"
#include "CatRig.hpp"
#include "Mesh.hpp"

// Weather snapshot produced by the background worker and consumed on the main thread
struct WeatherReport {
    bool        isRaining = false;
    float       temp      = 82.0f; // In the units requested from the API
    std::string condition = "Sunny";
    bool        isDay     = true;
};

// ============================================================================
// Desktop Companion Class
// ============================================================================
class DesktopCompanion {
public:
    DesktopCompanion() = default;
    ~DesktopCompanion();

    bool initialize();
    void run();

    // Called from the cat window's move hook while the cat is being dragged
    void onCatWindowMoved(sf::Vector2i catPos);

private:
    // Initialization Helpers
    void setupMediaControls();

    // Rendering & Physics Updates
    void updateAnimation(float dt);
    void resizeSceneBuffer();
    void resizeClockBuffer();
    bool resizeBuffer(sf::RenderTexture& buffer, sf::Vector2f logicalSize, float scale);
    void presentBuffer(sf::RenderTexture& buffer, sf::RenderWindow& window, sf::Vector2f logicalSize);
    void drawCat();
    bool isUserIdle() const;
    void updateRoutine(CatRig::Inputs& in);   // Morning stretch, evening zoomies, sleepier late at night
    void updateTyping(float dt);              // Ears flick at fast typing; after a long stretch of it, asks you to take a break
    void updateMarqueeText();
    void updatePomodoro(float dt);
    void updateClockSignText();
    void applyPendingWeather();
    void cycleWeather();                      // Weather hotkey: the real weather -> rain -> snow -> the real weather
    void applyWeatherState();                 // Shows the real weather, or the rain/snow the hotkey chose

    // Particle Systems
    void drawFlower(const FlowerParticle& flower);
    void drawSparkle(const Sparkle& sparkle);
    void drawStarBit(const StarBit& bit);
    void drawSleepZ(const SleepZ& z);
    void updateWeatherMoods(float dt);
    void drawSnow(bool nearLayer);
    void drawBolt();
    // Yarn ball: a toy on the ground beside the cat (window units)
    bool grabYarn(sf::Vector2f clickPos);              // A press on the ball picks it up (true if it hit)
    void updateYarn(float dt);                         // Rolling, bouncing, being carried by the mouse, the loose strand
    void yarnCatInputs(float dt, CatRig::Inputs& in);  // The cat watches it, and swats it when it comes within reach
    void yarnStrike();                                 // A swipe connecting knocks it rolling away
    void drawYarn();
    // Food bowl: on the ground by the cat's left paw, its name on the front; a click drops in a treat
    sf::FloatRect bowlRect() const;                    // Its body, window units
    bool clickBowl(sf::Vector2f clickPos);             // A click on it drops a treat in (true if it hit)
    void dropTreat();                                  // A treat drops in (the tray's "Give a treat" too)
    void updateBowl(float dt);                         // Treats falling in and settling
    void bowlCatInputs(float dt, CatRig::Inputs& in);  // The cat looks over and fishes one out with a paw
    void bowlStrike();                                 // ...the paw reaching in takes the treat
    void drawBowl();
    void drawTreat(Mesh& mesh, sf::Vector2f pos, float angle, float scale);   // Added to the mesh
    void drawHeldTreat();                              // On the cat's paw, on the way to its mouth
    bool bowlShown() const { return m_settings.foodBowl && m_settings.showCat; }
    // Full screen: hides the cat and clock while a game, video or presentation fills their monitor
    void updateFullscreen(float dt);
    bool catShown() const { return m_settings.showCat && !m_fsHideCat; }
    bool yarnShown() const { return m_settings.yarnBall && m_settings.showCat; }
    bool isSnowing() const { return m_weatherCondition == "Snow"; }
    bool isStormy() const  { return m_weatherCondition == "Thunderstorm"; }
    void drawCircle(sf::Vector2f center, float radius, sf::Color color);
    void spawnRainSplash(sf::Vector2f hitPos, float bounceDirX = 0.0f, bool onGround = false);
    void drawRain(bool nearLayer);
    void triggerPetEffect(sf::Vector2f clickPos);
    bool meow(float minGain);
    void nudgeClock();
    void noticeSong(const std::string& title);
    std::optional<sf::Vector2f> clockInRig() const;
    void purr(float seconds);
    bool purrAudible() const;

    // Audio & Playlist Management
    void scanPlaylist();
    bool loadTrack(size_t index, bool startPlaying);
    size_t randomTrackIndex();
    void toggleMusic();
    void previousTrack();
    void nextTrack();

    // Media Controls (route to System media keys or the Local player)
    void mediaPlayPause();
    void mediaNext();
    void mediaPrevious();
    void toggleMusicSource();
    void setMusicSource(MusicSource source, bool persist = true);
    void updateSystemAudio(float dt);
    std::string currentTrackLabel() const;

    // Settings, Tray & Window Management
    void saveSettings();
    void checkSettingsFile(float dt);
    void applySettings(const Settings& previous);
    void applyAlwaysOnTop();
    void handleTrayCommands();
    void syncTrayMenu();
    void setCatVisible(bool visible);
    void setClockVisible(bool visible);
    void placeWindows();
    void dragWindow(sf::RenderWindow& window, std::optional<sf::Vector2i>& saved);
    void rememberDrop(sf::RenderWindow& window, sf::Vector2i before, std::optional<sf::Vector2i>& saved, bool carryClock);
    void beginCatDrag(sf::Vector2f clickPos);
    void updateCatDrag(float dt);

    // High DPI: windows draw in logical units through a view; the OS window is
    // logical size x monitor scale, so art and text render at full resolution
    void updateDpiScales(bool keepCatBottom = false);   // keepCatBottom: a size change, the cat stays sitting where it is
    bool fitWindowToDpi(sf::RenderWindow& window, sf::Vector2f logicalSize, float& scale, bool keepBottom = false);
    void applySize();                                   // After the size setting changed: resize both windows and keep their spots
    sf::Color clockEar(bool left) const;               // The clock sign's ears match the cat's (built-in art)
    void applyCoat();                                   // After the coat setting changed: redraw the cat and the clock's ears
    static std::optional<sf::Color> collarColor(const std::string& name);   // nullopt = no collar
    void styleTextForScale(sf::Text& text, unsigned int baseSize, float outline, float scale);
    void refreshClockTextStyle();
    void cyclePomodoro();
    void quit();

    // Event & Background Threads
    void processEvents();
    void startWeatherWorker();
    void stopWeatherWorker();
    bool isMainWindowAnimating() const;
    void render(bool redrawMain);

    // SFML Windows
    sf::RenderWindow           m_window;      // Main Purrlody Window
    sf::RenderWindow           m_clockWindow; // Standalone Draggable Clock Window

    // Display scaling per window (1.0 = 100%) and the size each scene is laid out in
    sf::Vector2f               m_mainLogicalSize;
    sf::Vector2f               m_clockLogicalSize;
    float                      m_mainScale  = 1.0f;
    float                      m_clockScale = 1.0f;

    // Textures & Sprites
    // The cat: parts moved by code. The whole main window is drawn smoothly into
    // a buffer, then cut out with a hard edge, because the window's colour-key
    // transparency has no partial alpha (soft edges would show as a pink fringe)
    CatRig                     m_cat;
    sf::RenderTexture          m_sceneBuffer;
    sf::RenderTarget*          m_target = &m_window;  // Where drawing goes this frame (the buffer, or the window as a fallback)
    sf::Shader                 m_edgeShader;
    bool                       m_hasEdgeShader = false;
    bool                       m_beatThisFrame = false;
    bool                       m_draggingCat = false;
    sf::Vector2i               m_dragCatStart;         // Where the cat and clock were when the drag began
    sf::Vector2i               m_dragClockStart;
    bool                       m_catGrabbed = false;   // Mouse down on the cat (a pet, or picking it up)
    bool                       m_carrying   = false;   // ...and moved: it is being carried, dangling
    sf::Vector2i               m_grabOffset;           // Cursor minus window position, physical px
    sf::Vector2i               m_grabStart;            // Window position when it was grabbed
    sf::Vector2i               m_prevCatPos;
    sf::Vector2f               m_carryVel;             // How fast it is carried, window units/s
    sf::Vector2f               m_grabRig;              // Where it was grabbed, rig coordinates
    sf::Vector2i               m_lastMouse;            // To notice the cursor moving (smoother eye tracking)
    float                      m_mouseMovedTimer = 0.0f;
    sf::Vector2i               m_prevMousePixel;       // Last frame's cursor, to measure how it darts about
    sf::Vector2f               m_lastMoveDir;          // Direction it last moved (unit)
    float                      m_cursorBuzz   = 0.0f;  // Recent distance moved, fading (physical px)
    float                      m_cursorZigzag = 0.0f;  // Recent direction reversals, fading

    sf::Texture                m_clockTexture;
    std::optional<sf::Sprite>  m_clockSprite;
    std::optional<sf::Text>    m_clockText;
    sf::FloatRect              m_clockTextArea;   // Chalkboard on the sign, logical units
    sf::RenderTexture          m_clockBuffer;     // Clean-edge drawing, like m_sceneBuffer
    std::string                m_clockSignString; // Cached to skip redundant text re-layout

    // User Settings (settings.ini, reloaded automatically when edited)
    Settings                   m_settings;
    Settings                   m_savedSettings;   // As last read from or written to the file (to merge with others' saves)
    std::filesystem::path      m_settingsPath;
    std::filesystem::file_time_type m_settingsWriteTime{};
    float                      m_settingsCheckTimer = 0.0f;

    // Pomodoro Timer State
    PomodoroMode               m_pomodoroMode = PomodoroMode::Clock;
    float                      m_pomodoroTimeRemaining = 0.0f;
    bool                       m_pomodoroRunning = false;
    int                        m_nudgesLeft    = 0;     // Session over: times the cat still paws at the clock to tell you
    float                      m_nudgeTimer    = 0.0f;  // Until the next nudge
    float                      m_pomodoroAlert = 0.0f;  // Seconds it stays awake and watching the clock

    // Font & UI Text
    sf::Font                   m_font;
    std::optional<sf::Text>    m_trackText;
    bool                       m_hasFont  = false;
    float                      m_textXPos = 0.0f;
    std::string                m_localTrackName;  // Current file in the Local playlist

    // Audio Player State
    std::vector<std::filesystem::path> m_playlist;
    std::vector<size_t>        m_history;
    size_t                     m_currentTrackIndex = 0;
    std::mt19937               m_rng{std::random_device{}()};

    // Written by the audio thread's effect processor, read each frame for beat detection.
    // Declared before m_music so it outlives the audio stream during destruction.
    std::atomic<float>         m_audioRms{0.0f};
    float                      m_audioEnergy    = 0.0f;
    float                      m_beatCooldown   = 0.0f;

    // System Audio (any app) & Music Source Routing
    SystemAudioMonitor         m_systemAudio;
    float                      m_loudEnergy = 0.0f;   // Music loudness over the last couple of seconds
    int                        m_stretchDay = 0, m_zoomDay = 0;   // Days (yyyymmdd) of the last morning stretch and zoomies plan
    int                        m_zoomAt     = 0;                  // Minute of the day the evening zoomies come
    bool                       m_zoomDone   = false;
    float                      m_typeRate   = 0.0f;    // Key presses a second, smoothed
    float                      m_typeFlick  = 0.0f;    // Until its ear may flick at the typing again
    float                      m_typingFor  = 0.0f;    // Seconds of typing since the last real break
    float                      m_sinceKey   = 1e6f;    // Seconds since the last key press
    bool                       m_systemAudioActive = false; // Sustained sound from any app
    float                      m_systemSoundTime   = 0.0f;
    float                      m_systemSilenceTime = 0.0f;
    float                      m_nowPlayingTimer   = 0.0f;
    std::string                m_nowPlayingTitle;           // From Spotify / YouTube window titles
    bool                       m_napping    = false;   // Sent off for a nap by its hotkey (until woken)
    std::string                m_lastSong;                  // Last song the cat noticed (a new one makes it perk up)
    bool                       m_sourcePlaying     = false; // Active source is playing (marquee + pause icon)
    bool                       m_musicActive       = false; // Any music audible (drives visual effects)

    // Weather State (main thread only)
    bool                       m_isRaining = false;
    bool                       m_isDaytime = true;          // Sun up where the weather is from
    float                      m_currentTemp = 82.0f;
    std::string                m_weatherCondition = "Sunny";
    bool                       m_weatherKnown = false;      // A real reading (or a debug key) has set the weather; until then no weather moods
    enum class WeatherOverride { None, Rain, Snow };
    WeatherOverride            m_weatherOverride = WeatherOverride::None;   // Chosen with the weather hotkey (not saved)
    WeatherReport              m_liveWeather;               // Latest real reading, shown again when the override ends
    bool                       m_liveWeatherKnown = false;  // m_liveWeather holds a real reading

    // Weather Worker Thread Handoff
    std::thread                    m_weatherThread;
    std::mutex                     m_weatherMutex;
    std::condition_variable        m_weatherCv;
    std::optional<WeatherReport>   m_pendingWeather;   // Guarded by m_weatherMutex
    bool                           m_stopWeatherThread = false; // Guarded by m_weatherMutex

    // Tray icon + global hotkeys (own thread; queues commands for the main loop)
    TrayController                 m_tray;

    sf::Music                  m_music;
    sf::SoundBuffer            m_purrBuffer;
    std::optional<sf::Sound>   m_purr;           // Built after the buffer (a Sound needs one)
    float                      m_purrTime  = 0.0f;   // Seconds left to purr
    float                      m_purrLevel = 0.0f;   // Fade, 0..1
    float                      m_purrQuiet = 0.0f;   // Seconds the loopback ignores our own sounds (purr, meows)
    std::vector<sf::SoundBuffer>      m_meowBuffers;     // assets/sounds/meow*
    std::vector<std::vector<float>>   m_meowLoudness;    // Each meow's loudness, 100 steps a second, 0..1
    std::vector<float>                m_meowEnd;         // Seconds into each meow where it falls silent
    std::optional<sf::Sound>          m_meow;
    int                               m_meowIndex = -1;  // Meow playing (or last played)
    float                             m_meowGain  = 1.0f; // This meow's loudness, 0.55..1 of meow_volume
    bool                       m_hasAudio    = false;
    bool                       m_wasPlaying  = false;
    bool                       m_isPlaying   = false; // Cached music status, refreshed once per frame
    float                      m_hoverTimer  = 0.0f;

    // Active Particle Collections
    std::vector<FlowerParticle> m_flowers;
    std::vector<StarBit>        m_starBits;      // Glints from notes the cat batted
    std::vector<SleepZ>         m_sleepZs;       // "z"s floating up while it sleeps
    std::vector<SnowFlake>      m_snow;
    float                       m_snowSpawn   = 0.0f;
    float                       m_weatherTime = 0.0f;     // Running clock for the snow's sway
    int                         m_shakeAt     = 5;        // Flakes on its head before it shakes them off
    float                       m_thunderTimer = 6.0f;    // Until the next thunderclap (in a thunderstorm)
    float                       m_boltTime    = -1.0f;    // Seconds into a lightning bolt's flash, <0 = none
    sf::Vector2f                m_boltPos;                // Its top, window units
    unsigned                    m_boltSeed    = 0;        // Shape of its zigzag
    float                       m_sleepZTimer = 1.0f;     // Until the next one
    bool                        m_sleepZBig   = false;    // Small and big in turn
    // Food bowl
    struct Treat {
        sf::Vector2f pos, vel;
        float angle = 0.0f, spin = 0.0f, age = 0.0f;
        float restY = 0.0f;                                // Where it comes to rest in the bowl
        bool  settled = false;
    };
    std::vector<Treat>          m_treats;
    Mesh                        m_mesh;                   // Reused each frame for the yarn, bowl and treats (one draw call each)
    std::optional<sf::Text>     m_bowlText;               // The name on the bowl, built once per name
    std::string                 m_bowlTextName;
    float                       m_bowlBump   = 0.0f;      // 1 on a click, fading: the bowl jiggles
    float                       m_eatTry     = 0.0f;      // Until the cat next goes for a treat

    // Yarn ball
    bool                        m_yarnPlaced  = false;    // Put down beside the cat yet
    sf::Vector2f                m_yarnPos;                // Centre, window units
    sf::Vector2f                m_yarnVel;
    float                       m_yarnAngle   = 0.0f;     // How far it has rolled round, radians
    float                       m_yarnSpin    = 0.0f;     // Radians/s
    bool                        m_yarnHeld    = false;    // Picked up with the mouse
    sf::Vector2f                m_yarnGrabOffset;
    std::vector<sf::Vector2f>   m_strand, m_strandPrev;   // The loose end of the yarn, from the ball out
    float                       m_yarnAwake   = 0.0f;     // Seconds more to keep animating (it, or its strand, still moving)
    float                       m_yarnSwatCooldown = 1.0f;
    float                       m_yarnPlayTimer = 30.0f;  // Until it bats the ball about on its own
    float                       m_yarnHitCooldown = 0.0f; // One knock per swipe
    sf::Vector2f                m_prevCarryVel;
    // Stepped aside for something full screen (the settings still say shown)
    bool                        m_fsHideCat   = false;
    bool                        m_fsHideClock = false;
    float                       m_fsTimer     = 0.0f;     // Until the next check
    // Double-clicking the clock's chalkboard switches the Pomodoro mode (a single press only drags it)
    bool                        m_clockClickArmed = false;   // One click on it so far
    unsigned long               m_clockClickTime  = 0;       // When (GetTickCount)
    sf::Vector2i                m_clockClickPoint;           // Where, screen pixels
    std::vector<Sparkle>     m_sparkles;
    std::vector<RainDrop>       m_raindrops;
    std::vector<RainSplash>     m_splashes;
    std::vector<RainRipple>     m_ripples;
    unsigned                    m_nextNoteId  = 0;
    unsigned                    m_watchNoteId = 0;        // Note the cat is watching, 0 = none
    float                       m_watchTimer  = 0.0f;     // Until it watches another note
    unsigned                    m_batNoteId   = 0;        // Note the cat is swiping at, 0 = none
    float                       m_batCooldown = 2.0f;     // Until it may think about swiping again
    float                       m_batWatch    = 0.0f;     // Seconds more it keeps its eyes on that note
    float                       m_rainSpawn     = 0.0f;   // Drops owed to the spawner (fractional)
    float                       m_rainHeaviness = 0.8f;   // Drifts, so showers come heavier and lighter
    float                       m_rainHeavyTarget = 0.8f;
    float                       m_rainHeavyTimer  = 0.0f;
    float                       m_leafDripTimer   = 1.0f; // Until a drop next runs off the leaf tip

    // Reusable Draw Resources (avoid per-particle shape allocations)
    sf::CircleShape            m_circleBrush;
    sf::ConvexShape            m_starShape;
    sf::VertexArray            m_rainVertices{sf::PrimitiveType::Triangles};

    // UI Shapes (Media Control Buttons)
    sf::ConvexShape            m_controlBar;   // Pill behind the three buttons
    sf::CircleShape            m_playBg;
    sf::ConvexShape            m_playIcon;
    sf::RectangleShape         m_pauseBar1;
    sf::RectangleShape         m_pauseBar2;

    sf::CircleShape            m_prevBg;
    sf::ConvexShape            m_prevTriangle;
    sf::RectangleShape         m_prevBar;

    sf::CircleShape            m_nextBg;
    sf::ConvexShape            m_nextTriangle;
    sf::RectangleShape         m_nextBar;

    bool                       m_isHovered = false;

    // Redraw Tracking (skip GPU work for frames where nothing visible changed)
    bool                       m_mainDirty        = true;  // One-off change needs a redraw
    bool                       m_clockDirty       = true;  // Clock sign text changed
    bool                       m_prevHovered      = false;
    bool                       m_prevSourcePlaying = false;
};
