| Sistema | File | Come si apre |
|---|---|---|
| Windows 10 e 11 | `Texfix-Setup.exe` | doppio clic |
| macOS 14 e successivi, Apple e Intel | `Texfix-Setup.dmg` | doppio clic, poi «Installa Texfix» |
| Linux x86_64 (Ubuntu 24.04, Debian 13, Fedora recente e simili) | `Texfix-Setup.run` | in un terminale: `sh Texfix-Setup.run` |

Il Setup chiede dove mettere Texfix e quali installare dei programmi che mancano (TeX, Poppler, pandoc, Git, Claude Code). Riaperto, aggiorna, ripara o disinstalla. Progetti e preferenze restano dove sono.

I file non sono firmati, quindi il sistema avvisa la prima volta:

- **Windows**: «Ulteriori informazioni», poi «Esegui comunque».
- **macOS**: dopo il primo tentativo, Impostazioni di Sistema, «Privacy e sicurezza», «Apri comunque».
