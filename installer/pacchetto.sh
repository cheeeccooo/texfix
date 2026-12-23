#!/usr/bin/env bash
# Fa il Setup di macOS e Linux da Texfix già compilato in Release: lo chiama «./build.sh setup». Dentro c'è Texfix con le sue
# librerie di Qt; aperto come Setup, è Texfix stesso che si copia dove si sceglie (src/app/Setup.cpp).
#   macOS   build/Texfix-Setup.dmg   con «Installa Texfix.app»
#   Linux   build/Texfix-Setup.run   uno script seguito da un archivio, che si apre in una cartella temporanea
set -euo pipefail
cd "$(dirname "$0")/.."
tree=build/cmake/Release
stage=build/setup
rm -rf "$stage"
mkdir -p "$stage"

if [ "$(uname -s)" = Darwin ]; then
    cmake --install "$tree" --component pacchetto --prefix "$PWD/$stage" >/dev/null
    app="$stage/Installa Texfix.app"                    # con questo nome Texfix sa di essere il Setup
    mv "$stage/Texfix.app" "$app"
    rm -rf "$stage/lib" "$stage/plugins" "$stage/qml"   # sul Mac sta tutto dentro l'app
    # la versione di macOS che serve: la più alta fra la nostra e quella di Qt
    min=$(otool -l "$app/Contents/MacOS/Texfix" "$app/Contents/Frameworks/QtCore.framework/QtCore" | awk '/ minos /{print $2}' | sort -V | tail -n 1)
    plutil -replace LSMinimumSystemVersion -string "$min" "$app/Contents/Info.plist"
    # firmata senza un certificato: basta perché macOS la apra, ma la prima volta chiede conferma
    codesign --force --deep --sign - "$app"
    codesign --verify --deep --strict "$app"
    out=build/Texfix-Setup.dmg
    for i in 1 2 3 4; do                                # a volte il disco è ancora occupato
        hdiutil create -quiet -ov -volname "Texfix" -srcfolder "$stage" -format UDZO "$out" && break
        [ "$i" = 4 ] && exit 1
        sleep 5
    done
else
    command -v patchelf >/dev/null || { echo "Manca patchelf: installalo con il gestore di pacchetti"; exit 1; }
    dir=$PWD/$stage/Texfix
    cmake --install "$tree" --component pacchetto --prefix "$dir" >/dev/null
    qt=$(sed -n 's|^Qt6_DIR:[A-Z]*=\(.*\)/lib/.*cmake/Qt6$|\1|p' "$tree/CMakeCache.txt")
    # per ogni tipo di schermo, e senza schermo per le prove
    for p in "$qt"/plugins/platforms/libq{xcb,offscreen,wayland}*.so; do [ -f "$p" ] && cp -n "$p" "$dir/plugins/platforms/"; done
    for d in xcbglintegrations wayland-shell-integration wayland-graphics-integration-client wayland-decoration-client; do
        [ -d "$qt/plugins/$d" ] && { mkdir -p "$dir/plugins/$d"; cp -n "$qt/plugins/$d"/*.so "$dir/plugins/$d/"; }
    done
    # Le librerie di Qt di cui queste hanno bisogno, e quelle di xcb e di OpenGL che un sistema può non
    # avere. Finché non se ne aggiungono più
    mkdir -p "$dir/lib"
    extra='/libxcb-(cursor|icccm|image|keysyms|render-util|util|xinerama|xkb)\.|/libxkbcommon|/libOpenGL\.'
    while :; do
        before=$(ls "$dir/lib" | wc -l)
        while read -r lib; do
            case $lib in "$qt"/lib/*) ;; *) echo "$lib" | grep -qE "$extra" || continue ;; esac
            [ -e "$dir/lib/$(basename "$lib")" ] || cp -L "$lib" "$dir/lib/"
        done < <(find "$dir" -type f \( -name '*.so*' -o -name Texfix \) -print0 | LD_LIBRARY_PATH="$qt/lib" xargs -0 ldd 2>/dev/null | awk '$2 == "=>" && $3 ~ /^\// {print $3}' | sort -u)
        [ "$(ls "$dir/lib" | wc -l)" = "$before" ] && break
    done
    for lib in "$dir"/lib/libx*; do patchelf --set-rpath '$ORIGIN' "$lib"; done
    find "$dir" -type f \( -name '*.so*' -o -name Texfix \) -exec strip --strip-unneeded {} + 2>/dev/null || true
    out=build/Texfix-Setup.run
    cat >"$out" <<'S'
#!/bin/sh
# Il Setup di Texfix per Linux: sh Texfix-Setup.run. Installa, aggiorna, ripara o disinstalla, nella tua cartella e senza
# diritti di amministratore. Senza finestre: --senza-finestre [--cartella D] [--programmi "git tex"] [--disinstalla]
set -e
cache=${XDG_CACHE_HOME:-$HOME/.cache}
mkdir -p "$cache"
dir=$(mktemp -d "$cache/texfix-setup.XXXXXX")
trap 'rm -rf "$dir"' EXIT
trap 'exit 1' HUP INT TERM
sed '1,/^#ARCHIVIO$/d' "$0" | tar -xzf - -C "$dir"
# Le librerie che ogni desktop ha non sono nel pacchetto: se ne manca una, dirlo invece di un errore incomprensibile
missing=$(ldd "$dir/Texfix/bin/Texfix" "$dir"/Texfix/lib/*.so* "$dir/Texfix/plugins/platforms/libqxcb.so" 2>/dev/null | awk '/not found/ {print $1}' | sort -u | tr '\n' ' ')
[ -z "$missing" ] || echo "A questo sistema mancano delle librerie: $missing" >&2
r=0
"$dir/Texfix/bin/Texfix" --setup "$@" || r=$?
exit $r
#ARCHIVIO
S
    tar -C "$stage" -czf - Texfix >>"$out"
    chmod +x "$out"
fi
rm -rf "$stage"
ls -lh "$out"
