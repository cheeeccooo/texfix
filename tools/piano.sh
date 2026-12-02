#!/bin/sh
# La vista di PIANO.md come lista da spuntare: in cima ciò che resta da fare, in fondo e sbiadito ciò che è fatto, a ogni
# livello. Scrive build/piano.html (con pandoc); la pagina aperta nel browser si rilegge da sé ogni pochi secondi.
#   tools/piano.sh          rifà la vista
#   tools/piano.sh --apri   rifà la vista e la apre
set -e
cd "$(dirname "$0")/.."
mkdir -p build
css=build/piano.css
cat > "$css" <<'CSS'
:root { color-scheme: light dark; --fg: #1d1d1f; --bg: #ffffff; --muted: #6e6e73; --line: #e5e5ea; --accent: #2f6fde; }
@media (prefers-color-scheme: dark) { :root { --fg: #e8e8ea; --bg: #1c1c1e; --muted: #98989d; --line: #38383a; --accent: #6ea0ff; } }
body { font: 15px/1.5 -apple-system, "Segoe UI", system-ui, sans-serif; color: var(--fg); background: var(--bg);
       max-width: 980px; margin: 0 auto; padding: 24px 16px 80px; }
h1 { font-size: 26px; } h2 { font-size: 19px; margin-top: 2em; border-bottom: 1px solid var(--line); padding-bottom: 4px; }
code { font-size: 13px; background: color-mix(in srgb, var(--fg) 8%, transparent); padding: 1px 4px; border-radius: 4px; }
table { border-collapse: collapse; } td, th { border: 1px solid var(--line); padding: 4px 8px; }
/* la lista: da fare in cima, fatto in fondo e sbiadito, a ogni livello */
ul.task-list { display: flex; flex-direction: column; list-style: none; padding-left: 0; gap: 6px; }
ul.task-list ul.task-list { padding-left: 24px; margin-top: 6px; }
ul.task-list > li { order: 0; }
ul.task-list > li:has(> label > input:checked), ul.task-list > li:has(> p:first-child > label > input:checked) { order: 1; opacity: .42; }
ul.task-list > li:has(> label > input:checked) li, ul.task-list > li:has(> p:first-child > label > input:checked) li { opacity: 1; }
input[type=checkbox] { pointer-events: none; margin-right: 8px; accent-color: var(--accent); transform: translateY(1px); }
body > ul.task-list > li { border: 1px solid var(--line); border-radius: 10px; padding: 10px 14px; }
body > ul.task-list > li:has(> label > input:not(:checked)), body > ul.task-list > li:has(> p:first-child > label > input:not(:checked)) {
    border-color: var(--accent); }
CSS
pandoc PIANO.md -f gfm -t html --standalone --metadata pagetitle="Piano" --css piano.css \
    -V header-includes='<meta http-equiv="refresh" content="5">' -o build/piano.html
left=$(grep -c '^ *- \[ \]' PIANO.md || true)
done=$(grep -c '^ *- \[x\]' PIANO.md || true)
echo "build/piano.html: $left da fare, $done fatte"
if [ "$1" = "--apri" ]; then
    case "$(uname)" in
        Darwin) open build/piano.html ;;
        Linux) xdg-open build/piano.html >/dev/null 2>&1 & ;;
        *) start build/piano.html ;;
    esac
fi
