# Purrlody: itch.io page setup

Create the project at https://itch.io/game/new and fill it in like this. Edit freely.

## Basics

- **Title:** Purrlody
- **Project URL:** `https://<your-itch-name>.itch.io/purrlody`
- **Short description or tagline:** A cozy desktop cat that grooves to your music.
- **Classification:** Games
- **Kind of project:** Downloadable
- **Release status:** Released
- **Pricing:** No payments (or "$0 or donate" if you want optional tips)
- **Uploads:** `dist/Purrlody-1.0.0-win64.zip`, tick **Windows** (or push with butler, see PUBLISHING.md)
- **Genre:** Simulation
- **Tags** (up to 10): desktop-pet, cat, cozy, cute, relaxing, music, pomodoro, virtual-pet, wholesome, idle
- **AI generation disclosure:** No, Purrlody's art and sounds aren't AI-generated (the cat is drawn by code; the sounds are from Pixabay)
- **App store links / Community:** optional; add the Steam page once it exists
- **Cover image:** `dist/steam-art/itch_cover.png` (630x500)
- **Screenshots:** the same captures as for Steam (the cat grooving, rain, snow, asleep, Pomodoro clock, ball of yarn)
- **Visibility:** Draft first, check the page, then Public

## Theme (Edit theme on the page)

- Background: `#FFECD6` (warm cream), inner background `#FFF6EC`
- Text `#4C2E26` (the cat's outline brown), links `#E0607E`, buttons `#FF8AAA`
- Font: a rounded one (for example "Nunito" or "Comfortaa")

## Description

> Paste the Markdown below into the Description box (itch's editor accepts it as rich text).

**Purrlody is a little orange cat that lives on your desktop.** It sits beside your windows, breathes, blinks, watches your cursor, and comes alive when the music starts.

### It grooves to your music
Purrlody listens to whatever your PC is playing (Spotify, YouTube, a game soundtrack, anything) and bobs its head on the beat while colourful music notes float up around it. Play, pause and skip from the cat itself.

### Pet it, play with it, feed it
- Click to pet it: it meows, purrs and kneads, and gets happier the more you pet it (don't overdo it).
- Toss it a ball of yarn and watch it swat it across the screen.
- Drop a treat in its bowl and it fishes it out and eats it, purring.
- Pick it up and carry it around.

### It lives through your day
Real local weather brings rain (and a leaf to shelter under), snow on its ears, sunny days to bask in, and thunderstorms that puff it up. It stretches in the morning, gets the zoomies in the evening, and curls up for a nap when you step away. Seasonal outfits come with the calendar.

### A Pomodoro clock that's a cat too
Start a focus session and the cat settles into a loaf beside you, then taps the clock when time's up.

### Made to stay out of the way
Almost no CPU when idle. It hides when a game or video goes full screen, lives in the system tray, and can start with Windows.

### Install
1. Download the zip and unzip it anywhere (for example `Documents\Purrlody`).
2. Run `Purrlody.exe`. The cat appears in the bottom-right corner. Drag it anywhere, click to pet it, and use the tray icon (it may be under the ^ arrow) for the menu and Settings.

To uninstall, untick "Start with Windows" in the tray menu, quit, and delete the folder.

Windows may show a SmartScreen warning the first time because the app isn't code-signed: click **More info > Run anyway**.

**Requirements:** Windows 10 or 11 (64-bit), any GPU with OpenGL. Internet is optional (live weather).

Purrlody is free, with no ads and no account. It collects nothing: the only thing it sends over the internet is the city you choose, to fetch the weather (weather data by [Open-Meteo.com](https://open-meteo.com/)). The source is MIT licensed.
