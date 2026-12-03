# Piano: la Texfix per «latexgne new 2»

Decisioni del 28/11/2026. Texfix serve a creare e sviluppare un progetto nuovo, «latexgne new 2», con un approccio nuovo
allo smistamento. Tutto ciò che non serve a questo si toglie: i progetti fatti con le versioni di prima non si aprono
più.

**Il piano è una lista da spuntare** (decisione del 02/12/2026): ogni passo e ogni sua voce è `- [ ]` da fare o `- [x]`
fatta. `tools/piano.sh` ne fa la vista, `build/piano.html` (`--apri` la apre nel browser, che si rilegge da sé ogni
pochi secondi): in cima ciò che resta da fare, in fondo e sbiadito ciò che è fatto, a ogni livello. Le voci restano nel loro
ordine logico, quello del file (i passi dal primo all'ultimo, le voci di un passo nell'ordine in cui si fanno): la vista
sposta in fondo le fatte senza cambiarne l'ordine. Una voce nuova si scrive dove va logicamente, non in fondo.

Si lavora un passo alla volta. Ogni passo:
- finisce con tutte le prove che passano (`./build.sh prove`), le foto delle viste toccate, CLAUDE.md e SPEC.md
  aggiornati e un commit;
- spunta qui le sue voci, con le decisioni prese strada facendo, e rifà la vista (`tools/piano.sh`);
- scrive qui ciò che non fa subito (una voce fatta a metà, rimandata, una verifica che resta), con il perché, come voce
  da fare nel passo in cui andrà fatta: niente resta solo nel censimento, in un commit o in un messaggio (decisione del
  30/11/2026). Lo stesso per ciò che si rallenta o si scopre ottimizzabile, con i numeri di prima e di dopo.

Il passo dopo comincia solo quando il precedente è fatto, salvo dove è detto.

## Il nuovo approccio, in breve

- **Due passi.** Prima le fonti aggiunte, fra loro: si leggono, si trovano le intersezioni, ne escono i concetti (uno per
  cosa spiegata, con le parti di ogni fonte e, se la fonte lo dice, la data). Poi i concetti contro il progetto: in comune
  con ciò che c'è, o collocati. Se il progetto è vuoto, i concetti costruiscono la struttura.
- **Una struttura sola, per argomenti.** Un file per argomento; dentro, i pezzi di lezione con `\lezione{N}{data}`.
  - L'ordine è quello degli argomenti; le date sono etichette, e dentro un argomento le lezioni vanno in ordine di data.
  - Le date sono una funzione, «Riconosci le date delle lezioni»: dalle fonti si capisce quando è stato spiegato ogni
    concetto, e i concetti si raggruppano in lezioni.
  - Un concetto senza data va in fondo a una lezione come approfondimento, o in una lezione senza data a sé, anche fra
    lezioni con data se gli argomenti lo chiedono.
- **Il grafo del piano in tre colonne:** fonti → concetti → lezioni del progetto.
- **Una versione nuova di una fonte** segue gli stessi passi, e il risultato è quello che si avrebbe avuto usandola fin
  dal primo smistamento. Ciò che l'utente ha deciso resta dove non contraddice la fonte; dove la contraddice, un dubbio.

## La lista

- [x] **Prima del piano** · fatto

    - Gestisci fonti (`72b48d4`): il gruppo Fonti nell'albero, il registro `salvataggi/fonti.json`, la scheda «fonti:».
      Resta.
    - La versione nuova di una fonte, prima maniera (`201e8a3`): la mappa sa che cosa veniva dalla vecchia, «Correggi con
      la versione nuova», «Non più nella versione nuova», `segnala_dubbio`, la vecchia tolta con le sue figlie. Rifatta al
      passo 6 sui principi nuovi, riusando ciò che reggeva.

- [x] **Passo 0 — Le fonti originali di latexgne** · fatto il 29/11/2026

    Fatto: 11 file in `LabSS/fonti latexgne/`, ognuno verificato con `cmp`. `notes_LabSS (1).pdf` e `(2).pdf` sono identici
    a `notes_LabSS_1/2.pdf`: copiati una volta sola. `DAFD_Notes` e `LezioneDFT` restano fuori (decisione dell'utente).

    Una cartella `LabSS/fonti latexgne/` accanto ai progetti, con le copie delle fonti originali. Si copia e basta: i
    progetti non si toccano.

    | File | Da dove |
    |---|---|
    | `labss1.tex`, `labss2.tex`, `labssex.tex` | `latexgne_labss_new/fonti/usate/smistate/` (uguali a quelli in `latexgne_LabSS/fonti/coda/`) |
    | `appunti_2026-09-29.tex`, `…-09-30`, `…-10-06`, `…-10-07`, `…-10-14` | `latexgne_LabSS/fonti/usate/lezione 1-5/` |
    | `notes_LabSS_1.pdf`, `notes_LabSS_2.pdf` | `latexgne_LabSS/fonti/usate/lezione 1-2/` |
    | `document.pdf` (Appunti di laboratorio di segnali e sistemi, F. Faccenda, 38 pagine) | `latexgne_LabSS/fonti/usate/` |

    Si controlla ogni copia con `cmp`. Da chiedere all'utente:
    - `notes_LabSS/notes_LabSS (1).pdf` e `(2).pdf` sembrano gli stessi file di `notes_LabSS_1/2.pdf` (stessa dimensione):
      da verificare, non da copiare due volte;
    - `DAFD_Notes_….pdf` e `LezioneDFT_….pdf` stanno nella cartella LabSS ma non nei progetti: vanno fra le fonti? NO

- [x] **Passo 1 — Censimento** · fatto il 29/11/2026

    Fatto: `CENSIMENTO.md`, dopo un giro automatico e la lettura di tutte le righe di motore, programma e QML (delle prove
    la struttura): 90 voci (11 V, 10 D, 9 M, 28 A, 15 S, 17 F). Le tre domande hanno avuto risposta il 29/11/2026: `myprofile`
    resta solo nella libreria dell'utente; le fonti usate in `fonti/usate/` e `fonti/usate/pezzi/`; `Workspace` si divide al
    passo 7. In fondo al censimento, che cosa entra nel passo 2.

    **Solo lettura: nessuna modifica al codice.** Serve a decidere la pulizia (passo 2) e l'ottimizzazione (passo 7).

    **Che cosa si guarda.** Ogni modulo di `src/core`, `src/app` e `qml`, gli strumenti dell'agente, i gesti, le prove, gli
    script, SPEC e CLAUDE.md.

    **Come si fa:**
    - per ogni modulo: a che cosa serve, quanto è grande, chi lo chiama (grep dei simboli, LSP), quali prove lo coprono;
    - per ogni funzione pubblica: chi la usa. Nessuno: è codice morto;
    - si percorrono a mano i flussi che restano (crea progetto, aggiungi materiale, smista, avvia, rivedi, impagina, figure,
      chat, versione nuova) e si segna ciò che toccano;
    - si leggono le parti più complesse (impaginazione, conversione, `Workspace.cpp` di 3800 righe, `Run`, `Sort`) cercando
      logiche che si possono dire più semplici.

    **Ogni voce trovata ha un tipo:**
    - **(V) vecchi progetti:** compatibilità con le versioni di prima, da togliere;
    - **(D) per data:** strade che esistono solo perché un progetto può essere per data, da togliere;
    - **(M) morto:** codice che nessuno usa, da togliere;
    - **(A) da accorpare:** due posti che fanno la stessa cosa (regole ripetute, espressioni regolari dei marcatori copiate in
      più moduli, letture di `progetto.json` sparse…);
    - **(S) da semplificare:** logiche complesse che si possono dire in meno;
    - **(F) falle e non sensi:** errori, casi non gestiti, comportamenti che contraddicono SPEC, stati che si perdono;
    - **(N) necessario:** resta com'è.

    **Da dove si comincia a guardare** (già noti, da verificare):
    - (V) `Project::complete` (progetti senza stile, `DEFAULT_STYLE`), il profilo `myprofile` e `Profiles::keepMine`, le
      macro portate da uno stile di prima (`carried`, `macro_portate`), le fonti figlie senza registro riconosciute dal nome
      e dalle righe `% da` (`sources::map`), le pagine in piccolo fatte prima di `pagine` (`shownPages`), i casi [C] di SPEC
      legati ai formati di prima;
    - (D) `Settings::topics` e `byTopic()`, `reorganize::toLessons`, `Workspace::backToLessons` e `setByTopic`, la scelta
      «per data o per argomento» in `ProfileSheet`, `addToMain` per data, `Convert::Wanted` senza argomento, i numeri delle
      lezioni per cartella «lezione N», la regola `owns` per cartella in `sources::map`;
    - (M) il compito «versione» in `core/Run`, `newlesson::nextNumber`/`lastFile` se il passo 4 li rende inutili, i gesti
      di funzioni tolte, le preferenze non più lette;
    - (A) le espressioni regolari dei marcatori dei blocchi (Workspace, Sources, NewLesson, Concepts, Blocks), le letture di
      `in-arrivo*.json`, i «chi è la lezione di questa fonte».

    **Che cosa ne esce.** `CENSIMENTO.md`: una riga per voce con tipo, posto (`file:riga`), che cosa fare, quanto costa,
    rischio e in quale passo si fa (2 o 7). In fondo, le domande per l'utente. L'utente lo legge prima del passo 2.

- [x] **Passo 2 — Pulizia** · fatto il 29/11/2026

    Fatto, in sei commit, con tutte le prove che passano (81) e foto delle viste toccate:
    - le falle piccole: le immagini di QML con `Workspace.fileUrl`, le revisioni che salvano le schede e l'editor che avvisa
      (R1), le figure accettate come passo della cronologia (R3), F14, F17; F6 era il commento di `files::bare`, sbagliato;
    - il codice morto (M1-M8), con F1;
    - i progetti di prima (V1-V4, V6, V9, V10): formato 2, un progetto di un altro formato si rifiuta con un avviso e non si
      tocca; uno stile sempre;
    - «per data» (D1-D9): una struttura sola; ogni lezione scritta va nel suo argomento (con la conversione di adesso, alla
      fine del lavoro: F7 resta per il passo 3);
    - le fonti usate (S2, V5, A4, A5, A20): `fonti/usate/` e `fonti/usate/pezzi/`, `sources::archive` e `sources::find`;
    - SPEC.md (V8).

    Restano come erano, di proposito: V7 (togliere le cartelle vuote in `fonti/usate` vale ancora), V11 (un CLI `claude` di
    prima), D10 (al passo 3). Per il passo 7: `runPauseKeepsConversation` aspetta tempi fissi e sotto carico può fallire.

    Il testo di com'era previsto:

    Si fanno le voci che il censimento assegna al passo 2 (elenco in fondo a `CENSIMENTO.md`).
    - **Formato:** `progetto.json` con `"formato": 2`. All'apertura un progetto che non è del formato nuovo si rifiuta con
      un messaggio chiaro («creato con una versione di Texfix che non è più compatibile»), senza toccarlo.
    - **Una struttura sola:** spariscono «per data», «Riorganizza per data di lezione» e «Riorganizza per argomenti» (un
      progetto nasce per argomenti), e le loro voci di menu, gesti e prove.
    - Si toglie anche il codice morto trovato; le prove che lo provavano si tolgono con lui.

    Un commit per gruppo di voci, così ogni taglio si annulla da solo.

- [x] **Passo 3 — La struttura per argomenti con le date** · fatto il 29/11/2026

    Fatto, con le proposte approvate dall'utente: `core/Course` al posto di Reorganize (pezzi, collocazione per data, lo
    stesso giorno nello stesso pezzo, approfondimenti, numeri per data, argomenti nuovi ricordati per titolo e riordinati per
    file); `\approfondimento` in `texfix.sty`; «Riconosci le date delle lezioni» (`Settings::dates`); la conversione colloca
    la lezione subito dopo averla messa insieme (F7); nel lavoro un compito dell'agente aspetta la conversione sullo stesso
    argomento (F8); i compiti dell'agente hanno la data (F9); la regola delle date nella trascrizione (D10); l'albero con le
    lezioni dentro gli argomenti; le revisioni per argomento, con la lezione di ogni elemento (R10); «Aggiungi materiale a
    questo argomento» (F3); gli agenti sanno della struttura. Prova nuova `lessonPieces`; foto di albero, Rivedi dubbi e PDF.
    Dove va un concetto (lezione, approfondimento, senza data) lo deciderà la mappa al passo 4: qui c'è come farlo.

    Il testo di com'era previsto:

    **Da decidere all'inizio del passo** (la proposta è fra parentesi):
    - un pezzo di lezione dentro un argomento (`\lezione{N}{data}` prima del pezzo, come oggi);
    - una lezione senza data (`\lezione{}{}`: un pezzo senza etichetta di data, nel punto che la logica dice);
    - un approfondimento (un comando di Texfix in `texfix.sty`, `\approfondimento{titolo}`, che ogni stile mostra uguale, in
      fondo al pezzo della lezione);
    - i numeri delle lezioni (l'ordine delle date in tutto il corso; una data nuova in mezzo rinumera le righe `\lezione`,
      senza modello);
    - l'albero (Argomenti, e dentro ogni argomento le sue lezioni con la data, gli approfondimenti contati).

    **Che cosa si fa:**
    - l'impostazione «Riconosci le date delle lezioni», accesa per default;
    - `texfix.sty` scrive `\lezione` e `\approfondimento`;
    - la collocazione (`reorganize::place`) sa mettere un pezzo nella lezione giusta dentro un argomento, in ordine di data,
      e un approfondimento in fondo a una lezione;
    - revisioni, impaginazione, figure e dubbi lavorano per file di argomento.

    **Prove:** collocazione, numerazione, approfondimento, lezione senza data in mezzo.

- [x] **Passo 3 bis — Le revisioni** · fatto il 29/11/2026

    Fatto: R2 (ogni lavoro dice le lezioni che tiene; lì le scelte sono spente con il perché, anche nel motore), R4 (dopo ⌘Z
    la revisione porta in vista l'elemento cambiato), R5 (una decisione rifà la sua lezione sola: circa 7 ms nel motore
    contro più di 40, più il processo git, di prima; l'albero intero dopo, a vista ferma), R6-R8 (righe, schede e scheda
    aperta per chiave; le pagine in piccolo con la cache), R9 (gli stessi tasti nelle quattro), R11 (la mossa porta il nome
    del suo blocco). Provato con il progetto finto di `texfix_bench --progetto`: foto di una decisione e del suo ⌘Z, di un
    lavoro che tiene la lezione, di Rivedi impaginazione con mosse vere e di Rivedi figure. Resta per il passo 7 la parte di
    S1 (le righe delle revisioni costruite nel motore, dove si provano).

    Il testo di com'era previsto:

    Rivedi dubbi, correzioni, figure e impaginazione: le voci (R) del censimento che non sono già nel passo 2.
    - **Funzionamento:** una decisione non si perde mai (né per un editor con modifiche in sospeso, né per un lavoro sulla
      stessa lezione); la scheda aperta si tiene per chiave.
    - **⌘Z:** ogni decisione è un passo con il suo nome; dopo ⌘Z la revisione mostra l'elemento tornato indietro.
    - **Fluidità:** una decisione rilegge solo la sua lezione, una volta; le schede e le immagini non si rifanno se non sono
      cambiate. Una misura in `texfix_bench` per «una decisione, dal clic alla vista».
    - **Interfaccia:** gli stessi tasti e lo stesso modo di muoversi nelle quattro.

    **Prove:** un progetto di prova con dubbi, aggiunte, figure e mosse (fatto a mano, senza modello); gesti e foto per ogni
    revisione, prima e dopo ⌘Z; la misura nuova.

- [x] **Passo 4 — Lo smistamento in due passi** · fatto

    Fatto (29/11/2026): la lettura con le date; `concepts::unite` (il primo passo, con la proposta fra fonti diverse, tenuto
    finché fonti e decisioni non cambiano); la mappa sui concetti uniti con «deepen»; il piano `versione_formato` 2 con
    «uniti»; `prepare` e la stima che lo traducono (`flatten`) e dividono ogni destinazione per lezione; «una versione sola»
    fra fonti diverse fusa dall'agente; la collocazione che ritrova un argomento nuovo dello stesso piano; il grafo in tre
    colonne, «Le fonti fra loro», le lezioni dentro ogni destinazione; `plans::newId` (S12). F12 non serve più: la stima va
    per concetti. Prova `sortTwoSteps`, le prove dello smistamento riscritte sui due passi, foto del piano.
    Prova con il modello vero (29/11/2026, approvata dall'utente) su `../prova-passo4`, un progetto vuoto con due fonti
    della stessa lezione (`appunti_2026-09-29.tex`, 568 righe, e `notes_LabSS_1.pdf`, 6 pagine a mano), qualità bilanciata:
    il piano 0,28 $ in 50 s (18 concetti uniti, 10 fra le due fonti con che cosa aggiunge ognuna; due argomenti nuovi), «Avvia»
    1,29 $ in 6 minuti (stimati 2,09; la seconda volta la stima imparata era 1,30 e il lavoro 1,41). Trovato e corretto:
    un approfondimento che fa l'argomento perdeva la data (`\lezione{}{}`) e la lezione del suo giorno gli finiva sotto; un
    pezzo con la data va prima di quelli senza; il primo `\subsection` di un approfondimento (preso dal resto della pagina)
    si toglie, e il suo titolo è quello dell'approfondimento; la scaletta della conversione sa dei «soli questi concetti»;
    le lezioni scritte dall'agente hanno marcatori senza la fonte, e le fonti risultavano «senza lezione»: il registro ricorda
    le lezioni di ogni fonte (`sources::usedBy`, da `chiudi_lezione`); un originale rinominato si portava anche le figlie della
    versione di prima; approfondimento è solo un concetto senza data (la mappa ne aveva dato uno con la data); l'agente legge
    i nomi uniti; cantieri ed esito senza i numeri provvisori; i nomi lunghi del grafo con «…». Rifatta su `../prova-passo4b`
    (la lettura riusata): tutto al suo posto, le fonti con i loro argomenti. Per il passo 5: la stima non distingue
    l'argomento nuovo da più fonti (lo scrive l'agente: «agente 0» nel piano).

    Il testo di com'era previsto:

    **Primo passo, le fonti fra loro:**
    - la lettura dei concetti dice anche la data in cui è stato spiegato ogni concetto;
    - con più fonti, una chiamata (il modello più forte) le confronta e ne fa concetti unici. Ognuno ha le parti di ogni
      fonte e, dove due fonti lo spiegano diversamente, che cosa le distingue e la proposta: una versione sola, tienile tutte,
      salta. Con una fonte sola non c'è chiamata.

    **Secondo passo, i concetti contro il progetto:**
    - in comune con il corso: una versione sola, tienile tutte, salta (e «correggi», per le versioni nuove);
    - collocati: argomento che c'è o nuovo (con il posto), lezione per data, approfondimento, lezione senza data;
    - un progetto vuoto: la scaletta degli argomenti, con il programma del corso se c'è.

    **Il piano** (formato «concetti» 2):
    - il grafo in tre colonne, fonti → concetti → lezioni, con i nomi cliccabili che filtrano;
    - i concetti uniti, con le scelte del primo passo, poi le scelte del secondo, la scaletta, il costo;
    - un'istruzione rifà solo il passo che serve.

    **«Avvia»** fa un pezzo per concetto unito (le parti di ogni fonte), poi conversione o agente come oggi, poi la
    collocazione del passo 3. Il registro delle fonti dice per ogni pezzo i concetti e i genitori.

    **Prove:** con il finto modello, tutte e due le chiamate, le scelte, `prepare`. Poi **una prova con il modello vero**
    su un progetto di prova, con poche fonti di LabSS (costo stimato prima e chiesto all'utente).

- [x] **Passo 5 — Gli strumenti intorno** · fatto

    - La stima del costo, ricalcolata per i due passi (le medie imparate in `stime.json` ripartono).
    - L'agente della chat: il suo prompt e gli strumenti (`stato_progetto`, `apri`) parlano di argomenti, lezioni e
      approfondimenti.
    - Gestisci fonti: le figlie mostrano i concetti uniti di cui fanno parte.

    Fatto (29/11/2026): `sort::estimate` decide come `prepare` chi scrive ogni pezzo di una destinazione (un file solo senza
    istruzioni né fusioni: la conversione; più fonti, una fusione, un'istruzione: l'agente, `FUSE_BASE` più metà della
    lettura, `AGENT_READ`, misurati sulla prova del passo 4) e conta le pagine di una fonte una volta sola; sul piano della
    prova dà 1,25 $ contro 1,29 reali (prima 2,09). `stime.json` ha `versione`: le correzioni del modo di prima non valgono.
    `stato_progetto` elenca gli argomenti con dentro le lezioni (numero, data, approfondimenti); il prompt della chat dice
    «la lezione del 29 settembre» come il pezzo di quel giorno. Il registro delle fonti ricorda per ogni pezzo i concetti
    uniti e con quali altre fonti (`sources::UnitRef`), e Gestisci fonti lo mostra. Prove `sortEstimate`, `agentTools`,
    `sortTwoSteps`; foto di Gestisci fonti.

- [x] **Passo 6 — La versione nuova sui principi nuovi** · fatto

    - Il primo passo sulla versione nuova (da sola, con le altre fonti nuove dello stesso «Smista»).
    - Il secondo passo con i concetti del corso che vengono dalla versione vecchia (i marcatori dei blocchi, come oggi):
      - uguale: si salta;
      - cambiato: si corregge (la nuova vince sul contenuto; dove contraddice una decisione dell'utente, un dubbio);
      - nuovo: si colloca (anche una lezione con una data nuova);
      - sparito: un dubbio sul passo;
      - un concetto che la vecchia aveva unito con un'altra fonte: si riunisce con la nuova.
    - La vecchia si toglie con le figlie che venivano solo da lei.

    **Prove:** che il risultato sia quello di uno smistamento fatto dall'inizio con la versione nuova (stesso piano, a meno
    delle decisioni dell'utente), con il finto modello.

    Fatto (30/11/2026). Il primo passo, il secondo con «update», «skip», il nuovo collocato e «gone» c'erano già (prova
    `sortNewVersion`); mancava il sapere da dove viene un blocco nelle lezioni dell'agente, che scriveva i marcatori senza la
    fonte. Ora l'agente scrive sopra ogni blocco nuovo `% @L · <fonte> p.N` e `chiudi_lezione` lo numera tenendo la fonte
    (`blocks::mark`); per le lezioni di prima, un blocco senza fonte è della versione vecchia se il registro dice che la lezione
    viene solo dalla sua famiglia (`sources::usedIn`). La regola della versione è una sola, `sources::versionOf` (A7);
    `sources::replace` toglie la vecchia con le figlie che venivano solo da lei, fa della nuova il genitore delle figlie fuse
    con altre fonti (ricordando la vecchia, F4) e porta alla nuova le lezioni del registro. F2 resta com'è (vedi il
    censimento). Prova `sortVersionFamily`: la mappa sa che cosa viene dalla vecchia anche attraverso un pezzo fuso e una
    lezione dell'agente senza fonti nei marcatori, e le famiglie dopo sono quelle di uno smistamento fatto con la nuova.

- [x] **Passo 7 — Ottimizzazione e rifinitura** · fatto

    - Le voci (A), (S) e (F) rimaste del censimento.
    - I tempi (`./build.sh misure`) contro `tests/misure.txt`.
    - Una rilettura di SPEC.md e CLAUDE.md contro il codice, perché dicano com'è.

    Fatto (30/11/2026): le voci, una per una, nel censimento («Passo 7: com'è andato»); le misure non sono peggiorate e
    c'è quella dell'albero intero; CLAUDE.md dice ciò che è in comune e dove; SPEC.md non nomina più ciò che non c'è (la
    sezione 2 resta il formato della vecchia app, come dichiara). Trovato e corretto: «Avvia» impagina alla fine gli argomenti
    che ha cambiato. Prove: 87.

- [x] **Passo 7 bis — Ciò che il passo 7 ha lasciato indietro** · fatto il 30/11/2026

    Il passo 7 ha fatto meno di quanto era scritto in queste voci, senza chiederlo (30/11/2026). Si fanno per intero prima
    del passo 8, con le prove e le foto.
    - **S1, la finestra del lavoro in una classe sua** (come diceva il censimento): il suo stato (`m_run…`) chiuso lì,
      `Workspace` più piccolo davvero; in QML `Workspace.run…` diventa il nome nuovo; la classe chiede a `Workspace` solo
      ciò che le serve (avviare un lavoro, la cronologia, i messaggi). Oggi è solo in un file a sé, `WorkspaceRun.cpp`. **Fatto:** `app/RunWindow`.
    - **S1, il resto nel motore, con le prove:** ciò che mostrano le revisioni (`reviewItems`, `figureItems`) e la coda di
      «Ridisegno le figure». **Fatto:** `review::shown`, `figures::placed`, `figures::Queue`.
    - **A11, il processo `claude` in un modulo:** la lettura delle righe (utilizzo, limite con l'ora, connessione, risultato)
      è ancora scritta due volte, in `Model::ask` e in `worker::run`; la chat la fa a modo suo. **Fatto:** `Model::Lines`, `Model::limitIn`.
    - **S3, il resto di `layout::lesson`:** il `Where` costruito quattro volte (`whereOf(spot)`), `measure` che rifà
      `geometryOf`, la riga di una mossa tolta in due posti, un giro per funzione. Le prove dell'impaginazione identiche. **Fatto:** `whereOf`, la geometria, `findSign`/`removeSign`; i giri sono funzioni di `layout::Pass` (`units`, `headings`, `holes`, `dropStale`), con i corpi identici; le prove passano uguali.
    - **A22, gli altri tre lavori** con `eachOne` e `jobDone`: `refreshShots`, `renderFigures`, `redoFollowing`. **Fatto.**
    - **La prova del passo 6 come era chiesta:** il piano di una versione nuova confrontato con quello di uno smistamento
      fatto dall'inizio con la versione nuova (stesso piano, a meno delle decisioni dell'utente), con il finto modello. Oggi
      `sortVersionFamily` controlla le famiglie delle fonti e che la mappa sappia che cosa viene dalla vecchia, non i piani. **Fatto:** confronta lezione per lezione le fonti originali; i piani no, perché la mappa vede le decisioni di prima (il perché è nella prova).
    - **S13:** `Project::create` riceve i file dello stile scelto (non la libreria), così il progetto nasce con lui invece di
      nascere con quello di partenza e cambiarlo. **Fatto.**
    - **`runPauseKeepsConversation`**, che sotto carico a volte non passa (visto al passo 3 bis, rimandato al 7 e lì
      dimenticato): trovare il perché e renderla sicura. **Fatto:** aspettava un tempo fisso, ora aspetta l'evento della conversazione.
    - **SPEC.md riletta riga per riga** contro il codice: al passo 7 ho cercato solo i nomi che non ci sono più.
      **Fatto (30/11/2026):** riletta tutta. Corretto nel codice: il doppio clic sul divisore fra editor e PDF non lo
      rimetteva alla pari (ora sì, con il gesto `doppio X Y` per provarlo). Corretto in SPEC ciò che descriveva com'era prima
      delle decisioni del 18, 23 e 29/11 (`generated.tex`, «per data o per argomento», le regole nelle Preferenze, «uno stile
      o nessuno», le righe dei Rivedi dentro la lezione, il prima e il dopo compilati, «Chiudi» in Rivedi figure, il grafo a
      tre colonne). Restano due domande per l'utente, sotto.

    **Domande per l'utente dalla rilettura di SPEC (30/11/2026):**
    - **Le lezioni fatte.** SPEC diceva che un lavoro su una lezione fatta chiede conferma; il codice la saltava o
      rifiutava. **Deciso dall'utente (30/11/2026): «fatta» non c'è più.** Tolta da impostazioni, albero (il ✓), menu, Rivedi,
      lavori (errori e righe, impaginazione, «Elimina le impaginazioni», «Avvia»), strumenti e prompt dell'agente, gesti,
      prove, SPEC. Un `progetto.json` con «fatte» si apre lo stesso: la chiave si ignora e alla prima scrittura sparisce.
    - **L'impaginazione** (§3.9) non ha ancora: una figura lontana da dove se ne parla (spostarla verso il richiamo), una
      frase spezzata al cambio di pagina in un punto brutto, lo spazio verticale e la misura esatta come mosse. Le righe
      sole in cima o in fondo le evita `texfix.sty`. Servono prima del passo 8, o dopo, viste sul documento vero?
      **Fatto (decisione dell'utente del 30/11/2026: «implementale»):** la figura citata da lontano va dopo il capoverso che
      la cita (`Pass::farFigures`), il capoverso che finisce con una riga o due sulla pagina dopo resta intero
      (`Pass::paragraphs`), lo spazio verticale prima delle formule di un riquadro che sfora di poco, il meno che basta
      (nel giro delle unità), e nessuna parola spezzata fra due pagine (`\brokenpenalty`); prove `layoutFarFigure`,
      `layoutParagraph`, `layoutSpacing`; provate anche dalla finestra. I due giri nuovi costano: le prove
      dell'impaginazione che c'erano passano da 183 a 195 secondi (una misura dei blocchi in più a ogni giro). Al passo 8
      va guardato quanto pesa su una lezione vera con molte figure.

    Trovato nel giro di controllo del 30/11/2026 (il censimento voce per voce, i documenti, i messaggi di prima, il codice):
    - **M9, mai fatto** (era del passo 7 e non l'ho elencato): `fix::lesson` con `Q_UNUSED(style)`; `Workspace::isLesson` e
      `setProjectRules` esposti a QML senza che QML li usi; `ProjectView.save` e `saveAll` uguali. **Fatto.**
    - **S6, mai fatto** (passo 4-7): i prompt sparsi (Concepts, le note all'agente in Sort, Convert, Figures, StyleSwitch,
      `review::decide` con le «regole del corso» prese a mano, AgentTools, Workspace `layoutToAgent` e `recheckFigures`) in un
      posto, `core/Prompts` o accanto. **Fatto:** tutto il testo che il modello legge è in `core/Prompts`, anche le note ai
      compiti di «Avvia» e le decisioni dell'utente per «Rivedi piano». Restano accanto ai dati solo le etichette dei dati
      in una richiesta («P3», «SOURCE A: …», «The page of the source:»): dicono che cosa segue, non come lavorare. Le
      regole del corso le porta anche chi verifica una trascrizione (prima no: un'istruzione dell'utente come «niente
      esempi in più» non la sapeva), e una prova lo controlla per ogni prompt (`promptsCarryRules`). Il primo passo e la
      mappa rifanno una risposta che non torna con una funzione sola (`askChecked`): il primo passo perdeva il motivo del
      modello che non risponde.
    - **S1, il registro dell'impaginazione solo da Layout:** oggi lo scrivono anche `restoreManual`
      (`WorkspaceReview.cpp`) e il JavaScript della modifica a mano (`ProjectView.qml`, che lo legge per rimetterlo). **Fatto:** `layout::entryOf`, `setEntry`.
    - **L'esito di «Avvia» nel piano** (`run::execute`) scrive ancora «Lezione N · titolo» con il numero provvisorio: nella
      finestra l'avevo tolto (passo 4), nel motore no. **Fatto.**
    - **Due commenti** dicono ancora «Aggiungi materiale a questa lezione…» (`Sort.cpp`, `NewLesson.h`): l'interfaccia dice
      «a questo argomento» (F3). **Fatto.**

    - **Trovato provando la modifica a mano (30/11/2026):** se nella modifica a mano si aggiunge un paragrafo sopra il blocco
      della mossa, il paragrafo diventa un blocco nuovo con una sua mossa da rivedere, che viene prima di quella appena
      risolta; la risolta diventa «aspetta le mosse prima» e perde la × per tornare indietro. Una mossa decisa non dovrebbe
      finire dopo una nata dopo di lei: o il blocco nuovo resta parte di quello della mossa, o la sua mossa si fa dopo.
      **Fatto:** ciò che sta sopra l'ultima mossa decisa l'utente l'ha visto e approvato, e non prende mosse nuove
      (`layout::lesson`); la prova è in `layoutLesson`.

    **I quasi-doppioni** (decisione dell'utente del 30/11/2026: anche ciò che sembra diverso «per poco» si accorpa, con una
    funzione sola che prende ciò che cambia come parametro; una differenza che non ha un perché è una svista). Quelli trovati:
    - **I segni delle figure `% img …`**: almeno quattro espressioni diverse (`Figures` ×2, `Layout`, `Convert`, e
      `Review::summarize` che li conta con `count`). Una lettura sola, come i marcatori (A1). **Fatto:** `blocks::figureOf`, `figuresIn`.
    - **Le protezioni in `core/Fix`**: la correzione degli errori non sostituisce un testo con un marcatore o un segno di
      figura, la riscrittura delle righe solo con un marcatore. È una svista: una variante del modello può togliere un segno
      di figura. Un controllo solo, nei due posti. **Fatto:** `blocks::carriesMarks`.
    - **Le figure per Blocks e per Figures**: `Style::units()` dice che le figure stanno nell'ambiente dello stile e in
      `figure`, `figures::wrappers` aggiunge `center` (F13). Un disegno in `center` è una figura per il registro e un tratto di
      testo per i blocchi e l'impaginazione. Una regola sola (un `center` è una figura se dentro c'è un disegno). **Fatto:** `Units::drawn`, `blocks::drawingIn`.
    - **Le date** «gg/mm/aaaa» lette e scritte a mano in sei posti accanto a `course::dateOf`; la data a parole («5 ottobre
      2026») in `course::nameOf`, in Concepts e in ConceptPlan (JavaScript). **Fatto:** `course::dateOf`, `dateText`, `words::day`.
    - **I costi** «1,23 $» formattati a mano in sei posti; **`plural`** in quattro copie (tre le ha fatte la divisione di
      Workspace al passo 7). Un posto per le parole che il programma dice (plurali, costi, date). **Fatto:** `core/Words`.
    - **A3, i titoli `\section`**: quattro letture che sembravano cose diverse (il titolo, il conteggio dei numerati, le
      lezioni dei `.tex` d'autore, l'inizio di un file): una lettura di una riga, con ciò che serve a ognuno. **Fatto:** `lessonIn`, `headingIn`, `deepeningIn`.
    - **A9, le graffe e gli ambienti aperti**: `drawingSpan`, `definitionOf`, `blocks::depthChange` e i contatori di
      `core/Fix` contano ognuno a modo suo quanto resta aperto. Una funzione. **Fatto:** `braceBalance`, `environmentBalance`.
    - **A21, «ha un repository»**: `git::hasRepository` (solo la cartella) e `Project::hasRepository` (anche sopra). Una
      funzione che dice qual è il repository, e le due domande da lei. **Fatto:** `git::repositoryOf`.
    - **A11**: vedi sopra. **Fatto.**
    - **Che cosa apre un blocco** (trovato il 30/11/2026): un titolo, `\lezione`, `\label` erano scritti in quattro modi
      (le righe non di contenuto in Blocks, `groupStart` e il giro dei titoli in Layout, il `\subsection` da togliere in
      Course). Le differenze erano sviste: un `\label` sotto un titolo, o un `\approfondimento`, diventava un blocco di
      testo a sé con un marcatore suo, e l'a capo prima di un riquadro lasciava indietro `\section` e `\lezione`.
      **Fatto:** `blocks::opens`, `isHeading`; prova in `blockMarkers`.
    - **Il giro sulle espressioni regolari** (30/11/2026, un centinaio lette a coppie). Accorpate, con le sviste che
      nascondevano: la fine di una formula in display (tre copie in Layout con quattro ambienti invece degli otto di Fix:
      `eqnarray`, `flalign`, `alignat` e `displaymath` non contavano; e solo a inizio riga) → `snippets::displayEdge`; la fine
      di un paragrafo (Fix e Layout, Layout con metà dei casi: un `\item` dopo una formula sembrava il suo commento) →
      `blocks::endsParagraph`; i pacchetti chiesti da un disegno (due letture: una prendeva solo la prima riga
      «% package:», e gli altri pacchetti non entravano nel progetto) → `packagesAsked`; `\includegraphics` ×2 →
      `included`; l'ambiente all'inizio di una riga ×2 → `beginOf`; il nome di una fonte senza le pagine (Blocks e
      Provenance, con due regole) → `blocks::sourceName`; il nome di uno stile (AgentTools e StyleSwitch; un `.sty`
      importato o messo in libreria con uno spazio nel nome non era controllato e rompeva `\RequirePackage`) →
      `styleswitch::fitsName`; i comandi che definiscono una macro (tre liste: le macro d'autore perdevano
      `\DeclarePairedDelimiter` e `\DeclareRobustCommand`, lo stile `\def` e `\let`) → `Style::definers`; l'area del
      testo letta due volte dal log → `Geometry::written`; le aggiunte e correzioni contate a parte → `review::declaredIn`;
      il nome di un file di lezione ×2 → `newlesson::stemIn`; il nome di un argomento scritto e poi riletto con
      un'espressione (con un ramo «Lezione» che non poteva più capitare) → la sua sigla; il rientro di una riga ×4 →
      `indentOf`. Prove in `texSources`, `styleLibrary`.
    - **Le liste di nomi e le costanti** (30/11/2026): i formati delle immagini (tre liste: gif, bmp e webp si
      convertivano nei documenti ma non si potevano aggiungere come fonte; una figura inclusa come `.jpeg` non contava
      nell'impronta della resa) → `Pages::images`, `includable`; le cartelle delle fonti (21 volte «fonti/coda», 8
      «fonti/usate», anche in QML) → `Project::QUEUE`, `USED`, `PIECES`, `queued`, `isQueued`, `isUsed`; i lavori e gli
      esiti → `plans::FOLDER`, `OUTCOMES`, `isOutcome` (anche per QML); gli stati di una mossa da rivedere (C++ e QML) →
      `layout::Move::pending`, e le righe delle revisioni dicono `open`; due costanti rimaste copiate in
      `WorkspaceReview.cpp` dopo la divisione, e gli include di `WorkspaceRun.cpp` copiati da `Workspace.cpp`. Provate con
      le foto di Rivedi correzioni e Rivedi impaginazione.
    - **Le funzioni copiate** (30/11/2026): `sameBytes` (Sort e Sources) → `files::sameBytes`; l'impronta corta scritta nove
      volte a mano → `files::footprint` (le lunghezze restano quelle già su disco); `braced` (Project e Figures) → una sola;
      in QML la rilettura delle tre revisioni (la coda, i quattro segnali, la visibilità; due su tre si rileggevano anche a
      fine lavoro, una no) → `TxReloader`. Provate con le foto delle revisioni dopo una decisione.
    - E un giro apposta per trovarne altri: le espressioni regolari sulla stessa sintassi (`\begin`, `\lezione`,
      `\approfondimento`, `\input`, i marcatori, i segni), le funzioni di un file copiate in un altro, le liste di nomi
      (ambienti, estensioni, stati), le costanti scritte due volte, in C++ e in QML. **Fatto:** le quattro voci sopra.

    **Decisioni dell'utente del 30/11/2026** sulle domande del giro di controllo:
    - una versione nuova con « (2)» nel nome resta com'è: si riconosce dal nome solo se è lo stesso (`files::bare`), se no
      con «Carica una versione nuova…»;
    - **da fare:** una fonte senza data i cui concetti sono quasi tutti uniti a concetti di un giorno solo è di quel giorno,
      e i suoi concetti soli prendono quella data (nel piano si vede e si cambia). Nella prova del passo 4 la ricostruzione
      dell'onda quadra delle note del 29/09 sarebbe andata nella lezione del 29/09; **fatto:** `concepts::inferDates`;
    - F3: «Aggiungi materiale a questo argomento…» basta così, la lezione la dicono le date.

- [x] **Passo 7 ter — Riottimizzare ciò che si è rallentato** · fatto il 30/11/2026

    Chiesto dall'utente il 30/11/2026: ciò che una modifica ha rallentato, o che si è visto essere ottimizzabile ancora di
    più, si rimette a posto prima del passo 8, con le misure (`./build.sh misure`) e i tempi delle prove.
    - **Le misure ripetute dell'impaginazione** (`Pass::paragraphs` dopo `units`, `holes` dopo, `farFigures` a ogni giro):
      invece di passarsi la misura da un giro all'altro, due memorie che valgono per tutto il programma. `Compiler::compileSync`
      non ricompila se nessun file letto (il `.fls`) è cambiato e il PDF è ancora il suo: erano tre compilazioni su quattro,
      0,09 s l'una (in layoutFormulaAndList 90 su 117, ora 8). `synctex::allToPdf` ricorda le risposte per lo stesso
      `.synctex.gz` (in layoutLesson da 536 domande a 342). E `geometryOf` ricorda la misura della pagina (era un `pdfinfo` a
      ogni prova). Non si ricorda una compilazione con errori (un'immagine che manca e poi arriva non è nel `.fls`), né una
      che ha cambiato il `.aux` (latexmk rifarebbe una passata per i rimandi).
    - **Lo spazio verticale** (`layoutSpacing`): prova prima la combinazione più forte; se non basta è una compilazione sola
      invece di sei, se basta cerca la più leggera che regge. Stimarla dalla misura non va: un riquadro che sfora di 10 pt sta
      intero con 1 mm, perché TeX stringe gli spazi delle formule.
    - **«Blocchi di una lezione»**: da 0,22 a 0,16 ms (era 0,18 prima di `blocks::opens`): `blocks::parse` guarda il primo
      carattere prima delle espressioni (marcatori, `\begin`, profondità).
    - **La cronologia**: `History::scan` usa la data e la dimensione già lette con la cartella (2,23–2,27 ms, riferimento
      2,33). «Una decisione, dalla scelta alle righe della sua lezione» resta fra 6,5 e 6,8 ms (riferimento 6,40): misurata a
      pezzi, sono le scritture su disco di `choose` e `reopen` (2 ms) e due passi della cronologia (2,4 ms); nessun pezzo è
      cambiato in questi passi.
    - **Le prove**: quelle che cercano il caso giusto compilando molte varianti provano prima quella che l'ha dato con TeX
      Live 2026 (`variants` in tst_core.cpp), poi le altre. layoutSpacing da 42 a 3,7 s, layoutParagraph da 36 a 3,1,
      layoutEnlarge da 40 a 2,8, layoutLongBoxStartsFresh da 52 a 4,3. Le prove intere da 420 a 201 secondi (erano 265 prima
      delle prove nuove).
    - **Ancora da fare, scoperto qui**: una compilazione vera di una lezione costa circa 1 s, e 0,66 s sono il solo preambolo
      (i pacchetti). Un formato precompilato del preambolo (`mylatexformat`, rifatto quando cambiano `main.tex` o gli stili)
      la porterebbe a circa un terzo: l'impaginazione di una lezione e le correzioni di `core/Fix` sono quasi solo
      compilazioni. Va provato su tutti e tre i sistemi (MiKTeX su Windows) e con i preamboli che il formato non regge
      (pacchetti che leggono il documento all'inizio): un passo a sé, dopo il passo 8, se l'impaginazione risulta lenta
      sul progetto vero.

- [ ] **Passo 8 — La prova generale e latexgne new 2**

    La prova generale su `../prova-latexgne` (le 11 fonti del passo 0, modello vero, qualità bilanciata), poi il progetto
    vero. Texfix non prova mai sul documento vero: quello lo fa l'utente.

    - [x] **Il progetto di prova** (30/11/2026): `../prova-latexgne`, profilo Scientifico, stile `science_default`, le
      fonti copiate in `../prova-latexgne-fonti` e controllate con `cmp`.

    - [x] **Smista con il modello vero** (30/11/2026): 4,64 $ (stimati 4–6), 8 minuti; la finestra di 5 ore dal 46 al
      63%, la settimana dal 6 all'8%. Il piano: 271 concetti uniti, 18 argomenti nuovi.
    - [x] **«Avvia» con il modello vero** (30/11–01/12/2026): 18,40 $ contro 11,58 stimati, 51 minuti, 18 argomenti; messo
      in pausa dall'utente dopo 7 minuti e ripreso (pausa, ripresa e il limite della finestra provati con il modello
      vero). Le fonti sopra i blocchi dell'agente (`% @L · fonte p.N`) ci sono quasi sempre: 5 blocchi senza su circa
      600. Le macro dell'autore ripetute in testa a ogni pezzo restano così (decisione dell'utente del 01/12/2026): ogni
      pezzo si legge da solo, e il modello le riceverebbe comunque a ogni chiamata.
    - [x] **Una regola sola per i pacchetti** (01/12/2026). Il documento della prova non compilava: 1767 errori in 15
      argomenti su 18, per `circuitikz` (e `booktabs`) non caricati. Le lezioni avevano già le righe `% package:` (il
      prompt le chiede), ma le raccoglieva solo «Ridisegna». Ora prima di ogni compilazione i pacchetti chiesti dalla
      lezione, o da tutte per il documento, entrano in `progetto.json` e in `texfix.sty`, se TeX li ha (`kpsewhich`:
      `Settings::packagesAsked`, `askPackages`); la regola strutturale dice di chiedere così anche `booktabs`, mai
      `\usepackage`. Gli altri 16 errori erano `\caption` in un `center`: `texfix.sty` la fa valere come in una figura.
    - [x] **L'esito che dice la verità** (01/12/2026). Il lavoro diceva «scritta» e «finito» per lezioni con centinaia di
      errori, e l'impaginazione passava senza dire niente. Ora il passo dell'impaginazione dice «Saltata: …» (rosso), e
      l'esito «scritta, ma non compila: N errori» e «Impaginazione saltata per «…»: il perché».
    - [x] **I pacchetti che mancano non vanno al modello** (01/12/2026). La conversione aveva mandato al modello 118, 157 e
      163 errori nati da un pacchetto mancante. Ora `fix::lesson`, prima del modello, chiede i pacchetti che mancano (un
      ambiente o un comando comune, `Settings::packageFor`: circuitikz, booktabs, tikz-cd…) con la riga `% package:`.
      Prova `lessonPackages`.
    - [x] **L'impaginazione della prova**, dopo i pacchetti (01/12/2026): il documento compila senza errori, 251 pagine, 4
      righe fuori misura.
    - [x] **I dubbi dentro un disegno** (01–02/12/2026, trovato dall'utente). Rivedi dubbi mostra la figura com'è
      (`figures::drawingAt`, composta da sola, anche fuori dal registro) e, nelle letture, solo ciò che cambia se è un
      valore (`snippets::differing`: «47 kΩ», «4,7 kΩ»), o la figura com'è con quella lettura se cambia il disegno.
    - [x] **Le frecce nelle revisioni** (02/12/2026, trovato dall'utente). Un editor di un `.tex` nascosto dietro una
      revisione teneva i tasti: le frecce spostavano il suo cursore e non arrivavano alla revisione. Ora la scheda che si
      vede prende i tasti (`EditorPane.focusCurrent`). Il gesto `tasto NOME` preme un tasto vero, scorciatoie comprese.
    - [x] **L'ordine degli argomenti dell'agente** (02/12/2026). Nella prova l'albero non aveva l'ordine del piano
      (Laplace prima di Fourier; transistor, diodo, semiconduttori al contrario). Due cause: `newlesson::settle` leggeva
      `procedure.json` all'inizio e lo riscriveva alla fine con la copia vecchia, cancellando l'argomento che
      `course::place` aveva appena ricordato (così gli argomenti dopo non lo trovavano come riferimento); e la conversione
      e gli agenti lo scrivevano insieme senza turni. Ora ogni scrittura è `files::updateObject` (rileggi, cambia,
      riscrivi, sotto un lucchetto). In più un compito «fondi» che prende un nome nuovo (il suo l'ha preso la conversione)
      porta con sé la sua collocazione. Prova: `topicOrder`, che senza la correzione dà Laplace prima di Fourier. La prova
      generale riordinata secondo la scaletta.
    - [x] **I pezzi rimasti in arrivo** (02/12/2026). I tre pezzi dell'argomento «Circuiti RC» restavano in arrivo
      («Smista 3») anche se l'agente aveva chiuso la lezione: `settle` trattava un pezzo `.tex` come il `.tex` di un
      autore, che resta finché il corso non ha tutte le sue lezioni, e un pezzo riscritto dall'agente non è mai
      «contenuto» nella lezione. Ora un pezzo del registro (`sources::isPiece`) va fra le usate con la sua lezione;
      `settle` accetta anche il solo nome che l'agente a volte passa; e `core/Run`, a compito fatto, porta fra le usate i
      pezzi del compito ancora in arrivo (anche se la lezione è già andata nel suo argomento con un altro nome). Il
      registro delle fonti si scrive sotto lo stesso lucchetto di `procedure.json` (`files::updateObject`). Prova
      `settlePieces`, che fallisce senza la correzione. Nella prova generale i tre pezzi sono fra le usate.
    - [x] **L'impaginazione più svelta** (02/12/2026). Misurata su una copia della prova, da capo (`texfix_bench
      --impagina`): tutti i 18 argomenti da 54 minuti a 265 s (poi 136 s con il formato, sotto), l'argomento 3 (17 circuiti) da 99 a 30 s. Dove andava il
      tempo: in una compilazione di 4,2 s i disegni ne prendevano 2,9; e ogni domanda a SyncTeX era un processo (2656 in un
      argomento, 26 s). Che cosa è cambiato:
      - più argomenti insieme, uno per processore (`layout::lessons`, `parallelFor`; il registro si scrive voce per voce
        sotto il lucchetto): «Impagina» e la fine di «Avvia»; anche «Preparo le figure» (161 rese: da 4–5 minuti a 70 s);
      - SyncTeX dentro il motore, con la libreria di `synctex` (scaricata da CMake, con zlib): le stesse risposte del
        programma su 2749 righe di tre argomenti, 0,35 ms invece di 20;
      - i disegni composti una volta (`drawings.tex`) e riusati, alla misura esatta: una compilazione da 4,2 a 1,4 s;
      - `pdflatex` direttamente invece di latexmk, per le compilazioni di misura delle lezioni.
      Le decisioni sono le stesse della compilazione di prima in 15 argomenti su 18. Negli altri 3 cambiano perché, con i
      disegni veri, SyncTeX attribuisce le scritte di un disegno anche al testo vicino (segni a pagina 11 dentro un
      circuito per righe che stanno a pagina 12): la vecchia via prendeva per «a cavallo» un capoverso che non lo era. Le
      pagine finali di quei tre argomenti, rimisurate con il metodo di prima, hanno 15 cose da sistemare contro 18.
      SIMD e simili non servono: il tempo è quasi tutto in TeX, un processo per compilazione; SyncTeX dentro il motore (86 mila domande) è circa il 2%.
    - [x] **Il preambolo già compilato anche per le lezioni** (02/12/2026, chiesto dall'utente: «devi riuscire a renderlo
      identico»). `mylatexformat` da solo non dava pagine identiche. La causa: la classe `article` chiude il preambolo con
      `\onecolumn`, che fa un `\clearpage`; nella compilazione normale lascia in cima alla prima pagina un `\write` vuoto e
      il colore, `\outputpenalty` −10001, `\deadcycles` 1 e la scatola `\@holdpg` vuota. Nel formato tutto questo succede
      mentre lo si crea e va perso, e una pagina «tenuta da parte» ricompare più avanti (a pagina 3 di arg9: una scatola
      vuota e un `\vfill` dopo una figura, 52 punti più in basso il testo). Ora lo stato si legge dal log mentre il formato
      si crea e si rifà dopo `\endofdump`; i caratteri non si precaricano (cambierebbero `\ex@` di amsmath); e un
      controllo confronta lo stato all'inizio del documento nei due modi (1000 contatori e misure, 500 spazi e scatole,
      tutti gli `\if` del kernel e della classe, la pagina in costruzione): solo se è identico il formato si usa. Su
      tutta la prova: 18 argomenti con le stesse mosse con e senza formato, da 245 a 136 s (54 minuti all'inizio). Prova
      `fastCompileExact`.
    - [x] **La stima della conversione** (02/12/2026). Stimata 4,77 $, costata 10,00 $: tolti i 0,08 $ fissi per lezione,
      la lettura stimata 3,57 $ è costata 8,65 (×2,4). `TEX_LINES`, `TEXT_LINES`, `PAGE` ×2,4; `AGENT_READ` da 0,5 a 0,26
      perché l'agente (8,40 $ contro 6,81) legge con gli stessi prezzi; `ESTIMATE_FORMAT` 3, così le correzioni imparate
      sui prezzi di prima ripartono.
    - [x] **Le finestre per dollaro** (02/12/2026). Texfix aveva imparato il 10% della finestra di 5 ore per dollaro, la
      prova misurava il 4%: le finestre sono di tutto l'account, e ciò che si usa fuori da Texfix (questa sessione di
      Claude, mentre il lavoro girava) gonfia ogni salto, mai il contrario. Ora si tengono le ultime 12 osservazioni (con
      almeno 0,20 $ spesi) e si usa la più bassa di un quarto, non la media mobile; un file di prima riparte da zero.
      Prova `usageEvents` con un salto gonfiato.
    - [x] **I compiti «fondi» insieme alla conversione** (02/12/2026). Aspettano solo se la conversione colloca una
      lezione nello stesso argomento (due file per un argomento nuovo, se nascessero insieme); gli altri partono subito.
      Provato solo con le prove dei lavori: lo dirà il prossimo «Avvia» vero.
    - [x] **Il grafo del piano con molti concetti** (02/12/2026). Quando i concetti sono molti più dei nomi ai lati, una
      fonte sta all'altezza del suo primo concetto e un argomento della scaletta alla media dei suoi, nello stesso ordine e
      senza sovrapporsi: scorrendo, ognuno compare accanto a ciò che lo riguarda. Foto su un piano finto con 270 concetti.
    - [x] **I titoli della scaletta** (02/12/2026, guardati sulle 18 lezioni della prova, senza spendere): ogni argomento ha
      sottosezioni del suo tema, nessuna presa dal resto di una pagina. Una piccolezza: in arg4 `Capacit\`a`, l'accento
      alla maniera del `.tex` dell'autore: la regola strutturale del sorgente ora chiede le lettere accentate.
    - [x] **Un argomento solo più svelto: deciso di no** (03/12/2026). Le prove di una mossa si potrebbero compilare
      insieme solo in copie del progetto (la lezione si riscrive a ogni prova e SyncTeX la cerca con il suo nome): tutta
      l'impaginazione dovrebbe passare un progetto per prova. Le mosse di una lezione dipendono una dall'altra, quindi il
      guadagno sarebbe una parte di 14–30 s, contro un cambiamento grosso nel modulo più delicato. Si riapre se
      «Impagina di nuovo» su una lezione sola risulta lento nell'uso vero.
    - [x] **Su Linux e Windows** (02/12/2026). La CI ha trovato due cose su Windows: `synctex_parser` con MSVC si aspetta
      la macro `ATTRIBUTE_FORMAT_PRINTF` degli header di TeX Live (`cmake/synctex_msvc.h`, vuota) e vuole `shlwapi`. Ora è
      verde sui tre sistemi, e `fastCompileExact` passa anche su Linux e Windows: il formato è identico anche lì.
    - [x] **Con il modello vero, i compiti nelle lezioni che ci sono** (02/12/2026, su `../prova-agente`: tre argomenti
      della prova e una fonte con due esercizi). Smista 0,55 $ in 45 s, «Avvia» 0,45 $ in 2 minuti e mezzo contro 0,71
      stimati: i due compiti 0,18 e 0,26 $, quindi `AGENT_BASE` da 0,35 a 0,22. Gli esercizi sono andati nella lezione del
      loro giorno, con la fonte sopra il blocco e i rimandi alle etichette che c'erano. Trovato e sistemato: un blocco
      nuovo in un argomento prendeva il numero della prima lezione del file («L0.1»); ora quello della lezione che lo
      contiene, con il primo indice libero (`blocks::mark`, prova `blockMarkers`).
    - [x] **L'utente rivede la prova** con mouse e tastiera: 6 dubbi, 63 correzioni, 161 figure, 105 mosse. Ciò che trova
      diventa una voce qui. Fatto il 02/12/2026:
      oltre alle frecce e ai dubbi sui disegni (sistemati), le revisioni funzionano.
    - [ ] **L'utente crea il progetto vero.**

## Idee da valutare (brainstorm del 03/12/2026)

Non sono voci da fare: si decidono con l'utente, e quelle scelte diventano un passo.

**Costi del modello**
- **La verifica dei blocchi di un `.tex`** (2,12 $ su 10 nella conversione della prova): un `.tex` d'autore ha già la
  struttura e le formule giuste; verificare solo i blocchi con figure o formule riscritte, o con il modello più piccolo.
- **La trascrizione** (6,59 $): blocchi più grandi per chiamata (meno istruzioni ripetute), e la memoria temporanea di
  Claude per le regole e lo stile, uguali in ogni chiamata dello stesso lavoro.
- **Una stima per fonte** nel piano («questa fonte costa 3 $»), per scegliere che cosa saltare prima di spendere.

**Revisioni**
- **Rivedi figure: 161 figure tutte «scritta»**, anche quelle col codice dell'autore tenuto com'è. Distinguere le figure
  dell'autore (resa identica all'originale) da quelle disegnate dal modello, e proporre «Accetta tutte quelle
  dell'autore».
- **Rivedi correzioni: 63** (32 correzioni, 31 aggiunte). Ordinarle per importanza (una correzione di un errore di
  calcolo prima di un'aggiunta di una frase), e un riassunto per argomento.
- **Impaginazione: 14 segnalate su 105.** Le più comuni: un riquadro senza una cucitura dove spezzarlo, un elenco che a
  capo lascia troppo vuoto. Una mossa che stringe di poco gli spazi interni di un riquadro.

**Velocità**
- **Impaginare ogni argomento appena «Avvia» l'ha finito**, invece che tutti alla fine: il lavoro finisce prima.
- **Le prove del motore in parallelo** (oggi 3 minuti una dopo l'altra): divise in gruppi che girano insieme.

**Per chi sviluppa**
- **CLAUDE.md è di 80 KB** (circa 20 mila token), letto a ogni richiesta di ogni sessione di Claude Code: il resoconto
  dello «Stato» si può spostare in un file a parte, letto solo quando serve. Meno costo e più spazio per il lavoro.

**Archivio**
- **«Chiudi e archivia» butta il piano** (`piano.json`): resta l'esito in Markdown, ma il grafo e le scelte non si
  riaprono più. Tenerlo nell'archivio, per rivedere perché un concetto è andato in un posto.

