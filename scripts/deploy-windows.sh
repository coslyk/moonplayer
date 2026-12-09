#!/bin/bash
# Bundle MoonPlayer for Windows. Must be run inside the MSYS2 UCRT64 shell
# after building the project into build/.
set -euo pipefail

: "${MINGW_PREFIX:?must run inside the MSYS2 UCRT64 shell}"

cd "$(dirname "$0")/.."

BUNDLE=moonplayer
rm -rf "$BUNDLE"
mkdir -p "$BUNDLE"

# Copy binary files
cp build/src/moonplayer.exe "$BUNDLE/"
cp "$MINGW_PREFIX/bin/ffmpeg.exe" "$BUNDLE/"
cp src/scripts/update-parsers.ps1 "$BUNDLE/"

# Bundle hlsdl
curl -fLo hlsdl.7z https://github.com/coslyk/moonplayer/releases/download/hlsdl-0.27/hlsdl-0.27-883acbd-win32-static-xpmod-sse.7z
7z e hlsdl.7z -o"$BUNDLE" hlsdl.exe
rm -f hlsdl.7z

# Bundle Qt libraries, plugins and QML modules
WINDEPLOYQT=""
for cmd in windeployqt6 windeployqt; do
    if command -v "$cmd" > /dev/null 2>&1; then
        WINDEPLOYQT="$cmd"
        break
    fi
done
if [ -z "$WINDEPLOYQT" ]; then
    echo "windeployqt not found" >&2
    exit 1
fi
"$WINDEPLOYQT" --release --qmldir src/qml "$BUNDLE/moonplayer.exe"

# Point Qt at the deployed plugins and QML modules. Without this, Qt expects
# them under <app dir>/share/qt6/ instead of where windeployqt put them, and
# fails to find the QML modules at runtime.
cat > "$BUNDLE/qt.conf" <<'EOF'
[Paths]
Prefix = .
Plugins = .
QmlImports = qml
EOF

# Copy every non-system DLL the executables, Qt plugins and other DLLs depend
# on (libmpv, ffmpeg, OpenSSL, the MinGW runtime, ...).
declare -A copied=()
queue=()
while IFS= read -r -d '' file; do
    queue+=("$file")
done < <(find "$BUNDLE" -type f \( -name '*.exe' -o -name '*.dll' \) -print0)

while [ ${#queue[@]} -gt 0 ]; do
    target="${queue[0]}"
    queue=("${queue[@]:1}")
    while IFS= read -r dll; do
        name=$(basename "$dll")
        if [ -z "${copied[$name]:-}" ]; then
            copied[$name]=1
            cp -f "$dll" "$BUNDLE/"
            queue+=("$BUNDLE/$name")
        fi
    done < <(ldd "$target" 2>/dev/null | grep -oE "${MINGW_PREFIX}/bin/[^[:space:]]+\.dll" || true)
done
