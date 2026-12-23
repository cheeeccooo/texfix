#!/usr/bin/env bash
# Prova il Setup di macOS e Linux senza mani, in una cartella temporanea: installa, apre, ripara, disinstalla. La lancia la CI.
#   installer/prova.sh [programmi]     con i programmi da installare davvero (per esempio «pandoc»), solo in una macchina di prova
set -uo pipefail
cd "$(dirname "$0")/.."
work=$(mktemp -d)
log=$work/prova.txt
mounted=""
close() { [ -n "$mounted" ] && hdiutil detach -quiet "$mounted"; rm -rf "$work"; }
trap close EXIT
fail() { # in CI il motivo si legge anche senza aprire il registro
    tail -n 25 "$log"
    echo "::error title=Setup::$1%0A$(tail -n 12 "$log" | cut -c1-300 | sed 's/%/%25/g' | awk '{printf "%s%%0A", $0}')"
    exit 1
}
export TEXFIX_DATI=$work/dati TEXFIX_PREFERENZE=$work/preferenze.ini
unset QT_PLUGIN_PATH QML2_IMPORT_PATH QML_IMPORT_PATH LD_LIBRARY_PATH DYLD_FRAMEWORK_PATH DYLD_LIBRARY_PATH
desktop=$(xdg-user-dir DESKTOP 2>/dev/null || echo "$HOME/Desktop")
if [ "$(uname -s)" = Darwin ]; then
    mounted=$work/disco
    hdiutil attach -quiet -nobrowse -mountpoint "$mounted" build/Texfix-Setup.dmg || { mounted=""; echo "il .dmg non si apre" >"$log"; fail "dmg"; }
    setup=("$mounted/Installa Texfix.app/Contents/MacOS/Texfix")
    app=$work/qui/Texfix.app
    program=$app/Contents/MacOS/Texfix
    icon=$desktop/Texfix
    export QT_QPA_PLATFORM=cocoa                      # il pacchetto del Mac ha solo quella: serve uno schermo, e la CI lo ha
else
    setup=(sh build/Texfix-Setup.run)
    app=$work/qui/Texfix
    program=$app/bin/Texfix
    icon=$desktop/it.checco.texfix.desktop
    export QT_QPA_PLATFORM=offscreen
fi
[ -e "$icon" ] || [ -L "$icon" ] && { echo "Sulla scrivania c'è già Texfix: questa prova la toglierebbe"; exit 1; }

"${setup[@]}" --foto "$PWD/foto-Setup.png" >"$log" 2>&1 || fail "la finestra del Setup non si apre"
"${setup[@]}" --senza-finestre --cartella "$work/qui" ${1:+--programmi "$1"} >"$log" 2>&1 || fail "non installa"
[ -x "$program" ] || fail "manca il programma installato"
[ -e "$icon" ] || fail "manca l'icona sulla scrivania"
if [ "$(uname -s)" = Darwin ]; then codesign --verify --deep --strict "$app" >"$log" 2>&1 || fail "la firma non è più valida"
else
    find "$app" -type f \( -name '*.so*' -o -name Texfix \) -exec ldd {} + 2>/dev/null | grep "not found" | sort | uniq -c >"$log"
    echo "Librerie che qui mancano (del sistema): $(cat "$log")"
fi
"$program" --foto "$PWD/foto-Installato.png" >"$log" 2>&1 || fail "il programma installato non si apre"
[ -s foto-Installato.png ] || fail "nessuna foto del programma installato"
rm "$program"
"${setup[@]}" --senza-finestre >"$log" 2>&1 || fail "non ripara"
[ -x "$program" ] || fail "la riparazione non rimette il programma"
"${setup[@]}" --senza-finestre --disinstalla >"$log" 2>&1 || fail "non disinstalla"
[ ! -e "$app" ] || fail "la disinstallazione ha lasciato il programma"
[ ! -e "$icon" ] && [ ! -L "$icon" ] || fail "la disinstallazione ha lasciato l'icona"
echo "Il Setup va: installa, apre, ripara, disinstalla"
