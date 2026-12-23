#!/usr/bin/env bash
# Prepara macOS e Linux per sviluppare Texfix (chi lo usa soltanto scarica il Setup). Controlla che cosa c'è già (anche
# installato a mano o con un altro gestore di pacchetti), dice che cosa installerebbe e dove, e solo dopo la conferma
# installa ciò che manca, compila il programma (Release e Debug, in build/) e lancia le prove. Si può rilanciare quante
# volte si vuole.
set -euo pipefail
cd "$(dirname "$0")"

QT_VERSION=6.12.0
# aqtinstall al commit che conosce la disposizione dei file di Qt 6.11 e successivi (la 3.3.0 non la conosce)
AQT_SOURCE="git+https://github.com/miurahr/aqtinstall.git@5a49f2b391ae8ee1d3c0dd87f8b33c1d49a4deb7"
TOOLS="$PWD/.strumenti"

say() { printf '\n\033[1;33m==> %s\033[0m\n' "$*"; }
. installer/programmi.sh   # Git, TeX, Poppler, pandoc e Claude Code: le stesse regole del Setup
SUDO=""
[ "$(id -u)" -ne 0 ] && SUDO="sudo"

# Due giri sugli stessi passi: nel primo (plan=1) si descrivono, che cosa e dove; dopo la conferma si eseguono.
plan=1
steps=0
step() { # $1 che cosa, $2 dove, poi il comando
    local what=$1 where=$2
    shift 2
    if [ "$plan" = 1 ]; then
        steps=$((steps + 1))
        printf '  %d. %s\n     \033[2min: %s\033[0m\n' "$steps" "$what" "$where"
    else
        say "$what"
        "$@" || { echo "Non riuscito: $what"; exit 1; }
    fi
    return 0
}

cxx_ok() { { have c++ || have g++ || have clang++; } && { have make || have ninja; }; }
cmake_ok() { # CMake 3.21 o più recente
    have cmake || return 1
    local v; v=$(cmake --version 2>/dev/null || true)
    [[ $v =~ ([0-9]+)\.([0-9]+) ]] || return 1
    [ "${BASH_REMATCH[1]}" -gt 3 ] || { [ "${BASH_REMATCH[1]}" -eq 3 ] && [ "${BASH_REMATCH[2]}" -ge 21 ]; }
}
# Qt 6.8 o più recente, con QtPdf e Qt Quick: quello scaricato in .strumenti/qt, di Homebrew o del sistema
local_qt() { ls -d "$TOOLS"/qt/*/macos/lib/cmake/Qt6Pdf "$TOOLS"/qt/*/gcc_64/lib/cmake/Qt6Pdf "$TOOLS"/qt/*/gcc_arm64/lib/cmake/Qt6Pdf 2>/dev/null | head -n 1; }
qt_version_ok() { # $1: una cartella lib/cmake con Qt6Core e Qt6Pdf
    local v
    [ -d "$1/Qt6Core" ] && [ -d "$1/Qt6Pdf" ] && [ -d "$1/Qt6QuickControls2" ] || return 1
    v=$(cat "$1"/Qt6Core/Qt6CoreConfigVersion*.cmake 2>/dev/null | sed -n 's/^ *set(PACKAGE_VERSION "\([0-9.]*\)").*/\1/p' | head -n 1)
    [[ $v =~ ^6\.([0-9]+) ]] && [ "${BASH_REMATCH[1]}" -ge 8 ]
}
qt_ok() {
    [ -n "$(local_qt)" ] && return 0
    local d
    for d in "$(brew --prefix 2>/dev/null || echo /nessuno)/lib/cmake" /usr/lib/cmake /usr/lib/*-linux-gnu/cmake /usr/lib64/cmake; do
        qt_version_ok "$d" && return 0
    done
    return 1
}
tlmgr_add() { # $1: dove sta TeX Live (se non è ancora installato), poi i pacchetti
    local root s="" fallback=$1
    shift
    root=$(tlmgr_root) || root=""
    if [ -z "$root" ] && [ "$plan" = 0 ]; then return 1; fi
    if [ -n "$root" ] && [ ! -w "$root" ]; then s="$SUDO"; fi
    [ -z "$root" ] && s="$SUDO"
    # shellcheck disable=SC2086
    step "Pacchetti LaTeX che mancano: $*" "${root:-$fallback}/texmf-dist (con tlmgr${s:+, serve la password})" \
        $s tlmgr install "$@"
}
# Qt dal server di Qt, con aqtinstall in un ambiente Python suo: tutto dentro .strumenti, niente nel sistema
qt_download() { # $1: architettura di aqt (clang_64, linux_gcc_64, linux_gcc_arm64), $2 host
    step "Qt $QT_VERSION con QtPdf (circa 1 GB), scaricato con aqtinstall" "$TOOLS/qt" \
        bash -c "python3 -m venv '$TOOLS/aqt' && '$TOOLS/aqt/bin/pip' install --quiet '$AQT_SOURCE' &&
                 '$TOOLS/aqt/bin/aqt' install-qt $2 desktop $QT_VERSION $1 -m qtpdf -O '$TOOLS/qt'"
}

status() { if "$@" >/dev/null 2>&1; then printf '  \033[32mc'"'"'è\033[0m     %s\n' "$label"; else printf '  \033[31mmanca\033[0m   %s\n' "$label"; fi; }
show_status() {
    label="Compilatore C++" status cxx_ok
    label="CMake 3.21+" status cmake_ok
    label="Qt 6.8+ con QtPdf e Qt Quick" status qt_ok
    label="Git" status have git
    label="TeX (pdflatex)" status have pdflatex
    label="latexmk, synctex e pacchetti LaTeX (amsthm, tcolorbox, TikZ, ...)" status test -z "$(tex_missing)"
    label="Poppler (pdftoppm, pdfunite, pdfseparate)" status pdftoppm_ok
    label="Claude Code" status have claude
    label="pandoc (legge i .docx, .odt, .rtf con figure, tabelle e formule)" status have pandoc
}

install_macos() {
    if ! xcode-select -p >/dev/null 2>&1; then
        step "Strumenti da riga di comando di Xcode (compilatore C++ e git)" \
            "/Library/Developer/CommandLineTools (si apre una finestra di macOS)" bash -c 'xcode-select --install || true'
        if [ "$plan" = 0 ]; then
            echo "Completa l'installazione nella finestra che si è aperta, poi rilancia ./install.sh"
            exit 1
        fi
    fi
    # Homebrew solo se serve per qualcosa che manca
    local brew_pkgs="" need_tex=0 prefix
    cmake_ok || brew_pkgs="$brew_pkgs cmake"
    qt_ok || brew_pkgs="$brew_pkgs qtbase qtdeclarative qtwebengine"
    pdftoppm_ok || brew_pkgs="$brew_pkgs poppler"
    have pandoc || brew_pkgs="$brew_pkgs pandoc"
    have pdflatex || need_tex=1
    if have brew; then prefix=$(brew --prefix)
    elif [ "$(uname -m)" = arm64 ]; then prefix=/opt/homebrew
    else prefix=/usr/local
    fi
    if [ -n "$brew_pkgs" ] || [ "$need_tex" = 1 ]; then
        if ! have brew; then
            step "Homebrew (serve per installare il resto)" "$prefix" \
                bash -c '/bin/bash -c "$(curl -fsSL https://raw.githubusercontent.com/Homebrew/install/HEAD/install.sh)"'
            [ "$plan" = 0 ] && for b in /opt/homebrew/bin/brew /usr/local/bin/brew; do [ -x "$b" ] && eval "$("$b" shellenv)" && break; done
        fi
        # shellcheck disable=SC2086
        [ -n "$brew_pkgs" ] && step "Con Homebrew:$brew_pkgs" "$prefix" brew install $brew_pkgs
        if [ "$need_tex" = 1 ]; then
            # BasicTeX (circa 100 MB) più i pacchetti che servono, invece dei 5 GB di MacTeX
            step "TeX Live in versione BasicTeX (circa 100 MB, serve la password)" \
                "/usr/local/texlive/<anno>basic, comandi in /Library/TeX/texbin" \
                bash -c "brew install --cask basictex && $SUDO /Library/TeX/texbin/tlmgr update --self"
            add_path /Library/TeX/texbin
        fi
    fi
    local missing; missing=$(tex_missing)
    if [ -n "${missing// /}" ]; then
        # shellcheck disable=SC2086
        tlmgr_add "/usr/local/texlive/<anno>basic" $missing ||
            echo "Non riesco ad aggiungere a questo TeX i pacchetti: $missing. Installali con il gestore della tua distribuzione TeX."
    fi
    return 0
}

install_linux() {
    local mgr pkgs=""
    mgr=$(package_manager)
    # Qt della distribuzione se è abbastanza nuovo (Debian 13, Ubuntu 25.04, Fedora, Arch); se no lo si scarica
    local qt_from=system
    if ! qt_ok && [ "$mgr" = apt ]; then
        local v; v=$(apt-cache policy qt6-base-dev 2>/dev/null | sed -n 's/^ *Candidate: *\([0-9]*:\)\{0,1\}\([0-9.]*\).*/\2/p')
        [[ $v =~ ^6\.([0-9]+) ]] && [ "${BASH_REMATCH[1]}" -ge 8 ] || qt_from=download
    fi
    cxx_ok || pkgs="$pkgs $(pkg_for "$mgr" cxx)"
    cmake_ok || pkgs="$pkgs $(pkg_for "$mgr" cmake)"
    have git || pkgs="$pkgs $(pkg_for "$mgr" git)"
    have curl || have claude || pkgs="$pkgs $(pkg_for "$mgr" curl)" # per l'installer di Claude Code
    pdftoppm_ok || pkgs="$pkgs $(pkg_for "$mgr" poppler)"
    have pandoc || pkgs="$pkgs $(pkg_for "$mgr" pandoc)"
    if ! qt_ok; then
        if [ "$qt_from" = system ]; then pkgs="$pkgs $(pkg_for "$mgr" qt)"; else pkgs="$pkgs $(pkg_for "$mgr" qtdownload)"; fi
    fi
    have pdflatex || pkgs="$pkgs $(pkg_for "$mgr" tex)"

    # Pacchetti LaTeX singoli che mancano a un TeX già presente
    local tex_pkgs=""
    if have pdflatex; then
        tex_pkgs=$(tex_missing)
        if [ -n "${tex_pkgs// /}" ] && ! tlmgr_root >/dev/null; then
            # TeX della distribuzione: i pacchetti LaTeX arrivano dal gestore di sistema
            pkgs="$pkgs $(pkg_for "$mgr" tex)"
            tex_pkgs=""
        fi
    fi

    # shellcheck disable=SC2086
    pkgs=$(echo $pkgs | tr ' ' '\n' | awk 'NF && !seen[$0]++' | tr '\n' ' ')
    pkgs=${pkgs% }
    if [ -n "$pkgs" ]; then
        if [ -z "$mgr" ]; then
            echo "  Gestore di pacchetti non riconosciuto: installa a mano ciò che manca ($pkgs),"
            echo "  poi rilancia ./install.sh"
            exit 1
        fi
        case $mgr in
            apt) step "Pacchetti di sistema (apt): $pkgs" "/usr (con sudo)" bash -c "$SUDO apt-get update && $SUDO apt-get install -y $pkgs" ;;
            dnf) step "Pacchetti di sistema (dnf): $pkgs" "/usr (con sudo)" bash -c "$SUDO dnf install -y $pkgs" ;;
            pacman) step "Pacchetti di sistema (pacman): $pkgs" "/usr (con sudo)" bash -c "$SUDO pacman -S --needed --noconfirm $pkgs" ;;
        esac
    fi
    if ! qt_ok && [ "$qt_from" = download ]; then
        case "$(uname -m)" in
            aarch64 | arm64) qt_download linux_gcc_arm64 linux_arm64 ;;
            *) qt_download linux_gcc_64 linux ;;
        esac
    fi
    # shellcheck disable=SC2086
    if [ -n "${tex_pkgs// /}" ]; then tlmgr_add /usr/local/texlive $tex_pkgs; fi
    if [ "$plan" = 0 ] && ! cmake_ok; then
        echo "La CMake del sistema è più vecchia della 3.21: installane una recente (per esempio 'pip install --user cmake')"
        echo "e rilancia ./install.sh"
        exit 1
    fi
    return 0
}

install_all() {
    case "$(uname -s)" in
        Darwin) install_macos ;;
        Linux) install_linux ;;
        *) echo "Sistema non supportato da questo script: su Windows usa install.cmd"; exit 1 ;;
    esac
    if ! have claude; then
        step "Claude Code (installer ufficiale)" "$HOME/.local/bin/claude" bash -c 'curl -fsSL https://claude.ai/install.sh | bash'
        add_path "$HOME/.local/bin"
    fi
}

say "Controllo che cosa c'è già"
show_status

say "Che cosa farei"
install_all
[ "$steps" = 0 ] && echo "  Non manca niente: non installo nulla."
echo "  $((steps + 1)). Compilo Texfix, Release e Debug, e lancio le prove del motore (qualche minuto)"
printf '     \033[2min: %s/build/Release e %s/build/Debug\033[0m\n' "$PWD" "$PWD"

printf '\nProcedo? [s/N] '
answer=""
read -r answer || true
case "$answer" in
    s | S | si | Si | sì | Sì | y | Y | yes) ;;
    *) echo "Non ho toccato niente."; exit 0 ;;
esac

plan=0
install_all

# Prima c'era una sola cartella di lavoro di CMake, direttamente in build/: via tutto quello che non è
# build/cmake, build/Release e build/Debug
if [ -f build/CMakeCache.txt ]; then
    find build -mindepth 1 -maxdepth 1 ! -name cmake ! -name Release ! -name Debug -exec rm -rf {} +
fi
for config in Release Debug; do
    say "Compilo Texfix ($config)"
    # Qt appena arrivato: la configurazione di prima puntava altrove
    cache=build/cmake/$config/CMakeCache.txt
    if [ -n "$(local_qt)" ] && [ -f "$cache" ] && ! grep -q "$TOOLS/qt" "$cache"; then rm -f "$cache"; fi
    ./build.sh "$config"
done
say "Le prove del motore"
build/Release/texfix_tests -silent || echo "Qualche prova non è passata: il programma si apre lo stesso, ma dimmelo."

say "Riepilogo"
show_status
echo
echo "Per aprire Texfix: ./avvia.sh [cartella]"
echo "Se non l'hai mai fatto, apri un terminale e lancia 'claude' una volta per fare il login."
