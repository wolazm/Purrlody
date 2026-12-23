#pragma once
#include <SFML/Graphics/Image.hpp>
#include <SFML/Graphics/Rect.hpp>
#include <SFML/Graphics/Color.hpp>
#include <atomic>
#include <filesystem>
#include <future>
#include <mutex>
#include <thread>
#include <string>

// ============================================================================
// System Tray Icon & Global Hotkeys
// ============================================================================
// Runs a hidden window on its own thread that owns the tray icon, its menu, and
// the Ctrl+Alt hotkeys. User actions are queued as Command bits for the main
// loop to apply, so the SFML windows are only ever touched from the main thread.
class TrayController {
public:
    enum Command : unsigned int {
        CmdPlayPause      = 1u << 0,
        CmdNext           = 1u << 1,
        CmdPrevious       = 1u << 2,
        CmdToggleSource   = 1u << 3,
        CmdSourceSystem   = 1u << 4,
        CmdSourceLocal    = 1u << 5,
        CmdToggleCat      = 1u << 6,
        CmdToggleClock    = 1u << 7,
        CmdResetPositions = 1u << 8,
        CmdQuit           = 1u << 9,
        CmdToggleOnTop    = 1u << 10,
        CmdTogglePurr     = 1u << 11,
        CmdToggleMeow     = 1u << 12,
        CmdToggleNotes    = 1u << 13,
        CmdToggleYarn     = 1u << 14,
        CmdSizeSmall      = 1u << 15,
        CmdSizeMedium     = 1u << 16,
        CmdSizeLarge      = 1u << 17,
        CmdGiveTreat      = 1u << 18,
        CmdNap            = 1u << 19,   // Nap hotkey / menu: off to sleep, or wake up
        CmdToggleBowl     = 1u << 20,
        CmdCycleWeather   = 1u << 21    // Weather hotkey / menu: real weather -> rain -> snow -> real
    };

    // Ctrl+Alt+<key> virtual-key codes; 0 disables that hotkey
    struct Hotkeys {
        unsigned int playPause    = 0;
        unsigned int next         = 0;
        unsigned int previous     = 0;
        unsigned int toggleSource = 0;
        unsigned int nap          = 0;
        unsigned int weather      = 0;
        bool operator==(const Hotkeys& o) const {
            return playPause == o.playPause && next == o.next &&
                   previous == o.previous && toggleSource == o.toggleSource && nap == o.nap &&
                   weather == o.weather;
        }
        bool operator!=(const Hotkeys& o) const { return !(*this == o); }
    };

    TrayController() = default;
    ~TrayController();
    TrayController(const TrayController&) = delete;
    TrayController& operator=(const TrayController&) = delete;

    // icon: frame of a chroma-keyed sprite sheet to shrink into the tray icon
    bool start(const sf::Image& iconSheet, sf::IntRect iconFrame, sf::Color chromaKey,
               const Hotkeys& hotkeys, std::filesystem::path settingsPath);
    void stop();

    void setHotkeys(const Hotkeys& hotkeys);
    void setMenuState(bool localSource, bool catVisible, bool clockVisible, bool onTop, bool purrOn, bool meowOn, bool notesOn, bool yarnOn, bool bowlOn, int size);
    void setNapping(bool napping) { m_napping = napping; }   // Shows "Wake up" instead of "Nap" in the menu
    unsigned int takeCommands() { return m_commands.exchange(0); }
    // Key presses since the last call (a count only, from a keyboard hook: never which keys)
    static unsigned int takeKeyPresses();
    // A notification from the tray icon
    void notify(const std::wstring& title, const std::wstring& text);

    // "Start with Windows" (HKCU Run key)
    static bool isStartWithWindowsEnabled();
    static bool setStartWithWindows(bool enabled);
    static void refreshStartWithWindowsPath(); // Keeps the entry valid if the exe moved

    // Asks an already-running copy to show its settings window (second launch)
    static bool openSettingsInRunningInstance();

    // Internal: the tray window's message handler (tray thread only). Win32 types
    // are spelled out as plain integers so this header stays free of <windows.h>.
    long long handleMessage(void* hwnd, unsigned int msg, unsigned long long wParam, long long lParam);

private:
    void run(std::promise<bool> ready);
    void addIcon();
    void showMenu();
    void registerHotkeys();
    void unregisterHotkeys();
    void onMenuCommand(unsigned int id);

    std::thread              m_thread;
    std::atomic<void*>       m_hwnd{nullptr};
    void*                    m_icon = nullptr;    // HICON
    unsigned int             m_taskbarCreatedMsg = 0;
    std::filesystem::path    m_settingsPath;

    std::mutex               m_hotkeyMutex;
    Hotkeys                  m_hotkeys;           // Guarded by m_hotkeyMutex

    std::atomic<bool>        m_localSource{false};
    std::atomic<bool>        m_catVisible{true};
    std::atomic<bool>        m_clockVisible{true};
    std::atomic<bool>        m_onTop{true};
    std::atomic<bool>        m_purrOn{true};
    std::atomic<bool>        m_meowOn{true};
    std::atomic<bool>        m_notesOn{true};
    std::atomic<bool>        m_yarnOn{true};
    std::atomic<bool>        m_bowlOn{true};
    std::atomic<bool>        m_napping{false};
    std::atomic<int>         m_size{1};
    std::atomic<unsigned int> m_commands{0};
};
