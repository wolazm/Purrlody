#!/bin/sh
# Builds a release of Purrlody: dist/Purrlody/ (the folder to upload to Steam or
# itch.io) and dist/Purrlody-<version>-win64.zip.
# Usage, from Git Bash:  packaging/build_release.sh 1.0.0
# Tool paths can be overridden: GXX=... WINDRES=... SFML=... packaging/build_release.sh
set -e
VERSION="${1:-1.0.0}"
GXX="${GXX:-D:/mingw64/bin/g++.exe}"
WINDRES="${WINDRES:-D:/mingw64/bin/windres.exe}"
SFML="${SFML:-D:/Libraries/SFML-3.1.0}"

cd "$(dirname "$0")/.."
IFS=. read -r MAJOR MINOR PATCH <<V
$VERSION
V
case "$MAJOR$MINOR$PATCH" in *[!0-9]*|"") echo "Version must look like 1.2.3" >&2; exit 1;; esac

DIST=dist/Purrlody
rm -rf build "$DIST" "dist/Purrlody-$VERSION-win64.zip"
mkdir -p build "$DIST/assets/fonts" "$DIST/assets/sounds" "$DIST/assets/cat" "$DIST/assets/music"

echo "== Resources (icon, version $VERSION)"
"$WINDRES" -DVERSION_MAJOR="$MAJOR" -DVERSION_MINOR="$MINOR" -DVERSION_PATCH="$PATCH" \
    -I packaging packaging/purrlody.rc -O coff -o build/purrlody.res.o

echo "== Compiling (release)"
"$GXX" -std=c++17 -O2 -DNDEBUG -DSFML_STATIC -mwindows -s -Wall *.cpp build/purrlody.res.o \
    -o "$DIST/Purrlody.exe" -I"$SFML/include" -L"$SFML/lib" -static \
    -lsfml-audio-s -lsfml-graphics-s -lsfml-window-s -lsfml-system-s \
    -lvorbisenc -lvorbisfile -lvorbis -logg -lFLAC -lfreetype -lharfbuzz \
    -lopengl32 -lwinmm -lgdi32 -lwininet -lole32 -lshell32 -ladvapi32

echo "== Files"
cp assets/fonts/Comfortaa.ttf "$DIST/assets/fonts/"
cp assets/sounds/* "$DIST/assets/sounds/"
cp assets/cat/rig.example.ini "$DIST/assets/cat/"
printf 'Put .mp3, .wav, .ogg or .flac files here for the built-in player\r\n(tray menu > Music source > Local playlist).\r\n' > "$DIST/assets/music/PUT MUSIC HERE.txt"
for f in LICENSE CREDITS.md packaging/THIRD_PARTY_NOTICES.txt packaging/README.txt; do
    # Windows line endings, so the text files read well in Notepad
    sed 's/\r$//; s/$/\r/' "$f" > "$DIST/$(basename "$f" .md)$( [ "${f##*.}" = md ] && echo .txt )"
done
mv "$DIST/LICENSE" "$DIST/LICENSE.txt"
cp packaging/itch/.itch.toml "$DIST/"   # Launch button in the itch app (Steam skips it)

echo "== Zip"
# Windows' own bsdtar writes standard zips with "/" separators (PowerShell 5.1's
# Compress-Archive writes "\", which breaks unzipping outside Windows and on itch.io)
"${WINTAR:-C:/Windows/System32/tar.exe}" -a -cf "dist/Purrlody-$VERSION-win64.zip" -C dist Purrlody

echo "Done: $DIST/ and dist/Purrlody-$VERSION-win64.zip"
