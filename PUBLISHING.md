# Publishing Purrlody

Checklist for putting Purrlody on Steam (or itch.io). Purrlody is released **for free**. The build
side is ready; the items marked **You** need your accounts.

## 1. Before any store

- [x] Sounds: all six in `assets/sounds/` are from Pixabay (Pixabay Content License: commercial use
      OK, no attribution needed, not to be redistributed on their own). Credited in `CREDITS.md`.
- [x] Free release: the weather uses Open-Meteo's free, non-commercial API, which fits. Keep the
      "Weather data by Open-Meteo.com" credit (it's in the app's `README.txt`, `CREDITS.txt` and
      `THIRD_PARTY_NOTICES.txt`). If a paid version or paid add-ons ever come, that needs an
      [Open-Meteo API plan](https://open-meteo.com/en/pricing), and sounds that allow commercial use.
- [x] Build the release: `packaging/build_release.sh 1.0.0` (Git Bash). Output: `dist/Purrlody/` and
      `dist/Purrlody-1.0.0-win64.zip`.
- [ ] Try the zip on a clean PC or a fresh Windows user account: unzip, run, check the tray menu,
      Settings, weather, music reactions and Start with Windows.
- [ ] Optional: sign `Purrlody.exe` with a code-signing certificate. Unsigned downloads from the web
      show a Windows SmartScreen warning at first (Steam installs usually don't).

## 2. Steam

Steam accepts desktop companions/utilities like this as a normal app ("Software", or a Game with the
"Desktop pet"-style tags). There is no Steamworks SDK in Purrlody, and none is required.

**You (Steamworks account):**
- [ ] Join Steamworks (https://partner.steamgames.com/) and pay the Steam Direct fee (US$100 per app).
      For a free app it isn't paid back (that needs US$1,000 in sales). Complete the identity and tax
      forms that onboarding asks for.
- [ ] Note: Valve requires about 30 days between paying the fee and releasing, and reviews both the
      store page and the build (allow a few business days for each).
- [ ] Create the app. Note its **App ID** and the Windows **depot ID**.

**Build upload:**
- [ ] Put those IDs in `packaging/steam/app_build.vdf`.
- [ ] Install `steamcmd` (from the Steamworks SDK, `tools/ContentBuilder/builder/`).
- [ ] Upload: `steamcmd +login <build account> +run_app_build "D:\Purrlody\packaging\steam\app_build.vdf" +quit`
- [ ] In Steamworks > Installation > General: launch option **Executable** `Purrlody.exe`, OS **Windows**,
      64-bit only.
- [ ] Set the build live on the `default` branch (Builds page) once it's reviewed.

**Store page (You):**
- [ ] Description, tags, the content survey, and system requirements: ready to paste from
      `packaging/steam/store_page.md`.
- [x] Capsule and library graphics, at Steam's exact sizes: render them with the store-art tool
      (Git Bash, from the repo root; writes `dist/steam-art/`, see the table in `store_page.md`):
      ```sh
      SFML=D:/Libraries/SFML-3.1.0
      D:/mingw64/bin/g++.exe -std=c++17 -O2 -DSFML_STATIC tools/make_store_art.cpp CatRig.cpp ShapeArt.cpp \
          -o build/make_store_art.exe -I$SFML/include -L$SFML/lib -static -lsfml-graphics-s \
          -lsfml-window-s -lsfml-system-s -lfreetype -lharfbuzz -lopengl32 -lwinmm -lgdi32
      ./build/make_store_art.exe
      ```
- [ ] **You:** at least 5 screenshots at 1920x1080, real captures of the app (the cat grooving, in
      rain, snow, asleep, the Pomodoro clock, the ball of yarn).
- [ ] Optional: a short trailer (strongly recommended; a 30-60 s screen recording works).
- [ ] Test with the Steam overlay on: Steam injects it into OpenGL apps, including the cat's
      transparent window. If it misbehaves, ask players to turn the overlay off for Purrlody.
- [ ] Price: **Free** (Steamworks > Pricing: mark the app free to play / free). Release date, and a
      "Coming Soon" page (needed at least 2 weeks before release).

Notes:
- Steam counts the time Purrlody runs as play time, and shows it as "in-app" to friends.
- "Start with Windows" points at the exe in the Steam library folder; it still runs without Steam open.
- Updates: bump the version, rebuild, re-run `run_app_build`, set the new build live.

## 3. itch.io (simplest alternative)

Everything for the page (settings, tags, theme colours, description) is ready to paste from
`packaging/itch/page.md`. Cover image: `dist/steam-art/itch_cover.png` (630x500, from the store-art
tool). The build includes `.itch.toml`, which gives Purrlody a Launch button in the itch app.

- [ ] **You:** create the project at https://itch.io/game/new (Kind: Downloadable), filled in from `page.md`.
- [ ] Upload `dist/Purrlody-1.0.0-win64.zip` and tick **Windows**. Or push with butler (later updates
      then upload only what changed): `butler login`, then
      `butler push dist/Purrlody <you>/purrlody:windows --userversion 1.0.0`
- [ ] Price: free ("No payments", or "$0 or donate" for optional tips; tips stay fine as long as the app is free).
- [ ] Save as Draft, check the page, then set it to Public.

## 4. GitHub (source and download)

Release notes are ready in `packaging/github/release-v1.0.0.md`, and the `v1.0.0` tag is pushed.

- [ ] **You:** make `github.com/wolazm/Purrlody` public (Settings > General > Danger Zone > Change
      visibility). On a private repo, only you can see the release.
- [ ] **You:** Releases > Draft a new release > choose tag `v1.0.0`, title `Purrlody 1.0.0`, paste the
      notes, attach `dist/Purrlody-1.0.0-win64.zip`, then Publish release. The download link in the
      notes works once the zip is attached under that exact name.
