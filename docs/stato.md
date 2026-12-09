# Lo stato, sezione per sezione di SPEC.md

Che cosa c'è, sezione per sezione di `SPEC.md`, e che cosa manca. «Provato» vuol dire: con le prove del motore, o con
gesti e foto, o con il modello vero su un progetto di prova (la prova generale del passo 8 di PIANO.md: `../prova-latexgne`,
`../prova-agente`). Le revisioni le ha provate l'utente con mouse e tastiera il 02/12/2026.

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
ripresa, fine) e con il modello vero nella prova generale. In arrivo (`fonti/coda/`): ogni riga ha uno stato (nel piano, in lavorazione,
da riconoscere, non riconosciuto con il perché in `build/lavori/smistamento/non-riconosciuti.json`, da smistare); un clic
apre il file e il gruppo ha «Riprova» per i non riconosciuti; aprire un progetto non riconosce niente da sé; mentre un lavoro gira il
riconoscimento aspetta (`nextSort`). Il modello che non risponde lo dice con il motivo (`Model`), in barra, in Attività
e accanto ai file. La struttura è una sola, per argomenti (decisione del 29/11/2026), con le date dentro gli argomenti. Texfix chiede il programma del corso alla
creazione (`Workspace::setProgram`, una riga nelle impostazioni): la mappa lo segue. Dentro un argomento le lezioni hanno la data
(«Riconosci le date delle lezioni», `Settings::dates`, nelle impostazioni; senza, ogni pezzo è `\lezione{}{}` e la
trascrizione non scrive date), in ordine di data; l'albero mostra in ogni argomento le sue lezioni (un clic apre il file
lì) con gli approfondimenti contati, e le revisioni vanno per argomento con la lezione di ogni elemento. Nel lavoro di
«Avvia» un compito dell'agente su un argomento in cui la conversione colloca una lezione aspetta che la conversione
abbia finito (un file, uno alla volta). Se propone un ordine più logico, il piano ha
«Ordine degli argomenti» (com'è, come diventa, la spunta: `Workspace::setPlanOrder`); «Avvia» lo applica alla fine del lavoro
(`course::reorder`, per file, solo le righe `\input`). I file degli argomenti hanno il nome del loro posto nel
documento (il quarto è `src/arg4.tex`): `Workspace::renumberTopics` li rinomina da sé all'apertura e quando niente lavora
più (non con un lavoro da riprendere o un'azione che aspetta), un passo della cronologia («File degli argomenti
rinumerati»); un file chiamato a modo suo resta com'è (`course::numbering`). `course::renameTopics` porta con i file
`main.tex`, le chiavi e i testi dei JSON di `salvataggi/` che sono proprio un nome di file, i dubbi, le cartelle
dell'impaginazione (i testi misurati restano anche sotto il nome di prima, per ⌘Z), lo stato delle compilazioni, e butta
ciò che la lezione da sola aveva compilato; «Rinomina» di una lezione passa di lì. Gli editor salvano prima
(`aboutToRenameFiles`), poi schede, revisioni, albero e modo a mano seguono (`filesRenamed`). Il PDF del documento ha i
nomi di prima finché non si ricompila: i salti li traducono (`m_inPdf`, in `build/nomi-nel-pdf.json`). Un dubbio nuovo
ha un nome che nessun file di dubbi usa. Il modello può mettere un argomento nuovo dopo un altro nuovo (`after`
«new:<titolo>»): stanno nello stesso gruppo, in ordine. `\lezione` stampa solo la data, se c'è
(`Project::packageText`), e il compito dell'agente dice «Crea l'argomento». L'agente riceve una copia leggibile di `.docx`, `.odt`, `.doc`, `.rtf` (markdown con tabelle, formule e figure,
letto con pandoc), HEIC e TIFF (`newlesson::forAgent`); la conversione vede le figure di un documento e le include
così come sono. Provato con il modello vero su una copia di labss (lettura del corso e delle nove lezioni nuove
2,46 $, la mappa da sola 0,49 $): concetti in comune trovati, esercizi di labssex divisi fra le lezioni 3 e 5 e le
lezioni nuove. «Avvia» provato con il modello vero il 23/11/2026 su un progetto di prova (una lezione nel corso, una fonte di 15 righe sulle derivate, qualità bilanciata): una lezione nuova scritta bene, 0,09 $ (trascrizione 0,054, verifica 0,014, scaletta 0,010, righe 0,013) contro 0,012 stimati; da qui `LESSON_BASE` (0,08 $ fissi per lezione nuova) in `sort::estimate`. Lo stesso giorno l'agente vero della chat, chiesto di aggiungere un esempio e impaginare, ha consegnato un piano senza toccare la lezione, e «Avvia» l'ha eseguito come lavoro: 0,10 $ contro 0,95 stimati, da qui `PLAN_PART` e `PLAN_ENTRY` per i piani dell'agente. I compiti dell'agente del piano dei concetti (`AGENT_BASE`, 0,22 $) misurati il 2/12/2026 su due esercizi aggiunti a lezioni che c'erano. Nei riquadri del piano ogni parte ha il suo nome (Dove compare, Che cosa cambia, Che cosa fare, Da, Concetti, Istruzioni); note e «che cosa dice» sono prosa disegnata con le formule (`TxRendered`, anche nei suggerimenti: `LatexTip`), titoli e nomi passano da `pretty()` (pedici, lettere greche, in RichText: StyledText non ha `<sub>`); le istruzioni vanno a capo e crescono (`TxTextArea` con `minHeight`). I concetti in comune stanno su due colonne che scorrono ognuna per conto suo, le destinazioni su una sola: su due restavano buchi. I prompt chiedono prosa breve e naturale, titoli senza formule. Nei piani dell'agente (formato di prima) le modifiche passano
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
rigenera, all'agente). In dubbi, correzioni e figure (`ReviewDeck`) un argomento si apre sul suo primo elemento da
rivedere, già in cima; ogni passo verso un altro elemento (le frecce, dopo una decisione col tasto o col mouse, dopo ⌘Z)
scorre fino a lui e lo mette in cima (`toTop`, 300 ms). Se la vista è sopra l'elemento evidenziato (si è scorso in su
dopo averlo raggiunto), ↓ porta a lui e non a quello dopo; con l'evidenza su un elemento sopra, ↓ va al seguente come
sempre. In Rivedi impaginazione si vede una scheda alla volta: lì non c'è niente da scorrere. `texfix_bench --progetto CARTELLA` scrive il progetto finto (30 lezioni con dubbi, aggiunte e
figure) per provare le revisioni con i gesti; «una decisione, dalla scelta alle righe della sua lezione» è circa 7 ms.
Mentre un lavoro gira le revisioni scorrono senza scatti: l'albero (fonti, lezioni, conti) si legge in un thread
(`Workspace::refreshTreeLater`: `treeInput` copia ciò che serve, `collectTree` legge il disco, `applyTree` confronta e
avvisa nel thread della finestra; una lettura alla volta, e una sola dopo se ne arrivano altre intanto), e la rilettura
di tutta una revisione (`TxReloader`) aspetta che la lista sia ferma (`still`, `TxScroll.scrolling`: si muove o si è
mossa da meno di un quarto di secondo) e, mentre un lavoro scrive, si fa al più ogni due secondi. Durante
un'impaginazione di tre lezioni, scorrendo Rivedi dubbi, i blocchi oltre i 100 ms sono passati da 78 (28 s in tutto) a 7
(circa 1 s). Poi (misurato con `sample` sul thread della finestra): il pannello del PDF stretto a niente da una revisione
a tutta finestra rifaceva di continuo le sue pagine (un quinto del tempo della finestra): ora senza spazio non tiene
pagine e, riaperto, torna dove era (`PdfPane`, `roomy`); le misure delle pagine si leggono una volta per caricamento
(`PdfBackend`); e `refreshTree` legge l'albero sempre nel thread a parte (`refreshTreeNow`, subito, solo aprendo un
progetto e alla fine di un turno dell'agente; una lettura partita prima di una decisione si butta, `refreshLesson`).
Restano 3 blocchi di 120–180 ms in un minuto, alle riletture. Col trackpad, arrivati in cima o in fondo e tornati
indietro, una lista restava ferma per un po': in un gesto `Flickable` somma lo spostamento dall'inizio, anche oltre il
bordo, e un gesto nuovo cominciato durante lo slancio di prima il Mac lo manda come il suo seguito. Ora quando la
direzione si inverte il gesto riparte da dove è la lista (`TrackpadReversal` in `main.cpp`, un filtro degli eventi per
tutte le liste); provato col gesto `trackpad` (con il filtro la lista risale, senza resta in fondo). Nelle revisioni il titolo di un argomento ha davanti il
suo numero nel documento, quello della sezione nel PDF («4 · Filtri in cascata…»).

**§3.7 Rivedi dubbi e correzioni.** Hanno la forma di `qml/ReviewDeck.qml` (anche Rivedi figure; non Rivedi impaginazione): all'inizio l'elenco delle lezioni con quanto resta, un clic apre la lezione con tutti i suoi elementi uno sotto l'altro, interi (ciò che è deciso è oscurato), con a destra le scelte colorate. I tasti valgono per l'elemento evidenziato (un clic, ↑ ↓; ← → la lezione prima e dopo, Esc l'elenco): le letture 1-9, A conferma o tiene, L toglie, M correggo io, S decide il modello o sistema, R riapre. Niente si sposta da sé: la lezione si ricorda per nome e resta aperta anche se per un momento non ha più niente; gli elementi si tengono per chiave (un `ListModel` aggiornato con il minimo: uno che c'era non si rifà); quando qualcosa cambia altezza lo scorrimento si corregge sull'ancora (il primo elemento che comincia nello schermo, o quello appena deciso: `hold`), anche in fondo alla lista; la vista scorre da sola solo con i tasti. La pagina della fonte di un dubbio sta in un riquadro di altezza fissa (un clic la mostra intera). Un dubbio dentro un disegno mostra la figura com'è (`figures::drawingAt`, composta da sola, anche fuori dal registro) e, nelle letture, solo ciò che cambia se è un valore (`snippets::differing`: «47 kΩ», «4,7 kΩ»), o la figura com'è con quella lettura se cambia il disegno. La scheda che si vede prende i tasti (`EditorPane.focusCurrent`): un editor nascosto non tiene più le frecce delle revisioni. Rivedi figure ricarica un'immagine solo se il suo file è cambiato (`Workspace::fileStamp` nell'indirizzo) e intanto tiene quella di prima con la sua altezza. Durante una revisione il pannello in basso non si apre da sé. Compilare una lezione da sola rifà solo i suoi avvisi: quelli delle altre restano (prima le lezioni sparivano e ricomparivano in Rivedi correzioni). Prendono la finestra come Rivedi impaginazione, Rivedi figure con l'anteprima accanto. Scegli, «Correggo io», «Decidi tu», «Fai decidere al modello tutti i dubbi» (anche
dal menu della lezione; se non resta niente da decidere rifà quelli decisi dal modello che aspettano la conferma),
«Ricorda come regola del progetto», riepilogo, «Riapri», «Annulla la modifica», «Riapri tutta». La risposta del modello
sta a destra, sotto «Conferma» e «Riapri», in un riquadro suo. Un dubbio senza pagina è su tutta la fonte (ciò che la
versione nuova di un PDF non ha più): il modello riceve il testo delle tre pagine più vicine al passo
(`Pages::pageTexts`, le parole rare in comune), la più vicina resta nel dubbio (`vicina`) e la scheda mostra quella;
prima non riceveva niente e rispondeva di non aver potuto leggere la fonte. Prova `decideWholeSource`. Un dubbio non
deciso dice il perché nell'esito. Un dubbio segue il suo passo anche se cambia dopo (una riga riscritta da «Risolvi
tutto», un disegno ridotto alla colonna): `review::passageNow` lo ritrova dalle righe distintive che stanno ancora una
volta sola nella lezione, nello stesso ordine (almeno la metà); le letture e le scelte si portano sul passo com'è adesso
con `review::carry` (solo la parte che cambiano; togliere o riscrivere tutto vale per tutto il passo), e «Annulla la
modifica» torna a com'era subito prima della scelta (`prima`), senza disfare ciò che è cambiato in mezzo. La scheda dice
«Il passo è cambiato dopo il dubbio», o che non si trova più (un pezzo di una riga cambiato non si indovina). Prova
`doubtFollowsPassage`. Domande, letture e aggiunte si disegnano subito (`TxRendered`, `LatexText`): testo e formule, non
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
costa circa un secondo a compilazione con la via veloce di `Compiler::compileSync`, ed è lì che va il tempo; più lezioni si impaginano insieme, `layout::lessons`). L'ordine conta: in ogni lezione c'è una mossa attuale, la prima ancora da rivedere
(`role` in `layoutItems`: chiusa, attuale, attesa). Quelle prima sono oscurate e non si toccano più; quelle dopo aspettano.
Per cambiarne una già decisa si torna indietro una alla volta: la × che compare passando sull'ultima scheda decisa della lezione annulla quella
scelta e si torna lì (`layout::reopen`: la mossa torna com'era quando il programma l'ha lasciata, da `origine` nel registro). Su una mossa sistemata a mano
la × rimette anche la lezione e le sue mosse com'erano prima della modifica (`Workspace::keepManual` le tiene in
`build/impaginazione/<lezione>/<blocco>-prima-della-modifica.json`), se dopo non è stato scritto altro nella lezione.
Se una decisione cambia la lezione le mosse non decise che seguono si tolgono e si ricalcolano (`layout::dropAfter`, poi
`layout::lesson`). Ciò che il programma non risolve (un a capo non basta, più lungo di una colonna, un grande vuoto) è
«segnalata», senza una riga sua: è da rivedere come le altre, con Accetta, a mano o all'agente, e senza «Lascia com'era». «Elimina le impaginazioni» (`layout::reset`, con
conferma) toglie tutte le mosse per farle rifare. Ogni lezione ha un tasto solo per rimpaginarla, «Impagina di nuovo…», con un menu: «Dal punto cambiato in giù» (se la lezione è cambiata: `paginateLesson`) e «Tutta da capo, anche le mosse decise» (`Workspace::repaginateLesson`: toglie tutte le mosse e la rimpagina in un lavoro; ⌘Z le rimette; anche nel menu della lezione nell'albero). Rivedi impaginazione prende tutta la finestra: i
pannelli si chiudono e tornano com'erano quando la si lascia (`ProjectView.syncReview`). È fatta come nella vecchia Texfix
(`qml/LayoutView.qml`): la panoramica, lezione per lezione, con una scheda piccola per mossa (stato, nome del blocco, una
pagina) e «Accetta le restanti»; un clic apre la scheda, con le pagine «Com'era» e «Com'è venuta» a sinistra e a destra le
scelte colorate (Accetta A, all'agente S, a mano M, com'era L; frecce per la scheda prima e dopo, Esc per la panoramica).
Nella modifica a mano le prove non restano finché non si preme «Applica alla lezione»: «Chiudi senza applicare» (o chiudere
la lezione) rimette la lezione e il registro com'erano (`Workspace::restoreManual`). Una lezione senza marcatori dei blocchi (scritta a mano o portata da fuori) resta da impaginare, e
l'impaginazione glieli aggiunge. La revisione elenca anche le lezioni ancora da impaginare. Un clic sul testo di una mossa
apre le pagine in piccolo del prima e del dopo (`layout::snap`, in `build/impaginazione/<lezione>/`), con il contorno del
blocco rosso com'era e verde com'è venuto. Sono solo le pagine che servono: quelle su cui sta il blocco, più la pagina prima se comincia in cima alla prima colonna (il vuoto lasciato), al più tre; il dopo anche quelle del prima. Nella scheda prima e dopo stanno affiancati, le pagine una sotto l'altra e allineate per numero (una che un lato non ha lascia il posto vuoto), una pagina alta quanto la vista, e si scorrono insieme. Le pagine fatte prima (sempre due, la pagina del blocco e la dopo: senza `pagine` nel `.json`) si mostrano ridotte a quelle con il blocco (`shownPages`) e il loro dopo si rifà. Le copie che iCloud lascia accanto («…-03 2.png») non sono pagine (`pagesOf`), e dopo «Risolta» a mano si rifà dalla lezione com'è (`layout::retake`). Rimpaginando una lezione il dopo si rifà anche per le mosse che c'erano già; ogni dopo si ricorda da quale testo della lezione è fatto (`testo` nel suo `.json`): se la lezione non è più quella (cambiata a mano, o tornata indietro con la cronologia, che non tocca `build/`), la revisione non lo mostra e, appena niente lavora, lo rifà con una compilazione sola (`layout::oldShots`, `Workspace::refreshShots`; la lezione non si tocca), e così anche un dopo che manca a una mossa fatta o applicata; togliere una mossa non cancella le sue pagine in piccolo (se torna con ⌘Z servono); se la lezione è cambiata da allora il loro segno «invariata» cade; la revisione è sempre quella della lezione com'è: accanto all'impronta si tiene il testo misurato, con le sue mosse (`build/impaginazione/<lezione>/misurata-<impronta>.tex`, le ultime dodici); se la lezione cambia, le mosse della zona cambiata, decise o no, guardavano una pagina che non c'è più (`layout::changedBlocks`): la zona va dal blocco che contiene la prima riga diversa al primo a capo colonna (`\newpage`, `\tcbbreak`…) che c'era già quando la lezione è stata misurata e sta dopo l'ultima riga diversa; dopo quell'a capo tutto comincia in cima a una colonna come allora, e le mosse lì (e quell'a capo) restano decise, se ne rifà solo la pagina in piccolo. Prima una figura scelta in Rivedi figure o un dubbio deciso in cima a una lezione segnavano «cambiata» tutte le mosse sotto, anche quelle accettate, e la rimpaginazione le rifaceva. Nella revisione le mosse della zona sono «cambiata», senza pagine in piccolo, e la lezione dice «Cambiata.» con «Impagina di nuovo» (`Workspace::paginateLesson`; non si rimpagina da sé): `layout::lesson` le toglie (`dropChanged`) e le rifà, e nella zona si possono fare mosse nuove anche sopra una mossa decisa; l'a capo dove la zona finisce resta, ma il vuoto
che lascia si rimisura: oltre il 25% e cresciuto di più di 10 punti la mossa torna «da rivedere» (`holeBefore`); le altre restano (senza il testo misurato, o con uno scritto senza le mosse, si rifà tutto dal punto cambiato in giù). `layout::lesson` scrive le mosse nella lezione man mano e il registro alla fine: se non arriva in fondo (fermata, chiusa, errori a metà) rimette lezione e registro come li ha trovati; e toglie le righe dell'impaginazione che nessuna mossa del registro ha scritto (`dropOrphans`: in un progetto vero un'impaginazione interrotta aveva lasciato tre a capo che la revisione non mostrava). Decidere una mossa non misura la lezione: l'impronta segue la decisione solo se era quella misurata; dopo una modifica a mano applicata le mosse che seguono, anche decise, si tolgono e si rifanno (`dropAfter(…, edited)`); un blocco che ha già una mossa non si riprova (la sua riga finirebbe scritta due volte: c'è una prova). Ciò che sta sopra l'ultima mossa decisa non prende mosse nuove: l'utente l'ha già visto (un riquadro scritto nella modifica a mano sopra il blocco verrebbe prima della mossa decisa). Una mossa che fa uscire qualcosa dalla colonna non resta. Un'unità spezzata fra due pagine (a pagina nuova, o spezzata fra due paragrafi); un titolo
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

**§3.10 Errori e righe.** Gli errori al modello; con errori in una lezione la barra ha «Risolvi errori» (`Workspace::errorLessons`, `fixAll("", true)`: solo le lezioni con errori). Le lezioni si sistemano insieme, una per processore (`fix::lessons`). Le righe: prima i disegni e le tabelle (`tabular`) più larghi della colonna
(una riga senza parole nel log, su un disegno o accanto: `figures::drawingAround`) ridotti alla sua larghezza con
`figures::fitToColumn`, tutti in una compilazione (uno per uno se insieme non migliora; uno già ridotto non si tocca;
uno ridotto a meno di tre quarti lo dice il messaggio del lavoro, «ridotti molto, con le scritte piccole», da ridisegnare
più stretto: la scala dalla larghezza della colonna, scritta nel log da `texfix.sty`, e da quanto sporgeva),
poi una formula in display troppo larga spezzata a ogni
segno di relazione o a un + (`fix::splitDisplay`), poi il paragrafo spezzato a una fine di frase, poi il modello. Le righe
di un disegno non sono mai un paragrafo (`fix::paragraph`), e non vanno al modello: nel progetto vero 19 dei 23 avvisi
erano disegni, che il modello riceveva come testo da riscrivere; ora su una copia 19 sistemati in 33 s, 22 compilazioni,
senza modello (`texfix_bench --sistema`). Un paragrafo è anche una voce d'elenco (`\item …`), un `\paragraph{…}` con il suo testo e il titolo di un riquadro (`\begin{…}[titolo]`, solo se l'avviso comincia lì): prima `fix::paragraph` li prendeva per struttura e «Risolvi tutto» lasciava le loro righe senza provarci; una formula larga che `splitDisplay` non spezza (un `align*`) va al modello com'è. Anche il titolo di un `\paragraph{…}` da solo sulla sua riga (nel PDF sta all'inizio della prima riga del testo) e il testo dopo una formula in display (TeX lo fa cominciare alla riga di `\]`; prima la carta non si faceva). Il modello dà quattro varianti per carta; si provano insieme, la variante k di ogni carta in una compilazione (le righe di un paragrafo dipendono solo dal suo testo), e un avviso è della variante dove comincia il suo paragrafo; resta la prima che lascia pulito il suo paragrafo. Il secondo giro c'è anche se il primo non ha sistemato niente: il modello vede le varianti provate e la riga che TeX non riusciva a comporre con ognuna. Sulla copia le 4 righe troppo vuote rimaste (lo stile non spezza mai le parole: `\hyphenpenalty=10000`) sistemate tutte in 48 s, 25 compilazioni, 0,10 $; prima due giri provavano e ne sistemavano una. Prova `fixRowsTogether`.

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

**§4 Regole e stile.** Le regole strutturali (`regole/strutturali/`: sorgente, rimandi, larghezza, figure, aggiunte e correzioni, impaginazione) sono uguali per ogni corso e non si cambiano. Il profilo del progetto è una copia, che si legge e si cambia nella sua finestra sezione per sezione (`Workspace::ruleSections`, `setRuleText`, `resetRule` che rimette la sezione del profilo da cui viene) senza toccare la libreria; nell'albero, sotto `main.tex`, lo stile in uso e il profilo. Alla creazione si sceglie il profilo (i tre predefiniti, i miei, con l'agente, da un file) e lo stile (proposto quello del profilo: Neutro `default`, Scientifico `science_default`, Umanistico `prose_default`); nelle impostazioni del progetto solo Cambia, Importa, Esporta (in un file o nella libreria, con un nome unico); nelle Preferenze le due librerie. L'agente crea e migliora profilo e stile in una chat sua (`Workspace::askAgent`); la proposta si vede accanto a ciò che c'è e si applica (un passo della cronologia; una nuova va anche nella libreria) o si scarta (`acceptProposal`, `discardProposal`). `Workspace::style()` è la descrizione dello stile del progetto: da lì i colori di begin ed end nell'editor (`Theme::readable` li rende leggibili sullo sfondo). Cambiare stile (`styleswitch::apply`) è un passo solo della cronologia.

I tre stili predefiniti: `science_default` (`theorem`, `proposition`, `lemma`, `corollary`, `definition`, `example`, `exercise`, `remark`, `proof`, più `siunitx`), `default` (definizioni, esempi, esercizi, osservazioni, `warning`, `passage` per un passo citato) e `prose_default` (`concept`, `thesis`, `argument` con `\premessa`/`\conclusione`, `objection` con `\replica`, `passage`, `example`, `question` con `\risposta`, `remark`: le macro di `psystyles`); ogni enunciato ha un contatore suo alias di quello comune (`aliascnt`: la numerazione è una sola e `\cref` dice il nome giusto).

All'importazione il modello legge il `.sty`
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

**§5 Prove.** `./build.sh prove` (99 prove del motore), `./build.sh misure` (i tempi di ciò che l'interfaccia rifà
spesso, contro `tests/misure.txt`; `--scrivi` li riscrive; valgono solo con `build/` in RelWithDebInfo, e `build.sh misure` la riconfigura se un editor l'ha messa in Debug). Dei riferimenti della vecchia app sono portate le formule in display vere (`tests/dati/display.json`), per la mossa
sulle formule; il resto dipende da prompt e stile, che qui sono cambiati per scelta.
