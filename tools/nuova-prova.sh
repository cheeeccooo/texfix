#!/bin/sh
# Ricrea da zero il progetto di prova della nuova Texfix (../prova-texfix-nuovo, o la cartella data): un progetto
# vuoto con lo stile «styles» della libreria.
#   tools/nuova-prova.sh [cartella]
set -e
HERE="$(cd "$(dirname "$0")/.." && pwd)"
P="${1:-$(dirname "$HERE")/prova-texfix-nuovo}"
case "$P" in *prova*) ;; *) echo "per prudenza la cartella deve contenere «prova» nel nome: $P"; exit 1;; esac
app() { # dove build.sh (o build.cmd) mette il programma
    for a in Texfix.app/Contents/MacOS/Texfix Texfix.exe Texfix; do [ -f "$HERE/build/Release/$a" ] && { echo "$HERE/build/Release/$a"; return; }; done
    return 0
}
[ -n "$(app)" ] || case "$(uname -s)" in MINGW* | MSYS*) cmd //c "$(cygpath -w "$HERE/build.cmd")" ;; *) "$HERE/build.sh" ;; esac
rm -rf "$P"
GESTI="nuovo $P; libreria styles"
# preferenze a parte: il progetto di prova non entra fra i recenti veri
TEXFIX_PREFERENZE="${TMPDIR:-/tmp}/texfix-prova.ini" "$(app)" --foto "${TMPDIR:-/tmp}/texfix-prova.png" --gesti "$GESTI" >/dev/null
echo "progetto di prova pronto in $P"
