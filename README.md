# Texfix

Appunti di un corso in LaTeX, da scansioni, PDF e file di altri autori: Texfix li converte in lezioni, le impagina, ne
tiene i dubbi e le correzioni, con un agente (Claude Code) che lavora dentro il progetto. Che cosa fa: [SPEC.md](SPEC.md);
com'è fatto il codice: [CLAUDE.md](CLAUDE.md).

## Installare

Dalle [Release](https://github.com/cheeeccooo/texfix/releases/latest) si scarica il Setup del proprio sistema:

- **Windows**: `Texfix-Setup.exe`, doppio clic;
- **macOS** 14 o successivo: `Texfix-Setup.dmg`, doppio clic e poi «Installa Texfix»;
- **Linux** x86_64: `Texfix-Setup.run`, da un terminale: `sh Texfix-Setup.run`.

Chiede dove installare, se mettere l'icona sul desktop e nel menu, e quali installare dei programmi che mancano (TeX, Poppler,
pandoc, Git, Claude Code). Se Texfix c'è già propone di aggiornarlo, ripararlo o disinstallarlo: per aggiornare si apre il
Setup nuovo. Progetti e preferenze restano dove sono; disinstallando si può scegliere di cancellare anche le preferenze. I
Setup non sono firmati: su Windows «Ulteriori informazioni» e poi «Esegui comunque», su macOS Impostazioni di Sistema,
«Privacy e sicurezza», «Apri comunque».

Dopo l'installazione, se non l'hai mai fatto, apri un terminale e lancia `claude` una volta per il login.

## Compilare da sé

`install` dice prima che cosa c'è già, che cosa installerebbe e dove; tocca qualcosa solo dopo la conferma. Si può rilanciare
quando si vuole.

| | macOS e Linux | Windows |
|---|---|---|
| Preparare | `./install.sh` | doppio clic su `install.cmd` |
| Aprire | `./avvia.sh [cartella]` | doppio clic su `avvia.cmd` |
| Aggiornare | `git pull`, poi `./avvia.sh` | `git pull`, poi `avvia.cmd` |
| Togliere | si cancella la cartella | si cancella la cartella |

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

## Dove stanno i dati

Il lavoro sta nella cartella di ogni progetto: il documento, le fonti e `salvataggi/`, ciò che Texfix ricorda. La libreria
di stili e profili e le preferenze (`preferenze.ini`) stanno nella cartella che il sistema dà al programma,
`Texfix/Texfix (nuovo)` dentro `%APPDATA%` su Windows, `~/Library/Application Support` su macOS, `~/.local/share` su Linux.
Aggiornare o ricompilare Texfix non tocca niente di questo.

## Per chi sviluppa

`./build.sh` (macOS e Linux) o `build.cmd` (Windows) compila la versione Release, con `debug` quella Debug; con `prove`
lancia le prove del motore, con `setup` crea il Setup del sistema in cui si è, in `build/` (su Windows vuole Inno Setup). Un tag
`vX.Y.Z` con la versione di `CMakeLists.txt` pubblica i tre Setup nelle Release. Come è fatto il codice e come
ci si lavora: [CLAUDE.md](CLAUDE.md), con il dettaglio in [docs/](docs/); il lavoro in corso: [PIANO.md](PIANO.md). La CI
([.github/workflows/build.yml](.github/workflows/build.yml)) compila e prova su macOS, Linux e Windows a ogni push, prova
gli installer rispondendo «no», apre il programma senza mani su un progetto nuovo e prova il Setup: la foto è fra i risultati.
