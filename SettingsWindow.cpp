#include "SettingsWindow.hpp"
#include "Settings.hpp"
#include "Tray.hpp"
#include "Utils.hpp"
#include <windows.h>
#include <algorithm>
#include <shellapi.h>
#include <shobjidl.h>
#include <cwctype>
#include <string>
#include <utility>
#include <vector>

namespace fs = std::filesystem;

namespace {
    constexpr wchar_t WINDOW_CLASS[] = L"PurrlodySettings";
    constexpr wchar_t WINDOW_TITLE[] = L"Purrlody Settings";

    enum ControlId : int {
        IDC_CITY = 100, IDC_DISPLAY_CITY, IDC_API_KEY, IDC_UNITS, IDC_UPDATE_MINUTES,
        IDC_SOURCE, IDC_FOLDER, IDC_BROWSE, IDC_THRESHOLD,
        IDC_HOTKEY_PLAY, IDC_HOTKEY_NEXT, IDC_HOTKEY_PREVIOUS, IDC_HOTKEY_SOURCE, IDC_HOTKEY_NAP, IDC_TYPING_BREAK,
        IDC_FOCUS, IDC_BREAK,
        IDC_SHOW_CAT, IDC_SHOW_CLOCK, IDC_START_WITH_WINDOWS, IDC_ALWAYS_ON_TOP, IDC_PURR_SOUND, IDC_MEOW_SOUND, IDC_MUSIC_NOTES, IDC_YARN_BALL, IDC_FOOD_BOWL, IDC_HIDE_FULLSCREEN, IDC_CAT_SIZE, IDC_COAT, IDC_COLLAR, IDC_CAT_NAME, IDC_SEASONAL,
        IDC_SLEEP_AFTER,
        IDC_EDIT_AS_TEXT,
        IDC_HOTKEY_WEATHER,
        IDC_HINT = 900 // Gray helper text
    };

    // Layout in pixels (the process is DPI-unaware, so Windows scales the whole window)
    constexpr int CLIENT_WIDTH = 480;
    constexpr int MARGIN       = 12;
    constexpr int LABEL_X      = 24;
    constexpr int LABEL_WIDTH  = 118;
    constexpr int FIELD_X      = 146;
    constexpr int COLUMN2_X    = 252; // Second label column (hotkeys, pomodoro)
    constexpr int COLUMN2_FIELD_X = 362;
    constexpr int ROW_STEP     = 30;
    constexpr int EDIT_HEIGHT  = 23;
    constexpr int GROUP_TOP    = 24; // Space for a group box caption

    struct WindowState {
        HWND           hwnd = nullptr;
        HFONT          font = nullptr;
        fs::path       settingsPath;
        HANDLE         visualStyles = INVALID_HANDLE_VALUE;
        bool           visualStylesTried = false;
        UINT           dpi = 96;     // Of the monitor the window is on; layout is scaled by dpi/96
    };
    WindowState g;

    // -------------------------------------------------------------------------
    // Text helpers
    // -------------------------------------------------------------------------
    std::wstring widen(const std::string& utf8) {
        if (utf8.empty()) return L"";
        const int size = MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
        std::wstring wide(size, L'\0');
        MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), wide.data(), size);
        return wide;
    }

    std::string narrow(const std::wstring& wide) {
        if (wide.empty()) return "";
        const int size = WideCharToMultiByte(CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()), nullptr, 0, nullptr, nullptr);
        std::string utf8(size, '\0');
        WideCharToMultiByte(CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()), utf8.data(), size, nullptr, nullptr);
        return utf8;
    }

    std::wstring trim(const std::wstring& text) {
        const auto first = text.find_first_not_of(L" \t\r\n");
        if (first == std::wstring::npos) return L"";
        const auto last = text.find_last_not_of(L" \t\r\n");
        return text.substr(first, last - first + 1);
    }

    HWND item(int id) { return GetDlgItem(g.hwnd, id); }

    int scaled(int value) { return MulDiv(value, static_cast<int>(g.dpi), 96); }

    std::wstring getText(int id) {
        HWND control = item(id);
        const int length = GetWindowTextLengthW(control);
        std::wstring text(length + 1, L'\0');
        GetWindowTextW(control, text.data(), length + 1);
        text.resize(length);
        return trim(text);
    }

    void setText(int id, const std::wstring& text) { SetWindowTextW(item(id), text.c_str()); }

    std::wstring formatFloat(float value) {
        wchar_t buffer[32];
        swprintf(buffer, 32, L"%g", static_cast<double>(value));
        return buffer;
    }

    // -------------------------------------------------------------------------
    // Visual styles: the exe has no manifest, so borrow the common controls v6
    // manifest that shell32.dll carries. Without it, controls look like Windows 95.
    // -------------------------------------------------------------------------
    HANDLE visualStylesContext() {
        if (!g.visualStylesTried) {
            g.visualStylesTried = true;
            wchar_t systemDir[MAX_PATH];
            const UINT length = GetSystemDirectoryW(systemDir, MAX_PATH);
            if (length > 0 && length < MAX_PATH) {
                const std::wstring shell32 = std::wstring(systemDir) + L"\\shell32.dll";
                ACTCTXW context{};
                context.cbSize              = sizeof(context);
                context.dwFlags             = ACTCTX_FLAG_RESOURCE_NAME_VALID | ACTCTX_FLAG_ASSEMBLY_DIRECTORY_VALID;
                context.lpSource            = shell32.c_str();
                context.lpResourceName      = MAKEINTRESOURCEW(124);
                context.lpAssemblyDirectory = systemDir;
                g.visualStyles = CreateActCtxW(&context);
            }
        }
        return g.visualStyles;
    }

    // -------------------------------------------------------------------------
    // High DPI: font, frame size, and rebuilding the form for a new scale
    // -------------------------------------------------------------------------
    constexpr DWORD WINDOW_STYLE    = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN;
    constexpr DWORD WINDOW_EX_STYLE = WS_EX_CONTROLPARENT;
    constexpr UINT  MSG_DPI_CHANGED = 0x02E0; // WM_DPICHANGED

    // System dialog font (Segoe UI 9pt on modern Windows) at the window's DPI.
    // SystemParametersInfo reports it at the system DPI, so rescale from there.
    HFONT createScaledFont(UINT dpi) {
        NONCLIENTMETRICSW metrics{};
        metrics.cbSize = sizeof(metrics);
        SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(metrics), &metrics, 0);

        HDC screen = GetDC(nullptr);
        const int systemDpi = GetDeviceCaps(screen, LOGPIXELSY);
        ReleaseDC(nullptr, screen);

        metrics.lfMessageFont.lfHeight = MulDiv(metrics.lfMessageFont.lfHeight, static_cast<int>(dpi),
                                                systemDpi > 0 ? systemDpi : 96);
        return CreateFontIndirectW(&metrics.lfMessageFont);
    }

    // Outer window size for a client area of logical height clientHeight
    SIZE frameSize(int clientHeight) {
        RECT frame{0, 0, scaled(CLIENT_WIDTH), scaled(clientHeight)};

        // Windows 10 1607+: title bar metrics for this DPI, not the system DPI
        using AdjustForDpiFn = BOOL(WINAPI*)(LPRECT, DWORD, BOOL, DWORD, UINT);
        static const auto adjustForDpi = reinterpret_cast<AdjustForDpiFn>(reinterpret_cast<void*>(
            GetProcAddress(GetModuleHandleW(L"user32.dll"), "AdjustWindowRectExForDpi")));
        if (!adjustForDpi || !adjustForDpi(&frame, WINDOW_STYLE, FALSE, WINDOW_EX_STYLE, g.dpi)) {
            AdjustWindowRectEx(&frame, WINDOW_STYLE, FALSE, WINDOW_EX_STYLE);
        }
        return {frame.right - frame.left, frame.bottom - frame.top};
    }

    int buildControls(); // Below

    // Builds the form with the modern control look; returns the logical client height
    int buildStyledControls() {
        ULONG_PTR cookie = 0;
        HANDLE styles = visualStylesContext();
        const bool styled = styles != INVALID_HANDLE_VALUE && ActivateActCtx(styles, &cookie);
        const int height = buildControls();
        if (styled) DeactivateActCtx(0, cookie);
        return height;
    }

    // Field values survive a rebuild for a new DPI
    struct FormSnapshot {
        std::vector<std::pair<int, std::wstring>> texts;
        std::vector<std::pair<int, LRESULT>>      combos;
        std::vector<std::pair<int, UINT>>         checks;
    };

    constexpr int TEXT_FIELDS[] = {IDC_CITY, IDC_DISPLAY_CITY, IDC_UPDATE_MINUTES, IDC_FOLDER,
                                   IDC_THRESHOLD, IDC_HOTKEY_PLAY, IDC_HOTKEY_NEXT, IDC_HOTKEY_PREVIOUS,
                                   IDC_HOTKEY_SOURCE, IDC_HOTKEY_NAP, IDC_HOTKEY_WEATHER, IDC_FOCUS, IDC_BREAK, IDC_TYPING_BREAK, IDC_SLEEP_AFTER, IDC_CAT_NAME};
    constexpr int COMBO_FIELDS[] = {IDC_UNITS, IDC_SOURCE, IDC_CAT_SIZE, IDC_COAT, IDC_COLLAR};
    constexpr int CHECK_FIELDS[] = {IDC_SHOW_CAT, IDC_SHOW_CLOCK, IDC_START_WITH_WINDOWS, IDC_ALWAYS_ON_TOP, IDC_PURR_SOUND, IDC_MEOW_SOUND, IDC_MUSIC_NOTES, IDC_YARN_BALL, IDC_FOOD_BOWL, IDC_HIDE_FULLSCREEN, IDC_SEASONAL};

    FormSnapshot takeSnapshot() {
        FormSnapshot snapshot;
        for (int id : TEXT_FIELDS)  snapshot.texts.emplace_back(id, getText(id));
        for (int id : COMBO_FIELDS) snapshot.combos.emplace_back(id, SendMessageW(item(id), CB_GETCURSEL, 0, 0));
        for (int id : CHECK_FIELDS) snapshot.checks.emplace_back(id, IsDlgButtonChecked(g.hwnd, id));
        return snapshot;
    }

    void restoreSnapshot(const FormSnapshot& snapshot) {
        for (const auto& [id, text] : snapshot.texts)    setText(id, text);
        for (const auto& [id, index] : snapshot.combos)  SendMessageW(item(id), CB_SETCURSEL, static_cast<WPARAM>(index), 0);
        for (const auto& [id, state] : snapshot.checks)  CheckDlgButton(g.hwnd, id, state);
    }

    // Moved to a monitor with different scaling: rebuild every control at the new size
    void rebuildForDpi(UINT dpi, const RECT& suggested) {
        const FormSnapshot snapshot = takeSnapshot();

        while (HWND child = GetWindow(g.hwnd, GW_CHILD)) DestroyWindow(child);
        if (g.font) DeleteObject(g.font);
        g.dpi  = dpi;
        g.font = createScaledFont(dpi);

        const int clientHeight = buildStyledControls();
        restoreSnapshot(snapshot);

        const SIZE size = frameSize(clientHeight);
        SetWindowPos(g.hwnd, nullptr, suggested.left, suggested.top, size.cx, size.cy,
                     SWP_NOZORDER | SWP_NOACTIVATE);
        SetFocus(item(IDC_CITY));
    }

    // -------------------------------------------------------------------------
    // Control creation
    // -------------------------------------------------------------------------
    HWND add(const wchar_t* cls, const wchar_t* text, DWORD style, int x, int y, int w, int h,
             int id = 0, DWORD exStyle = 0) {
        // Layout constants are at 100% scaling; convert to this monitor's pixels
        HWND control = CreateWindowExW(exStyle, cls, text, WS_CHILD | WS_VISIBLE | style,
                                       scaled(x), scaled(y), scaled(w), scaled(h),
                                       g.hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
                                       GetModuleHandleW(nullptr), nullptr);
        SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(g.font), FALSE);
        return control;
    }

    void addGroup(const wchar_t* caption, int y, int height) {
        add(L"BUTTON", caption, BS_GROUPBOX, MARGIN, y, CLIENT_WIDTH - 2 * MARGIN, height);
    }

    void addLabel(const wchar_t* text, int x, int y, int width = LABEL_WIDTH) {
        add(L"STATIC", text, SS_LEFT, x, y + 4, width, 18);
    }

    void addHint(const wchar_t* text, int x, int y, int width) {
        add(L"STATIC", text, SS_LEFT, x, y + 4, width, 18, IDC_HINT);
    }

    HWND addEdit(int id, int x, int y, int width, DWORD extraStyle = 0) {
        return add(L"EDIT", L"", WS_TABSTOP | ES_AUTOHSCROLL | extraStyle, x, y, width, EDIT_HEIGHT,
                   id, WS_EX_CLIENTEDGE);
    }

    HWND addCombo(int id, int x, int y, int width, std::initializer_list<const wchar_t*> options) {
        HWND combo = add(L"COMBOBOX", L"", WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST, x, y, width, 200, id);
        for (const wchar_t* option : options) {
            SendMessageW(combo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(option));
        }
        return combo;
    }

    HWND addHotkeyEdit(int id, int x, int y) {
        HWND edit = addEdit(id, x, y, 34, ES_UPPERCASE | ES_CENTER);
        SendMessageW(edit, EM_LIMITTEXT, 1, 0);
        return edit;
    }

    void addCheckbox(int id, const wchar_t* text, int x, int y, int width) {
        add(L"BUTTON", text, WS_TABSTOP | BS_AUTOCHECKBOX, x, y, width, 22, id);
    }

    // Builds every control and returns the client height needed
    int buildControls() {
        int y = 8;

        // Weather ----------------------------------------------------------
        addGroup(L"Weather", y, GROUP_TOP + 4 * ROW_STEP + 6);
        int row = y + GROUP_TOP;
        addLabel(L"City:", LABEL_X, row);
        addEdit(IDC_CITY, FIELD_X, row, 200);
        addHint(L"e.g. London,GB", FIELD_X + 208, row, 110);   // (Weather: Open-Meteo, no key needed)
        row += ROW_STEP;
        addLabel(L"Name on marquee:", LABEL_X, row);
        addEdit(IDC_DISPLAY_CITY, FIELD_X, row, 200);
        addHint(L"empty = city", FIELD_X + 208, row, 110);
        row += ROW_STEP;
        addLabel(L"Units:", LABEL_X, row);
        addCombo(IDC_UNITS, FIELD_X, row, 150, {L"Fahrenheit (°F)", L"Celsius (°C)"});
        row += ROW_STEP;
        addLabel(L"Update every:", LABEL_X, row);
        addEdit(IDC_UPDATE_MINUTES, FIELD_X, row, 50, ES_NUMBER);
        addHint(L"minutes", FIELD_X + 58, row, 80);
        y += GROUP_TOP + 4 * ROW_STEP + 6 + 8;

        // Music ------------------------------------------------------------
        addGroup(L"Music", y, GROUP_TOP + 3 * ROW_STEP + 6);
        row = y + GROUP_TOP;
        addLabel(L"Controls:", LABEL_X, row);
        addCombo(IDC_SOURCE, FIELD_X, row, 310,
                 {L"Any app that's playing (Spotify, YouTube...)", L"Built-in player (music folder)"});
        row += ROW_STEP;
        addLabel(L"Music folder:", LABEL_X, row);
        addEdit(IDC_FOLDER, FIELD_X, row, 228);
        add(L"BUTTON", L"Browse...", WS_TABSTOP | BS_PUSHBUTTON, FIELD_X + 234, row - 1, 76, 25, IDC_BROWSE);
        row += ROW_STEP;
        addLabel(L"Sound threshold:", LABEL_X, row);
        addEdit(IDC_THRESHOLD, FIELD_X, row, 60);
        addHint(L"lower = reacts to quieter music", FIELD_X + 68, row, 220);
        y += GROUP_TOP + 3 * ROW_STEP + 6 + 8;

        // Hotkeys ----------------------------------------------------------
        addGroup(L"Global hotkeys (Ctrl+Alt + key)", y, GROUP_TOP + 4 * ROW_STEP + 26);
        row = y + GROUP_TOP;
        addLabel(L"Play / Pause:", LABEL_X, row);
        addHotkeyEdit(IDC_HOTKEY_PLAY, FIELD_X, row);
        addLabel(L"Next track:", COLUMN2_X, row, 100);
        addHotkeyEdit(IDC_HOTKEY_NEXT, COLUMN2_FIELD_X, row);
        row += ROW_STEP;
        addLabel(L"Previous track:", LABEL_X, row);
        addHotkeyEdit(IDC_HOTKEY_PREVIOUS, FIELD_X, row);
        addLabel(L"Switch source:", COLUMN2_X, row, 100);
        addHotkeyEdit(IDC_HOTKEY_SOURCE, COLUMN2_FIELD_X, row);
        row += ROW_STEP;
        addLabel(L"Nap:", LABEL_X, row);
        addHotkeyEdit(IDC_HOTKEY_NAP, FIELD_X, row);
        addHint(L"a nap now; press again (or pet it) to wake it", FIELD_X + 48, row, 280);
        row += ROW_STEP;
        addLabel(L"Weather:", LABEL_X, row);
        addHotkeyEdit(IDC_HOTKEY_WEATHER, FIELD_X, row);
        addHint(L"the real weather, then rain, then snow", FIELD_X + 48, row, 280);
        row += ROW_STEP;
        addHint(L"One letter or digit each. Leave empty to turn a hotkey off.", LABEL_X, row - 4, 420);
        y += GROUP_TOP + 4 * ROW_STEP + 26 + 8;

        // Pomodoro ---------------------------------------------------------
        addGroup(L"Pomodoro timer and breaks", y, GROUP_TOP + 2 * ROW_STEP + 6);
        row = y + GROUP_TOP;
        addLabel(L"Focus length:", LABEL_X, row);
        addEdit(IDC_FOCUS, FIELD_X, row, 50, ES_NUMBER);
        addHint(L"min", FIELD_X + 56, row, 40);
        addLabel(L"Break length:", COLUMN2_X, row, 100);
        addEdit(IDC_BREAK, COLUMN2_FIELD_X, row, 50, ES_NUMBER);
        addHint(L"min", COLUMN2_FIELD_X + 56, row, 40);
        row += ROW_STEP;
        addLabel(L"Typing break after:", LABEL_X, row);
        addEdit(IDC_TYPING_BREAK, FIELD_X, row, 50, ES_NUMBER);
        addHint(L"min of typing, then it asks for a break (0 = off)", FIELD_X + 56, row, 270);
        y += GROUP_TOP + 2 * ROW_STEP + 6 + 8;

        // General ----------------------------------------------------------
        addGroup(L"General", y, GROUP_TOP + 6 * 28 + 6);
        row = y + GROUP_TOP;
        addCheckbox(IDC_SHOW_CAT, L"Show cat", LABEL_X, row, 130);
        addCheckbox(IDC_SHOW_CLOCK, L"Show clock", LABEL_X + 140, row, 150);
        addCheckbox(IDC_START_WITH_WINDOWS, L"Start with Windows", LABEL_X + 300, row, 140);
        row += 28;
        addCheckbox(IDC_ALWAYS_ON_TOP, L"Always on top", LABEL_X, row, 130);
        addCheckbox(IDC_PURR_SOUND, L"Purr sound", LABEL_X + 140, row, 150);
        addCheckbox(IDC_MEOW_SOUND, L"Meow sound", LABEL_X + 300, row, 140);
        row += 28;
        addCheckbox(IDC_MUSIC_NOTES, L"Music notes", LABEL_X, row, 130);
        addLabel(L"Nap after:", LABEL_X + 140, row, 70);
        addEdit(IDC_SLEEP_AFTER, LABEL_X + 212, row, 40, ES_NUMBER);
        addHint(L"min idle (0 = never)", LABEL_X + 258, row, 140);
        row += 28;
        addCheckbox(IDC_YARN_BALL, L"Yarn ball", LABEL_X, row, 70);
        addCheckbox(IDC_FOOD_BOWL, L"Bowl", LABEL_X + 74, row, 62);
        addCheckbox(IDC_HIDE_FULLSCREEN, L"Hide in full screen", LABEL_X + 140, row, 150);
        addLabel(L"Size:", LABEL_X + 300, row, 34);
        addCombo(IDC_CAT_SIZE, LABEL_X + 336, row - 2, 96, {L"Small", L"Medium", L"Large"});
        row += 28;
        addLabel(L"Coat:", LABEL_X, row, 40);
        addCombo(IDC_COAT, LABEL_X + 44, row - 2, 110, {L"Tabby", L"Black", L"Calico", L"Tuxedo", L"Torbie"});
        addLabel(L"Collar:", LABEL_X + 170, row, 46);
        addCombo(IDC_COLLAR, LABEL_X + 218, row - 2, 90, {L"None", L"Red", L"Blue", L"Green", L"Pink", L"Purple", L"Yellow"});
        addLabel(L"Name:", LABEL_X + 320, row, 42);
        addEdit(IDC_CAT_NAME, LABEL_X + 364, row, 76);
        row += 28;
        addCheckbox(IDC_SEASONAL, L"Seasonal outfits", LABEL_X, row, 130);
        addHint(L"Santa hat, witch hat, flower crown, scarf", LABEL_X + 140, row + 1, 290);
        y += GROUP_TOP + 6 * 28 + 6 + 12;

        // Buttons ----------------------------------------------------------
        add(L"BUTTON", L"Edit as text...", WS_TABSTOP | BS_PUSHBUTTON, MARGIN, y, 110, 28, IDC_EDIT_AS_TEXT);
        add(L"BUTTON", L"Save", WS_TABSTOP | BS_DEFPUSHBUTTON, CLIENT_WIDTH - MARGIN - 2 * 84 - 8, y, 84, 28, IDOK);
        add(L"BUTTON", L"Cancel", WS_TABSTOP | BS_PUSHBUTTON, CLIENT_WIDTH - MARGIN - 84, y, 84, 28, IDCANCEL);
        return y + 28 + MARGIN;
    }

    void fillControls(const Settings& s) {
        setText(IDC_CITY, widen(s.city));
        setText(IDC_CAT_NAME, widen(s.name));
        setText(IDC_DISPLAY_CITY, widen(s.displayCity));
        SendMessageW(item(IDC_UNITS), CB_SETCURSEL, s.metric ? 1 : 0, 0);
        setText(IDC_UPDATE_MINUTES, std::to_wstring(s.weatherUpdateMinutes));

        SendMessageW(item(IDC_SOURCE), CB_SETCURSEL, s.musicSource == MusicSource::Local ? 1 : 0, 0);
        setText(IDC_FOLDER, widen(s.musicFolder));
        setText(IDC_THRESHOLD, formatFloat(s.audioThreshold));

        auto hotkey = [](unsigned int key) { return key ? std::wstring(1, static_cast<wchar_t>(key)) : std::wstring(); };
        setText(IDC_HOTKEY_PLAY, hotkey(s.hotkeyPlayPause));
        setText(IDC_HOTKEY_NEXT, hotkey(s.hotkeyNext));
        setText(IDC_HOTKEY_PREVIOUS, hotkey(s.hotkeyPrevious));
        setText(IDC_HOTKEY_SOURCE, hotkey(s.hotkeyToggleSource));
        setText(IDC_HOTKEY_NAP, hotkey(s.hotkeyNap));
        setText(IDC_HOTKEY_WEATHER, hotkey(s.hotkeyWeather));

        setText(IDC_FOCUS, std::to_wstring(s.focusMinutes));
        setText(IDC_SLEEP_AFTER, std::to_wstring(s.sleepAfterMinutes));
        setText(IDC_BREAK, std::to_wstring(s.breakMinutes));
        setText(IDC_TYPING_BREAK, std::to_wstring(s.typingBreakMinutes));

        CheckDlgButton(g.hwnd, IDC_SHOW_CAT, s.showCat ? BST_CHECKED : BST_UNCHECKED);
        CheckDlgButton(g.hwnd, IDC_SHOW_CLOCK, s.showClock ? BST_CHECKED : BST_UNCHECKED);
        CheckDlgButton(g.hwnd, IDC_ALWAYS_ON_TOP, s.alwaysOnTop ? BST_CHECKED : BST_UNCHECKED);
        CheckDlgButton(g.hwnd, IDC_PURR_SOUND, s.purrSound ? BST_CHECKED : BST_UNCHECKED);
        CheckDlgButton(g.hwnd, IDC_MEOW_SOUND, s.meowSound ? BST_CHECKED : BST_UNCHECKED);
        CheckDlgButton(g.hwnd, IDC_MUSIC_NOTES, s.musicNotes ? BST_CHECKED : BST_UNCHECKED);
        CheckDlgButton(g.hwnd, IDC_YARN_BALL, s.yarnBall ? BST_CHECKED : BST_UNCHECKED);
        CheckDlgButton(g.hwnd, IDC_FOOD_BOWL, s.foodBowl ? BST_CHECKED : BST_UNCHECKED);
        CheckDlgButton(g.hwnd, IDC_SEASONAL, s.seasonalOutfits ? BST_CHECKED : BST_UNCHECKED);
        CheckDlgButton(g.hwnd, IDC_HIDE_FULLSCREEN, s.hideInFullscreen ? BST_CHECKED : BST_UNCHECKED);
        SendMessageW(item(IDC_CAT_SIZE), CB_SETCURSEL, std::clamp(s.size, 0, 2), 0);
        {
            static const char* COATS[] = {"tabby", "black", "calico", "tuxedo", "torbie"};
            int coat = 0;
            for (int i = 0; i < 5; ++i) if (s.coat == COATS[i]) coat = i;
            SendMessageW(item(IDC_COAT), CB_SETCURSEL, coat, 0);
        }
        {
            static const char* COLLARS[] = {"none", "red", "blue", "green", "pink", "purple", "yellow"};
            int collar = 0;
            for (int i = 0; i < 7; ++i) if (s.collar == COLLARS[i]) collar = i;
            SendMessageW(item(IDC_COLLAR), CB_SETCURSEL, collar, 0);
        }
        CheckDlgButton(g.hwnd, IDC_START_WITH_WINDOWS,
                       TrayController::isStartWithWindowsEnabled() ? BST_CHECKED : BST_UNCHECKED);
    }

    // -------------------------------------------------------------------------
    // Validation & saving
    // -------------------------------------------------------------------------
    bool fail(int id, const std::wstring& message) {
        MessageBoxW(g.hwnd, message.c_str(), WINDOW_TITLE, MB_OK | MB_ICONWARNING);
        HWND control = item(id);
        SetFocus(control);
        SendMessageW(control, EM_SETSEL, 0, -1);
        return false;
    }

    bool readInt(int id, int minValue, int maxValue, const wchar_t* what, int& out) {
        const std::wstring text = getText(id);
        try {
            std::size_t used = 0;
            const int value = std::stoi(text, &used);
            if (used == text.size() && value >= minValue && value <= maxValue) {
                out = value;
                return true;
            }
        } catch (...) {}
        return fail(id, std::wstring(what) + L" must be a whole number from " +
                        std::to_wstring(minValue) + L" to " + std::to_wstring(maxValue) + L".");
    }

    bool readHotkey(int id, unsigned int& out) {
        const std::wstring text = getText(id);
        if (text.empty()) { out = 0; return true; }
        const wchar_t c = static_cast<wchar_t>(std::towupper(text[0]));
        if ((c >= L'A' && c <= L'Z') || (c >= L'0' && c <= L'9')) {
            out = static_cast<unsigned int>(c);
            return true;
        }
        return fail(id, L"Hotkeys must be a letter (A-Z) or a digit (0-9).");
    }

    bool save() {
        // Start from the file as it is now, so values this window doesn't show
        // (window positions from dragging) are kept
        Settings s = Settings::load(g.settingsPath);

        int updateMinutes = 0, focus = 0, breakLength = 0, sleepAfter = 0;
        if (!readInt(IDC_UPDATE_MINUTES, 5, 24 * 60, L"Weather update interval", updateMinutes)) return false;

        float threshold = 0.0f;
        {
            const std::wstring text = getText(IDC_THRESHOLD);
            bool ok = false;
            try {
                std::size_t used = 0;
                threshold = std::stof(text, &used);
                ok = used == text.size() && threshold >= 0.0005f && threshold <= 0.5f;
            } catch (...) {}
            if (!ok) return fail(IDC_THRESHOLD, L"Sound threshold must be a number from 0.0005 to 0.5 (default 0.01).");
        }

        unsigned int keys[6] = {};
        const int keyIds[6] = {IDC_HOTKEY_PLAY, IDC_HOTKEY_NEXT, IDC_HOTKEY_PREVIOUS, IDC_HOTKEY_SOURCE, IDC_HOTKEY_NAP,
                               IDC_HOTKEY_WEATHER};
        for (int i = 0; i < 6; ++i) {
            if (!readHotkey(keyIds[i], keys[i])) return false;
            for (int j = 0; j < i; ++j) {
                if (keys[i] != 0 && keys[i] == keys[j]) {
                    return fail(keyIds[i], L"Each hotkey needs a different key.");
                }
            }
        }

        if (!readInt(IDC_FOCUS, 1, 240, L"Focus length", focus)) return false;
        if (!readInt(IDC_BREAK, 1, 120, L"Break length", breakLength)) return false;
        if (!readInt(IDC_SLEEP_AFTER, 0, 240, L"Nap after", sleepAfter)) return false;
        int typingBreak = 0;
        if (!readInt(IDC_TYPING_BREAK, 0, 600, L"Typing break after", typingBreak)) return false;

        const std::wstring folder = getText(IDC_FOLDER);
        if (folder.empty()) return fail(IDC_FOLDER, L"Choose a music folder.");

        s.city                 = narrow(getText(IDC_CITY));
        s.name                 = narrow(getText(IDC_CAT_NAME));
        s.displayCity          = narrow(getText(IDC_DISPLAY_CITY));
        s.metric               = SendMessageW(item(IDC_UNITS), CB_GETCURSEL, 0, 0) == 1;
        s.weatherUpdateMinutes = updateMinutes;
        s.musicSource          = SendMessageW(item(IDC_SOURCE), CB_GETCURSEL, 0, 0) == 1 ? MusicSource::Local
                                                                                       : MusicSource::System;
        s.musicFolder          = narrow(folder);
        s.audioThreshold       = threshold;
        s.hotkeyPlayPause      = keys[0];
        s.hotkeyNext           = keys[1];
        s.hotkeyPrevious       = keys[2];
        s.hotkeyToggleSource   = keys[3];
        s.hotkeyNap            = keys[4];
        s.hotkeyWeather        = keys[5];
        s.focusMinutes         = focus;
        s.breakMinutes         = breakLength;
        s.showCat              = IsDlgButtonChecked(g.hwnd, IDC_SHOW_CAT) == BST_CHECKED;
        s.showClock            = IsDlgButtonChecked(g.hwnd, IDC_SHOW_CLOCK) == BST_CHECKED;
        s.alwaysOnTop          = IsDlgButtonChecked(g.hwnd, IDC_ALWAYS_ON_TOP) == BST_CHECKED;
        s.purrSound            = IsDlgButtonChecked(g.hwnd, IDC_PURR_SOUND) == BST_CHECKED;
        s.meowSound            = IsDlgButtonChecked(g.hwnd, IDC_MEOW_SOUND) == BST_CHECKED;
        s.musicNotes           = IsDlgButtonChecked(g.hwnd, IDC_MUSIC_NOTES) == BST_CHECKED;
        s.yarnBall             = IsDlgButtonChecked(g.hwnd, IDC_YARN_BALL) == BST_CHECKED;
        s.foodBowl             = IsDlgButtonChecked(g.hwnd, IDC_FOOD_BOWL) == BST_CHECKED;
        s.seasonalOutfits      = IsDlgButtonChecked(g.hwnd, IDC_SEASONAL) == BST_CHECKED;
        s.hideInFullscreen     = IsDlgButtonChecked(g.hwnd, IDC_HIDE_FULLSCREEN) == BST_CHECKED;
        s.size                 = std::clamp(static_cast<int>(SendMessageW(item(IDC_CAT_SIZE), CB_GETCURSEL, 0, 0)), 0, 2);
        {
            static const char* COATS[] = {"tabby", "black", "calico", "tuxedo", "torbie"};
            s.coat = COATS[std::clamp(static_cast<int>(SendMessageW(item(IDC_COAT), CB_GETCURSEL, 0, 0)), 0, 4)];
        }
        {
            static const char* COLLARS[] = {"none", "red", "blue", "green", "pink", "purple", "yellow"};
            s.collar = COLLARS[std::clamp(static_cast<int>(SendMessageW(item(IDC_COLLAR), CB_GETCURSEL, 0, 0)), 0, 6)];
        }
        s.sleepAfterMinutes    = sleepAfter;
        s.typingBreakMinutes   = typingBreak;

        if (!s.save(g.settingsPath)) {
            MessageBoxW(g.hwnd, L"Couldn't save settings.ini. Check that the folder is writable.",
                        WINDOW_TITLE, MB_OK | MB_ICONERROR);
            return false;
        }

        const bool startWithWindows = IsDlgButtonChecked(g.hwnd, IDC_START_WITH_WINDOWS) == BST_CHECKED;
        if (startWithWindows != TrayController::isStartWithWindowsEnabled()) {
            TrayController::setStartWithWindows(startWithWindows);
        }
        return true;
    }

    // -------------------------------------------------------------------------
    // Folder picker (Vista-style; COM is initialized on the tray thread)
    // -------------------------------------------------------------------------
    void browseFolder() {
        static const CLSID CLSID_FileOpenDialogLocal =
            {0xDC1C5A9C, 0xE88A, 0x4DDE, {0xA5, 0xA1, 0x60, 0xF8, 0x2A, 0x20, 0xAE, 0xF7}};

        IFileOpenDialog* dialog = nullptr;
        if (FAILED(CoCreateInstance(CLSID_FileOpenDialogLocal, nullptr, CLSCTX_INPROC_SERVER,
                                    IID_PPV_ARGS(&dialog)))) {
            return;
        }

        DWORD options = 0;
        dialog->GetOptions(&options);
        dialog->SetOptions(options | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST);
        dialog->SetTitle(L"Choose your music folder");

        // Start in the current folder (relative paths are relative to the app folder)
        std::error_code ec;
        const fs::path current = fs::absolute(fs::u8path(narrow(getText(IDC_FOLDER))), ec);
        IShellItem* startFolder = nullptr;
        if (!ec && SUCCEEDED(SHCreateItemFromParsingName(current.wstring().c_str(), nullptr,
                                                         IID_PPV_ARGS(&startFolder)))) {
            dialog->SetFolder(startFolder);
            startFolder->Release();
        }

        if (SUCCEEDED(dialog->Show(g.hwnd))) {
            IShellItem* result = nullptr;
            if (SUCCEEDED(dialog->GetResult(&result))) {
                PWSTR path = nullptr;
                if (SUCCEEDED(result->GetDisplayName(SIGDN_FILESYSPATH, &path))) {
                    setText(IDC_FOLDER, path);
                    CoTaskMemFree(path);
                }
                result->Release();
            }
        }
        dialog->Release();
    }

    // -------------------------------------------------------------------------
    // Window procedure
    // -------------------------------------------------------------------------
    LRESULT CALLBACK windowProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
        switch (msg) {
            case WM_COMMAND:
                switch (LOWORD(wParam)) {
                    case IDOK:
                        if (save()) DestroyWindow(hwnd);
                        return 0;
                    case IDCANCEL:
                        DestroyWindow(hwnd);
                        return 0;
                    case IDC_BROWSE:
                        browseFolder();
                        return 0;
                    case IDC_EDIT_AS_TEXT: {
                        // Close the form so it can't overwrite the text edits later
                        const fs::path path = g.settingsPath;
                        DestroyWindow(hwnd);
                        SettingsWindow::openSettingsFile(path);
                        return 0;
                    }
                }
                break;

            case WM_CTLCOLORSTATIC: {
                // Labels, hints, checkboxes and group captions share the window background
                HDC dc = reinterpret_cast<HDC>(wParam);
                const bool hint = GetDlgCtrlID(reinterpret_cast<HWND>(lParam)) == IDC_HINT;
                SetTextColor(dc, GetSysColor(hint ? COLOR_GRAYTEXT : COLOR_WINDOWTEXT));
                SetBkColor(dc, GetSysColor(COLOR_WINDOW));
                return reinterpret_cast<LRESULT>(GetSysColorBrush(COLOR_WINDOW));
            }

            case MSG_DPI_CHANGED:
                rebuildForDpi(HIWORD(wParam), *reinterpret_cast<const RECT*>(lParam));
                return 0;

            case WM_CLOSE:
                DestroyWindow(hwnd);
                return 0;

            case WM_DESTROY:
                g.hwnd = nullptr;
                if (g.font) {
                    DeleteObject(g.font);
                    g.font = nullptr;
                }
                return 0; // Not PostQuitMessage: the tray thread keeps running
        }
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
}

namespace SettingsWindow {

void open(const fs::path& settingsPath, void* icon) {
    if (g.hwnd) {
        ShowWindow(g.hwnd, SW_RESTORE);
        SetForegroundWindow(g.hwnd);
        return;
    }
    g.settingsPath = settingsPath;

    HINSTANCE instance = GetModuleHandleW(nullptr);
    WNDCLASSEXW windowClass{};
    windowClass.cbSize        = sizeof(windowClass);
    windowClass.lpfnWndProc   = windowProc;
    windowClass.hInstance     = instance;
    windowClass.hCursor       = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512)); // IDC_ARROW
    windowClass.hbrBackground = GetSysColorBrush(COLOR_WINDOW);
    windowClass.lpszClassName = WINDOW_CLASS;
    windowClass.hIcon         = static_cast<HICON>(icon);
    RegisterClassExW(&windowClass); // Fails harmlessly if already registered

    // Lay out for the monitor under the mouse, where the window will open
    POINT cursor;
    GetCursorPos(&cursor);
    g.dpi  = getDpiForPoint({cursor.x, cursor.y});
    g.font = createScaledFont(g.dpi);

    g.hwnd = CreateWindowExW(WINDOW_EX_STYLE, WINDOW_CLASS, WINDOW_TITLE, WINDOW_STYLE,
                             CW_USEDEFAULT, CW_USEDEFAULT, scaled(CLIENT_WIDTH), scaled(400),
                             nullptr, nullptr, instance, nullptr);
    if (!g.hwnd) return;

    const int clientHeight = buildStyledControls();
    fillControls(Settings::load(settingsPath));

    // Size to the controls and center on that monitor
    const SIZE size = frameSize(clientHeight);
    const sf::IntRect work = getWorkAreaAt({cursor.x, cursor.y});
    SetWindowPos(g.hwnd, nullptr,
                 work.position.x + (work.size.x - size.cx) / 2,
                 work.position.y + (work.size.y - size.cy) / 2,
                 size.cx, size.cy, SWP_NOZORDER);

    if (icon) {
        SendMessageW(g.hwnd, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(icon));
        SendMessageW(g.hwnd, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(icon));
    }

    ShowWindow(g.hwnd, SW_SHOWNORMAL);
    SetForegroundWindow(g.hwnd);
    SetFocus(item(IDC_CITY));
}

bool preTranslateMessage(void* msg) {
    return g.hwnd && IsDialogMessageW(g.hwnd, static_cast<MSG*>(msg));
}

void close() {
    if (g.hwnd) DestroyWindow(g.hwnd);
}

void openSettingsFile(const fs::path& settingsPath) {
    const std::wstring path = settingsPath.wstring();
    const auto result = reinterpret_cast<INT_PTR>(
        ShellExecuteW(nullptr, L"open", path.c_str(), nullptr, nullptr, SW_SHOWNORMAL));
    if (result <= 32) { // No app associated with .ini
        const std::wstring args = L"\"" + path + L"\"";
        ShellExecuteW(nullptr, L"open", L"notepad.exe", args.c_str(), nullptr, SW_SHOWNORMAL);
    }
}

}
