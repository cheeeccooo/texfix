#!/bin/sh
# Configura (la prima volta) e compila Texfix su macOS e Linux. Come build.cmd su Windows.
#   ./build.sh [release|debug]                   compila (se non dici quale: release)
#   ./build.sh [release|debug] prove [prova…]    compila e lancia le prove del motore
#   ./build.sh misure [--scrivi]                 compila e misura i tempi di ciò che l'interfaccia rifà spesso
#   ./build.sh setup                             compila e crea il Setup: build/Texfix-Setup.dmg, o .run su Linux
#   ./build.sh [release|debug] avvia [cartella]  compila e apre il programma
# Il programma finisce in build/Release o build/Debug, le cartelle di lavoro di CMake in build/cmake.
set -e
cd "$(dirname "$0")"
config=Release
case "$1" in
    release | Release) shift ;;
    debug | Debug) config=Debug; shift ;;
esac
case "$1" in
    "" | prove | avvia) ;;
    setup) [ "$config" = Release ] || { echo "Il Setup si fa solo in release: ./build.sh setup"; exit 1; } ;;
    misure) [ "$config" = Release ] || { echo "Le misure valgono solo in release: ./build.sh misure"; exit 1; } ;;
    *) echo "Non conosco «$1»: ./build.sh [release|debug] [prove|misure|setup|avvia]"; exit 1 ;;
esac
tree=build/cmake/$config
out=build/$config
# Dove sta Qt: quello indicato con TEXFIX_QT, quello scaricato da install.sh in .strumenti/qt, o quello di Homebrew, o quello del sistema
qt_prefix() {
    [ -n "$TEXFIX_QT" ] && { echo "$TEXFIX_QT"; return; }
    for d in .strumenti/qt/*/macos .strumenti/qt/*/gcc_64 .strumenti/qt/*/gcc_arm64; do
        [ -d "$d/lib/cmake/Qt6" ] && { echo "$PWD/$d"; return; }
    done
    command -v brew >/dev/null 2>&1 && brew --prefix
    return 0
}
if [ ! -f "$tree/CMakeCache.txt" ]; then
    prefix=$(qt_prefix)
    cmake -S . -B "$tree" -DCMAKE_BUILD_TYPE="$config" ${prefix:+-DCMAKE_PREFIX_PATH="$prefix"}
fi
# al massimo 4 processi: una build da zero con di più blocca un Mac da 8 GB
cpus=$(sysctl -n hw.ncpu 2>/dev/null || nproc 2>/dev/null || echo 4)
JOBS="${TEXFIX_JOBS:-$([ "$cpus" -gt 4 ] && echo 4 || echo "$cpus")}"
cmake --build "$tree" --parallel "$JOBS"
case "$1" in
    prove) shift; exec "$out/texfix_tests" "$@" ;;
    setup) exec installer/pacchetto.sh ;;
    misure) shift; exec "$out/texfix_bench" "$@" ;;
    avvia)
        shift
        if [ -d "$out/Texfix.app" ]; then exec "$out/Texfix.app/Contents/MacOS/Texfix" "$@"; fi
        exec "$out/Texfix" "$@" ;;
esac
