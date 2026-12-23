# Texfix (nuovo)

La riscrittura di Texfix come app nata app. Che cosa deve fare: `SPEC.md`. La vecchia app (`../texfix`) è il riferimento
quando un dettaglio manca: si legge il suo codice prima di scrivere il modulo corrispondente (SPEC §8), non lo si copia.

I documenti, e quando si leggono:

| File | Che cosa dice |
|---|---|
| `PIANO.md` | il lavoro in corso, una lista da spuntare (`- [ ]`, `- [x]`): si legge prima di cominciare, si aggiorna a ogni passo e se ne rifà la vista con `tools/piano.sh` |
| `docs/moduli.md` | ogni modulo nel dettaglio, con le funzioni che contano: si legge prima di lavorare su un modulo |
| `docs/stato.md` | che cosa c'è e come funziona, sezione per sezione di SPEC.md, e che cosa è stato provato |
| `docs/gesti.md` | i gesti delle prove senza mani (`--gesti`) |

Questi file descrivono il codice com'è: si aggiornano insieme al codice.

## Comandi

```sh
./build.sh [release|debug]    # configura (la prima volta) e compila, al massimo 4 processi; senza dire quale: release
./build.sh [debug] prove      # compila e lancia le prove del motore
./build.sh misure [--scrivi]  # i tempi di ciò che l'interfaccia rifà spesso, contro tests/misure.txt (solo in release)
./build.sh avvia [cartella]   # compila e apre il programma
./build.sh setup              # il Setup di questo sistema: build/Texfix-Setup.dmg, .run (Linux), .exe (build.cmd setup)
installer/prova.sh            # prova quel Setup senza mani (macOS, Linux): installa, apre, ripara, disinstalla
./install.sh                  # installa ciò che manca (dice prima che cosa), compila release e debug, prova
tools/nuova-prova.sh [cartella]   # ricrea il progetto di prova (../prova-texfix-nuovo) con lo stile styles
tools/piano.sh [--apri]           # build/piano.html, la vista di PIANO.md: da fare in cima, fatto in fondo e sbiadito
build/Release/texfix_bench --impagina CARTELLA [LEZIONE…]   # impagina da capo una copia di prova: tempo, compilazioni, SyncTeX
build/Release/texfix_bench --figure CARTELLA                # rifà le rese delle figure di una copia di prova
build/Release/texfix_bench --sistema CARTELLA [LEZIONE…]    # «Risolvi tutto» su una copia di prova: tempo, compilazioni, costo; i passi, le chiamate in build/lavori/sistema
build/Release/texfix_bench --progetto CARTELLA              # un progetto finto (30 lezioni) per provare le revisioni
build/Release/Texfix.app/Contents/MacOS/Texfix <cartella> --foto f.png [--gesti "apri src/src1.tex 12; compila"] [--dimensione 1000x620]
build/Release/Texfix.app/Contents/MacOS/Texfix --strumenti-progetto <cartella>   # gli strumenti dell'agente di un lavoro (li lancia `claude`)
```

Gli script della radice: `build`, `install`, `avvia` sono in coppia, `.sh` (macOS, Linux) e `.cmd` (Windows), con gli stessi
argomenti, e servono a chi sviluppa. Chi usa Texfix lo installa, aggiorna, ripara e disinstalla con il Setup: su Windows
`Texfix-Setup.exe` (`installer/Texfix.iss`, Inno Setup); su macOS e Linux è Texfix stesso aperto con `--setup`, o come
«Installa Texfix.app», che si copia dove si sceglie (`app/Setup`, `core/Install`, `qml/SetupWindow.qml`), impacchettato da
`installer/pacchetto.sh`. Le pagine e le scelte sono le stesse: chi ne cambia una cambia anche l'altra. La CI li crea e li prova
a ogni push; un tag `vX.Y.Z` li pubblica nelle Release con le note di `installer/novita.md`. Quali programmi esterni servono e
come si installano lo dicono `installer/programmi.ps1` e `installer/programmi.sh`, per il Setup e per `install`. L'icona la
disegna `tools/icona.py` (i file in `icone/` si tengono in git). Il compilato, uguale sui tre sistemi: `build/Release/` e `build/Debug/` hanno il programma
(`Texfix.app`, `Texfix.exe` con accanto le librerie di Qt, `Texfix`), `texfix_tests` e `texfix_bench`;
`build/cmake/Release` e `build/cmake/Debug` sono le cartelle di lavoro di CMake. Su Windows `build.cmd` carica da sé
l'ambiente di MSVC e compila con Ninja, che arriva con i Build Tools.

Dipendenze: Qt 6.8+ con QtPdf e Qt Quick, CMake (la prima volta scarica MicroTeX, tinyxml2 e `synctex_parser`), TeX
(latexmk, pdflatex, synctex, `mylatexformat`), Poppler, pandoc, git, claude; sul Mac `brew install cmake qtbase
qtdeclarative qtwebengine poppler pandoc` e MacTeX. Niente Python nel programma; gli installer lo usano solo per
scaricare Qt (aqtinstall, in `.strumenti/`) dove non c'è un pacchetto: Windows e le distribuzioni Linux vecchie.

Le variabili d'ambiente: `TEXFIX_CLAUDE=<programma>` (un finto modello), `TEXFIX_PREFERENZE=<file>` e
`TEXFIX_DATI=<cartella>` (preferenze e dati separati, per le prove; senza, le preferenze sono `preferenze.ini` nella cartella dei dati, su ogni
sistema; la prima volta ci si portano quelle che stavano dove le vuole il sistema), `TEXFIX_TEMA=chiaro|scuro`,
`TEXFIX_RETE=assente|presente`; per confrontare con la via lenta `TEXFIX_COMPILA=latexmk`, `TEXFIX_FORMATO=no`,
`TEXFIX_DISEGNI=no`, `TEXFIX_SYNCTEX=programma`.

## Sistemi

macOS, Linux e Windows, con una CI (`.github/workflows/build.yml`) che su tutti e tre compila con Qt 6.12, lancia le prove,
prova gli installer rispondendo «no» e apre il programma senza mani su un progetto nuovo (`QT_QPA_PLATFORM=offscreen`).
Ciò che cambia da un sistema all'altro sta in `core/Tools` (processi, PATH, immagini e documenti), in
`Workspace::revealFile`, nel nome del canale locale (`app/Setup`), in `core/Install`, in `Theme::keys` (le scorciatoie scritte «⌘» sul Mac,
«Ctrl+» altrove; nel codice sono `Ctrl`, che Qt fa diventare ⌘ sul Mac) e, per MSVC, in `cmake/synctex_msvc.h`. Su
Windows uno script senza estensione (i finti modelli delle prove) lo esegue lo `sh` di Git. Con `TEXFIX_NO_PAUSE` (o `CI`) i `.cmd` non aspettano un
tasto alla fine; `TEXFIX_QT` indica una Qt già scaricata.

## Architettura

Due parti, un processo solo.

- **`src/core/` — il motore** (`texfix_core`, namespace `tx`): una libreria senza finestre, chiamata direttamente dal
  programma e dalle prove. Niente eseguibile a riga di comando, niente protocolli fra processi. I soli processi figli
  sono i programmi esterni (latexmk, pdflatex, git, pandoc, Poppler, il CLI `claude`).
- **`src/app/` + `qml/` — il programma**: una finestra sola tutta in Qt Quick. I tipi C++ di `src/app` sono il modello
  che QML legge (`Workspace`, `Theme`) e ciò che QML non fa da sé (`EditorBackend`, `LineGutter`, `PdfBackend`).
  Niente Widgets: l'editor è un `TextEdit` con un `QSyntaxHighlighter`, il PDF una lista di pagine disegnate da
  `QPdfDocument` come immagini. Così c'è un tema solo, una scena sola e un solo modo di fotografarla.

I moduli in una riga (il dettaglio in `docs/moduli.md`):

| Modulo | Che cosa fa |
|---|---|
| `core/Files` | letture, scritture sicure, JSON letto e riscritto sotto un lucchetto (`updateObject`), `dataDir`, `sha1` |
| `core/Tools` | PATH dei programmi esterni, processi e gruppi di processi, immagini e documenti per il modello |
| `core/Install` | il Setup di macOS e Linux: copia Texfix dove si sceglie, le icone, `installazione.json`, disinstalla |
| `core/Project` | il progetto su disco: crea, completa, la regola delle lezioni (`inputs`), il formato |
| `core/TexLog` | gli avvisi di un `.log` |
| `core/Compiler` | latexmk; una lezione da sola, anche per la via veloce (`pdflatex`, preambolo in un formato verificato, disegni composti una volta con `drawings.tex`); `compileSync` non ricompila ciò che non è cambiato |
| `core/SyncTex` | il salto sorgente ↔ PDF, dentro il motore con `synctex_parser` |
| `core/History` | la cronologia del progetto |
| `core/Settings` | `salvataggi/progetto.json`; i pacchetti chiesti con `% package:` |
| `core/Rules`, `core/Profiles` | regole strutturali e profilo; i profili predefiniti, della libreria, del progetto |
| `core/Style`, `core/StyleSwitch` | la descrizione di uno stile e i ruoli; importare, cambiare, salvare uno stile |
| `core/Job` | un lavoro in un thread: «Ferma», eventi, limite e tetto di utilizzo, `parallelFor` |
| `core/Usage` | l'utilizzo di Claude (finestre di cinque ore e settimana), il tetto dei lavori |
| `core/Model` | le chiamate a `claude -p`: modello per fase, costi, limite, connessione che manca |
| `core/Pages` | i formati letti; una fonte come la vede il modello; unire PDF |
| `core/Blocks` | i marcatori dei blocchi (`% @L6.3 · fonte p.2`) |
| `core/Prompts` | i prompt (parte strutturale) |
| `core/Convert` | la conversione di una fonte in una lezione |
| `core/Snippets` | liste comuni e i piccoli pezzi di LaTeX dei pannelli Rivedi (`prose`, `tokens`) |
| `core/Review` | il riassunto di una lezione; dubbi e correzioni |
| `core/Figures` | il registro delle figure, rese, «Ridisegna», «Ritaglia», le figure dell'autore (`fromAuthor`) |
| `core/Fix` | errori e righe fuori misura di una lezione |
| `core/Layout` | l'impaginazione senza modello, mossa per mossa, più lezioni insieme |
| `core/AgentTools` | permessi e strumenti dell'agente (chat e lavori), le proposte di profilo e stile |
| `core/Worker` | l'agente dentro un lavoro |
| `core/Run` | il lavoro di «Avvia»: conversione e compiti dell'agente, pausa, ripresa, esito |
| `core/Plans` | i piani: modifiche dell'utente, `piano.json`, archivio degli esiti |
| `core/NewLesson` | in arrivo, `settle`, le lezioni di un `.tex`, le fonti come le legge l'agente |
| `core/Concepts`, `core/Sort` | lo smistamento per concetti: lettura, concetti uniti, mappa, piano, stima, `prepare` |
| `core/Sources` | fonti originali e figlie, il registro `salvataggi/fonti.json` |
| `core/TexSource` | le fonti `.tex` di altri autori, lezione per data |
| `core/Course` | argomenti e lezioni con la data, `place`, `renumber`, `reorder`; i file con il nome del loro posto (`numbering`, `renameTopics`) |
| `core/Provenance` | i tag di provenienza |
| `core/Git` | il version control dell'utente |
| `app/Workspace` | il progetto aperto per la finestra (`Workspace.cpp`, `WorkspaceReview.cpp`, `WorkspaceRun.cpp`); `app/RunWindow` la finestra del lavoro |
| `app/Chat` | la chat con l'agente |
| `app/Formulas`, `app/LatexText` | le formule disegnate con MicroTeX, prosa e formule insieme |
| `app/Setup` | il Setup per la sua finestra (`SetupWindow.qml`) e senza finestre: scelte, avanzamento, programmi che mancano |
| `app/Theme` | l'unico posto con colori e misure |
| `app/EditorBackend`, `LatexHighlighter`, `LineGutter`, `PdfBackend` | editor e PDF |
| `qml/` | le viste; `qml/style/` lo stile dei controlli |

## Il progetto su disco (formato 2)

```
main.tex            il documento; le lezioni sono i suoi \input{src/…} dopo \begin{document}
texfix.sty          carica lo stile del progetto (\RequirePackage{<stile>}) e ha ciò che è di Texfix (\lezione,
                    \approfondimento, le aggiunte, il segnaposto delle figure, i pacchetti chiesti); lo scrive il
                    programma per intero e l'albero non lo mostra. main.tex carica solo questo
<stile>.sty         lo stile del progetto, con accanto <stile>.stile.json, la sua descrizione
.latexmkrc          creato se manca; quello dell'utente non si tocca (e allora niente via veloce)
src/ imgs/          lezioni (un file per argomento, `argN` dal suo posto nel documento) e immagini
fonti/coda/         in arrivo
fonti/usate/        gli originali usati; pezzi/ le figlie
docs/               documenti di consultazione
salvataggi/         ciò che Texfix ricorda; progetto.json dice che la cartella è un progetto
build/              ciò che si rifà: main.pdf, lezioni/, formato/, disegni/, cronologia/, lavori/, impaginazione/
```

Ogni progetto ha uno stile; i tre predefiniti (`stili/`: `science_default`, `default`, `prose_default`) sono `article`
con `amsthm`, senza colori, con una numerazione sola (`aliascnt`). Un progetto nasce con `science_default`.
Un progetto di un altro formato non si apre (`Project::incompatible`): niente si converte da sé.

Un dato, una fonte: numero, data e titolo di una lezione si leggono dal suo `.tex` (`\lezione{N}{data}`, il primo
`\section`); l'elenco degli argomenti da `main.tex`. Nessun file li ripete.

## Regole per chi sviluppa

- `./build.sh prove` deve passare per intero. Le prove lavorano in cartelle temporanee, senza modello.
- Mai provare su un documento vero: le prove con il modello vero solo in cartelle di prova (`../prova-…`), con la stima
  del costo detta prima. Le prove dell'interfaccia usano `TEXFIX_PREFERENZE` e `TEXFIX_DATI`.
- Interfaccia, commenti e documenti in italiano, senza gergo (SPEC §1: mai seed, hbox, overfull, profilo, ramo, root,
  GUI, report, sessione, id). I nomi nel codice in inglese.
- In QML: colori e misure solo da `Theme`; un testo ha sempre una larghezza (`TxLabel`); ciò che scorre è fermo ai bordi
  (`TxScroll`, `boundsBehavior: Flickable.StopAtBounds`); ciò che ha un tasto non sta nei menu (ha uno `Shortcut`).
  Una proprietà non può chiamarsi `on…` con la maiuscola dopo (`onStyles`): è presa per un gestore di segnale. Gli
  elenchi che vengono dal C++ non sono array JavaScript: `Array.from` prima di `concat`.
- Ciò che fa quasi la stessa cosa si accorpa con parametri; una regola sta in un posto solo.
- Un caso limite di SPEC marcato [C] vale solo se la sua condizione c'è ancora: quelli tenuti hanno una prova.

## Cronologia

`Workspace::undo/redo/goToStep` chiamano `tx::History`; `Workspace::checkpoint(titolo)` registra un passo (prima di un
lavoro le modifiche a mano, dopo il lavoro con il suo nome). In QML ⌘Z passa da `ProjectView.undo()`: prima il testo
dell'editor finché la sua pila ne ha, poi la cronologia (salvando prima le schede). Dopo un salto `filesChanged` fa
rileggere gli editor senza modifiche in sospeso.

## Regole e stile (SPEC §4)

I prompt si compongono da tre parti: strutturale (`core/Prompts`), `rules::forPrompt` (le regole strutturali di
`regole/strutturali/`, uguali per ogni corso, e il profilo del progetto: cinque sezioni sui ruoli più le regole in più)
e `Style::forPrompt` (le convenzioni dello stile). Il profilo e lo stile si scelgono alla creazione, si cambiano nelle
impostazioni del progetto, le librerie stanno nelle Preferenze; l'agente li crea e migliora solo come proposte, che
l'utente applica (un passo della cronologia) o scarta.
