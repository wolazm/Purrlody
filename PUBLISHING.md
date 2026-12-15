# Publishing Purrlody

Checklist for putting Purrlody on Steam (or itch.io). The build side is ready; the items marked
**You** need your accounts or decisions.

## 1. Before any store

- [ ] **You:** fill in `CREDITS.md` for the six sounds in `assets/sounds/`: title, author, source URL and
      license. CC BY sounds must name their author. If Purrlody will be **sold**, every sound's license
      must allow commercial use (CC0 and CC BY do; CC BY-NC does not). Replace any sound you can't trace.
- [ ] **You:** decide free or paid.
  - **Paid** (or with paid add-ons): the weather uses Open-Meteo's free API, which is for
    non-commercial use only. Buy an [Open-Meteo API plan](https://open-meteo.com/en/pricing) and add its
    key (`&apikey=...` on `customer-api.open-meteo.com`), or turn the weather off for the paid version.
  - **Free:** no change needed. Keep the "Weather data by Open-Meteo.com" credit (it's in the app's
    `README.txt`, `CREDITS.txt` and `THIRD_PARTY_NOTICES.txt`).
- [ ] Build the release: `packaging/build_release.sh 1.0.0` (Git Bash). Output: `dist/Purrlody/` and
      `dist/Purrlody-1.0.0-win64.zip`.
- [ ] Try the zip on a clean PC or a fresh Windows user account: unzip, run, check the tray menu,
      Settings, weather, music reactions and Start with Windows.
- [ ] Optional: sign `Purrlody.exe` with a code-signing certificate. Unsigned downloads from the web
      show a Windows SmartScreen warning at first (Steam installs usually don't).

## 2. Steam

Steam accepts desktop companions/utilities like this as a normal app ("Software", or a Game with the
"Desktop pet"-style tags). There is no Steamworks SDK in Purrlody, and none is required.

**You (Steamworks account):**
- [ ] Join Steamworks (https://partner.steamgames.com/) and pay the Steam Direct fee (US$100 per app,
      recouped after US$1,000 in sales). Complete the identity, tax and bank forms.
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
- [ ] Description, tags, the content survey, and system requirements: Windows 10 or 11 (64-bit), any
      GPU with OpenGL, ~20 MB disk, internet optional (weather).
- [ ] Graphics (exact pixel sizes; Steam rejects other sizes):
  - Header capsule 920x430, small capsule 462x174, main capsule 1232x706, vertical capsule 748x896
  - Library capsule 600x900, library hero 3840x1240, library logo 1280x720 (transparent PNG)
  - At least 5 screenshots at 1920x1080 (the cat grooving, in rain, snow, asleep, the Pomodoro clock)
  - Client icon: `packaging/purrlody.ico`; community icon 184x184 JPG (from `packaging/purrlody-256.png`)
  - A short trailer is strongly recommended
- [ ] Price, release date, and "Coming Soon" page (needed at least 2 weeks before release).

Notes:
- Steam counts the time Purrlody runs as play time, and shows it as "in-app" to friends.
- "Start with Windows" points at the exe in the Steam library folder; it still runs without Steam open.
- Updates: bump the version, rebuild, re-run `run_app_build`, set the new build live.

## 3. itch.io (simplest alternative)

- [ ] **You:** create the project page on https://itch.io/ (Kind: Downloadable; Platform: Windows).
- [ ] Upload `dist/Purrlody-1.0.0-win64.zip`, or push with butler:
      `butler push dist/Purrlody <you>/purrlody:windows --userversion 1.0.0`
- [ ] Price: free, pay-what-you-want, or paid (paid = see the Open-Meteo note above).

## 4. GitHub (source)

- [ ] **You:** make `github.com/wolazm/Purrlody` public if you want the source shared (it's MIT licensed).
- [ ] Optional: attach the zip to a GitHub Release tagged `v1.0.0`.
