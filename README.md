# Texfix

Appunti di un corso in LaTeX, da scansioni, PDF e file di altri autori: Texfix li converte in lezioni, le impagina, ne
tiene i dubbi e le correzioni, con un agente (Claude Code) che lavora dentro il progetto. Che cosa fa: [SPEC.md](SPEC.md);
com'è fatto il codice: [CLAUDE.md](CLAUDE.md).

## Installare

**Windows**: scarica `Texfix-Setup.exe` dalle [Release](https://github.com/cheeeccooo/texfix/releases/latest) e aprilo.
Chiede dove installare, se mettere l'icona sul desktop e nel menu Start, e quali installare dei programmi che mancano (TeX,
Poppler, pandoc, Git, Claude Code). Per aggiornare si apre il Setup nuovo: trova Texfix e propone di aggiornarlo o di
disinstallarlo. Il Setup non è firmato: Windows può avvisare che l'editore è sconosciuto. Il resto di questa sezione è per
macOS, Linux e chi compila Texfix da sé.

Ogni installer dice prima che cosa c'è già, che cosa installerebbe e dove; tocca qualcosa solo dopo la conferma. Si può
rilanciare quando si vuole, e su macOS e Linux annota in `.installati` ciò che ha messo, così la disinstallazione toglie solo quello.

| | macOS | Linux | Windows, da compilare |
|---|---|---|---|
| Installare | `./install.sh` | `./install.sh` | doppio clic su `install.cmd` |
| Aprire | `./avvia.sh [cartella]` | `./avvia.sh [cartella]` | doppio clic su `avvia.cmd` |
| Aggiornare | `./update.sh` | `./update.sh` | `git pull`, poi `avvia.cmd` |
| Disinstallare | `./uninstall.sh` | `./uninstall.sh` | si cancella la cartella |

L'installer compila due versioni, Release (quella da usare) e Debug (per chi sviluppa): su ogni sistema il programma sta in
`build/Release` e `build/Debug`. `avvia` apre la Release, `./avvia.sh debug` o `avvia.cmd debug` l'altra.

Che cosa serve, e da dove arriva se manca:

| | macOS | Linux | Windows |
|---|---|---|---|
| Compilatore C++, CMake | strumenti di Xcode, Homebrew | apt, dnf o pacman | Visual Studio Build Tools (winget) |
| Qt 6.8+ con QtPdf | Homebrew | la distribuzione se è abbastanza nuova (Debian 13, Ubuntu 25.04, Fedora, Arch), se no Qt 6.12 scaricato in `.strumenti/` | Qt 6.12 scaricato in `.strumenti\` |
| TeX (latexmk, synctex, i pacchetti degli stili, `mylatexformat`) | BasicTeX e tlmgr | la distribuzione, o tlmgr | TeX Live (o MiKTeX) |
| Poppler | Homebrew | la distribuzione | winget |
| Claude Code | installer ufficiale | installer ufficiale | winget |
| pandoc (legge .docx, .odt, .rtf con tabelle, formule e figure) | Homebrew | la distribuzione | winget |

Qt non ha un pacchetto per Windows né per le distribuzioni Linux più vecchie: lì l'installer lo scarica dal server di Qt
con [aqtinstall](https://github.com/miurahr/aqtinstall), che gira in un ambiente Python suo dentro `.strumenti/`. Python
serve solo a questo.

Dopo l'installazione, se non l'hai mai fatto, apri un terminale e lancia `claude` una volta per il login.

## Dove stanno i dati

Il lavoro sta nella cartella di ogni progetto: il documento, le fonti e `salvataggi/`, ciò che Texfix ricorda. La libreria
di stili e profili sta nella cartella che il sistema dà al programma, `Texfix/Texfix (nuovo)` dentro `%APPDATA%` su Windows,
`~/Library/Application Support` su macOS, `~/.local/share` su Linux. Le preferenze sono lì su Windows (`preferenze.ini`), dove
le vuole il sistema altrove. Aggiornare o ricompilare Texfix non tocca niente di questo.

## Per chi sviluppa

`./build.sh` (macOS e Linux) o `build.cmd` (Windows) compila la versione Release, con `debug` quella Debug; con `prove`
lancia le prove del motore. `build.cmd setup` crea `build\Texfix-Setup.exe`
(vuole Inno Setup); un tag `vX.Y.Z` con la versione di `CMakeLists.txt` lo pubblica nelle Release. Come è fatto il codice e come
ci si lavora: [CLAUDE.md](CLAUDE.md), con il dettaglio in [docs/](docs/); il lavoro in corso: [PIANO.md](PIANO.md). La CI
([.github/workflows/build.yml](.github/workflows/build.yml)) compila e prova su macOS, Linux e Windows a ogni push, prova
gli installer rispondendo «no» e apre il programma senza mani su un progetto nuovo: la foto è fra i risultati.
