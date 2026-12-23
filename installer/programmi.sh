#!/usr/bin/env bash
# I programmi che Texfix usa su macOS e Linux (Git, TeX, Poppler, pandoc, Claude Code): che cosa c'è e come si installa ciò
# che manca. Lo carica install.sh e lo lancia il Setup (src/app/Setup.cpp), che ne legge le righe come quelle di programmi.ps1:
#   programmi.sh --elenca                 chiave|1 o 0 (c'è o manca)|nome
#   programmi.sh --installa "tex git"     @@percentuale|che cosa fa|secondi che mancano;  !!nome  se non è riuscito
# La bash del Mac è la 3.2: niente array associativi.

have() { command -v "$1" >/dev/null 2>&1; }
# Strumenti già installati ma fuori dal PATH di questo terminale (Homebrew, TeX Live, Claude Code)
add_path() { [ -d "$1" ] && case ":$PATH:" in *":$1:"*) ;; *) PATH="$PATH:$1" ;; esac; return 0; }
refresh_path() {
    local d newest
    for d in "$HOME/.local/bin" /opt/homebrew/bin /usr/local/bin /Library/TeX/texbin; do add_path "$d"; done
    newest=$(ls -d /usr/local/texlive/*/bin/* 2>/dev/null | sort -r | head -n 1 || true)
    [ -n "$newest" ] && add_path "$newest"
    export PATH
}
refresh_path

# Su un Mac senza gli strumenti di Xcode /usr/bin/git c'è, ma apre solo la finestra per installarli
git_ok() { have git && { [ "$(uname -s)" != Darwin ] || [ "$(command -v git)" != /usr/bin/git ] || xcode-select -p >/dev/null 2>&1; }; }
pdftoppm_ok() { have pdftoppm && have pdfunite && have pdfseparate; }
# File LaTeX che usano Texfix e lo stile «styles», ciascuno con il pacchetto TeX Live che lo contiene
TEX_FILES="amsthm.sty:amscls amssymb.sty:amsfonts mathtools.sty:mathtools cleveref.sty:cleveref hyperref.sty:hyperref
           italian.ldf:babel-italian tikz.sty:pgf pgfplots.sty:pgfplots varwidth.sty:varwidth preview.sty:preview
           tcolorbox.sty:tcolorbox environ.sty:environ trimspaces.sty:trimspaces tikzfill.image.sty:tikzfill pdfcol.sty:pdfcol
           enumitem.sty:enumitem titlesec.sty:titlesec fancyhdr.sty:fancyhdr stackengine.sty:stackengine
           listofitems.sty:listofitems cancel.sty:cancel contour.sty:contour truncate.sty:truncate microtype.sty:microtype
           caption.sty:caption float.sty:float bm.sty:tools raleway.sty:raleway plex-serif.sty:plex fontaxes.sty:fontaxes
           mweights.sty:mweights ly1enc.def:ly1 bookmark.sty:bookmark geometry.sty:geometry ecrm1000.tfm:ec
           aliascnt.sty:aliascnt siunitx.sty:siunitx csquotes.sty:csquotes mylatexformat.ltx:mylatexformat"
tex_missing() { # pacchetti TeX Live che mancano, separati da spazi
    local out="" pair found="" names=""
    for pair in $TEX_FILES; do names="$names ${pair%%:*}"; done
    # una domanda sola per tutti i file: kpsewhich risponde con i percorsi di quelli che trova
    # shellcheck disable=SC2086
    have kpsewhich && found=" $(kpsewhich $names 2>/dev/null | tr -d '\r' | sed 's|.*/||' | tr '\n' ' ')" || true
    for pair in $TEX_FILES; do
        case "$found" in *" ${pair%%:*} "*) ;; *) out="$out ${pair##*:}" ;; esac
    done
    have latexmk || out="$out latexmk"
    have synctex || out="$out synctex"
    echo "${out# }"
}
tex_ok() { have pdflatex && [ -z "$(tex_missing)" ]; }
# TeX Live installato dal suo installer (MacTeX, BasicTeX, install-tl): i pacchetti si aggiungono con tlmgr.
# Quello delle distribuzioni Linux invece si aggiorna con il gestore di pacchetti.
tlmgr_root() {
    have tlmgr && have kpsewhich || return 1
    local root; root=$(kpsewhich -var-value SELFAUTOPARENT 2>/dev/null)
    [ -f "$root/tlpkg/texlive.tlpdb" ] && echo "$root"
}

package_manager() { # apt, dnf, pacman, o niente
    if have apt-get; then echo apt; elif have dnf; then echo dnf; elif have pacman; then echo pacman; fi
}
pkg_for() { # $1: il gestore, $2: che cosa serve
    case "$1:$2" in
        :cxx) echo compilatore-C++ ;; :cmake) echo CMake-3.21+ ;; :tex) echo TeX-Live ;; :poppler) echo Poppler ;;
        :qt) echo Qt-6.8+-con-QtPdf ;; :*) echo "$2" ;;
        apt:cxx) echo build-essential ;; dnf:cxx) echo "gcc-c++ make" ;; pacman:cxx) echo base-devel ;;
        *:cmake) echo cmake ;; *:git) echo git ;; *:curl) echo curl ;; *:pandoc) echo pandoc ;;
        apt:poppler | dnf:poppler) echo poppler-utils ;; pacman:poppler) echo poppler ;;
        apt:qt) echo "qt6-base-dev qt6-declarative-dev qt6-pdf-dev libgl-dev qml6-module-qtquick qml6-module-qtquick-controls
                     qml6-module-qtquick-layouts qml6-module-qtquick-templates qml6-module-qtquick-dialogs qml6-module-qtquick-effects
                     qml6-module-qtquick-window qml6-module-qtqml-models qml6-module-qtqml-workerscript qml6-module-qtcore" ;;
        dnf:qt) echo "qt6-qtbase-devel qt6-qtdeclarative-devel qt6-qtpdf-devel" ;;
        pacman:qt) echo "qt6-base qt6-declarative qt6-webengine" ;;
        # per il Qt scaricato: Python per aqtinstall e le librerie che il suo xcb vuole
        apt:qtdownload) echo "python3-venv libgl-dev libegl1 libxkbcommon-x11-0 libxcb-cursor0 libxcb-icccm4 libxcb-image0
                              libxcb-keysyms1 libxcb-randr0 libxcb-render-util0 libxcb-shape0 libxcb-xinerama0 libxcb-xkb1
                              libfontconfig1 libdbus-1-3 libnss3" ;;
        apt:tex) echo "texlive-latex-extra texlive-pictures texlive-fonts-extra texlive-lang-italian texlive-extra-utils texlive-science latexmk" ;;
        dnf:tex) echo "texlive-scheme-medium latexmk" ;;
        pacman:tex) echo "texlive-basic texlive-latex texlive-latexrecommended texlive-latexextra texlive-pictures texlive-fontsrecommended texlive-fontsextra texlive-langitalian texlive-mathscience texlive-binextra" ;;
    esac
}

# ---------------------------------------------------------------- da qui: ciò che fa quando lo lancia il Setup
KEYS="git tex poppler pandoc claude"
program_name() {
    case $1 in
        git) echo "Git (version control)" ;;
        tex) echo "TeX Live, con i pacchetti LaTeX che servono" ;;
        poppler) echo "Poppler (pagine dei PDF)" ;;
        pandoc) echo "pandoc (legge i .docx, .odt, .rtf)" ;;
        claude) echo "Claude Code (l'agente)" ;;
    esac
}
program_ok() {
    case $1 in git) git_ok ;; tex) tex_ok ;; poppler) pdftoppm_ok ;; *) have "$1" ;; esac
}

# Con i diritti di amministratore: su Linux la password la chiede il sistema (polkit), sul Mac una finestra di macOS
as_root() {
    if [ "$(id -u)" = 0 ]; then "$@"
    elif sudo -n true 2>/dev/null; then sudo "$@"
    elif [ "$(uname -s)" = Darwin ]; then sudo -A "$@"
    elif have pkexec; then pkexec "$@"
    else echo "Servono i diritti di amministratore, e pkexec non c'è"; return 1
    fi
}

# L'avanzamento: ogni passo è una parte uguale del tutto
step_done=0 step_of=1 step_name=""
tell() { # $1 quanto è fatto di questo passo (0-100), $2 che cosa, $3 secondi che mancano
    echo "@@$(((100 * step_done + $1) / step_of))|$2|${3:-}"
}
seconds() { # 01:30 -> 90
    local n=0 x
    for x in ${1//:/ }; do n=$((60 * n + 10#$x)); done
    echo "$n"
}
# Ciò che scrivono i programmi diventa avanzamento: tlmgr «[2/9, 00:03/00:20]», apt con Status-Fd «pmstatus:nome:12.5:…»,
# dnf e pacman «(3/120)» o «[ 3/120]». Senza una stima loro, quella dal tempo passato
follow() { # $1 e $2: da dove a dove va questa parte del passo (0-100)
    local from=$1 to=$2 line part best=0 what left start=$SECONDS
    local tl='\[ *([0-9]+)/([0-9]+), *([0-9:?]+)/([0-9:?]+)\]' count='[[(] *([0-9]+)/([0-9]+) *[])]'
    while IFS= read -r line; do
        echo "$line" >&2
        what=$step_name left=""
        if [[ $line =~ $tl ]]; then
            part=$((100 * 10#${BASH_REMATCH[1]} / 10#${BASH_REMATCH[2]}))
            what="$step_name: pacchetto ${BASH_REMATCH[1]} di ${BASH_REMATCH[2]}"
            case "${BASH_REMATCH[3]}${BASH_REMATCH[4]}" in *\?*) ;; *) left=$(($(seconds "${BASH_REMATCH[4]}") - $(seconds "${BASH_REMATCH[3]}"))) ;; esac
        elif [[ $line =~ ^dlstatus:[^:]*:([0-9]+) ]]; then part=$((10#${BASH_REMATCH[1]} * 2 / 5))
        elif [[ $line =~ ^pmstatus:[^:]*:([0-9]+) ]]; then part=$((40 + 10#${BASH_REMATCH[1]} * 3 / 5))
        elif [[ $line =~ $count ]] && [ "$((10#${BASH_REMATCH[2]}))" -gt 0 ]; then part=$((100 * 10#${BASH_REMATCH[1]} / 10#${BASH_REMATCH[2]}))
        else continue
        fi
        [ "$part" -gt 100 ] && part=100
        [ "$part" -lt "$best" ] && part=$best
        best=$part
        if [ -z "$left" ] && [ "$part" -ge 5 ] && [ $((SECONDS - start)) -ge 5 ]; then left=$(((SECONDS - start) * (100 - part) / part)); fi
        [ -n "$left" ] && [ "$left" -lt 0 ] && left=0
        tell $((from + (to - from) * part / 100)) "$what" "$left"
    done
    return 0
}

tlmgr_missing() { # i pacchetti LaTeX che mancano a un TeX Live con tlmgr; $1: da dove parte nel passo
    local missing root run=""
    missing=$(tex_missing)
    [ -z "$missing" ] && return 0
    root=$(tlmgr_root) || return 1
    [ -w "$root" ] || run=as_root
    # un tlmgr più vecchio dell'archivio non installa niente. Una volta sola con i diritti: una password sola
    # shellcheck disable=SC2086
    $run env "PATH=$PATH" sh -c 'tlmgr update --self; tlmgr install "$@"' sh $missing 2>&1 | follow "$1" 100
}
ensure_brew() {
    local b
    if ! have brew; then
        # installa anche gli strumenti di Xcode, e con loro git
        NONINTERACTIVE=1 /bin/bash -c "$(curl -fsSL https://raw.githubusercontent.com/Homebrew/install/HEAD/install.sh)" 2>&1 | follow 0 50
        refresh_path
    fi
    for b in /opt/homebrew/bin/brew /usr/local/bin/brew; do if [ -x "$b" ]; then eval "$("$b" shellenv)"; return 0; fi; done
    have brew
}
install_claude() { curl -fsSL https://claude.ai/install.sh | bash; }

install_macos() { # $@: le chiavi
    local key
    export HOMEBREW_NO_ENV_HINTS=1 NONINTERACTIVE=1
    ASKPASS=$(mktemp "${TMPDIR:-/tmp}/texfix-password.XXXXXX")
    trap 'rm -f "$ASKPASS"' EXIT
    cat >"$ASKPASS" <<'S'
#!/bin/sh
exec osascript -e 'display dialog "Per installare i programmi che mancano serve la password con cui accedi a questo Mac." with title "Installazione di Texfix" default answer "" with hidden answer with icon caution' -e 'text returned of result'
S
    chmod 700 "$ASKPASS"
    export SUDO_ASKPASS="$ASKPASS"
    step_of=$#
    for key in "$@"; do
        step_name=$(program_name "$key")
        tell 0 "$step_name"
        case $key in
            claude) install_claude ;;
            git) ensure_brew && { git_ok || brew install git; } ;;
            tex)
                if ! have pdflatex; then
                    # BasicTeX (circa 100 MB) più i pacchetti che servono, invece dei 5 GB di MacTeX
                    ensure_brew && brew install --cask basictex
                    refresh_path
                fi
                tlmgr_missing 50 ;;
            *) ensure_brew && brew install "$key" ;;
        esac
        refresh_path
        step_done=$((step_done + 1))
    done
}
install_linux() {
    local mgr key packages="" steps="" list
    mgr=$(package_manager)
    # tutto ciò che viene dal sistema in una volta sola: una password sola
    for key in "$@"; do
        case $key in
            claude) have curl || packages="$packages $(pkg_for "$mgr" curl)"; steps="$steps claude" ;;
            tex) if have pdflatex && tlmgr_root >/dev/null; then steps="$steps tex"; else packages="$packages $(pkg_for "$mgr" tex)"; fi ;;
            *) packages="$packages $(pkg_for "$mgr" "$key")" ;;
        esac
    done
    [ -n "$packages" ] && steps="sistema$steps"
    # shellcheck disable=SC2086
    set -- $steps
    step_of=$#
    for key in "$@"; do
        step_name=$(program_name "$key")
        [ "$key" = sistema ] && step_name="Pacchetti del sistema"
        tell 0 "$step_name"
        # shellcheck disable=SC2086
        case $key in
            claude) install_claude ;;
            tex) tlmgr_missing 0 ;;
            sistema)
                list=$(echo $packages)
                case $mgr in
                    apt) as_root sh -c "export DEBIAN_FRONTEND=noninteractive; apt-get update; apt-get install -y -o APT::Status-Fd=1 $list" 2>&1 | follow 0 100 ;;
                    dnf) as_root dnf install -y $list 2>&1 | follow 0 100 ;;
                    pacman) as_root pacman -S --needed --noconfirm $list 2>&1 | follow 0 100 ;;
                    *) echo "Gestore di pacchetti non riconosciuto" ;;
                esac ;;
        esac
        refresh_path
        step_done=$((step_done + 1))
    done
}

if [ "${BASH_SOURCE[0]}" = "$0" ]; then
    case "${1:-}" in
        --elenca)
            for k in $KEYS; do if program_ok "$k"; then echo "$k|1|$(program_name "$k")"; else echo "$k|0|$(program_name "$k")"; fi; done ;;
        --installa)
            wanted=""
            for k in $KEYS; do case " ${2:-} " in *" $k "*) program_ok "$k" || wanted="$wanted $k" ;; esac; done
            if [ -n "$wanted" ]; then
                # shellcheck disable=SC2086
                if [ "$(uname -s)" = Darwin ]; then install_macos $wanted; else install_linux $wanted; fi
                for k in $wanted; do program_ok "$k" || echo "!!$(program_name "$k")"; done
            fi
            echo "@@100|Fatto|" ;;
        *) echo "programmi.sh --elenca, o --installa \"tex git\""; exit 1 ;;
    esac
fi
