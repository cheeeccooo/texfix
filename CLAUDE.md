# Texfix (nuovo)

La riscrittura di Texfix come app nata app. Che cosa deve fare: `SPEC.md`. La vecchia app (`../texfix`) è il riferimento
quando un dettaglio manca: si legge il suo codice prima di scrivere il modulo corrispondente (SPEC §8), non lo si copia.
Questo file descrive il codice com'è: si aggiorna insieme al codice.
Il lavoro in corso, a passi, è in `PIANO.md`, una lista da spuntare (`- [ ]`, `- [x]`): si legge prima di cominciare,
si aggiorna a ogni passo e si rifà la sua vista con `tools/piano.sh` (`build/piano.html`: da fare in cima, fatto in fondo e sbiadito).

## Comandi

```sh
tools/nuova-prova.sh [cartella]   # ricrea il progetto di prova (../prova-texfix-nuovo) con lo stile styles
tools/piano.sh [--apri]           # la vista di PIANO.md come lista: da fare in cima, fatto in fondo e sbiadito
./install.sh | install.bat    # installa ciò che manca (dice prima che cosa), compila, prova; poi avvia, update, uninstall
./build.sh                    # configura (la prima volta) e compila in build/, al massimo 4 processi (macOS, Linux)
./build.sh prove              # compila e lancia le prove del motore (build/texfix_tests)
./build.sh misure [--scrivi]  # misura i tempi di ciò che l'interfaccia rifà spesso (build/texfix_bench)
./build.sh avvia [cartella]   # compila e apre il programma
build/Texfix.app/Contents/MacOS/Texfix <cartella> --foto f.png [--gesti "apri src/src1.tex 12; compila"] [--dimensione 1000x620]
build/Texfix.app/Contents/MacOS/Texfix --strumenti-progetto <cartella>   # gli strumenti dell'agente di un lavoro (li lancia `claude`)
```

Dipendenze: Qt 6.8+ con QtPdf e Qt Quick, CMake (la prima volta scarica MicroTeX e tinyxml2), TeX (latexmk, synctex), Poppler, pandoc, git, claude; sul Mac
`brew install cmake qtbase qtdeclarative qtwebengine poppler pandoc` e MacTeX. Niente Python nel programma; gli installer lo usano solo
per scaricare Qt (aqtinstall, in `.strumenti/`) dove non c'è un pacchetto: Windows e le distribuzioni Linux vecchie.

## Sistemi

macOS, Linux e Windows, con una CI (`.github/workflows/build.yml`) che su tutti e tre compila con Qt 6.12, lancia le prove,
prova gli installer rispondendo «no» e apre il programma senza mani su un progetto nuovo (`QT_QPA_PLATFORM=offscreen`).
Ciò che cambia da un sistema all'altro sta in `core/Tools` (processi, PATH, immagini e documenti), in
`Workspace::revealFile`, nel nome del canale locale (`main.cpp`) e in `Theme::keys` (le scorciatoie scritte «⌘» sul Mac,
«Ctrl+» altrove; nel codice le scorciatoie sono `Ctrl`, che Qt fa diventare ⌘ sul Mac). Su Windows uno script senza
estensione (i finti modelli delle prove) lo esegue lo `sh` di Git. Gli installer seguono quelli di Studify: piano,
conferma, `.installati` per la disinstallazione.

## Architettura

Due parti, un processo solo.

- **`src/core/` — il motore** (`texfix_core`, namespace `tx`): una libreria senza finestre, chiamata direttamente dal
  programma e dalle prove. Niente eseguibile a riga di comando, niente protocolli fra processi. I soli processi figli
  sono i programmi esterni (latexmk, git; poi il CLI `claude`).
- **`src/app/` + `qml/` — il programma**: una finestra sola tutta in Qt Quick (D4). I tipi C++ di `src/app` sono il
  modello che QML legge (`Workspace`, `Theme`) e ciò che QML non fa da sé (`EditorBackend`, `LineGutter`, `PdfBackend`).
  Niente Widgets: l'editor è un `TextEdit` con un `QSyntaxHighlighter` sul suo documento, il PDF una lista di pagine
  disegnate da `QPdfDocument` come immagini. Così c'è un tema solo, una scena sola e un solo modo di fotografarla.

| Modulo | Che cosa fa |
|---|---|
| `core/Files` | letture; scritture sicure (`QSaveFile`); un oggetto JSON letto e scritto (`readObject`, `writeObject`; `updateObject`: rileggi, cambia, riscrivi sotto un lucchetto, per ciò che più thread scrivono, come `procedure.json`); la cartella dei dati del programma (`dataDir`: profili, stili, stime, utilizzo; `TEXFIX_DATI` nelle prove); nomi liberi «nome (2)»; `sha1` (e `sha1File`, a pezzi), l'impronta di tutto il motore (un oggetto per thread: `QCryptographicHash::hash` con OpenSSL costa cento volte tanto, SPEC §3.7 [C]) |
| `core/Tools` | il PATH dei programmi esterni (con le cartelle di TeX, Homebrew, Git, claude di ogni sistema); `start` (su Windows uno script passa da `sh`, un `.cmd` da `cmd`); processi a capo di un gruppo (`ownGroup`, `stopGroup`: lui e i figli; su Windows `taskkill /T`; la famiglia muore con Texfix: su Windows il contenitore ha `KILL_ON_JOB_CLOSE`, su Linux `PR_SET_PDEATHSIG`); `commandOf` (la riga di comando di un processo vivo); immagini e documenti per il modello (`imageToPng`, `imageToPdf`, `documentText`: sips e textutil sul Mac, Qt e pandoc altrove); `documentMarkdown`: un documento con pandoc, tabelle, formule e immagini estratte |
| `core/Project` | il progetto su disco (gli `\input` di main.tex con una regola sola: `inputs`, `inputIn`, `inputAt`, `dropInput`; `uncommented`, `closingBrace`): crea, anche da una cartella con dei file (`loose`: i file con la proposta; `create` con dove va ognuno: in arrivo, in `docs/`, dov'è), completa ciò che manca; la regola delle lezioni (`inputs`) |
| `core/TexLog` | gli avvisi di un `.log`: errori con file e riga, righe troppo larghe o vuote |
| `core/Compiler` | latexmk: il documento, o una lezione da sola con il main ridotto; avanzamento, «Ferma», sorveglianza; latexmk uscito male con il log di prima e un byte che non si scrive accanto (cartella non scrivibile, disco pieno) è un fallimento con il perché, non «compilato pulito» (`unwritable`); `compileSync` non ricompila se nessun file del progetto che la compilazione ha letto (il `.fls`) è cambiato e il PDF è ancora il suo (non si ricorda una compilazione con errori, né una dopo la quale latexmk rifarebbe una passata) |
| `core/SyncTex` | il salto sorgente ↔ PDF, con il programma `synctex` e il `.synctex.gz` accanto al PDF; le risposte si ricordano per lo stesso `.synctex.gz` (data e dimensione): l'impaginazione chiede le stesse righe a ogni giro |
| `core/History` | la cronologia del progetto: passi in memoria, contenuti in `build/cronologia/`, buttati alla chiusura |
| `core/Settings` | `salvataggi/progetto.json`: le cinque scelte del progetto, lo stile, il programma del corso; e il profilo del progetto (`Project::PROFILE`, letto con le impostazioni); i pacchetti che le lezioni chiedono con `% package:` (`packagesAsked`, `askPackages`: la regola sola, prima di ogni compilazione, se TeX li ha), in `texfix.sty` |
| `core/Rules` | le regole in due parti: le strutturali (`regole/strutturali/*.md`, dentro il programma, uguali per ogni corso: aggiunte e correzioni, rimandi, figure, sorgente, larghezza, impaginazione) e il formato del profilo (`Profile`: cinque sezioni, «Come si scrive», «Riquadri», «Controlli», «Notazione», «Figure», più le regole in più; un file Markdown); `forPrompt` mette per ogni argomento la strutturale e la sezione del profilo, le regole in più per ultime |
| `core/Style` | `units()`: quali ambienti sono blocchi; la descrizione di uno stile (ambienti con ruolo e colore, macro, rimandi, figure, convenzioni); `classic()`; `scan` di un `.sty`; i ruoli sono parole libere (`roles()` sono solo i più comuni, con il loro prefisso): ogni ambiente ha il suo prefisso delle etichette (`prefixOf`, `prefixes`, nel prompt della trascrizione); «fulcro» (un riquadro dentro un riquadro: `formula` nelle descrizioni di prima) e «altro» hanno un senso per il programma |
| `core/StyleSwitch` | importare uno stile nel progetto; cambiare stile riscrivendo le lezioni secondo i ruoli; `modified` (lo stile del progetto è diverso da quello della libreria), `rename` (file, `\ProvidesPackage`, descrizione, impostazioni, `texfix.sty`), `saveToLibrary` (con un nome nuovo lo stile cambia nome anche nel progetto; uno della libreria si sostituisce solo se si chiede), `exportTo` |
| `core/Job` | (Job.h e Job.cpp) `rethrowStops()`, dentro un catch: rilancia ciò che interrompe un lavoro; `JobControl`: «Ferma», avanzamento e registro di un lavoro che gira in un thread suo; i numeri di chiamate e passi (`nextCall`; ripreso continua dopo i vecchi: `callsAfter`); il limite di utilizzo (`pause`, `checkLimit`: nessuna chiamata nuova parte, `LimitPause`, e il lavoro si ferma da sé; `pausedUntil` dice quando si può riprendere); il tetto dei lavori (`checkLimit` prima di ogni chiamata: al tetto la pausa dura fino all'azzeramento, `pausedForCap`); gli eventi per chi guarda (`onEvent`: chiamate e cantieri) e dove registrare le chiamate (`records`); `Site`, il cantiere del thread; `Step`, un passo che non è una chiamata (lo manda `Compiler::compileSync`, se non è dentro un passo che lo copre); `Stopped`, `LimitReached` (solo senza un lavoro) |
| `core/Usage` | l'ora di azzeramento letta in un modo solo (`resetIn`, anche per `Model::limit`); l'utilizzo di Claude come lo dice il CLI a ogni chiamata (`rate_limit_event`, `unifiedWindows`: cinque ore e settimana, `utilization`, `resetsAt`, `status`): `record` (lo chiamano Model, Worker e `app/Chat` su ogni riga), `current`, `blockedUntil`, `runsOutAt` (il ritmo, dai campioni della finestra di cinque ore); `perDollar` (quanto sale ogni finestra per un dollaro: imparato da sé confrontando i salti dell'utilizzo con i `total_cost_usd` delle chiamate fra un campione e l'altro); il tetto dei lavori (`setCap`, `cappedUntil`: una finestra al tetto e non ancora azzerata); si ricorda in `utilizzo.json` fra i dati del programma. Le finestre sono di tutto l'account: ciò che si usa fuori da Texfix lo si legge con `Model::checkUsage`, cioè `claude -p /usage`, che il CLI fa senza modello e senza costo (il suo testo lo legge `fromReport`; un CLI che non lo conoscesse e lo mandasse al modello non viene più interrogato), e che `Workspace::refreshUsage` fa quando il dato ha più di 3 minuti e la finestra è in primo piano, o più di mezzo minuto e si guarda la barra (mai con `TEXFIX_CLAUDE`). In QML `Workspace.usage`: la barra in alto (`ProjectView`), la riga in RunView, il dettaglio in Attività |
| `core/Model` | il CLI `claude` in comune con l'agente dei lavori e la chat (`program`, `TEXFIX_CLAUDE`; `userLine`; `await`, l'attesa con «Ferma»); le fasi e il loro nome per chi guarda (`roleOf`, `whatOf`); la velocità a parole dai suoi numeri (`paceWords`); le chiamate al modello: `claude -p` senza strumenti, al più `parallelCalls()` insieme (la velocità, `setPace`: piano 2 chiamate e un agente, normale 4 e uno, veloce 6 e due; si cambia anche mentre un lavoro gira); modello e impegno per qualità e fase; costi; se non risponde lo dice con il motivo; `limit` riconosce il limite di utilizzo e ne legge l'ora di ripresa (anche la chat); con un lavoro il limite lo ferma (la chiamata si rifà alla ripresa); la connessione che manca (`offline`, `online` con curl, `awaitOnline`): la chiamata aspetta che torni e si rifà, dopo `OFFLINE_WAIT` (10 minuti) il lavoro si ferma come per il limite (`pause(…, connection)`, `pausedForConnection`; `onOffline` dice quando si aspetta); `TEXFIX_RETE=assente|presente` decide nelle prove; `when` scrive l'ora («domani alle 02:21»); ogni chiamata manda i suoi eventi e lascia il registro (istruzioni, parti, risposta). `TEXFIX_CLAUDE=<programma>` mette un finto modello (prove) |
| `core/Pages` | i formati che Texfix legge (`images`, `documents`: l'unica lista; `includable`, le immagini che LaTeX e il modello leggono così come sono, le altre diventano PNG); una pagina di PDF su carta bianca (`onPaper`, anche per la vista); una fonte come la vede il modello: pagine in immagini (pdftoppm, sips; un PDF che poppler disegna tutto bianco, per esempio con i caratteri incorporati rovinati, si ridisegna con QtPdf) o testo; `unite` unisce dei PDF (pdfunite; se uno è protetto, `encrypted`, anche uno solo si ridisegna con QtPdf in un PDF nuovo senza protezione: l'agente non apre i PDF protetti); un documento con la radice del progetto si legge in markdown con le sue figure (`figures`, in `build/lavori/documenti/<impronta>/`, relative al progetto; gif, tiff… diventano PNG) e `note` per ciò che non si legge (senza pandoc, emf) |
| `core/Blocks` | ciò che apre un blocco e va con lui (`opens`: titoli, `\lezione`, `\approfondimento`, `\label`; non è un blocco a sé); i marcatori dei blocchi `% @L6.3 · fonte p.2`, letti solo qui (`markerOf`, `sourceName`, `sourcesNamed`): leggere, aggiungere quelli che mancano, numerare quelli che l'agente scrive senza numero (`% @L · fonte p.2`, sopra ogni blocco nuovo: così si sa da dove viene quando arriva una versione nuova) |
| `core/Prompts` | i prompt, in tre parti: strutturale (qui), `rules::forPrompt`, `Style::forPrompt` |
| `core/Convert` | la conversione di una fonte in una lezione (da «Avvia» di Aggiungi materiale): scaletta, blocchi trascritti e verificati insieme, assemblaggio, lezione subito nel suo argomento (`course::place`: figure, errori, righe e impaginazione si fanno lì), fonte fra le usate con `sources::archive` (un `.tex` quando tutte le sue lezioni sono scritte), dubbi in `salvataggi/dubbi/<nome>.json`; cache in `build/lavori/converti/`, con le scelte del piano per «Riprendi»; con `Wanted::only` (pagine che portano anche concetti di altri posti) scrive e verifica solo i suoi concetti |
| `core/Snippets` | le liste comuni: gli ambienti in display (`displayEnvironments`, anche per core/Fix) e i simboli Unicode in LaTeX (`unicodeMath`, anche per app/Formulas); i piccoli pezzi dei pannelli Rivedi (domande, letture, aggiunte, didascalie): `prose` (la prosa del modello in LaTeX: «ω0», «V_CB», i simboli Unicode, le unità di siunitx scritte fuori da una formula: `\SI{40}{dB}` in una didascalia) e `tokens`, il testo spezzato in parole, formule, a capo, elenchi, riquadri col nome e il titolo, titoli, rimandi, «[disegno]», unità di siunitx (portato da `rich_text.cpp` di Studify). Non compila niente: li disegna `app/LatexText` |
| `core/Review` | il riassunto di una lezione per l'albero (`summarize`: quanto resta da rivedere, se è da impaginare, lo stato a parole); ciò che resta da decidere: i dubbi (`salvataggi/dubbi/`: scegli una lettura, riapri, annulla la modifica; `flag` ne apre uno nuovo su un passo, per Texfix o per l'agente di un lavoro) e le aggiunte e correzioni dichiarate (`salvataggi/correzioni.json`: tieni, togli, rimetti); i conti per lezione |
| `core/Figures` | il registro delle figure (`salvataggi/figure.json`), anche di quelle scritte fuori (`adopt`); didascalia, resa e originale per Rivedi figure; il segno `% img <lezione>-NN` nella lezione; «Ridisegna» (TikZ: disegno, prova con `pdflatex`, revisione sulla resa) e «Ritaglia dalla fonte» (`imgs/<nome>.png`); i pacchetti chiesti dai disegni vanno in `progetto.json` e da lì in `texfix.sty` (`Settings::askPackages`, anche a ogni compilazione); `bringImages`: le immagini incluse da fuori di `imgs/` (quelle dei documenti) si copiano in `imgs/<lezione>-dNN` (la chiamano `settle` e la conversione) |
| `core/Fix` | errori e righe fuori misura di una lezione: gli errori al modello (sostituzioni esatte), le righe prima spezzando il paragrafo a una fine di frase poi con varianti del modello; ogni mossa resta solo se, compilata (`Compiler::compileSync`), migliora |
| `core/Layout` | l'impaginazione, con qualunque stile: dove cade ogni blocco nel PDF (SyncTeX, e l'area del testo scritta nel log da `texfix.sty`); un'unità a cavallo di due pagine (o colonne) va a pagina nuova (`\newpage % impaginazione` prima del marcatore) se il vuoto è al più il 25%; altrimenti, o se è più lunga di una colonna, si spezza in un punto scelto (ma una più lunga di una colonna che comincia nell'ultimo 25% va a colonna nuova lo stesso, `freshColumn`: spezzata, in fondo resterebbero il titolo e poco più; si spezza dove finisce quella): il comando dello stile (`comando_spezza`: `\tcbbreak` per `styles`, `\pagebreak` senza stile) sull'ultima cucitura fra due paragrafi prima del punto in cui passerebbe alla colonna dopo (se le pagine in piccolo del prima e del dopo sono uguali la mossa ha il segno «invariata»: `same`, `invariata` nel registro); se nessuna mossa regge resta proposta; registro `salvataggi/impaginazione.json` |
| `core/AgentTools` | la regola dei permessi dell'agente (`permission`: chat e lavori); le proposte che aspettano l'utente (`proposals`, `acceptProfile`, `acceptStyle`, `discardProposal`); gli strumenti che l'app dà all'agente e il protocollo a righe (MCP, `handle` con `only`: chi chiama vede solo i suoi). L'agente della chat (`CHAT_TOOLS`, decisione del 23/11/2026) non scrive file e non lavora nella chat: legge (`stato_progetto`: gli argomenti con dentro le lezioni e gli approfondimenti, `dubbi`, `avvisi`: gli avvisi dell'ultima compilazione, senza compilare), porta l'utente alla vista (`apri`: una lezione, Rivedi dubbi, correzioni, figure, impaginazione, un piano, la finestra di un lavoro, il profilo, le impostazioni), avvia un'azione del programma (`avvia`: compila, smista, risolvi_errori, impagina, decidi_dubbi, ridisegna_figura, proponi_argomenti; `checkAction` controlla gli argomenti e dice se usa il modello), mette materiale in arrivo (`aggiungi_materiale`), consegna un piano per ogni modifica alle lezioni (`consegna_piano`), propone profilo e stile; il suo prompt di sistema dice che cosa usare per ogni richiesta; `serve`: gli strumenti senza la finestra per l'agente di un lavoro (`WORKER_TOOLS`: `stato_progetto`, `compila_lezione`, `dubbi`, `segnala_dubbio`, `chiudi_lezione`; permessi dati da sé: dentro il progetto sì); `workerPrompt` (una parte di un piano dell'agente tocca le lezioni che nomina, e `main.tex` se lo chiede); `outside`, l'unica regola del «fuori dal progetto»; `compila_lezione` compila anche una lezione nuova in `src/` non ancora nel documento (`Compiler::reducedMain` la mette in fondo); il profilo e lo stile l'agente di un lavoro non li scrive mai (`guarded`: `salvataggi/profilo.md`, i `.sty`, le descrizioni, le proposte): li propone con `proponi_profilo` e `proponi_stile` (che prima compila una pagina di prova con ogni ambiente), in `salvataggi/proposte/`; `procedureMessage`: le procedure crea/migliora profilo e stile |
| `core/Worker` | l'agente dentro un lavoro: il CLI `claude` senza chat, con i file e `--strumenti-progetto`; esegue un compito di un piano approvato (una fonte che non si apre non si salta: l'agente risponde «FONTE ILLEGGIBILE», `UNREADABLE`, e `core/Run` ferma il lavoro con il perché), il suo flusso (testo, strumenti, risposte di Texfix) va a chi guarda; al limite il compito si ferma con la sua conversazione e alla ripresa la continua; ogni agente acceso è scritto in `build/lavori/agenti.json`, e `stopStrays` (all'apertura del progetto e prima di un lavoro) ferma quelli rimasti vivi da un Texfix ucciso, solo se il processo è ancora lui |
| `core/Run` | il lavoro di «Avvia», da orchestratore, per il piano dei concetti e per quello dell'agente (un compito `piano` per sezione con voci da fare, `plans::taskMessage`, uno dopo l'altro: hanno tutti la stessa «lezione», nessuna; interrotto senza conversazione si rifà guardando com'è): una copia del progetto (`build/lavori/esecuzione/<piano>/prima/`, per «Annulla tutto il lavoro»), `sort::prepare` una volta, poi la conversione e i compiti dell'agente insieme (al più `Model::parallelAgents()` alla volta, mai due sulla stessa lezione; le fusioni dopo); lo stato in `salvataggi/lavori/<piano>/esecuzione.json`; il costo dai registri delle chiamate (`spentOf`: prima una ripresa contava due volte le sessioni di prima); si riprende senza rifare (un compito in pausa o fermato dal limite continua la sua conversazione, `sessione`, se la pausa è durata al più cinque minuti; dopo, la memoria temporanea di Claude è scaduta e riprenderla vorrebbe dire rileggere tutto a prezzo pieno: un agente nuovo guarda la lezione com'è e fa il resto, `fermo_alle`, `FRESH_SECONDS`; uno interrotto prima di cominciare, o dalla chiusura senza conversazione, riparte dalla lezione com'era); alla fine, se il progetto vuole l'impaginazione da sola, gli argomenti che il lavoro ha cambiato (`History::changedSince` sulla copia di prima) e che non sono impaginati si impaginano, poi l'esito nel piano |
| `core/Plans` | le modifiche dell'utente a un piano (`setEntry`, `setAnswer`, `setOrder`, `setText`; nel piano dei concetti `sort::setField`, che rifà la stima); i lavori con un piano: `salvataggi/lavori/<nome>/piano.json` (voci con spunta e istruzioni, la scelta di una sezione, domande con la risposta proposta, commento, esito); l'agente della chat consegna il piano con `consegna_piano` (e lo rifà, con le istruzioni dell'utente, da `Workspace::planRevision`); «Avvia» lo esegue `core/Run` e l'esito lo scrive lui; l'archivio in `salvataggi/esiti/` |
| `core/NewLesson` | il numero e il nome del file dopo l'ultimo (`nextNumber`, `lastFile`); i file portati in `fonti/coda` (`toQueue`, senza riconoscere niente; una cartella fino in fondo, senza i nascosti e i vuoti, solo ciò che `Pages::kindOf` sa leggere, con la sottocartella nel nome: «cap1 - sotto - n1.txt»; così anche `Project::create`) e la lezione scelta per ciascuno (`chosenLessons`, `salvataggi/in-arrivo.json`, finché è in arrivo); `settle` chiude una lezione scritta dall'agente (documento, marcatori, fonti usate: lo strumento `chiudi_lezione`); i messaggi dei compiti dell'agente (fusione, integrazione, versione nuova); `texLectures`: le lezioni di un `.tex` rispetto al corso (contenute, per marcatori o per testo; dello stesso giorno; nuove), la regola unica della conversione, dello smistamento e di `settle`; `forAgent`: le fonti come le legge l'agente (copia in testo o PNG di .docx, .odt, .rtf, HEIC, TIFF; di un PDF le pagine in immagini, `pagesForAgent` in `build/lavori/leggibili/pagine-<impronta>/`: lo strumento dell'agente un PDF lungo lo legge solo a pezzi, e a pezzi su Windows non riesce e dice «protetto da password»); `addToMain`: una lezione entra nel documento in fondo, poi `course::place` la mette nel suo argomento; la usano `settle` e la conversione |
| `core/Concepts` | i concetti del materiale, in due passi (decisione del 28/11/2026). La lettura: il modello legge per intero ogni lezione del corso e ogni fonte nuova (una chiamata ciascuna, tenuta in `build/lavori/concetti/`), e di ogni concetto della fonte dice anche la data in cui è stato spiegato («Riconosci le date», `dates`; una lezione di un `.tex` la sa già). Dopo il primo passo, `inferDates`: una fonte senza date i cui concetti uniti sono quasi tutti di un giorno è di quel giorno, e i suoi concetti soli prendono la data (`dateFrom`; nel piano una riga lo dice, con «Senza data»). Il primo passo, `unite`: con più fonti una chiamata con il modello più forte fa i concetti uniti (`Unit`, «U4»: le parti di ogni fonte, la data, e fra fonti diverse che cosa le distingue e la proposta one/both/skip), tenuta finché fonti e decisioni dell'utente su questo passo non cambiano; con una fonte sola niente modello. Il secondo, `map`: i concetti uniti contro il corso (in comune, dove va ognuno, «deepen»: l'approfondimento della lezione di un giorno, da saltare, l'ordine, ciò che una versione nuova non ha più). `survey` fa tutto il giro (una fonte nuova che non si legge resta fuori, `unread`; il modello che non risponde è un `failure`, non un'eccezione); `textOf` e `extract` danno il testo di una fonte e le righe di alcuni concetti; `program`: i temi del programma del corso, letti una volta e tenuti |
| `core/Sort` | Aggiungi materiale per concetti: senza modello doppioni, file illeggibili, lezioni di un `.tex` già nel corso, file che i marcatori di una lezione nominano (rimasti in arrivo: `newlesson::namedBy`, e `prepare` li porta fra le fonti di quella lezione); il resto con `core/Concepts`; il piano (formato «concetti», `versione_formato` 2: fonti, corso, concetti anche uniti, uniti con le scelte del primo passo, comuni, destinazioni con `deepen`, salta, gia, versioni; `previousUnits` e `previousPlan` per «Rivedi piano»: un'istruzione sul primo passo lo rifà, se no è tenuto) e `estimate` (il costo di «Avvia» dal piano: chi scrive ogni pezzo deciso come in `prepare`, conversione o agente, che legge a metà prezzo; le pagine di una fonte una volta; le voci con la spunta, rifatta da `Workspace::setPlanField`; `learn` la corregge alla fine di ogni lavoro, per qualità, in `stime.json` fra i dati del programma: `files::dataDir`) e `prepare`, che traduce il piano ai concetti delle fonti (`flatten`: un concetto unito diventa le sue parti; «una versione sola» fra fonti diverse le fonde l'agente; ogni destinazione si divide per lezione: un pezzo per giorno, ogni approfondimento a sé, il senza data insieme), prende le righe o le pagine dei concetti e dice che cosa si converte e che cosa passa dall'agente (in un argomento che c'è, con dove va ogni pezzo: la lezione del suo giorno, l'approfondimento) |
| `core/Git` | il version control dell'utente: modifiche, differenze, commit di tutto, cronologia (chiama `git`) |
| `core/Course` | la struttura del corso, un file per argomento; dentro, i pezzi delle lezioni (`\lezione{N}{data}`; senza data `\lezione{}{}`) e in fondo a un pezzo gli approfondimenti (`\approfondimento{titolo}`, in `texfix.sty`): `pieces`, `nameOf` (il nome di un pezzo per chi guarda), `sections` (le sezioni con la lezione che le precede), `place` (una lezione nuova va nel suo posto: nello stesso pezzo se ha la stessa data, prima dei suoi approfondimenti; se no un pezzo nuovo prima del primo con una data più tardi o senza data; un approfondimento in fondo alla lezione del suo giorno, con la sua data anche quando fa l'argomento, e il suo titolo al posto del primo `\subsection`; un argomento nuovo si ricorda con il titolo, `newTopic`), `renumber` (i numeri sono l'ordine delle date in tutto il corso; lo fa `core/Run` alla fine del lavoro), `reorder` (l'ordine degli argomenti, per file); `anchor`: gli argomenti nuovi di uno stesso piano vanno nell'ordine del piano, anche se le lezioni sono pronte in disordine |

| `core/Sources` | le fonti originali e le figlie: il registro `salvataggi/fonti.json` (`remember`, lo scrive `sort::prepare` quando nasce un pezzo: i genitori con le pagine o i concetti presi, a che cosa serve, quando; un pezzo `.tex` lo dice anche nella prima riga), `freshName` (un pezzo nuovo non prende il nome di una fonte che c'è, in arrivo o usata), `forget`, `usedBy`/`usedIn` (le lezioni scritte da una fonte, da `chiudi_lezione`: le lezioni dell'agente di prima non hanno la fonte nei marcatori), `versionOf` (l'unica regola della versione nuova: la scelta di «Carica una versione nuova…», `chosenVersions`, poi il nome) e `replace` (la vecchia si toglie con le figlie che venivano solo da lei; quelle fuse con altre fonti passano alla nuova, che ricorda la vecchia, `before`), i concetti uniti di ogni pezzo con le altre fonti dello stesso concetto (`UnitRef`, in Gestisci fonti), `map`: originali, figlie (anche in arrivo; figlia è solo ciò che il registro conosce), le lezioni di ognuna (i marcatori e il registro; un originale anche attraverso le figlie). Le cartelle sono due (decisione del 29/11/2026): `fonti/usate/` gli originali, `fonti/usate/pezzi/` le figlie; ci porta `archive` (lo stesso file non due volte; un nome preso da un file diverso diventa libero e il registro lo segue) e `find` ritrova una fonte dal nome che dicono marcatori, dubbi e figure. La usano l'albero (`refreshTree`) e Gestisci fonti |
| `core/TexSource` | le fonti `.tex` di altri autori: le lezioni per data (`\section{Lezione del …}`), le macro dell'autore, il testo per il modello; una lezione si indica con `file.tex@AAAA-MM-GG` (la seconda dello stesso giorno `@AAAA-MM-GG.2`); `shingles` e `contained`: quanto del testo di una lezione sta in un'altra, senza modello |
| `core/Profiles` | i profili: i predefiniti (Neutro, Scientifico, Umanistico, in `profili/` dentro il programma, ognuno con il suo stile: `styleOf`), la libreria dell'utente (fra i dati del programma, `profili/<nome>.profilo.md`), la copia del progetto (`salvataggi/profilo.md`): cambiata resta del progetto; `saveToLibrary` con un nome unico (anche fra i predefiniti), importa, esporta, togli; un progetto nuovo parte dal Neutro |
| `core/Provenance` | i tag di provenienza (D5): le fonti con la loro sigla e, per ogni blocco con una fonte nel marcatore, dove cade nel PDF (SyncTeX). Niente nel documento: li disegna la vista del PDF |
| `app/Chat` | la chat: il CLI `claude` chiuso nel progetto e senza scrivere (`Read,Grep,Glob`, shell no, nessuna impostazione dell'utente), messaggi in streaming, strumenti eseguiti dal motore in un thread; `apri` e `avvia` li esegue la finestra (`Workspace::agentOpen`, `openAsked`; `queueAgentAction`: l'azione parte a fine turno, una alla volta, come un lavoro; secondo il modo parte da sé o chiede con la scheda «Avvia / No»); `Texfix --strumenti <nome>` è il passacarte fra il CLI e il programma, su un canale locale; storico in `salvataggi/chat/` |
| `app/Workspace` | il progetto aperto per la finestra (singleton QML), in tre file: `Workspace.cpp` (progetto, albero, compilazione, cronologia, impostazioni, chat, piani, utilizzo), `WorkspaceReview.cpp` (le revisioni e i lavori che ne nascono, con `eachOne` e `jobDone`), `WorkspaceRun.cpp` (avviare, riprendere, annullare, archiviare il lavoro di «Avvia»); la finestra del lavoro è una classe sua, `app/RunWindow` (cantieri, chiamate, passi, flussi, esito: dagli eventi, salvata in vista.json; `Workspace.run` e `runCall` per QML le passano a lei); lezioni con lo stato, avvisi, PDF, compilazione; il lavoro di «Avvia» per la sua finestra (`run`, `runCall`, da `runEvent`; `vista.json` per la riapertura) |
| `app/Formulas`, `app/LatexText` | le formule disegnate nel programma, come in Studify: MicroTeX (scaricato a versione fissa da CMake, con tinyxml2; le sue risorse nel pacchetto, `Contents/Resources/microtex`) sopra QPainter, i glifi alla loro dimensione vera, una memoria delle formule lette, le macro degli appunti, `siunitx` dentro una formula (`\SI`, `\qty`, `\si`, `\unit`, `\num`, con `snippets::unitLatex`: MicroTeX non lo conosce e lo scriveva in rosso) e i simboli Unicode del modello tradotti (`expand`); `LatexText` (in QML dentro `TxRendered`): le parole nel carattere dell'interfaccia e le formule sulla stessa linea di base, impaginate subito alla larghezza che ha, così l'altezza è giusta da subito (niente lampeggia, niente si sposta); una formula a sé più larga della riga si rimpicciolisce; una che non si legge resta il suo sorgente |
| `app/Theme` | l'unico posto con colori e misure (singleton QML); chiaro e scuro col sistema, `TEXFIX_TEMA=chiaro\|scuro` |
| `app/EditorBackend`, `LatexHighlighter`, `LineGutter` | evidenziazione, righe ↔ posizioni, numeri di riga |
| `app/PdfBackend` (+ `PdfPages`) | pagine e misure di un PDF; le pagine come `image://pdf/<revisione>/<pagina>/<pixel>/<percorso>` |
| `qml/style/` | lo stile dei controlli, `TexfixStyle` sopra Basic: suggerimenti (cartellino chiaro con ombra, a capo oltre 360 punti) e menu (foglio arrotondato, largo quanto la voce più lunga), colori da `Theme` |
| `qml/` | `SourcesView` (Gestisci fonti, scheda «fonti:» a tutta finestra), `ProfileView` (la finestra del profilo, scheda «profilo:» a tutta finestra: le cinque sezioni, le regole in più, ciò che Texfix fa sempre; salva nella libreria, esporta, migliora con l'agente), `ProfileSheet` (il progetto nuovo: organizzazione e programma, profilo, stile), in `Main` la conferma delle proposte dell'agente; `ReviewDeck` (la forma comune delle revisioni: l'elenco delle lezioni, poi la lezione con tutti i suoi elementi; la usano `ReviewView` per dubbi e correzioni e `FiguresView`), `TxRendered` (un pezzo di LaTeX o di prosa disegnato subito con `LatexText`), `TxChoice`, `TxReloader` (la rilettura delle revisioni: più segnali, una rilettura, di una lezione o di tutto); `RunView` (il lavoro di «Avvia»: cantieri, chiamate, dettaglio, esito); `Main` (finestra, menu, scorciatoie), `Welcome`, `ProjectView` (barra, pannelli), `ProjectPanel`, `EditorPane` (schede: `TexEditor`, `PdfPane`, `ImageView`), `BottomPanel`, `StatusBar`; componenti `Tx…` |

## Il progetto su disco (formato 2)

```
main.tex            il documento; le lezioni sono i suoi \input{src/…} dopo \begin{document}
texfix.sty          carica lo stile del progetto (\RequirePackage{<stile>}) e ha ciò che è di Texfix (\lezione, le
                    aggiunte, il segnaposto delle figure); lo scrive il programma per intero e l'albero non lo mostra.
                    main.tex carica solo questo
<stile>.sty         lo stile del progetto, con accanto <stile>.stile.json, la sua descrizione; nell'albero sotto main.tex
.latexmkrc          creato se manca; quello dell'utente non si tocca
src/ imgs/          lezioni e immagini
fonti/coda|usate/   fonti da convertire e già usate
docs/               documenti di consultazione
salvataggi/         ciò che Texfix ricorda; progetto.json (formato, impostazioni, regole, stile) dice che la
                    cartella è un progetto
build/              ciò che si rifà: main.pdf, lezioni/<nome>.pdf, stato-lezioni.json, cronologia/
```

Ogni progetto ha uno stile. I tre predefiniti, nella libreria di Texfix (`stili/`), sono semplici e senza colori,
`article` con `amsthm`, e ogni enunciato ha un contatore suo alias di quello comune (`aliascnt`: la numerazione è una sola e
`\cref` dice il nome giusto): `science_default` (il documento classico di prima, D10: `theorem`, `proposition`, `lemma`,
`corollary`, `definition`, `example`, `exercise`, `remark`, `proof`, più `siunitx`), `default` (neutro: definizioni, esempi,
esercizi, osservazioni, `warning`, `passage` per un passo citato) e `prose_default` (umanistico: `concept`, `thesis`,
`argument` con `\premessa`/`\conclusione`, `objection` con `\replica`, `passage`, `example`, `question` con `\risposta`, `remark`:
le macro di `psystyles`). Un progetto nasce con `science_default` (`Project::DEFAULT_STYLE`) e ha sempre uno stile.

`progetto.json` dice il formato (`Project::FORMAT`, 2). Un progetto di un altro formato, cioè delle versioni di prima, non
si apre (`Project::incompatible`, decisione del 29/11/2026): niente si converte da sé.

Un dato, una fonte: numero, data e titolo di una lezione si leggono dal suo `.tex` (`\lezione{N}{data}`, il primo
`\section`); l'elenco delle lezioni da `main.tex`. Nessun file li ripete.

## Regole per chi sviluppa

- `build/texfix_tests` deve passare per intero. Le prove lavorano in cartelle temporanee, senza modello.
- Mai provare su un documento vero. Le prove dell'interfaccia usano `TEXFIX_PREFERENZE=<file>` (preferenze separate) e
  `TEXFIX_DATI=<cartella>` (profili e regole delle Preferenze separati da quelli veri).
- Interfaccia, commenti e documenti in italiano, senza gergo (SPEC §1: mai seed, hbox, overfull, profilo, ramo, root,
  GUI, report, sessione, id). I nomi nel codice in inglese.
- In QML: colori e misure solo da `Theme`; un testo ha sempre una larghezza (`TxLabel`); ciò che scorre è fermo ai bordi
  (`TxScroll`, `boundsBehavior: Flickable.StopAtBounds`); ciò che ha un tasto non sta nei menu (ha uno `Shortcut`).
- Un caso limite di SPEC marcato [C] vale solo se la sua condizione c'è ancora: quelli tenuti hanno una prova
  (regola delle lezioni, «Ferma» sulla famiglia del processo, `.aux` troncato).

## Cronologia

`Workspace::undo/redo/goToStep` chiamano `tx::History`; `Workspace::checkpoint(titolo)` registra un passo (prima di un
lavoro le modifiche a mano, dopo il lavoro con il suo nome). In QML ⌘Z passa da `ProjectView.undo()`: prima il testo
dell'editor finché la sua pila ne ha, poi la cronologia (salvando prima le schede). Dopo un salto `filesChanged` fa
rileggere gli editor senza modifiche in sospeso; una rilettura svuota la pila del testo.

## Prove senza mani

`--gesti`, separati da «;»: `clic X Y` (un clic vero del mouse, in punti della finestra), `doppio X Y` (due clic di fila), `passa X Y` (il puntatore fermo lì: i suggerimenti), `destro X Y` (il tasto destro; un menu aperto con `popup()` va dove sta il puntatore vero), `rotella X Y PASSI` (la rotella, in giù; negativi in su), `tasto NOME` (un tasto vero, come dalla tastiera, che passa dalle scorciatoie: `tasto Down`, `tasto Ctrl+Z`), `apri FILE [RIGA]`, `compila`, `tutto`, `salta` (⌘J), `sorgente PAGINA X Y`, `divisore 0|1|2`,
`avvisi`, `progetto chiuso`, `annulla`, `ripeti`, `passo TITOLO`, `scrivi FILE TESTO`, `impostazioni`,
`preferenze [N]` (0 profili, 1 stili), `scheda-nuovo CARTELLA` (il foglio dell'inizio), `inizio-file FILE|CARTELLA/ coda|docs|lascia`, `crea-progetto`, `profilo-usa NOME`, `profilo-salva NOME`, `stile-salva NOME`, `apri profilo:`, `agente crea-profilo|migliora-profilo|crea-stile|migliora-stile` (costa), `proposta si|no`, `stile FILE.sty` (importa), `usa-stile NOME`, `apri rivedi:dubbi|rivedi:correzioni`, `scegli LEZIONE DUBBIO N`, `apri rivedi:figure`, `figura NOME[,NOME…] ridisegna|ritaglia` (più nomi: insieme), `ritaglio NOME` (apre il ritaglio a mano), `risolvi`, `impagina`, `apri rivedi:impaginazione`, `chiedi TESTO` (un messaggio all'agente: costa), `modo auto|chiedi|autonomo`, `rispondi si|no` (a una richiesta di conferma), `materiale FILE…` (mette in arrivo), `materiale-lezione LEZIONE FILE…`, `smista` (riconosce ciò che è da smistare: il piano), `versione-nuova USATA FILE`, `versioni` (la linguetta Version control), `apri diff:FILE|commit:HASH`, `rinomina FILE NOME`, `console`, `aspetta N`, `foto-ora FILE` e `ferma` (non aspettano che niente lavori: per fotografare un lavoro mentre gira, e metterlo in pausa), `programma FILE` (il programma del corso), `lavoro` (la finestra del lavoro di «Avvia»), `chiamata [N]` (apre una chiamata), `riprendi`, `adesso` (ciò che aspetta il limite, subito), `nuovo CARTELLA [PROFILO]`, `correggo LEZIONE DUBBIO`, `decidi LEZIONE [DUBBIO…]` (costa), `tag [no]` (mostra o nasconde i tag di provenienza), `libreria STILE`, `avvia-piano [ID]` (quel piano, o il primo, come un lavoro), `archivia`, `a-mano` (la prima mossa, a mano), `risolta`, `mossa STATO` (decide la mossa attuale), `annulla-mossa`, `elimina-impaginazioni`, `rifai-impaginazione LEZIONE` (tutte le mosse di una lezione, da capo), `chiudi-scheda`, `inserisci TESTO`, `miniature`, `ramo LEZIONE` (apre la lezione nell'albero), `pannello PANNELLO LEZIONE`, `cita` (⌘L), `allega FILE`, `foto editor|pdf|finestra`, `invia`, `storico`, `chat`, `attivita`. Ogni gesto parte quando niente lavora; poi la foto.

## Regole e stile (SPEC §4)

- **Regole strutturali**: ciò che serve a Texfix per funzionare, in `regole/strutturali/` (sorgente, rimandi,
  larghezza, figure, aggiunte e correzioni, impaginazione): uguali per ogni corso, non si cambiano.
- **Profilo**: le regole editoriali di un corso, cinque sezioni che parlano di ruoli e non di nomi di ambienti, più le
  regole in più (quelle che erano le regole del progetto). Un progetto ne ha una copia, che si legge e si cambia nella
  sua finestra (sezione per sezione: `Workspace::ruleSections`, `setRuleText`, `resetRule` che rimette la sezione del
  profilo da cui viene) senza toccare la libreria. Nell'albero, sotto `main.tex`, lo stile in uso e il profilo.
- **Dove si gestiscono**: alla creazione si sceglie il profilo (i tre predefiniti, i miei, con l'agente, da un file) e lo
  stile (proposto quello del profilo: Neutro `default`, Scientifico `science_default`, Umanistico `prose_default`).
  Impostazioni del progetto: per profilo e stile solo Cambia, Importa, Esporta (in un file o nella libreria, con un nome
  unico). Preferenze: le due librerie (importa, togli). L'agente crea e migliora profilo e stile in una chat sua
  (`Workspace::askAgent`); la proposta si vede accanto a ciò che c'è e si applica (un passo della cronologia; una
  nuova va anche nella libreria) o si scarta (`acceptProposal`, `discardProposal`).
- **Stile**: `Workspace::style()` è la descrizione dello stile del progetto. Da lì vengono i colori di begin ed end
  nell'editor (`Theme::readable` li rende leggibili sullo sfondo) e, con `Style::forPrompt`, le convenzioni per i
  prompt. Cambiare stile (`styleswitch::apply`) è un passo solo della cronologia.
- I prompt si compongono da tre parti: strutturale (nel codice), `rules::forPrompt` (strutturali e profilo),
  `Style::forPrompt`.

## Stato

Che cosa c'è, sezione per sezione di `SPEC.md`, e che cosa manca. «Provato» vuol dire: con le prove del motore, o con
gesti e foto, o con il modello vero su un progetto di prova. Niente è stato provato con mouse e tastiera veri.

**§3.1 Progetti, §3.2 Editor, PDF, compilazione, §3.14 Cronologia, §3.15 Impostazioni.** Fatti. Il primo passo della
cronologia è «Modifiche fuori da Texfix» se i file sono cambiati dalla chiusura (`build/stato-alla-chiusura`).

**§3.3 Albero.** Gruppi: Lavori, Lezioni (o Argomenti), In arrivo (§3.4), Documento, Fonti (tutti gli originali usati,
a destra le lezioni che li usano o «senza lezione»; «Gestisci» apre la scheda «fonti:», `qml/SourcesView.qml`, anche da
Progetto › Gestisci fonti…: ogni originale con le sue figlie, ogni figlia con tutti i genitori e ciò che prende da
ognuno; il filtro sceglie uno o più originali, e con più di uno le figlie di uno qualsiasi o solo quelle di tutti insieme), Da consultare (ci si trascinano file: `Workspace::addDocuments`), Esiti, Immagini (con la lezione che le usa).
Una lezione si apre con la freccia: dentro solo le sue fonti (`sources::map`). Ciò che si rivede sta nel menu del tasto destro, «Rivedi ›
Dubbi, Correzioni, Impaginazione, Figure» con il conto (apre il pannello su quella lezione: `showLesson`). Il pallino
della lezione resta; il suggerimento dice lo stato a parole (`status` in `refreshTree`: la compilazione e ciò che resta). Le fonti di una lezione sono quelle che i suoi
marcatori nominano, più gli originali dei suoi pezzi (dal registro); i nomi si confrontano con `files::bare`, l'unico posto
con quella regola. Il doppio clic apre con un'altra app ciò che non è testo.

**§3.4 Aggiungi materiale, §3.5 Gli argomenti.** Una porta sola (decisioni del 18/11/2026): «＋ Aggiungi
materiale» (⇧⌘K), i file e le cartelle trascinati sul pannello, «File › Aggiungi una cartella di materiale…», «Aggiungi materiale a questa lezione…» (il modello sa dove l'utente
l'ha messo: `newlesson::chosenLessons`, file per file), «Carica una versione nuova…» (solo su un originale; su una figlia carica
quella del suo originale, `Workspace::versionTarget`; il file arriva con il nome dell'originale e la scelta resta in
`salvataggi/in-arrivo-versioni.json`, `sources::chosenVersions`: vale anche con un'altra estensione). Tutte mettono solo in arrivo; riconosce e fa il piano «Smista N», accanto ad Aggiungi materiale
(decisione del 23/11/2026).
Non ci sono più Nuova lezione, il tasto Converti, «Smista in lezioni», «Fai il piano» né la finestra delle versioni.
Si smista **per concetti** (`sort::plan`, formato «concetti»): senza modello i doppioni, i file che
non si leggono, le lezioni di un `.tex` che il corso contiene (`texLectures`); il resto lo legge il modello
(`concepts::survey`: i concetti di ogni lezione del corso e di ogni fonte, in cache in `build/lavori/concetti/`, poi la
mappa con il modello più forte). Una versione nuova di una fonte usata si legge tutta: `concepts::survey` segna i concetti
del corso che vengono dalla vecchia (i blocchi i cui marcatori nominano lei o le sue figlie) e la mappa salta ciò che è
uguale, propone «update» per ciò che è cambiato («Correggi con la versione nuova»: la nuova vince sul contenuto, l'agente
corregge la lezione e, dove contraddice un passo che l'utente aveva deciso, apre un dubbio con `segnala_dubbio`), mette
il nuovo dove va e dice in `gone` ciò che non c'è più (nel piano «Non più nella versione nuova»: un dubbio sul passo,
`review::flag`, «Lo tengo» o «Lo tolgo», se l'utente non dice «Lascialo»). La versione nel piano: «Al posto della
vecchia» (`porta`), «Tienile tutte e due» (`nuovo`: la mappa si rifà, `letta` dice come è stata letta), «Salta»
(resta in arrivo). «Avvia» toglie la vecchia e le figlie che venivano solo da lei: le versioni vecchie non si tengono. Il piano (`qml/ConceptPlan.qml`, aperto da `PlanView` quando `formato` è «concetti»):
in cima, se il corso non c'è ancora, la scaletta in breve (le parti nuove in ordine secondo `after`) con «Vuoi un'altra scaletta?» (`nota_scaletta`, `Workspace::setOutlineNote`) e il programma del corso (dare, cambiare, togliere: un programma diverso da quello della mappa, `programma` nel piano, vale come un'istruzione e «Avvia» diventa «Rivedi piano»), poi il grafo (Canvas: dai file nuovi alla scaletta, quanti concetti vanno dove; gli archi a sinistra fra i file con concetti in comune; i nomi cliccabili filtrano), i concetti in comune con «Una versione sola, in …» (dove va il concetto tenuto: una lezione che hai o una della scaletta, non la sua fonte), «Tienile tutte», «Salta il nuovo», ciò che resta, il tutto nuovo, versioni, già nel corso, le parti da saltare (ognuna con «Non saltarla»: `salta[i].tieni`, un'istruzione che porta a «Rivedi piano»), costo.
Le sigle dei concetti non arrivano all'utente: il prompt lo vieta e `sort::plan` le sostituisce con i nomi. Le modifiche
passano da `Workspace::setPlanField` (comuni, destinazioni, versioni). «Rivedi piano» (un'istruzione, un commento, una
versione da smistare) rifà solo la mappa, con `previousPlan`. «Avvia» (`sort::prepare`): per ogni destinazione le righe
dei concetti (`concepts::extract`, allargate al paragrafo solo in un testo che ha paragrafi: il testo di un `.docx` ha una riga
per paragrafo e nessuna riga vuota) o le pagine diventano un file in arrivo (i testi e i `.tex` di
più fonti in un `.tex` solo con le macro di tutti, le pagine in un PDF per fonte); una lezione nuova di un file solo e
senza istruzioni la scrive la conversione (`Convert::Wanted`, con titolo e `after`), il resto sono compiti
dell'agente del lavoro (`sort::Task`: aggiunte, «una versione sola» nel corso, correzioni da una versione nuova, fusioni; le aggiunte alla stessa
lezione sono un compito solo); i doppioni si tolgono per primi, gli originali smistati vanno fra le usate (`sources::archive`). Le
collocazioni stanno in `salvataggi/procedure.json` (`settle` colloca con `course::place`). Tutto ciò che
segue «Avvia» è un lavoro solo (`core/Run`), nella sua finestra (`qml/RunView.qml`, «lavoro:<piano>», a tutta finestra
come le revisioni; l'albero apre lì il piano avviato): «Adesso» (che cosa fa ogni cantiere), cantieri con le fasi («Ora:», le fasi saltate con il perché: `nota`), l'attività: chiamate e passi senza modello insieme (`Step`: compilazioni con l'esito, prove di `core/Fix` e mosse di `core/Layout`, copia e preparazione; «Solo le chiamate»; le chiamate quelle in corso in cima; un clic apre
istruzioni, parti con le pagine, flusso e risposta), tempo, costo con la stima, esito con i «Rivedi», «Metti in pausa» (una pausa, non un annullamento: un compito dell'agente a metà tiene la sua conversazione e la lezione com'è, `pausa` e `sessione` nello stato, e «Riprendi» la continua), «Riprendi»,
«Annulla tutto il lavoro», «Chiudi e archivia» (via `build/lavori/esecuzione/<piano>/`), il tempo lavorato e quanto manca. Il
limite di utilizzo ferma il lavoro: finisce le chiamate in corso, non ne fa partire altre, dice quando si può riprendere e si
riprende con un clic, come dopo una chiusura (`Workspace::stillRun`: fermo e riaperto mostrano la stessa cosa); la
trascrizione di un blocco non ancora verificato resta (`…-trascritto.json`). Ogni lavoro ha una rete in `startJob`: niente
che ne esca chiude il programma (decisioni del 18 e 19/11/2026). Chiuso da fuori (SIGTERM, SIGINT, SIGHUP: `main.cpp`) Texfix si chiude come dalla finestra: il lavoro resta interrotto e i suoi processi si fermano. La conversione ripresa non riscrive una lezione già nel
documento (`nomi` e `scritte` in `in-corso.json`): riparte dalle figure. Provato con il finto modello (pausa, chiusura,
ripresa, fine), non ancora con il modello vero. In arrivo (`fonti/coda/`): ogni riga ha uno stato (nel piano, in lavorazione,
da riconoscere, non riconosciuto con il perché in `build/lavori/smistamento/non-riconosciuti.json`, da smistare); un clic
apre il file e il gruppo ha «Riprova» per i non riconosciuti; aprire un progetto non riconosce niente da sé; mentre un lavoro gira il
riconoscimento aspetta (`nextSort`). Il modello che non risponde lo dice con il motivo (`Model`), in barra, in Attività
e accanto ai file. La struttura è una sola, per argomenti (decisione del 29/11/2026: niente più «per data» né
«Riorganizza»; le date tornano dentro gli argomenti al passo 3 di PIANO.md). Texfix chiede il programma del corso alla
creazione (`Workspace::setProgram`, una riga nelle impostazioni): la mappa lo segue. Dentro un argomento le lezioni hanno la data
(«Riconosci le date delle lezioni», `Settings::dates`, nelle impostazioni; senza, ogni pezzo è `\lezione{}{}` e la
trascrizione non scrive date), in ordine di data; l'albero mostra in ogni argomento le sue lezioni (un clic apre il file
lì) con gli approfondimenti contati, e le revisioni vanno per argomento con la lezione di ogni elemento. Nel lavoro di
«Avvia» un compito dell'agente su un argomento in cui la conversione colloca una lezione aspetta che la conversione
abbia finito (un file, uno alla volta). Se propone un ordine più logico, il piano ha
«Ordine degli argomenti» (com'è, come diventa, la spunta: `Workspace::setPlanOrder`); «Avvia» lo applica alla fine del lavoro
(`course::reorder`, per file, solo le righe `\input`). Il modello può mettere un argomento nuovo dopo un altro nuovo (`after`
«new:<titolo>»): stanno nello stesso gruppo, in ordine. `\lezione` stampa solo la data, se c'è
(`Project::packageText`), e il compito dell'agente dice «Crea l'argomento». L'agente riceve una copia leggibile di `.docx`, `.odt`, `.doc`, `.rtf` (markdown con tabelle, formule e figure,
letto con pandoc), HEIC e TIFF (`newlesson::forAgent`); la conversione vede le figure di un documento e le include
così come sono. Provato con il modello vero su una copia di labss (lettura del corso e delle nove lezioni nuove
2,46 $, la mappa da sola 0,49 $): concetti in comune trovati, esercizi di labssex divisi fra le lezioni 3 e 5 e le
lezioni nuove. «Avvia» provato con il modello vero il 23/11/2026 su un progetto di prova (una lezione nel corso, una fonte di 15 righe sulle derivate, qualità bilanciata): una lezione nuova scritta bene, 0,09 $ (trascrizione 0,054, verifica 0,014, scaletta 0,010, righe 0,013) contro 0,012 stimati; da qui `LESSON_BASE` (0,08 $ fissi per lezione nuova) in `sort::estimate`. Lo stesso giorno l'agente vero della chat, chiesto di aggiungere un esempio e impaginare, ha consegnato un piano senza toccare la lezione, e «Avvia» l'ha eseguito come lavoro: 0,10 $ contro 0,95 stimati, da qui `PLAN_PART` e `PLAN_ENTRY` per i piani dell'agente. I compiti dell'agente del piano dei concetti (`AGENT_BASE`) non sono ancora misurati. Nei riquadri del piano ogni parte ha il suo nome (Dove compare, Che cosa cambia, Che cosa fare, Da, Concetti, Istruzioni); note e «che cosa dice» sono prosa disegnata con le formule (`TxRendered`, anche nei suggerimenti: `LatexTip`), titoli e nomi passano da `pretty()` (pedici, lettere greche, in RichText: StyledText non ha `<sub>`); le istruzioni vanno a capo e crescono (`TxTextArea` con `minHeight`). I concetti in comune stanno su due colonne che scorrono ognuna per conto suo, le destinazioni su una sola: su due restavano buchi. I prompt chiedono prosa breve e naturale, titoli senza formule. Nei piani dell'agente (formato di prima) le modifiche passano
da `Workspace::setPlanEntry|Choice|Answer|Comment`; in tutti e due la vista si rilegge dopo il gestore del clic
(`Qt.callLater`) e resta dov'era. La capsula del divisore (PDF pieno, alla pari, editor pieno) sta in alto, all'altezza
delle schede: in basso copriva «Avvia». Aprire un piano chiude l'anteprima del PDF e lasciarlo la riapre com'era (`ProjectView.planSaved`, in `syncReview`). La vista segue lo spazio: colonna fino a 1280 punti, concetti e destinazioni su due colonne da 1000, il grafo da 560 (le
posizioni ricavate dalla larghezza, i numeri sulle loro linee), sotto un elenco con una riga per file nuovo. In QML gli
elenchi che vengono dal C++ non sono array JavaScript: `Array.from` prima di `concat`.

**§3.6 La conversione.** Scansioni, PDF, immagini, documenti di testo, `.tex` di altri autori. Gira dentro il lavoro di «Avvia» (`core/Run`), che la ferma e la riprende (le scelte del piano restano in `build/lavori/converti/in-corso.json`).
Dopo le figure sistema errori e righe, poi impagina. Le figure
dei `.tex` (`figures::authored`): con «Tieni» il codice dell'autore resta, asciugato (via commenti e righe vuote) solo se la resa è identica, e
un disegno più largo della colonna si restringe; con «Ridisegna» il disegnatore lo rifà guardando la resa del codice.
«Ridisegna» per i `.tex` è provato con il modello.

**Le revisioni, in comune** (passo 3 bis, 29/11/2026). Una decisione non si perde: aprire una revisione salva le schede,
e un lavoro dice le lezioni che tiene (`Workspace::holdNext` prima di `startJob`, `held`, `refuseHeld`): lì le scelte
sono spente con il perché. Una decisione rifà solo la sua lezione (`Workspace::refreshLesson`, la riga dell'albero e i
conti, `lessonsChanged`; `lessonTouched(file)` per le viste e l'editor): l'albero intero si rifà quando niente si muove
più (`m_treeSoon`; il guardiano dei file non rifà tutto per ciò che Texfix ha appena scritto, `m_selfUntil`). Le viste
rileggono una lezione sola, una volta, e tengono le righe uguali per chiave (`ReviewDeck.merged`; in Rivedi impaginazione
anche le schede e la scheda aperta, `currentKey`); dopo ⌘Z (`stepped`) portano in vista ciò che è cambiato. Gli stessi
tasti nelle quattro: ↑ ↓ l'elemento, ← → l'argomento, Esc l'elenco; A accetta, R riapre, M a mano, S al modello (decide,
rigenera, all'agente). `texfix_bench --progetto CARTELLA` scrive il progetto finto (30 lezioni con dubbi, aggiunte e
figure) per provare le revisioni con i gesti; «una decisione, dalla scelta alle righe della sua lezione» è circa 7 ms.

**§3.7 Rivedi dubbi e correzioni.** Hanno la forma di `qml/ReviewDeck.qml` (anche Rivedi figure; non Rivedi impaginazione): all'inizio l'elenco delle lezioni con quanto resta, un clic apre la lezione con tutti i suoi elementi uno sotto l'altro, interi (ciò che è deciso è oscurato), con a destra le scelte colorate. I tasti valgono per l'elemento evidenziato (un clic, ↑ ↓; ← → la lezione prima e dopo, Esc l'elenco): le letture 1-9, A conferma o tiene, L toglie, M correggo io, S decide il modello o sistema, R riapre. Niente si sposta da sé: la lezione si ricorda per nome e resta aperta anche se per un momento non ha più niente; gli elementi si tengono per chiave (un `ListModel` aggiornato con il minimo: uno che c'era non si rifà); quando qualcosa cambia altezza lo scorrimento si corregge sull'ancora (il primo elemento che comincia nello schermo, o quello appena deciso: `hold`), anche in fondo alla lista; la vista scorre da sola solo con i tasti. La pagina della fonte di un dubbio sta in un riquadro di altezza fissa (un clic la mostra intera). Un dubbio dentro un disegno mostra la figura com'è (`figures::drawingAt`, composta da sola, anche fuori dal registro) e, nelle letture, solo ciò che cambia se è un valore (`snippets::differing`: «47 kΩ», «4,7 kΩ»), o la figura com'è con quella lettura se cambia il disegno. La scheda che si vede prende i tasti (`EditorPane.focusCurrent`): un editor nascosto non tiene più le frecce delle revisioni. Rivedi figure ricarica un'immagine solo se il suo file è cambiato (`Workspace::fileStamp` nell'indirizzo) e intanto tiene quella di prima con la sua altezza. Durante una revisione il pannello in basso non si apre da sé. Compilare una lezione da sola rifà solo i suoi avvisi: quelli delle altre restano (prima le lezioni sparivano e ricomparivano in Rivedi correzioni). Prendono la finestra come Rivedi impaginazione, Rivedi figure con l'anteprima accanto. Scegli, «Correggo io», «Decidi tu», «Fai decidere al modello tutti i dubbi» (anche
dal menu della lezione), «Ricorda come regola del progetto», riepilogo, «Riapri», «Annulla la modifica», «Riapri
tutta». Domande, letture e aggiunte si disegnano subito (`TxRendered`, `LatexText`): testo e formule, non
identici al PDF (i riquadri sono il loro nome in grassetto) ma senza attese; il prima e il dopo di una correzione sono il sorgente. In Rivedi correzioni ci sono anche errori e righe fuori misura
dell'ultima compilazione, con «Sistema» (`fixAll(lezione)`). Quando una lezione va nel suo argomento i dubbi seguono il loro
passo nel file che lo contiene. La lista si rilegge ma cambia solo ciò che è cambiato (`ReviewView.reload`: una riga
uguale a prima resta la stessa).

**§3.8 Figure.** Registro unico, «Ridisegna», «Ritaglia dalla fonte», «Ricontrolla con le fonti» (l'agente rilegge le
fonti e propone un piano). Rivedi figure (`qml/FiguresView.qml`) ha tutte le figure delle lezioni: quelle scritte fuori da
Converti (a mano, dall'agente, portate da fuori) entrano nel registro quando lo si apre (`figures::adopt`: il segno
`% img <lezione>-NN` sulla riga del `\begin`, stato «scritta»; l'impaginazione non lo conta come una modifica). Di ogni
figura: la didascalia come nel PDF (`figures::caption`: il comando dello stile, anche se la descrizione lo dice con un
esempio, o `\caption`; altrimenti la descrizione della conversione), la resa com'è nella lezione (`figures::render`,
compilata da sola con il preambolo di `main.tex` e rifatta quando cambia il codice, un'immagine inclusa o il testo di uno stile: non l'ora di `texfix.sty`, né i pacchetti che un altro disegno ha chiesto; una `\caption` dentro la figura lì vale come nella figura) e,
se viene da un'altra, l'originale accanto (il pezzo della pagina della fonte, o la resa del codice dell'autore, tenuto in
`salvataggi/figure/<nome>-autore.tex`). Rese e originali che mancano si fanno in un lavoro, «Preparo le figure». «Vai
alla figura» la mostra nell'anteprima del documento (non apre il `.tex`). Il salto al PDF (`Workspace::toPdf`, anche ⌘J) cerca la riga nel PDF mostrato, poi in quello della lezione e in quello del documento, se non sono più vecchi del file, e mostra quello che ce l'ha (`showPdf`): il PDF mostrato può essere un'altra lezione compilata da sola; se nessuno è aggiornato si compila. Accettare o rigenerare una figura porta in cima la prossima da rivedere, scorrendo in fretta (`ReviewDeck.next(…, "top")`, `toTop`: la meta si rilegge a ogni passo); mentre scorre niente di pesante: la scheda cambia subito nella vista, la scrittura, l'avvio di «Rigenera» e le riletture aspettano che sia ferma (`whenStill`; con 40 figure il passo più lungo è sceso da 72 a 18 ms). `figureItems` legge i segni di ogni lezione una volta e passa la lezione a `caption` e `rendered` (`lesson`: non la si cerca fra tutte), e `span` cerca il segno senza espressioni regolari: da 160 a 24 ms con 120 figure. Accettata, la scelta diventa «Accettata», piena nel verde `Theme.accepted`, e resta solo «Riapri»: niente «Rigenera», commento o ritaglio. Mentre si rigenera la figura è oscurata, con «Rigenerazione in corso», e niente si sceglie. Rigenerare è un lavoro, «Ridisegno le figure», con una coda: le figure rigenerate mentre gira vi si aggiungono e vanno insieme (quante chiamate permette la velocità dei lavori), ognuna compare appena è pronta («la rigenero…» intanto), un passo solo della cronologia alla fine; il disegno nuovo prende il posto del solo disegno (`drawingSpan`: il tikzpicture con i suoi `\resizebox`, o l'immagine), `\centering`, `\caption` e `\label` restano. Si accetta (una per una, «Accetta tutte» in una lezione, o in alto «Accetta tutte» e «Riapri tutte»; `decisione` nel registro; le figure
non accettate contano fra quelle da rivedere), si rigenera con un commento facoltativo per il disegnatore (vede anche
il disegno com'è; senza fonte rifà quello) e, se viene da una fonte, si passa fra l'ultimo disegno
(`salvataggi/figure/<nome>.tex`, che resta anche passando al ritaglio) e il ritaglio, che si sistema a mano: riquadro e
cancellino sulla pagina (`cancellino`, `riquadro_scelto`: esatto, senza margine).

**§3.9 Impaginazione.** L'impaginazione non usa il modello: ogni mossa si misura compilando la lezione (una lezione con molte figure
costa 7-10 secondi a compilazione, ed è lì che va il tempo). L'ordine conta: in ogni lezione c'è una mossa attuale, la prima ancora da rivedere
(`role` in `layoutItems`: chiusa, attuale, attesa). Quelle prima sono oscurate e non si toccano più; quelle dopo aspettano.
Per cambiarne una già decisa si torna indietro una alla volta: la × che compare passando sull'ultima scheda decisa della lezione annulla quella
scelta e si torna lì (`layout::reopen`: la mossa torna com'era quando il programma l'ha lasciata, da `origine` nel registro). Su una mossa sistemata a mano
la × rimette anche la lezione e le sue mosse com'erano prima della modifica (`Workspace::keepManual` le tiene in
`build/impaginazione/<lezione>/<blocco>-prima-della-modifica.json`), se dopo non è stato scritto altro nella lezione.
Se una decisione cambia la lezione le mosse non decise che seguono si tolgono e si ricalcolano (`layout::dropAfter`, poi
`layout::lesson`). Ciò che il programma non risolve (un a capo non basta, più lungo di una colonna, un grande vuoto) è
«segnalata», senza una riga sua: è da rivedere come le altre, con Accetta, a mano o all'agente, e senza «Lascia com'era». «Elimina le impaginazioni» (`layout::reset`, con
conferma) toglie tutte le mosse dalle lezioni non fatte per farle rifare. Ogni lezione ha un tasto solo per rimpaginarla, «Impagina di nuovo…», con un menu: «Dal punto cambiato in giù» (se la lezione è cambiata: `paginateLesson`) e «Tutta da capo, anche le mosse decise» (`Workspace::repaginateLesson`: toglie tutte le mosse e la rimpagina in un lavoro; ⌘Z le rimette; anche nel menu della lezione nell'albero). Rivedi impaginazione prende tutta la finestra: i
pannelli si chiudono e tornano com'erano quando la si lascia (`ProjectView.syncReview`). È fatta come nella vecchia Texfix
(`qml/LayoutView.qml`): la panoramica, lezione per lezione, con una scheda piccola per mossa (stato, nome del blocco, una
pagina) e «Accetta le restanti»; un clic apre la scheda, con le pagine «Com'era» e «Com'è venuta» a sinistra e a destra le
scelte colorate (Accetta A, all'agente S, a mano M, com'era L; frecce per la scheda prima e dopo, Esc per la panoramica).
Nella modifica a mano le prove non restano finché non si preme «Applica alla lezione»: «Chiudi senza applicare» (o chiudere
la lezione) rimette la lezione e il registro com'erano (`Workspace::restoreManual`). Una lezione senza marcatori dei blocchi (scritta a mano o portata da fuori) resta da impaginare, e
l'impaginazione glieli aggiunge. La revisione elenca anche le lezioni ancora da impaginare. Un clic sul testo di una mossa
apre le pagine in piccolo del prima e del dopo (`layout::snap`, in `build/impaginazione/<lezione>/`), con il contorno del
blocco rosso com'era e verde com'è venuto. Sono solo le pagine che servono: quelle su cui sta il blocco, più la pagina prima se comincia in cima alla prima colonna (il vuoto lasciato), al più tre; il dopo anche quelle del prima. Nella scheda prima e dopo stanno affiancati, le pagine una sotto l'altra e allineate per numero (una che un lato non ha lascia il posto vuoto), una pagina alta quanto la vista, e si scorrono insieme. Le pagine fatte prima (sempre due, la pagina del blocco e la dopo: senza `pagine` nel `.json`) si mostrano ridotte a quelle con il blocco (`shownPages`) e il loro dopo si rifà. Le copie che iCloud lascia accanto («…-03 2.png») non sono pagine (`pagesOf`), e dopo «Risolta» a mano si rifà dalla lezione com'è (`layout::retake`). Rimpaginando una lezione il dopo si rifà anche per le mosse che c'erano già; ogni dopo si ricorda da quale testo della lezione è fatto (`testo` nel suo `.json`): se la lezione non è più quella (cambiata a mano, o tornata indietro con la cronologia, che non tocca `build/`), la revisione non lo mostra e, appena niente lavora, lo rifà con una compilazione sola (`layout::oldShots`, `Workspace::refreshShots`; la lezione non si tocca), e così anche un dopo che manca a una mossa fatta o applicata; togliere una mossa non cancella le sue pagine in piccolo (se torna con ⌘Z servono); se la lezione è cambiata da allora il loro segno «invariata» cade; la revisione è sempre quella della lezione com'è: accanto all'impronta si tiene il testo misurato (`build/impaginazione/<lezione>/misurata-<impronta>.tex`, le ultime dodici); se la lezione cambia, le mosse dal blocco che contiene il punto cambiato in giù, decise o no, guardavano una pagina che non c'è più (`layout::changedBlocks`): nella revisione sono «cambiata», senza pagine in piccolo, e la lezione dice «Cambiata.» con «Impagina di nuovo» (`Workspace::paginateLesson`; non si rimpagina da sé): `layout::lesson` le toglie (`dropChanged`) e le rifà, mentre quelle sopra restano decise (senza il testo misurato si rifà tutta la lezione). Decidere una mossa non misura la lezione: l'impronta segue la decisione solo se era quella misurata; dopo una modifica a mano applicata le mosse che seguono, anche decise, si tolgono e si rifanno (`dropAfter(…, edited)`); un blocco che ha già una mossa non si riprova (la sua riga finirebbe scritta due volte: c'è una prova). Ciò che sta sopra l'ultima mossa decisa non prende mosse nuove: l'utente l'ha già visto (un riquadro scritto nella modifica a mano sopra il blocco verrebbe prima della mossa decisa). Una mossa che fa uscire qualcosa dalla colonna non resta. Un'unità spezzata fra due pagine (a pagina nuova, o spezzata fra due paragrafi); un titolo
rimasto in fondo senza il suo testo (a pagina nuova con lui); un grande vuoto prima di un'unità che non ci stava (una figura si
rimpicciolisce quanto basta, `\scalebox{…}{% impaginazione` … `}% impaginazione` attorno al disegno, fino al 55%; se non basta resta
dov'è con un a capo e il vuoto è voluto; il resto si segnala); ciò che non si spezza (una figura, un riquadro intero) ed è passato oltre
da solo lasciando poco vuoto (fra il 2% e il 25%) prende un a capo che fissa il punto, di solito «invariata»; una formula rimasta in fondo senza la frase che la commenta (passa oltre con il paragrafo che la introduce: da una riga vuota, o da dopo la formula di prima se il paragrafo nel sorgente continua, e allora la riga è `\par\newpage\noindent % impaginazione`) e un elenco che lascia
una voce sola dall'altra parte (la penultima raggiunge l'ultima, o l'elenco passa oltre con la sua frase): `breakBefore`, un a capo dentro il blocco
(`\par\newpage % impaginazione` nel testo, il comando dello stile in un riquadro), se il vuoto è al più il 25%. Qualunque unità passata oltre
lasciando un grande vuoto prende un a capo e il vuoto è voluto. Resta segnalato solo ciò che nessuna mossa sistema: un riquadro senza una
cucitura dove spezzarlo, una formula o un elenco che a capo lascerebbero troppo vuoto, un titolo che un a capo non riunisce al suo testo. Un'unità che finisce con poche righe sulla pagina dopo resta intera allungando la pagina
(`\enlargethispage`, su una colonna sola). Se no, un riquadro con delle formule in display che sfora di una o due righe prende uno o due millimetri prima di alcune (al più tre: `\vspace{-1mm} % impaginazione`, il meno che basta; anche su due colonne). Un capoverso che finisce con una riga o due sulla pagina dopo resta intero allungando la pagina (su una colonna sola; la riga va subito prima del capoverso, dentro il blocco: `after` «+N», la riga contata dal marcatore). Una figura citata (`\ref`, `\cref`…) da un capoverso lontano almeno due colonne o pagine va subito dopo il capoverso (o il riquadro) della prima citazione, se così le sta vicino; al suo posto resta `% qui stava <blocco>, … % impaginazione`, che «lascia com'era» ed «Elimina le impaginazioni» usano per rimetterla. Mettere e togliere una mossa passa da due funzioni sole (`apply`, `unapply`). `texfix.sty` non spezza una parola fra due pagine (`\brokenpenalty`). Ogni mossa si accetta, si lascia com'era, si sistema a mano o si manda
all'agente. A mano (`ProjectView.startManual`): Progetto e chat si chiudono, la lezione si apre al blocco accanto alla
prova, che è della lezione sola (la prima si compila da sola, poi «Prova» o ⌘B). La striscia in alto dice che cosa c'è
da sistemare e ha «Vai alla mossa» (nell'editor e nella prova), lo scambio «Con la mossa · Senza la mossa», i comandi
pronti da inserire alla riga del cursore (`\newpage`, il comando dello stile per spezzare, `\vspace{-2mm}`). ⌘J porta
dal cursore alla prova (se la riga non lascia segno, una vicina). «Risolta», «Torna alla revisione» o
chiudere la lezione dall'editor rimettono i pannelli com'erano e ricompilano il documento. Una mossa si decide anche
mentre un lavoro gira, purché non stia lavorando su quella lezione. Righe sole in cima o in fondo le evita `texfix.sty`. Con poco spazio (finestra sotto i 900 px) la prova va sotto l'editor (`ProjectView.stacked`).

I tre giri (unità a cavallo, titoli, vuoti e formule) si ripetono finché uno non cambia più niente, al più otto volte: una figura
rimpicciolita o un a capo spostano ciò che segue, e un riquadro può finire a cavallo dopo. L'ordine conta anche qui: alla fine di ogni giro le mosse fatte prima di un'altra che sta più in alto nella lezione (e che cambia la pagina:
non una «invariata») si tolgono, perché guardavano una pagina che non c'è più, e il giro dopo le rifà. Un titolo che comincia nell'ultimo 13% della
colonna (`NEAR_END`) passa oltre con il suo testo, anche se due righe gli stavano sotto. Le misure non guardano le righe vuote: SyncTeX le mette dove comincia ciò che le segue, magari nella colonna dopo (un riquadro che cadeva già su una cucitura si spezzava alla cucitura prima, lasciando un vuoto; uno con una riga vuota prima di `\end` sembrava stare in una colonna). Una formula che finisce con un punto (anche se dopo, prima dell'`\end`, c'è solo un `\label`), seguita da una frase che comincia con la maiuscola, non ha un commento da cui è separata: resta dov'è; se la frase nuova comincia in fondo alla colonna e continua nella dopo, passa oltre lei (`\par\newpage\noindent` proprio prima, se il vuoto è al più il 25%; senza, niente). Dove comincia una riga lo dice il suo segno più indietro (`whereStarts`): una riga del sorgente su due colonne SyncTeX non la elenca per forza dall'inizio. Un `.aux` troncato (una compilazione interrotta) non ferma un lavoro: anche `Compiler::compileSync` lo butta e ricompila, una volta. Ogni prova lascia il PDF com'era con la prova: chi misura dopo ricompila prima (`breakInside` lo fa da sé, e se l'ultima cucitura non regge
prova le due prima). Le misure: un'unità che non si spezza sta dove sta il segno più alto delle sue righe (`tallest`: la prima riga lascia un segno
in fondo alla colonna di prima, lo spazio che la precede); i segni fuori dall'area del testo non contano (`spotOf`: una riga su cui
la pagina si chiude si prende intestazione e piè di pagina).

**§3.10 Errori e righe.** Gli errori al modello; con errori in una lezione non fatta la barra ha «Risolvi errori» (`Workspace::errorLessons`, `fixAll("", true)`: solo le lezioni con errori). Le righe: prima una formula in display troppo larga spezzata a ogni
segno di relazione o a un + (`fix::splitDisplay`), poi il paragrafo spezzato a una fine di frase, poi il modello. Un paragrafo è anche una voce d'elenco (`\item …`), un `\paragraph{…}` con il suo testo e il titolo di un riquadro (`\begin{…}[titolo]`, solo se l'avviso comincia lì): prima `fix::paragraph` li prendeva per struttura e «Risolvi tutto» lasciava le loro righe senza provarci; una formula larga che `splitDisplay` non spezza (un `align*`) va al modello com'è.

**§3.12 Lavori, §3.16 Version control.** Fatti. Version control: differenze affiancate (in colonna
con poco spazio o a richiesta), scelta dei file del commit con la spunta.

**§3.13 Agente e chat.** L'agente della chat non fa niente nella chat (decisione del 23/11/2026): legge, spiega, apre le viste del programma, avvia le sue azioni e consegna piani; ogni modifica alle lezioni è un piano che «Avvia» esegue come un lavoro (pausa, «Annulla tutto il lavoro», esito), anche la mossa di impaginazione «all'agente» (`Workspace::layoutToAgent`, un lavoro con `core/Worker`). I tre modi dicono quanto avvia da sé: Automatico ciò che non usa il modello, Chiedi conferma niente, Autonomo tutto. Streaming, righe degli strumenti che si aprono (che cosa ha chiesto), Sonnet o Opus.
Allegati con miniature (trascinati o scelti; copiati in `salvataggi/chat/allegati/`), foto di un pezzo della finestra,
⌘L porta la selezione nel messaggio, storico con elimina a due clic, una chat con il suo nome per ogni procedura
(`Chat::startProcedure`: crea e migliora profilo e stile, «Ricontrolla con le fonti», che consegna un piano). Il limite di utilizzo la chat lo dice con l'ora. Se la chat di prima non si riprende, riparte con la conversazione nel messaggio. L'agente è
chiuso nel progetto in tutti e tre i modi: ogni richiesta di permesso passa da `conferma`, che nega da sé ciò che sta
fuori dalla cartella (provato con il modello vero).

**L'utilizzo e i lavori** (decisioni del 23/11/2026). Nel pannello che si apre dalla barra «Claude» in alto, e in una riga
della finestra del lavoro (`qml/UsageControls.qml`), si sceglie la velocità dei lavori (Piano, Normale, Veloce) e il tetto
(acceso o spento, dal 10 al 95%, di 5 in 5; un segno sulla barra): si ricordano nelle preferenze (`lavori/velocita`,
`lavori/tetto`, `lavori/tetto_percento`) e valgono anche per il lavoro che gira. Al tetto un lavoro si ferma come al limite
(`pausa_per` «tetto») e riparte da sé quando la finestra si azzera, anche dopo una riapertura (`loadRun`); la chat non ha
tetto (`limited(…, capped = false)`). La stima di «Avvia» si dice anche in finestre (`Workspace::windowsFor`, `planCost`:
«Ci sta nella finestra di adesso», «Ci vogliono circa 3 finestre di 5 ore», la parte della settimana), nel piano e, per ciò
che resta, nella finestra del lavoro. In Attività un lavoro fermo che aspetta la finestra è una riga sola, con «Apri».

**§3.17 Attività.** Nel pannello in basso, accanto ad Avvisi e Console: una riga per la compilazione, il lavoro, l'agente,
il lavoro di «Avvia» (con la pausa e «Apri»), il lavoro da riprendere, i lavori finiti da poco. Ciò che aspetta il limite di utilizzo
(`Workspace::limited` prima di ogni azione con il modello, `later` per un lavoro che il limite ha fermato, con `restartJob`;
la chat con `Chat::resend`, solo nella stessa chat): riparte da sé quando la finestra si azzera (`nextLater`, ogni mezzo
minuto e a ogni fine lavoro), con «Adesso» e «Lascia stare».

**§3.18 Tag di provenienza.** Li disegna la vista del PDF, dai marcatori dei blocchi; non sono nel PDF su disco (scelta
confermata dall'utente il 15/11/2026).

**§4 Regole e stile.** Regole editoriali nelle Preferenze; ogni progetto ha uno stile (i tre predefiniti, o uno importato). All'importazione il modello legge il `.sty`
e propone ruoli (parole libere: «massima», «caso clinico»), prefissi, note, macro e convenzioni (`styleswitch::propose`),
poi l'utente conferma o scrive un ruolo suo (`StyleRolesSheet`). Al cambio di stile gli ambienti con lo stesso ruolo si
scambiano da soli. Al cambio di stile gli
ambienti senza corrispondente sono una domanda (`orphans`, `qml/StyleMatchSheet.qml`); le macro dello stile di prima
cambiano nome se il nuovo ne ha una con lo stesso significato, altrimenti la loro definizione passa in `texfix.sty`
(`macro_portate` in `progetto.json`). Se il `.sty` del progetto cambia (l'agente, o l'utente che lo salva) la
descrizione lo segue (`refresh`) e un ambiente nuovo è una domanda. La libreria: gli stili di Texfix (`:/stili/`) e
quelli dell'utente (Preferenze › Stili; fra i dati del programma, `stili/`). Profili di partenza.
A confronto con la vecchia app sulle stesse pagine (`../prova-texfix`, src4.pdf e src5.pdf): stesse famiglie di
riquadri, stesso numero di definizioni e di figure; la nuova dà titoli alle sezioni, mette in un riquadro
un'osservazione che la vecchia lasciava in prosa, e non va a capo nel sorgente. Simili, non uguali.

**§5 Prove.** `./build.sh prove` (87 prove del motore), `./build.sh misure` (i tempi di ciò che l'interfaccia rifà
spesso, contro `tests/misure.txt`; `--scrivi` li riscrive; valgono solo con `build/` in RelWithDebInfo, e `build.sh misure` la riconfigura se un editor l'ha messa in Debug). Dei riferimenti della vecchia app sono portate le formule in display vere (`tests/dati/display.json`), per la mossa
sulle formule; il resto dipende da prompt e stile, che qui sono cambiati per scelta.

Attenzione in QML: una proprietà non può chiamarsi `on…` con la maiuscola dopo (`onStyles`): viene presa per un
gestore di segnale e vale sempre falso.
