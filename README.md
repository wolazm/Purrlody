# Purrlody

<p align="center">
  <a href="https://wolazm.itch.io/purrlody"><img src="docs/cover.png" alt="Purrlody: a cartoon orange tabby cat with big eyes and a red collar, surrounded by floating music notes" width="420"></a>
</p>

A cozy desktop cat for Windows that lives on your screen and grooves to your music. It comes with a Pomodoro clock, live weather, and media controls for whatever you're listening to. Built in C++17 with **SFML 3**, **Win32 Layered Windows**, **WinINet HTTPS networking**, and weather from **[Open-Meteo](https://open-meteo.com/)** (no API key needed).

All the artwork is drawn in code (the cat, a chubby orange tabby with big sparkly eyes, and its cat-face clock sign), so the app needs no image files.

## Download

**[Get Purrlody on itch.io](https://wolazm.itch.io/purrlody)**: free, for Windows 10 and 11 (64-bit). The zip is also attached to each [GitHub release](https://github.com/wolazm/Purrlody/releases). Unzip it anywhere and run `Purrlody.exe`. Nothing else to install.

---

## Overview & Key Features

* **Dual-Window Architecture**:
  * **Main Companion Window**: Displays the cat with smooth, code-driven animation, audio visualizer beat effects, weather interactions, and media player controls.
  * **Pomodoro Clock Window**: A cat-face chalkboard sign that shows the time, or works as a Pomodoro focus/break timer. It rides along when you drag the cat, and can also be dragged on its own.
* **Live Weather Integration**: Fetches local temperatures and weather conditions from **Open-Meteo** (free, no API key) in the background via native WinINet HTTPS requests. When it rains, a plant sprouts from the ground beside the cat and grows a big leaf over its head: it sways in the wind, dips as drops land on it, and folds up and sinks back into the ground when the rain stops. The cat minds the weather: when a strong gust picks up it flinches, then squints into the wind with its head turned away and ears pressed back; and when a heavy drip from the leaf plops down beside it, its ears go flat (once in a while: it gets used to it).
* **A Living Cat**: The cat is built from separate parts (body, head, ears, eyes, tail) that code animates at up to 60 fps. Its motion runs on springs, so everything eases, bounces and settles softly. It breathes (with the odd deep sigh), shifts its weight now and then, sways its tail, blinks (and now and then gives a slow, contented cat blink), swivels each ear on its own to listen, sniffs and twitches its whiskers, kneads with its front paws when petted, taps them to music and now and then lifts one to set it down again, now and then sticks out the tip of its tongue (a "blep") or licks its lips, now and then grooms (licks a paw a few times, then wipes it over its cheek and behind its ear, eyes shut), meows when petted, mouths along to the beat, yawns when drowsy, and twitches them (sometimes a quick double flick, even in its sleep), and looks around on its own: its eyes dart to a new spot (often with a blink) and hold it with tiny flicks, the head follows, and now and then tilts its head curiously. Move the mouse and it turns to watch your cursor, eyes first, then the head; when you stop, it loses interest after a few seconds. While the mouse is idle and music plays, it watches the floating music notes instead, following one for a second or two, then another, and now and then bats at one that floats within reach of a front paw, popping it into a burst of twinkling sparkles in its colour (it misses sometimes). Wiggle the mouse fast near it, like a toy, and it gets playful: its pupils go big, it crouches low with its haunches wiggling and its tail tip twitching, then pounces with a little hop, paws up. It keeps time with the music: it picks up the tempo and bobs its head on the beat (every other beat in fast songs) while swaying side to side, and nods off before dozing when you've been away from the PC for 5 minutes, then wakes with a big stretch.
* **Reacts to Any Music on Your PC**:
  * Listens to your PC's audio output (WASAPI loopback), so the cat bobs its head, flicks its ears and swishes its tail while music notes burst on the beat, whether the music comes from Spotify, YouTube, or anything else.
  * Media controls drive the app that's playing (via standard media keys), and the marquee shows the current song from the Spotify app, the Spotify web player (open.spotify.com in Chrome, Edge, Brave, Firefox...) or a YouTube tab.
  * A built-in **Local** player is still available for `.mp3`, `.wav`, `.ogg`, and `.flac` files in `assets/music/` or any folder you choose (see [Music Sources](#music-sources)).
  * Animated marquee text displays current track details alongside live weather conditions.
* **Interactive Particle Systems**:
  * **Petting Feedback**: Clicking the cat squishes it, makes its eyes pop open to look at you (even mid-purr), spawns multi-colored blooming flower particles, and makes it meow: one of the `meow*` sounds in `assets/sounds` at random (never the same twice running) and at a random loudness, with its mouth (opening less for a soft meow) opening and closing along with the sound (`meow_volume` in settings.ini, 0 = silent; or turn the meow off from the tray menu). It purrs while the mouse is over it, tilting its head into it, relaxing its ears and kneading its paws in contented bouts, its eyes drifting shut for a few seconds at a time and opening again to gaze at you (sometimes with a slow blink) (the recording in `assets/sounds/purr.mp3`, looped seamlessly and started at a random spot each time; a purr synthesized in code if the file is missing), fading out a moment after the mouse leaves. Pet it several times in a row and it gets more and more pleased: the purr grows louder, slower and deeper, and it does a happy wiggle or a long knead (3rd pet), then flops onto one side or the other with its paws curled up (6th). Overdo it (10 quick pets) and it gets grumpy for a moment: one sharp flick of the tail, ears twitched flat, eyes narrowed, no meow or purr; set `purr_volume` (0-100, 0 = silent) in settings.ini, or turn the purr sound off from the tray menu.
  * **Weather Particles**: Rain with depth: faint, thin streaks fall behind the cat and brighter ones in front, slanting with the same wind gusts that sway the leaf, in showers that come heavier and lighter. Drops splash off the leaf (or the cat's head) in little arcs, run off the leaf tip, and leave small ripples where they hit the ground.
  * **Music Sparkles**: On the beat, music notes (eighths, beamed pairs, quarters and sixteenths) spring up in a burst of matching colours from an 11-colour palette, then float up, each swaying at its own pace and leaning into it, drifting with the wind, hopping on later beats, and twinkling out as a star.
  * **Notices New Songs**: When the song changes (in Spotify, YouTube or the local playlist) the cat pricks up its ears, perks its whiskers and glances off to one side with a curious tilt, and for the first few seconds its tail tip flicks side to side on the beat. Pausing and resuming the same song doesn't count
  * **Naps When You're Away**: After a few minutes with no keyboard or mouse input (5 by default; `sleep_after_minutes` in settings.ini or "Nap after" in the settings window, 0 = never) it dozes off: eyes shut, ears and head droop, breathing slows, a yawn or two and a nod. Once fast asleep it settles down into a low, round loaf, chin sunk, and sweeps its tail round to lie across its paws, while little "z"s float up from above its ear. Music keeps it awake. Touch the mouse or keyboard and it uncurls and wakes with a big stretch and a yawn
  * **Dangles When Carried**: Pick the cat up by dragging it and it hangs from where you hold it: lifted up, body stretched long, forelegs dangling and paddling the air, tail drooping in a lazy curl. It swings behind the way you carry it, trailing back as you move and swinging past and back when you stop. Let go and it drops onto its feet with a squash and gives itself a quick shake. A click without moving is still just a pet
  * **Keeps You Company While You Focus**: Start a focus session on the clock and the cat settles into a loaf beside you, paws tucked and tail wrapped round, eyes open. A break starts with a big stretch and a yawn. When a session runs out it lets you know: it gets up, meows and reaches a paw up toward the clock, tapping at it, and keeps doing so every 15 seconds (four times in all) until you move the timer on; it stays awake for it even if it had dozed off
  * **Weather Moods**: The weather sets its mood too. On a sunny day (when no music is playing) it sits back and basks, dozing with its eyes closed in contentment and peeking out now and then. When it snows, flakes drift down in front of and behind it, settle on its head and ears and melt away on the ground; once a few have piled up on its head it gives a quick shake and flings them off. In a thunderstorm, every so often a bolt of lightning flashes in a corner and the cat puffs right up, bigger all over with a bottle-brush tail, ears flat and pupils wide, before slowly smoothing back down. (Snow no longer brings the rain leaf.)
  * **Plays With a Ball of Yarn**: A ball of yarn sits on the ground beside the cat, its loose end trailing. Pick it up with the mouse and toss it: it bounces, rolls and spins along, off the window's sides and off the cat, the strand trailing after it. The cat follows it with its eyes (a fast one gets big pupils and a crouch), and when it rolls within reach it swats it away with a low swipe along the ground (or bats it out of the air). Leave it lying close by and every so often the cat gives it a bat on its own. Carry the cat about and the ball rolls off behind. Turn it off in the tray menu or settings (`yarn_ball`)
  * **A Daily Routine**: The first time it's up and about in the morning (5 to 11) it has a big stretch and a yawn. Once each evening, at a random moment between 6 and 10, it gets the zoomies: puffed up, ears back, eyes huge, it dashes off one way, skids, races back the other way and trots home. Late at night (11 till 5) it yawns now and then and naps after half the usual idle time
  * **Notices Your Typing**: Type fast and an ear flicks toward the keyboard, often with a glance down at it. After a long stretch of typing with no 5-minute break (50 minutes by default, `typing_break_minutes`), it asks you to take a break: a big stretch, a meow and a notification. It only counts key presses, never which keys
  * **Loud Music Bothers It**: Turn the music way up (Windows volume at 80% or more) and its ears go flat back; every so often it holds a paw over an ear for a few seconds, eyes squeezed shut
  * **Seasonal Outfits**: The cat dresses for the time of year: a Santa hat with a floppy end and a pom-pom in December, a witch hat in October, a crown of little flowers in April and May, and a knitted, striped scarf in the collar's colour in January, February and whenever it snows. Turn it off in settings (`seasonal_outfits`)
  * **Food Bowl With Its Name**: A food bowl sits by the cat's left paw, in the collar's colour, with the cat's name in big letters on the front in the opposite colour, so it stands out (a paw print until you set a name). Click the bowl and a fish-shaped treat drops in. The cat watches it land, fishes it out with a paw, brings it up to its mouth, chews, licks its lips and purrs happily. The tray menu's **Give a treat** drops one in too (onto the ground where the bowl would be, if the bowl is off). Click a few times and the treats pile up, and it eats them one by one. The ball of yarn bounces off the bowl. Turn it off in settings (`food_bowl`)
* **Tray Icon & Settings**: A system tray icon with media controls, show/hide, "Start with Windows", and quit, plus a **Settings** window for weather, music, hotkeys, and Pomodoro options. Changes apply instantly; window positions are remembered (see [Settings](#settings-settingsini)).
* **Steps Aside for Full Screen**: When a game, a full-screen video or a presentation fills the screen, the cat and the clock hide themselves, and come back as soon as it leaves full screen. With several monitors only the ones on that monitor step aside. A maximised window doesn't count. Turn it off with `hide_in_fullscreen` (or "Hide in full screen" in the settings window).
* **High-DPI Aware**: Renders sharply at any Windows display scale (125%, 150%, 200%...). Pick a small, medium or large size too (tray menu or settings); the art is drawn at twice its medium size, so it stays sharp up to twice its size on screen (large at up to 133% display scale). Windows resize to match each monitor's scaling, including when dragged between monitors with different settings.
* **Native Win32 Transparency & Dragging**: Uses Chroma Keying (`LWA_COLORKEY`) for borderless transparency, and drags the cat window itself (mouse capture, moved every frame) so the cat keeps animating while carried; the clock window hands its drags to the OS via `WM_NCLBUTTONDOWN`.
* **Clean Edges**: The whole window (cat, text, buttons, particles) is drawn smoothly into an offscreen buffer, then a small shader cuts it out with a hard edge, so nothing gets a pink fringe from the colour-key transparency.

---

## Project Structure

```text
Purrlody/
├── Config.hpp            # Build-time constants (asset paths, scale, frame rates) and enums
├── CatRig.hpp/.cpp       # The cat: its parts, all its motion, and optional rig.ini loading
├── ShapeArt.hpp/.cpp     # Built-in artwork drawn in code: shared palette, shape helpers, the clock sign
├── PurrSound.hpp/.cpp    # The purr when petted: the recording readied for looping, or one synthesized in code
├── Settings.hpp/.cpp     # User settings: load/save %APPDATA%\Purrlody\settings.ini
├── Tray.hpp/.cpp         # Tray icon + menu, global hotkeys, "Start with Windows"
├── SettingsWindow.hpp/.cpp # Native settings form (opened from the tray)
├── Particles.hpp         # Flower, Sparkle (music note), RainDrop, RainSplash, RainRipple, SleepZ and SnowFlake structs
├── Utils.hpp             # Win32, WinINet and JSON parsing declarations
├── Utils.cpp             # Utility implementations (API queries, media keys, transparency keying)
├── AudioMonitor.hpp/.cpp # WASAPI loopback capture of system audio for beat detection
├── DesktopCompanion.hpp  # Main application class declaration and state management
├── DesktopCompanion.cpp  # Core loop, rendering, audio visualizer, and particle physics
├── main.cpp              # Entry point (single-instance guard, working directory)
├── assets/
│   ├── cat/
│   │   └── rig.example.ini # Template for optional custom art (see The Cat)
│   ├── fonts/
│   │   └── Comfortaa.ttf
│   ├── music/            # Drop your custom .mp3 / .wav audio files here
│   └── sounds/
│       ├── meow1.mp3 ... meow5.mp3   # Meows when petted (add more meow* files and they join in)
│       └── purr.mp3      # The purr while hovered: "purring-cat_01" by freesound_community on Pixabay (#63402)
├── docs/
│   └── cover.png         # README image (the itch.io cover, rendered by tools/make_store_art.cpp)
└── .gitignore            # Build artifact exclusions (.exe, .o, build files)
```

---

## The Cat

The cat is a puppet made of separate parts (body, front paws, head, ears, whiskers, eyes, pupils, mouth, tongue, a twelve-part tail and a rain leaf), and code moves the parts every frame. Its look is drawn in code from outlined shapes once at startup, in `CatRig::buildBuiltInCat`. The tail is the exception: every frame it is drawn as one smooth tapered tube through its twelve joints (`CatRig::drawBuiltInTail`), so it bends without seams. The colours are shared constants in `ShapeArt.hpp` (`FUR`, `STRIPE`, `BLUSH`...), so a different coat is a small code change. The Pomodoro clock sign is drawn the same way, in `ShapeArt::drawClockSign`.

### Optional: custom art

The same puppet can be skinned with image files instead, without touching the motion code. Put one transparent PNG per part in `assets/cat/`, copy `rig.example.ini` to `rig.ini`, and adjust the numbers. The template's numbers match the built-in cat, so it's a good guide to proportions. Delete `rig.ini` to go back to the built-in cat.

| Part | Required | What to draw | What the code does with it |
|---|---|---|---|
| `body.png` | **Yes** | Sitting body (with front paws, unless you draw them separately); no head or tail | Breathes; squishes when petted and on beats |
| `paw_left.png`, `paw_right.png` | | One front paw each, pivot at its bottom; leave them off the body image. They stand on the ground (`attach` is an offset from the ground point) | Knead after a pet, tap to music, get lifted and set down again, tuck in asleep |
| `head.png` | | Head without ears or eyes | Slow idle tilt, bobs to music, droops when asleep |
| `ear_left.png`, `ear_right.png` | | One ear each | Random twitches, flick on beats |
| `whiskers_left.png`, `whiskers_right.png` | | Each side's whiskers, pivot at the cheek (leave them off the head image) | Sniffs, twitches, perk up when curious, droop sleepy |
| `mouth.png`, `mouth_open.png`, `tongue.png` | | The closed mouth line; the open mouth (stretched downward from its top edge); a tongue tip (pokes out downward from its top). Leave the mouth off the head image | Yawns, meows, mouths to the beat, bleps and licks |
| `eyes.png` | | Both eyes open: whites and outline, **no pupils** | Shown while awake |
| `pupils.png` | | Both pupils only, same canvas as `eyes.png` | Follow your cursor |
| `eyes_half.png` | | Half-closed eyes | Mid-blink and drowsy |
| `eyes_closed.png` | | Closed eyes | Blinks, sleep, petting |
| `tail.png`, `tail_tip.png` (+ optional `tail_mid.png` ... `tail_mid10.png`) | | Tail in two (or up to twelve) pieces, each drawn straight | Sways in an S: each piece lags behind the one before; swishes to music |
| `umbrella.png` | | Umbrella with the canopy spanning the image width | Held up while it rains; raindrops bounce off it. (The built-in cat grows a leaf plant instead.) |

Any part except the body can be left out. Its motion is simply skipped.

**Drawing tips**
* Draw at **2× the on-screen size**. The cat is shown at 50% (`SCALE_FACTOR`), and the template's canvas is 520 × 480 art pixels.
* Give every part a **dark outline** and a transparent background. Edges are cut out sharply on screen, and a dark outline hides any stair-stepping.
* Where parts meet (neck, ear bases, tail joint), let the part underneath **extend past the seam**, so no gap opens up when the parts rotate.
* Keep the outline and fill colours on separate layers in your drawing app. That makes coat variants (tabby, black, calico) a recolour rather than a redraw.

---

## Prerequisites

1. **Operating System**: Windows 10 or Windows 11
2. **Compiler**: MinGW-w64 (`g++` C++17 compliant)
3. **Libraries**: [SFML 3.x](https://www.sfml-dev.org/download.php) (Tested on SFML 3.1.0, MinGW 64-bit build)

---

## SFML Setup (kept outside the repo)

SFML is **not** stored in this repository (it is ~300 MB). It is only needed to **build**; the app links SFML statically, so `main.exe` runs on its own with no SFML DLLs. The build expects SFML at:

```text
D:\Libraries\SFML-3.1.0\
├── include\  # headers (needed to compile)
└── lib\      # static libraries *-s.a plus FLAC/vorbis/ogg/freetype (needed to link)
```

1. Download the **SFML 3.1.0 GCC MinGW (SEH) 64-bit** package from the [SFML download page](https://www.sfml-dev.org/download.php). It must match your MinGW compiler version.
2. Extract it so the folder above exists at `D:\Libraries\SFML-3.1.0`.

**Using a different location?** Replace `D:/Libraries/SFML-3.1.0` everywhere it appears:

* `.vscode/tasks.json`: the `-I.../include` and `-L.../lib` arguments (in both tasks)
* `.vscode/c_cpp_properties.json`: `includePath` (for IntelliSense)

`SFML-*/` is gitignored, so an SFML copy accidentally placed inside the project won't be committed.

---

## Build & Compilation Instructions

### Command Line Compilation (MinGW `g++`)

Open terminal in the project root directory and execute:

```bash
g++ -std=c++17 -g -DSFML_STATIC *.cpp -o main.exe \
  -ID:/Libraries/SFML-3.1.0/include \
  -LD:/Libraries/SFML-3.1.0/lib \
  -static \
  -lsfml-audio-s -lsfml-graphics-s -lsfml-window-s -lsfml-system-s \
  -lvorbisenc -lvorbisfile -lvorbis -logg -lFLAC -lfreetype -lharfbuzz \
  -lopengl32 -lwinmm -lgdi32 -lwininet -lole32 -lshell32 -ladvapi32
```

#### Compilation Flag Breakdown
* `-std=c++17`: Enables C++17 filesystem support and SFML 3 requirements.
* `-DSFML_STATIC`: Tells the SFML headers you are linking the static (`-s`) libraries.
* `*.cpp`: Compiles all source files (`main.cpp`, `DesktopCompanion.cpp`, `Utils.cpp`, `AudioMonitor.cpp`, `Settings.cpp`, `Tray.cpp`).
* `-I.../include` / `-L.../lib`: SFML header and library search paths.
* `-static`: Bakes SFML and the MinGW runtime into `main.exe`, so it needs no DLLs beyond those built into Windows.
* `-lsfml-*-s`: Static SFML modules. **Order matters**: each library must come before the ones it depends on.
* `-lvorbis… -logg -lFLAC -lfreetype -lharfbuzz`: Third-party codec/font libraries SFML's static modules depend on (shipped in SFML's `lib` folder).
* `-lopengl32 -lwinmm -lgdi32`: Windows system libraries used by SFML's window/graphics and layered-window transparency.
* `-lwininet`: Windows Internet API for HTTPS weather fetching.
* `-lole32`: COM runtime, used by WASAPI to capture system audio.
* `-lshell32 -ladvapi32`: Tray icon (`Shell_NotifyIcon`) and the "Start with Windows" registry entry.

---

### VS Code Build Tasks (`.vscode/tasks.json`)

Two tasks are provided (run via **Terminal → Run Task**):

* **Build Purrlody** (default, `Ctrl+Shift+B`): debug build (`-g -Wall`) with a console window for `[Debug]` logs.
* **Build Purrlody (Release)**: optimized build (`-O2 -mwindows`) with no console window, for everyday desktop use.

---

## Running

`main.exe` is fully self-contained: no PATH setup or DLL copying is needed. Keep it **next to the `assets/` folder**. It always loads them from its own folder, so shortcuts and "Start with Windows" work from anywhere.

Only one copy runs at a time; launching it again while it's running opens its **Settings** window.

---

## Release Builds

`packaging/build_release.sh 1.0.0` (from Git Bash) builds a release ready to upload:

* `dist/Purrlody/`: `Purrlody.exe` (with its icon and version info), `assets/`, a player's `README.txt`, `LICENSE.txt`, `CREDITS.txt` and `THIRD_PARTY_NOTICES.txt`. This folder is what goes on Steam.
* `dist/Purrlody-1.0.0-win64.zip`: the same folder zipped (itch.io, GitHub Releases).

The icon (`packaging/purrlody.ico`) is rendered from the built-in cat by `tools/make_icon.cpp`. See `PUBLISHING.md` for the store checklist.

---

## Tray Icon

Purrlody adds an icon to the notification area (it may be under the **^** overflow arrow; drag it onto the taskbar to keep it visible). Left- or right-click it for:

* **Play / Pause**, **Next track**, **Previous track** (with their hotkeys shown)
* **Music source** → System or Local playlist
* **Give a treat**: drops a treat in the bowl
* **Nap** / **Wake up**: sends the cat off for a nap, or wakes it (same as `Ctrl+Alt+Z`)
* **Change weather**: the real weather, then rain, then snow, then back to the real weather (same as `Ctrl+Alt+W`)
* **Show cat** / **Show clock**: hide either window without quitting
* **Always on top**: keep the cat and clock above other windows (on by default), or uncheck it to let them sit among your windows like any other app
* **Purr sound**: turn the purr on or off (on by default); with it off the cat still purrs, just silently
* **Meow sound**: turn the meow on or off (on by default); with it off petting is silent and the mouth stays shut
* **Music notes**: show or hide the notes that float up to the beat while music plays (on by default); with them off the cat still bobs to the music, it just has nothing to bat at
* **Yarn ball**: show or hide the ball of yarn beside the cat (on by default)
* **Food bowl**: show or hide the food bowl (on by default)
* **Size**: small, medium (the default) or large, for the cat and the clock together. The cat stays sitting on the same spot as it grows or shrinks
* **Collar**: a collar with a little gold name tag (red by default; blue, green, pink, purple, yellow or none) in the settings window. Type your cat's name in "Name" and its initial is engraved on the tag (no name: a paw print). The tag swings as the cat moves
* **Coat**: tabby (orange, the default), black, calico, tuxedo or torbie (a brown tabby with ginger patches, white bib and socks and green eyes), in the settings window. The cat redraws itself in its new colours at once, and the clock's ears change to match (custom art from `rig.ini` keeps its own colours)
* **Reset window positions**: move the cat back to the bottom-right corner and the clock to just above it
* **Start with Windows**: launch automatically when you sign in
* **Settings...**: opens the settings window (see [Settings](#settings-settingsini))
* **Quit**

---

## Music Sources

The cat reacts to **any** audio playing on your PC, whichever source is selected. The source only decides where the media controls go and what the marquee shows:

| Source | Play/Pause, Next, Previous | Marquee shows |
|---|---|---|
| **System** (default) | Sent as media keys to the app that's playing (Spotify, YouTube in a browser, most players) | Spotify's current track, or the YouTube tab title |
| **Local** | Built-in shuffle player for files in the music folder (`assets/music/` by default) | The file name |

* Switch with the tray menu, **`M`** (with the cat focused; whichever letter `toggle_source` is set to), or **`Ctrl+Alt+M`** (anywhere). Switching to System pauses the Local player. The choice is remembered.
* Track names come from window titles: Spotify desktop's `Artist - Song` title, or a browser tab whose title contains ` - YouTube` (only the active tab of a browser window is visible to Windows). Other apps still get controls and beat effects; the marquee just says "Now Playing".
* Brief sounds (notifications) are ignored; audio must play for ~0.4 s to count as music. Adjust `audio_threshold` in `settings.ini` if quiet music isn't detected.

---

## Controls & Interaction Guide

* **Left Click + Drag**: Drag the cat or the clock window anywhere across your screens. The clock follows the cat as you drag it, keeping the same distance; drag the clock by itself to change that distance. The cat's position is remembered; the clock starts centred above the cat each time the app launches.
* **Click the Cat**: It squishes, meows, and blooms flower particles.
* **Hover Over the Cat**: Shows a small media control bar over its head (Previous, Play/Pause, Next).
* **Double-Click the Clock's Chalkboard**: Toggle Pomodoro Timer modes (a single click or a drag only moves the clock):
  * **Mode 1**: Real-time Digital Clock (`hh:mm AM/PM`)
  * **Mode 2**: Focus Timer (`FOCUS 25:00`, length set by `focus_minutes`)
  * **Mode 3**: Break Timer (`REST 05:00`, length set by `break_minutes`)
* **Global Media Hotkeys** (work from any app, no need to focus the cat):
  * **`Ctrl+Alt+P`**: Play / Pause.
  * **`Ctrl+Alt+N`**: Next track.
  * **`Ctrl+Alt+B`**: Previous track ("back").
  * **`Ctrl+Alt+M`**: Switch music source (System ↔ Local).
  * **`Ctrl+Alt+Z`**: Nap now: the cat dozes off right away, even with music playing or while you work. Press it again, pet it, pick it up or give it a treat to wake it (a Pomodoro alarm or a typing-break reminder wakes it too).
  * **`Ctrl+Alt+W`**: Change the weather: the real weather → rain → snow → the real weather again. While rain or snow is on, weather updates still come in (temperature, day and night) but don't replace it. It isn't saved: Purrlody always starts with the real weather.
  * Change or disable the letters in the `[hotkeys]` section of `settings.ini`. If another app already owns a combo, a warning is printed and that hotkey is skipped.
* **Keyboard Hotkeys** (when the cat's window is focused):
  * **`Space`**: Play / Pause.
  * **`→` / `←`**: Next / Previous track.
  * The global hotkeys' letters work on their own too: **`P`** play/pause, **`N`** next, **`B`** previous, **`M`** source, **`Z`** nap or wake up, **`W`** weather (or whichever letters you set them to).
  * Debug builds only: **`R`** cycles sunny → snow → thunderstorm → cloudy, **`T`** / **`Y`** lower / raise the temperature by 10°.
* **`Esc`** (with the cat focused) or **Quit** in the tray menu closes the app. **`Alt+F4`** on the clock hides it (bring it back from the tray menu); on the cat it quits.

---

## Settings (`settings.ini`)

Open **Settings...** from the tray menu, or launch the app again while it's running. The window covers everything in the table below. **Save** applies changes within a second, with no restart; invalid values are pointed out before anything is saved.

Behind the window is a plain text file, **`%APPDATA%\Purrlody\settings.ini`**, created with defaults on first run. **Edit as text...** in the Settings window opens it, and saved edits also apply live. Invalid values in the file are ignored (a warning is printed) and the default is kept.

| Section | Key | Default | Meaning |
|---|---|---|---|
| `[weather]` | `city` | `Austin,US` | Where the weather is from: `London`, `London,GB` (country code), `London, Canada` or `Portland, Oregon` (country or state/region name) |
| | `display_city` | `Austin, TX` | Label in the marquee; empty = same as `city` |
| | `units` | `imperial` | `imperial` (°F) or `metric` (°C) |
| | `update_minutes` | `15` | How often to fetch weather (minimum 5) |
| `[music]` | `source` | `system` | `system` or `local` |
| | `folder` | `assets/music` | Local player folder; absolute, or relative to the app folder |
| | `audio_threshold` | `0.01` | Loudness that counts as "music playing" |
| `[cat]` | `purr` | `true` | Purr sound on/off; off, it still purrs (head tilt, kneading), just silently (also set from the tray and the settings window) |
| | `meow` | `true` | Meow sound on/off when you pet it (also set from the tray and the settings window) |
| | `music_notes` | `true` | Notes float up to the beat while music plays (also set from the tray and the settings window) |
| | `yarn_ball` | `true` | A ball of yarn beside the cat to toss about (also set from the tray and the settings window) |
| | `food_bowl` | `true` | A food bowl with the cat's name on it: click it to drop in a treat (also set from the tray) |
| | `seasonal_outfits` | `true` | Santa hat in December, witch hat in October, flower crown in April and May, scarf in January, February and in snow (also in the settings window) |
| | `typing_break_minutes` | `50` | After this long typing with no 5-minute break, the cat asks you to take one (0 = never) (also in the settings window) |
| | `hide_in_fullscreen` | `true` | Hide the cat and clock while a game, video or presentation is full screen on their monitor |
| | `size` | `medium` | How big the cat and clock are: `small` (75%), `medium` or `large` (150%), on top of Windows' display scale (also set from the tray and the settings window) |
| | `coat` | `tabby` | The built-in cat's colours: `tabby` (orange, striped), `black`, `calico` (white with orange and black patches) `tuxedo` (black with a white chest, muzzle and paws) or `torbie` (brown tabby with ginger patches, white bib and socks, green eyes); also set from the settings window |
| | `collar` | `red` | A collar with a name tag: `none`, `red`, `blue`, `green`, `pink`, `purple` or `yellow` (also set from the settings window) |
| | `name` | (empty) | Your cat's name: its initial is engraved on the collar tag and it is written on the food bowl (empty = a paw print; also set from the settings window) |
| | `sleep_after_minutes` | `5` | Minutes with no keyboard or mouse input before it naps; 0 = never (also set in the settings window) |
| | `purr_volume`, `meow_volume` | `60`, `70` | Loudness, 0-100 (0 = silent) |
| `[hotkeys]` | `play_pause`, `next`, `previous`, `toggle_source`, `nap`, `weather` | `P`, `N`, `B`, `M`, `Z`, `W` | `Ctrl+Alt+<letter or digit>`, or `none` |
| `[pomodoro]` | `focus_minutes`, `break_minutes` | `25`, `5` | Timer lengths |
| `[windows]` | `show_cat`, `show_clock` | `true` | Window visibility (also set from the tray) |
| `[windows]` | `always_on_top` | `true` | Keep the cat and clock above other windows (also set from the tray and the settings window) |
| | `cat_position` | *(empty)* | `x, y`; saved automatically when you drag the cat. Empty = the bottom-right corner. A position on a disconnected monitor falls back to the default. The clock's position isn't saved: it starts centred above the cat at each launch. |

### Weather Data

Weather comes from [Open-Meteo](https://open-meteo.com/) (CC BY 4.0): free, with no API key or sign-up. The city is looked up once, then the current weather every `update_minutes`. If a request fails (no network yet just after Windows starts, say), it tries again after 1, 2, 4... minutes. Until the first reading arrives, the marquee shows no weather.

> Purrlody is free, which fits Open-Meteo's free non-commercial API. A paid version would need an [Open-Meteo API subscription](https://open-meteo.com/en/pricing) (see `PUBLISHING.md`).

### Build-time Constants (`Config.hpp`)

Things that only change with the artwork stay in `Config.hpp`: asset paths, `SCALE_FACTOR`, frame rates (60 fps while music, rain or petting is happening, 30 fps for calm idle motion, 12 fps asleep), and the `CHROMA_KEY` transparency color. The cat's layout lives in `assets/cat/rig.ini`, and its motion is tuned in `CatRig::update`.

---

## Troubleshooting

1. **Undefined Reference Linker Errors**: Ensure `*.cpp` is specified in your build command so every source file is compiled alongside `main.cpp`.
2. **"sfml-*.dll was not found" (`0xC0000135`)**: `main.exe` was built the old dynamic way. Rebuild with the VS Code task (or the command above); the static build has no SFML DLL dependency. Check with `objdump -p main.exe | grep "DLL Name"`: no `sfml-` entries should appear.
3. **`SFML/Graphics.hpp: No such file or directory`**: SFML isn't at `D:\Libraries\SFML-3.1.0`, or `.vscode/tasks.json` points somewhere else. See [SFML Setup](#sfml-setup-kept-outside-the-repo).
4. **No weather in the marquee**: It appears once the first reading arrives. Check `city` in the Settings window (e.g. `London,GB`); the debug build prints `[Warning] Weather: no place called ...` if the city isn't found. Weather needs an internet connection.
5. **Launching opens Settings instead of a new cat**: Another copy is already running. Look for its tray icon (check the **^** overflow area).
6. **The app closes right away**: `assets/cat/rig.ini` exists but has no usable `[body]` image. Run the debug build to see the `[Error]` and `[Warning] rig.ini` messages, or delete `rig.ini` to go back to the built-in cat.
7. **The cat is off-screen or lost**: Use **Reset window positions** in the tray menu, or clear `cat_position` in `settings.ini`. (Saved positions are pulled back on-screen automatically if your resolution or display scale changed.)

---

## License

Purrlody is released under the [MIT License](LICENSE). The font, sounds, weather data and libraries have their own licenses: see [CREDITS.md](CREDITS.md) and [packaging/THIRD_PARTY_NOTICES.txt](packaging/THIRD_PARTY_NOTICES.txt).
