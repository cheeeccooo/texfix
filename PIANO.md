# Piano: la Texfix per «latexgne new 2»

Texfix serve a creare e sviluppare un progetto nuovo, «latexgne new 2», con l'approccio deciso il 28/11/2026 (in
SPEC.md: lo smistamento in due passi §3.4, la struttura per argomenti con le date §3.5, la versione nuova di una fonte).
I progetti delle versioni di prima non si aprono più.

**Come si usa questo piano** (decisioni del 30/11 e del 02/12/2026):
- è una lista da spuntare: ogni voce è `- [ ]` da fare o `- [x]` fatta, nel suo ordine logico (i passi dal primo
  all'ultimo, le voci nell'ordine in cui si fanno; una voce nuova dove va logicamente);
- `tools/piano.sh` ne fa la vista, `build/piano.html` (`--apri` la apre; si rilegge da sé): in cima ciò che resta, in
  fondo e sbiadito ciò che è fatto, a ogni livello. Si rifà dopo ogni modifica;
- una voce fatta dice in breve che cosa ha prodotto, con i numeri e le decisioni che valgono ancora; il diario del
  lavoro sta nei commit;
- ciò che non si fa subito (a metà, rimandato, una verifica che resta, qualcosa che si è rallentato) diventa una voce
  da fare nel passo in cui andrà fatta, con il perché: niente resta solo in un commit o in un messaggio;
- ogni passo finisce con tutte le prove che passano (`./build.sh prove`), le foto delle viste toccate, CLAUDE.md e
  SPEC.md aggiornati e un commit.

## La lista

- [x] **Prima del piano.** Gestisci fonti (`72b48d4`); la versione nuova di una fonte, prima maniera (`201e8a3`),
  rifatta al passo 6.

- [x] **Passo 0 — Le fonti originali di latexgne** (29/11/2026). 11 file in `LabSS/fonti latexgne/`, verificati con
  `cmp`; `DAFD_Notes` e `LezioneDFT` restano fuori (decisione dell'utente).

- [x] **Passo 1 — Censimento** (29/11/2026). 90 voci su motore, programma, QML e prove (`CENSIMENTO.md`, tolto il
  03/12/2026 quando tutte le voci erano lavorate: resta nella storia di git). Decisioni: `myprofile` resta solo nella
  libreria dell'utente; le fonti usate in `fonti/usate/` e `fonti/usate/pezzi/`.

- [x] **Passo 2 — Pulizia** (29/11/2026). Via i progetti di prima (formato 2, `Project::incompatible`), la struttura
  «per data», Riorganizza, i rami «senza stile» (un progetto ha sempre uno stile).

- [x] **Passo 3 — La struttura per argomenti con le date** (29/11/2026). `core/Course`: pezzi `\lezione{N}{data}`,
  collocazione per data, approfondimenti, numeri come ordine delle date, lezioni senza data.

- [x] **Passo 3 bis — Le revisioni** (29/11/2026). Una decisione non si perde, ⌘Z mostra che cosa è tornato indietro,
  una decisione rilegge solo la sua lezione (circa 7 ms), gli stessi tasti nelle quattro revisioni.

- [x] **Passo 4 — Lo smistamento in due passi** (29/11/2026). La lettura con le date, i concetti uniti fra le fonti
  (`concepts::unite`, con la proposta), la mappa contro il corso, il piano «concetti» 2 con il grafo, «Avvia» per
  concetto unito.

- [x] **Passo 5 — Gli strumenti intorno.** Stima per i due passi, Gestisci fonti sui concetti uniti, i dubbi e le
  aggiunte che seguono i pezzi.

- [x] **Passo 6 — La versione nuova sui principi nuovi.** Il primo passo sulla versione nuova, la mappa che sa che cosa
  veniva dalla vecchia, «Correggi con la versione nuova», «Non più nella versione nuova»; ciò che l'utente aveva deciso
  resta dove non contraddice la fonte, se no un dubbio.

- [x] **Passo 7 — Ottimizzazione e rifinitura**, **7 bis** e **7 ter** (30/11/2026). Le voci rimaste del censimento,
  SPEC riletta riga per riga, i quasi-doppioni accorpati (decisione dell'utente: ciò che fa quasi la stessa cosa si
  accorpa con parametri), le tre mosse d'impaginazione che mancavano (figura lontana da dove se ne parla, capoverso a
  cavallo, spazio prima delle formule), via la lezione «fatta» (decisione dell'utente). Poi riottimizzato ciò che si
  era rallentato: le prove intere da 420 a 201 s.

- [ ] **Passo 8 — La prova generale e latexgne new 2**

    La prova generale su `../prova-latexgne` (le 11 fonti del passo 0, modello vero, qualità bilanciata) e
    `../prova-agente` (tre argomenti e due esercizi), poi il progetto vero. Texfix non prova mai sul documento vero.

    - [x] **Smista e «Avvia» con il modello vero** (30/11–01/12/2026): Smista 4,64 $ in 8 minuti, «Avvia» 18,40 $ in 51
      minuti (18 argomenti, 225 pagine); pausa, ripresa e limite della finestra provati. Le fonti sopra i blocchi
      dell'agente quasi sempre (5 su circa 600). Le macro dell'autore in testa a ogni pezzo restano (decisione
      dell'utente del 01/12/2026: ogni pezzo si legge da solo).
    - [x] **Ciò che la prova ha trovato, sistemato** (01–03/12/2026):
      - i pacchetti dei disegni con una regola sola (`% package:`, raccolti a ogni compilazione): da 1767 errori a 0;
      - l'esito che dice «non compila» e «impaginazione saltata»; i pacchetti che mancano chiesti senza modello;
      - l'ordine degli argomenti dell'agente e i pezzi rimasti in arrivo (due letture vecchie riscritte sopra le nuove,
        e scritture da più thread: `files::updateObject`);
      - i dubbi dentro un disegno: la figura com'è e, nelle letture, solo ciò che cambia o la figura di ogni lettura;
      - le frecce delle revisioni rubate da un editor nascosto;
      - le stime: la lettura della conversione ×2,4, l'agente 0,26, un compito in una lezione che c'è 0,22 $
        (misurato su `../prova-agente`: 0,18 e 0,26 $); le finestre per dollaro dal più basso di un quarto delle
        osservazioni (l'uso fuori da Texfix gonfiava i salti: 10% imparato, 4% vero);
      - i compiti «fondi» insieme alla conversione, salvo lo stesso argomento;
      - il grafo del piano con molti concetti: fonti e argomenti accanto ai loro concetti;
      - i titoli della scaletta guardati sulle 18 lezioni; le lettere accentate nella regola del sorgente;
      - un blocco nuovo in un argomento numerato con la lezione che lo contiene (prima «L0.1»).
    - [x] **L'impaginazione più svelta** (02/12/2026): tutta la prova da 54 minuti a 136 s, con le stesse mosse della
      compilazione di prima salvo 3 argomenti, dove la vecchia via sbagliava per i segni delle scritte dei disegni
      (rimisurate: 15 cose da sistemare contro 18). Più lezioni insieme (`parallelFor`), SyncTeX dentro il motore
      (libreria `synctex_parser`, 60 volte più svelto, risposte identiche), i disegni composti una volta
      (`drawings.tex`), `pdflatex` diretto, e il preambolo in un formato reso identico (lo stato del `\clearpage` della
      classe rifatto dopo `\endofdump`, con un controllo di tutto lo stato: prova `fastCompileExact`). Verde anche su
      Linux e Windows (per MSVC `cmake/synctex_msvc.h` e `shlwapi`). Le figure: 161 rese da 4–5 minuti a 70 s.
    - [x] **Un argomento solo più svelto: deciso di no** (03/12/2026). Servirebbero copie del progetto per ogni prova di
      una mossa, e le mosse di una lezione dipendono una dall'altra: una parte di 14–30 s contro un cambiamento grosso.
      Si riapre se «Impagina di nuovo» risulta lento nell'uso vero.
    - [x] **L'utente ha provato le revisioni** con mouse e tastiera (02/12/2026): funzionano.
    - [x] **Dal brainstorm** (03/12/2026): Rivedi figure riconosce le figure col disegno dell'autore com'era (il codice
      tale e quale nella fonte del blocco: 85 su 161 nella prova) e le accetta in un colpo; la verifica dei blocchi da
      un `.tex` con il modello più piccolo (Haiku); i documenti snelliti: CLAUDE.md da 391 a 161 righe, con il
      dettaglio in `docs/moduli.md`, `docs/stato.md`, `docs/gesti.md`; SPEC.md senza la vecchia app (le voci «Oggi»,
      il suo formato su disco, Riorganizza, le domande com'erano poste); via CENSIMENTO.md. Gli installer aggiungono i
      pacchetti TeX che mancavano: `mylatexformat` (senza, la via veloce restava spenta), `aliascnt`, `siunitx`,
      `csquotes`.
    - [ ] **L'utente crea il progetto vero.**
      - [x] **«Sistemo errori e righe» lentissimo sul progetto vero** (08/12/2026): la cornice dei riquadri tcolorbox
        (lo stile `styles`) apre un `tikzpicture` che `drawings.tex` prendeva per un disegno, e leggeva il testo fino
        al disegno dopo: il giro dei disegni falliva in tutte le 26 lezioni, a volte girava a vuoto fino ai 10 minuti,
        e si rifaceva a ogni mossa perché ricordato con l'impronta di tutta la lezione. Ora la cornice si riconosce
        (un `\end` di un ambiente non aperto nel disegno), il giro ha tre minuti e si ricorda per disegni e preambolo,
        e gli errori del testo non lo fanno fallire. Su una copia di `arg5`: 4 s, 10 disegni, nessun errore. La pagina
        di un disegno si manda in stampa con `\protect` come fa LaTeX: `arg11` si fermava a metà (21 disegni ora).
        Sulla copia, con e senza disegni composti, le pagine di sei lezioni uguali al pixel salvo qualche sfumatura.
        Prova `fastCompileDrawings`.
      - [x] **Un riquadro spezzato dopo un paragrafo a cavallo delle colonne** (08/12/2026, «Partitore RC caricato»
        in `arg5`): il paragrafo, una riga sola del sorgente, era contato dove comincia; il salto andava dopo di lui, la
        colonna nuova restava quasi vuota e la scheda diceva «vuoto lasciato: 3%». Ora dove finisce ciò che sta prima
        si misura con `whereEnds` e dove comincia ciò che segue con `whereStarts`, in tutte le mosse. Dei 14 salti del
        progetto solo questo era sbagliato. Prova `layoutBreakBeforeLongParagraph`.
      - [x] **«Risolvi tutto» ne sistemava 2 per volta, lentamente** (08/12/2026): 19 dei 23 avvisi del progetto erano
        disegni (circuiti, grafici) più larghi della colonna, che nessuna mossa sapeva sistemare: il modello li riceveva come
        testo da riscrivere, una lezione dopo l'altra. Ora un disegno troppo largo si riduce alla larghezza della colonna
        senza modello (`\resizebox{\linewidth}{!}`, la stessa regola delle rese delle figure: `figures::fitToColumn`),
        tutti quelli di una lezione in una compilazione, e le lezioni vanno insieme. Su una copia: 19 avvisi in 33 s, 22
        compilazioni, 0 $; restano 4 righe troppo vuote, per il modello. Nel pannello degli avvisi «più» e non «pi�»
        (`texlog::read`). Prova `fixWideDrawings`, misura `texfix_bench --sistema`.
      - [x] **Le righe troppo vuote restavano** (09/12/2026, 4 su 4 dopo tre «Risolvi tutto»): il modello riscriveva alla
        cieca, con tre varianti e un giro solo se il primo serviva; il titolo di `\paragraph{…}` da solo sulla sua riga non
        era nella carta (e la riga vuota era proprio quella del titolo); il testo dopo una formula non aveva carta (TeX dice
        la riga di `\]`). Ora quattro varianti provate insieme, una compilazione per variante per tutte le carte, e un
        secondo giro con la riga che TeX non riusciva a comporre con ogni variante. Sulla copia 4 su 4 in 48 s, 0,10 $.
        Prova `fixRowsTogether`.
      - [x] **«Fai decidere al modello tutti i dubbi»: il modello diceva di non aver potuto leggere la fonte** (09/12/2026,
        i 9 dubbi di `arg5` su ciò che la versione nuova di `labss2.pdf` non ha più): un dubbio senza pagina non mandava
        niente della fonte. Ora il testo delle tre pagine più vicine al passo (`Pages::pageTexts`, `closestPages`), la più
        vicina nella scheda; la risposta del modello a destra sotto le scelte, in un riquadro. Sulla copia 8 dubbi su 9 ora
        citano le pagine 39–46 della versione nuova (0,30 $ circa). Prova `decideWholeSource`.
      - [x] **Un dubbio il cui passo è cambiato dopo** (09/12/2026; per esempio «Risolvi tutto» che riduce un disegno dentro
        il passo) non si trovava più: «Decidi tu» rispondeva «Non trovo il passo nel testo una volta sola». Ora il dubbio
        segue il passo (`review::passageNow`: le righe distintive ancora una volta sola, nello stesso ordine), le letture ci
        si portano sopra (`review::carry`), «Annulla la modifica» disfa solo la scelta (`prima`), e la scheda dice che il
        passo è cambiato. Sulla copia il dubbio 9 di `arg5` ora si decide. Prova `doubtFollowsPassage`.
      - [x] **Le revisioni scattavano mentre un lavoro girava** (09/12/2026): ogni scrittura del lavoro rifaceva l'albero
        nel thread della finestra e rileggeva tutta la revisione, anche mentre si scorreva. Ora l'albero si legge in un
        thread (`refreshTreeLater`), e la rilettura aspetta che la lista sia ferma e, mentre un lavoro scrive, si fa al più
        ogni due secondi (`TxReloader.still`, `TxScroll.scrolling`). Scorrendo Rivedi dubbi durante un'impaginazione i
        blocchi oltre 100 ms sono passati da 78 (28 s) a 7 (circa 1 s). Poi il pannello del PDF, stretto a niente dalla
        revisione a tutta finestra, rifaceva di continuo le sue pagine (un quinto del tempo della finestra), e l'albero si
        leggeva ancora nel thread della finestra a ogni compilazione e decisione: ora 3 blocchi di 120–180 ms in un minuto.
        Nelle revisioni il titolo dell'argomento ha davanti il suo numero nel documento.
      - [x] **Rivedi impaginazione: dopo un «Accetta» mosse già decise tornavano «cambiata» e si rifacevano** (09/12/2026).
        Una figura scelta in Rivedi figure o un dubbio deciso cambiavano la lezione, e tutte le mosse sotto il punto
        cambiato, anche accettate, erano da rifare; lo si vedeva alla prima rilettura, dopo un «Accetta». Ora la zona
        cambiata finisce al primo a capo colonna che c'era già quando la lezione è stata misurata (il testo misurato
        tiene le mosse): dopo, le mosse restano e se ne rifà solo la pagina in piccolo (`layout::zoneOf`). Inoltre
        `layout::lesson` interrotta lasciava le sue righe nella lezione senza il registro (in `arg5` e `arg19` tre a capo
        che la revisione non mostrava): ora torna com'era se non arriva in fondo, e toglie le righe senza mossa
        (`dropOrphans`). Prova `layoutLesson`.
      - [x] **Un a capo accettato dopo una zona cambiata restava anche se ora lasciava più vuoto** (09/12/2026): nella
        rimpaginazione si rimisura il vuoto prima dell'a capo dove finisce la zona; se supera il 25% ed è cresciuto di
        più di 10 punti, la mossa torna «da rivedere» e dice di quanto (`holeBefore`). Prova `layoutLesson`.
      - [x] **Sul progetto vero, «Impagina di nuovo» su `arg5`, `arg18` e `arg19`**: provata su una copia
        (`../prova-vero-impagina`): 63 s, nessun modello; gli a capo senza mossa di `arg5` e `arg19` tornano mosse da
        rivedere (`arg5` 4 righe e 4 mosse, `arg19` 8 e 8). Sul progetto vero lo fa l'utente con «Impagina ciò che è nuovo».
      - [x] **I disegni ridotti di più, guardati** (09/12/2026, sul PDF del progetto vero, senza toccarlo): troppo piccoli
        FIG 9.1, 10.2, 10.3 (il peggiore), 16.6 e 16.8; bene 10.1, 10.11, 10.12, 10.13, 16.5, 16.7, 16.12. Da ridisegnare
        più stretti con «Ridisegna» (il modello, sul progetto vero: lo fa l'utente). D'ora in poi «Risolvi tutto» dice da
        sé quali disegni ha ridotto a meno di tre quarti (`fix::Result::small`; la larghezza della colonna nel log, da
        `texfix.sty`). Prova `fixWideDrawings`.
      - [x] **Il file del quarto argomento si chiamava `arg5`** (09/12/2026): i nomi nascevano con il primo numero
        libero e non seguivano i riordini. Ora i file degli argomenti hanno il nome del loro posto nel documento, da sé:
        all'apertura e quando niente lavora più (`course::numbering`, `course::renameTopics`, `Workspace::renumberTopics`),
        un passo della cronologia. Con loro vanno ciò che Texfix ne ricorda (i JSON di `salvataggi/`, i dubbi, le pagine
        dell'impaginazione, lo stato delle compilazioni) e le schede aperte, anche con modifiche in sospeso; vale anche
        per «Rinomina» di una lezione. I salti nel PDF del documento traducono i nomi finché non si ricompila
        (`build/nomi-nel-pdf.json`). Un file chiamato a modo suo dall'utente resta com'è. Sulla copia del progetto vero
        (`../prova-rinumera`): 10 file rinominati, registri identici a prima con i nomi nuovi. Gli esiti dei lavori
        passati (`salvataggi/esiti/*.md`) restano con i nomi di allora. Prova `renumberTopics`.
      - [x] **Col trackpad, in cima o in fondo e poi indietro, la lista restava ferma** (09/12/2026): `Flickable` somma lo
        spostamento di tutto il gesto, anche oltre il bordo, e un gesto nuovo durante lo slancio di prima arriva come il
        suo seguito: tornando indietro bisognava prima «restituire» ciò che era andato oltre. Ora all'inversione il gesto
        riparte da dove è la lista (`TrackpadReversal`, per tutte le liste). Provato con il gesto `trackpad`.
      - [x] **Le revisioni scorrono verso il prossimo elemento sempre** (09/12/2026): prima solo «A» in Rivedi figure
        scorreva fino al prossimo; le frecce e le altre decisioni saltavano. Ora ogni passo scorre fino all'elemento e lo
        mette in cima; un argomento si apre sul primo elemento da rivedere; se si è scorso sopra l'elemento evidenziato, ↓
        porta a lui. Provato con i gesti sul progetto finto (`../prova-frecce`).
      - [x] **«Risolvi tutto» non sistemava una tabella troppo larga** (09/12/2026, `arg19` riga 838: la tabella delle
        architetture di ADC, 3 pt oltre la colonna). Per TeX una tabella è come un disegno, una riga senza parole: il
        modello non la riceve e la riduzione era solo per i disegni. Ora anche una `tabular` troppo larga si riduce alla
        larghezza della colonna, con la stessa regola (`tableAround` in `core/Fix`); se la riduzione è forte lo si dice come
        per i disegni. Su una copia del progetto vero: 4 s, nessun modello, la riga pulita. Prova `fixWideDrawings`.
      - [x] **Un'icona, un Setup per ogni sistema, le preferenze in un posto solo** (23/12/2026). L'icona la disegna
        `tools/icona.py`. Il Setup di Windows è di Inno Setup; su macOS (`.dmg`) e Linux (`.run`) è Texfix stesso, con le stesse
        pagine: dove, icone, programmi che mancano con percentuale e tempo, aggiorna, ripara, disinstalla. Un tag li pubblica
        nelle Release. Le preferenze stanno in `preferenze.ini` fra i dati di Texfix su ogni sistema, e quelle di prima ci
        passano da sé. Via `update.sh` e `uninstall.sh`. Prova `installsItself`; il Setup lo prova la CI (`installer/prova.sh`).
      - [x] **I modelli nuovi arrivano da soli** (23/12/2026): Texfix chiede «opus», «sonnet», «haiku» senza versione, e Claude
        Code dà la più recente che conosce. La finestra del lavoro dice quale ha risposto («Opus 5.6»; prima Haiku risultava
        «Sonnet»). I costi veri erano già quelli detti da Claude; la stima parte da misure e si corregge a ogni lavoro.
      - [x] **Il Setup di Windows con un TeX incompleto** (24/12/2026): se a TeX mancava anche un solo pacchetto, la pagina dei
        programmi mostrava un pezzo di errore al posto di TeX, Poppler, pandoc e Claude Code. Ora l'elenco è sempre intero, e un
        controllo che si rompe vale «manca». Lo prova la CI («I programmi che mancano»).
      - [ ] **Guardare il Setup su un Mac e su un Linux veri**: in CI si prova senza mani; la finestra, l'avviso di macOS sulla
        firma e l'installazione di TeX con la password vanno visti a mano.

## Idee da valutare (brainstorm del 03/12/2026)

Non sono voci da fare: si decidono con l'utente, e quelle scelte diventano voci della lista.

- **La trascrizione** (6,59 $ su 10 della conversione nella prova): blocchi più grandi per chiamata, e la memoria
  temporanea di Claude per regole e stile, uguali in ogni chiamata dello stesso lavoro.
- **Una stima per fonte** nel piano («questa fonte costa 3 $»), per scegliere che cosa saltare prima di spendere.
- **Rivedi correzioni** (63 nella prova: 32 correzioni, 31 aggiunte): in ordine di importanza, una correzione di un
  calcolo prima di una frase aggiunta.
- **Impaginazione** (14 segnalate su 105): una mossa che stringe di poco gli spazi dentro un riquadro.
- **Impaginare ogni argomento appena «Avvia» l'ha finito**, invece che tutti alla fine.
- **Le prove del motore in parallelo** (oggi 3 minuti una dopo l'altra).
- **«Chiudi e archivia» tiene il piano** (`piano.json`), non solo l'esito: il grafo e le scelte si riaprono.
