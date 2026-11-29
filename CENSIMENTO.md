# Censimento del codice (passo 1 di PIANO.md)

29/11/2026. Solo lettura: niente è stato cambiato. Serve a decidere la pulizia (passo 2) e l'ottimizzazione (passo 7).

## Come è stato fatto, e i suoi limiti

**Il metodo:**
- l'inventario dei file, con le righe;
- per ogni funzione dichiarata negli header: chi la usa fuori dal suo modulo (uno script, poi ricontrollato a mano con
  grep);
- per ogni funzione e proprietà che `Workspace` mostra a QML: se QML o i gesti la usano;
- grep delle parole che segnano «per data» e i progetti di prima;
- le funzioni più lunghe di ogni modulo;
- la lettura dei punti in cui le voci si toccano (`Project::complete`, `refreshTree`, la conversione fuori da «Avvia»,
  la copia di «Avvia», la cronologia delle fonti).

**I limiti.** Non ho letto tutte le 32 000 righe. Le voci (S) e (F) sono quelle trovate guardando i punti grossi e i
flussi; altre possono uscire lavorando. Ogni voce ha il posto in cui si comincia e va riverificata prima di toccarla.

**Le dimensioni.** Motore (`src/core`) 15 900 righe, programma (`src/app`) 6 800, QML 9 100, prove 3 900. Il file più
grande è `Workspace.cpp` (3 889 righe, 201 funzioni).

**I tipi** (come in PIANO.md):

| Sigla | Che cosa | Che cosa se ne fa |
|---|---|---|
| (V) | compatibilità con i progetti di prima | si toglie |
| (D) | strade che esistono solo per «per data» | si tolgono; dove serve, rinascono al passo 3 come date dentro gli argomenti |
| (M) | codice morto | si toglie |
| (A) | da accorpare | due o più posti che fanno la stessa cosa diventano uno |
| (S) | da semplificare | logiche complesse che si possono dire in meno |
| (F) | falle e non sensi | errori, casi non gestiti, comportamenti incoerenti |

---

## (V) I progetti di prima

| # | Dove | Che cosa | Che cosa fare | Passo |
|---|---|---|---|---|
| V1 | `Project.h:33` `FORMAT = 1`, `Project::isProject` (`Project.cpp:134`) | Un progetto si riconosce solo da `progetto.json`, senza guardare il formato. | `FORMAT = 2`. `isProject` riconosce una cartella che *sembra* un progetto; l'apertura rifiuta con un messaggio chiaro ogni formato diverso da 2, senza toccare niente. | 2 |
| V2 | `Project::complete` (`Project.cpp:211-233`) | Dà `science_default` a un progetto senza stile e `myprofile` (con le «regole» di prima) a un progetto senza profilo. | Via tutti e due. `complete` resta solo per ciò che il programma riscrive (`texfix.sty`, le cartelle che mancano). | 2 |
| V3 | `Project.h:30` `DEFAULT_STYLE` (9 usi: StyleSwitch, AgentTools, Project, Workspace) | Lo stile di chi non ne ha uno; `styleswitch::apply` con un nome vuoto lo usa. | Un progetto nuovo ha sempre uno stile: via la costante e i rami «senza stile» (anche `packageText`, «senza stile, il classico amsthm»). Da verificare a uno a uno. | 2 |
| V4 | `Profiles::keepMine`, `profili/myprofile.profilo.md`, `Workspace.cpp` (chiamata all'apertura) | Mette `myprofile` nella libreria dell'utente, per i progetti di prima. | Via `keepMine` e la chiamata. Per il file del profilo vedi la **domanda 1**. | 2 |
| V5 | `sources::map` (`Sources.cpp`, «quelli nati prima del registro») | Riconosce le figlie senza registro dal nome «A · posto» e dalle righe `% da`. | In un progetto nuovo ogni pezzo nasce con il registro: via questa strada e le due prove che la usano. | 2 |
| V6 | `layout::shownPages` (e il commento «sempre due, senza `pagine`») | Le pagine in piccolo fatte prima che esistesse `pagine`. | Via. | 2 |
| V7 | `History.cpp:297-305` | Toglie le cartelle rimaste vuote in `fonti/usate` (le cartelle «lezione N» di una lezione tolta). | Con S2 le cartelle per lezione non ci sono più: si toglie o si riduce. | 2 |
| V8 | SPEC §2 (il formato della vecchia app, D1), i casi [C] legati ai formati di prima, SPEC §3.5 «per data» | Documenti che descrivono ciò che non c'è più. | Si riscrivono le parti, non si aggiungono note. | 2 |

## (D) Per data

Molte voci non spariscono del tutto: la data rinasce al passo 3, ma *dentro* gli argomenti (`\lezione{N}{data}` nei
pezzi). Qui si toglie la struttura per data, non la data.

| # | Dove | Che cosa | Che cosa fare | Passo |
|---|---|---|---|---|
| D1 | `Settings::topics`, `byTopic()` (78 usi in 20 file), la chiave `argomenti` di `progetto.json` con le «lezioni com'erano» | La scelta fra le due strutture, e la memoria per tornare per data. | Via la chiave e `byTopic()`: ogni ramo `if (byTopic)` tiene il lato «argomento» e perde l'altro. Va fatto file per file, con le prove a ogni file. | 2 |
| D2 | `reorganize::toLessons`, `sections`, `sectionsOf`, `propose`, `toTopics`, `commit`, `startByTopic` | «Riorganizza per argomenti» e il ritorno per data. | Via. Restano `place`, `anchor` e `reorder` (che il passo 3 cambia). Il modulo si riduce molto e forse confluisce in un modulo «struttura» (vedi S8). | 2 |
| D3 | `Workspace`: `proposeTopics`, `applyTopics`, `backToLessons`, `setByTopic`, `outlineReady`, `newProject(…, byTopic, …)`. QML: `OutlineSheet.qml`, la scelta in `SettingsSheet` (righe 33-67) e in `ProfileSheet` (`organization`), le voci «Riorganizza…» del menu Progetto, i testi doppi in `ConceptPlan` e `ProjectPanel`. | Tutta l'interfaccia della scelta. | Via. `ProfileSheet` chiede solo profilo, stile, programma e «Riconosci le date» (passo 3). | 2 |
| D4 | `Convert` (numero e data per una lezione-file, `Wanted` senza argomento), `newlesson::addToMain` per data (`NewLesson.cpp`, 43 righe), le cartelle `fonti/usate/lezione N/` e `più lezioni/` (11 posti, vedi S2) | Una lezione nuova come file a sé, messa nel documento per data. | Al passo 2 restano solo i rami per argomento; al passo 3 la conversione scrive un pezzo che la collocazione mette nell'argomento. | 2-3 |
| D5 | `packageText(…, byTopic)` (`Project.cpp:258-282`) | Due versioni di `\lezione`, la seconda ottenuta *sostituendo pezzi di codice LaTeX con QString::replace*. | Una versione sola, scritta com'è. Vedi anche S7. | 2 |
| D6 | `concepts::map` e la lettura del corso: «BY LECTURES» o «BY TOPICS», `L%1` dal numero o dalla posizione, e il paragrafo del prompt sulle lezioni senza data | Due prompt in uno. | Un prompt per argomenti. Il passo 4 lo riscrive comunque. | 2-4 |
| D7 | `sources::map` `owns`: la cartella «lezione N» | Una fonte usata è di una lezione se sta nella sua cartella. | Solo i marcatori dei blocchi (vedi S2). | 2 |
| D8 | Gesti: `per-data`, `argomenti`, `applica-argomenti`, `nuovo-argomenti`, `inizio-organizza` (`Main.qml:354-391`), e CLAUDE.md che li elenca | Le prove senza mani di ciò che sparisce. | Via; `nuovo` crea sempre per argomenti. | 2 |
| D9 | Prove: `reorganizeCourse`, la parte per data di `addToMainOrder`, `topicChain`, `topicOrder`, `sortByTopic`, `createProject` e le altre che chiamano `startByTopic`/`toLessons`/`toTopics` (righe 2012-2403) | Le prove delle due strutture. | Si tolgono o si riducono al caso per argomenti; nessuna prova si perde senza che la sua funzione sia sparita. | 2 |

## (M) Codice morto

| # | Dove | Che cosa | Che cosa fare | Passo |
|---|---|---|---|---|
| M1 | `Workspace::convert`, `convertFinished`, `m_converting`, il ramo di `resume()` senza un lavoro, `resumable()` che guarda `Convert::interrupted`, `Convert::interrupted` | Una conversione fuori da «Avvia», nata prima di `core/Run`. Ci si arriva solo da «Riprendi» quando non c'è un lavoro di «Avvia». Vedi anche F1. | Via. «Riprendi» è solo del lavoro di «Avvia». | 2 |
| M2 | `core/Run`: il tipo di compito `"versione"` (`runTasks({"integra", "versione", "piano"})`) | Nessuno lo crea più (tolto con la versione nuova di prima maniera). | Via. | 2 |
| M3 | `texsource::gist`, `Style::undecided`, `Convert::estimate`, `Workspace::figurePage`, la proprietà `Workspace::jobLog` (mai letta da QML) | Mai usati, o usati solo dalle prove. | Via. | 2 |
| M4 | `agent::guardedRules`, `fix::splitDisplay`, `Style::prefixOf`, `Rules::structuralSection`, `Sort::previousPlan`, `Project::packageText` (pubblici, usati solo dalle prove fuori dal loro modulo) | Non sono morti: li usa il loro modulo e li provano le prove. | Restano. Si guarda solo se `guardedRules` serve ancora davvero. | — |
| M5 | `Workspace::isLesson` come `Q_INVOKABLE` | Usato solo dentro `Workspace`. | Torna una funzione privata. | 7 |
| M6 | CLAUDE.md, la riga di `core/TexSource` che parla di `gist` | Documenta una funzione morta. | Si corregge con M3. | 2 |

## (A) Da accorpare

| # | Dove | Che cosa | Che cosa fare | Passo |
|---|---|---|---|---|
| A1 | L'espressione dei marcatori con la fonte, copiata **4 volte** (`NewLesson.cpp:273` e `:435`, `Concepts.cpp:445`, `Sources.cpp:191`), più 3 varianti senza fonte (`Layout.cpp:1590`, `Workspace.cpp:3834`, `Reorganize.cpp:257`) e i `contains("% @L")` | Ognuna con piccole differenze (la pagina obbligatoria o no). | Le regole dei marcatori sono di `core/Blocks`: `blocks::isMarker(line)`, `blocks::sourceOf(line)` (la fonte senza pagina), `blocks::sourcesOf(text)`. Tutti gli altri le chiamano. | 7 |
| A2 | L'espressione di `\input{src/…}` di `main.tex`, copiata **6 volte** (`Project.cpp` ×2, `Compiler.cpp`, `Reorganize.cpp` ×3) | Leggere e cambiare le righe `\input`. | Le regole di `main.tex` stanno in `Project`: `inputs()` c'è già; servono «la riga dell'`\input` di un file», «metti un `\input` dopo», «togli un `\input` con il suo `\clearpage`», usate da Reorganize e Compiler. | 7 |
| A3 | Il titolo `\section`, cercato con **4 espressioni** diverse (`Project.cpp:321`, `Compiler.cpp:69`, `TexSource.cpp:39`, `Reorganize::isSection`) | Ognuna accetta cose un po' diverse (asterisco, titolo corto). | Una regola sola in `Project` (`lessonOf` la usa già). TexSource resta a parte: legge file di altri autori. | 7 |
| A4 | «Di quale lezione è questa fonte», in tre posti: `sources::map`, `newlesson::namedBy`, il vecchio `ownerOf` (tolto) e le cartelle di Convert e `settle` | Regole simili ma non uguali. | Una sola: `sources::map` (i marcatori). `namedBy` diventa una sua domanda. | 2-7 |
| A5 | Dove una fonte usata viene spostata: `Convert::run` (`Convert.cpp:801-841`), `newlesson::settle` (`NewLesson.cpp:194-212`), `sort::prepare` (gli originali in `smistate/`) | Tre regole di cartella. | Una funzione, `sources::archive(project, file)`, con la cartella unica di S2. | 2 |
| A6 | `salvataggi/in-arrivo.json` (la lezione scelta) e `in-arrivo-versioni.json` (la versione scelta) | Due file per «che cosa sa Texfix di un file in arrivo». | Un file, un oggetto per file in arrivo: `{lezione, versione}`. | 4 |
| A7 | Il riconoscimento di una versione: `newlesson::versionOf` (per nome) e `chosenVersions` (per scelta), uniti a mano in `sort::plan` | Due regole cucite insieme. | Una funzione `sources::versionOf(project, file)` che guarda prima la scelta e poi il nome. | 6 |

## (S) Da semplificare

| # | Dove | Che cosa | Che cosa fare | Passo |
|---|---|---|---|---|
| S1 | `Workspace.cpp`: 3 889 righe, 201 funzioni (`refreshTree` 247 righe, `runEvent` 137, `run` 112, `startJob` 95, `startFigureJob` 94, …) | Fa tutto: albero, revisioni, lavori, piani, stile, utilizzo. Difficile da leggere e da provare: la sua logica non ha prove del motore. | Ciò che non riguarda la finestra va nel motore, dove si prova: lo stato delle lezioni di `refreshTree` (`core/`, una funzione che dà le righe dell'albero), le modifiche ai piani (`setPlanField` e simili in `core/Plans`). `Workspace` resta il ponte con QML. Si fa a pezzi, con una prova per pezzo. | 7 |
| S2 | Le cartelle delle fonti usate: `lezione N/`, `più lezioni/`, `smistate/`, `precedenti/` (11 posti nel codice) | Una convenzione nata per i progetti per data. Le fonti di una lezione si sanno già dai marcatori, quindi le cartelle sono una seconda verità. | Due cartelle: `fonti/usate/` per gli originali e `fonti/usate/pezzi/` per le figlie. Di chi è un pezzo lo dicono solo i marcatori e il registro. Tocca Convert, `settle`, `prepare`, Sources, l'albero e la cronologia. | 2 |
| S3 | `layout::lesson`: una funzione di 576 righe | I tre giri, ripetuti fino a otto volte, con lo stato condiviso. Ha molte prove (`layout*`), ma è la parte che è cambiata più spesso. | Un giro per funzione, lo stato in una struttura, nessun cambiamento di comportamento: le prove di impaginazione devono passare identiche. | 7 |
| S4 | `sort::prepare` (421 righe), `sort::plan` (226), `Convert::run` (388), `Convert::plan` (338) | Grandi e intrecciate. | Si riscrivono al passo 4 per i due passi: lì si dividono (un pezzo per concetto unito, i compiti, la collocazione). Non si toccano prima. | 4 |
| S5 | `run::execute` (410 righe) | Copia, preparazione, conversione e agenti insieme, le riprese, lo stato. | Le fasi in funzioni, dopo il passo 4 (che cambia ciò che `execute` riceve). | 7 |
| S6 | Il compito dell'agente e le sue note scritte a mano in `sort::prepare` (`Integration::notes`, `onlyThese`, le note delle correzioni) | Testo dei prompt sparso nella logica. | I testi per l'agente vanno in un posto solo (`newlesson::…Message` o `core/Prompts`), come gli altri prompt. | 4 |
| S7 | `Project::packageText`, che costruisce `\lezione` per argomento *sostituendo pezzi del sorgente LaTeX* | Si rompe in silenzio se il testo da sostituire cambia. | Con una struttura sola, `PACKAGE_TAIL` scrive direttamente il `\lezione` giusto (e `\approfondimento`, al passo 3). | 2-3 |
| S8 | `core/Reorganize` dopo D2 | Resterebbero `place`, `anchor`, `reorder`: la collocazione dei pezzi negli argomenti. | Un modulo «struttura del corso» (argomenti, lezioni con data, approfondimenti) che il passo 3 scrive; Reorganize confluisce lì. | 3 |

## (F) Falle e non sensi

| # | Dove | Che cosa | Che cosa fare | Passo |
|---|---|---|---|---|
| F1 | M1: `Workspace::resume` senza un lavoro di «Avvia» | Riprende una conversione **senza** la copia di «Annulla tutto il lavoro» e senza la finestra del lavoro: un secondo modo di lavorare, incoerente con SPEC §3.4 («tutto ciò che segue «Avvia» è un lavoro solo»). | Si risolve togliendolo (M1). | 2 |
| F2 | `sort::prepare` toglie la versione vecchia e le sue figlie **prima** di fare i pezzi nuovi | Se poi `prepare` fallisce (una pagina che non si ritaglia), la vecchia è già sparita. Si torna indietro solo con «Annulla tutto il lavoro». | Al passo 6: si toglie la vecchia **dopo** che i pezzi nuovi sono pronti. Da verificare anche che un fallimento di `prepare` lasci «Annulla tutto il lavoro» disponibile. | 6 |
| F3 | Il menu dell'albero «Aggiungi materiale a questa lezione…» e `newlesson::chosenLessons` | In una struttura per argomenti la «lezione» di un file è un argomento, e il modello riceve «THE UNIT». Funziona, ma la parola e la regola non tornano con il passo 3 (lezioni dentro gli argomenti). | Al passo 3: «Aggiungi materiale a questo argomento…», ed eventualmente a una lezione (data) dentro l'argomento. | 3 |
| F4 | `sources::map` | Una figlia con più genitori resta quando la versione nuova di uno di loro la sostituisce: il suo genitore vecchio nel registro ha lo stesso nome del nuovo, e la figlia sembra figlia della versione nuova. | Al passo 6, con il «riunisci con la nuova» del piano: la figlia si rifà. | 6 |
| F5 | `refreshTree` | A ogni aggiornamento rilegge per ogni lezione dubbi, correzioni, mosse, figure e ora anche la mappa delle fonti (tutte le cartelle di `fonti/`). Non c'è una misura in `tests/misure.txt` che la copra. | Una misura in `texfix_bench` con un progetto di 15 lezioni; poi si decide se serve una cache. | 7 |

---

## Domande per l'utente

1. **`myprofile`.** Il profilo con cui è stato scritto latexgne (`profili/myprofile.profilo.md`, dentro il programma)
   serviva ai progetti di prima. Per latexgne new 2 lo vuoi ancora? Le strade sono due:
   - **(a, la mia proposta)** diventa un profilo tuo nella libreria (le Preferenze lo mostrano fra «i miei») e non è più
     dentro il programma;
   - **(b)** si toglie, e latexgne new 2 parte da Scientifico, o da un profilo che crei con l'agente.
2. **La cartella unica delle fonti (S2):** `fonti/usate/` per gli originali e `fonti/usate/pezzi/` per le figlie, al posto
   delle cartelle per lezione. Va bene?
3. **`Workspace` (S1)** si alleggerisce a pezzi al passo 7, non al passo 2: la pulizia resta piccola e sicura, e la
   divisione si fa con le prove. Va bene questo ordine?

## Che cosa entra nel passo 2

V1-V8, D1-D9 (le parti che si tolgono; ciò che rinasce come data va al passo 3), M1-M3, M6, F1, e A4, A5 e S2 (la
cartella unica: tocca gli stessi posti delle voci D). Il resto resta per i passi indicati.

---

## Lettura completa (in corso)

Gli appunti della lettura di tutte le righe, nell'ordine in cui si legge. Alla fine diventano voci delle tabelle sopra.


## Files, Tools, Project, Settings, Rules, Profiles, Style
- (F) files::bare: il commento dice «senza « (2)»», ma «x (2).pdf» → «x2», diverso da «x». La regola non toglie il « (n)»; «notes_LabSS (1)» = «notes_LabSS_1» solo per caso. versionOf e Sources ci contano. Correggere: togliere « (n)» finale prima di ridurre.
- (A) Files.cpp: tre blocchi `namespace tx::files` uno dopo l'altro.
- (A) profiles::home() ripete files::dataDir() (TEXFIX_DATI/AppData) invece di usarla.
- (M) tools::nullDevice: un involucro di QProcess::nullDevice (da vedere chi lo usa).
- (A) Tools: documentText (textutil/pandoc plain) e documentMarkdown (pandoc markdown): due letture dei documenti; da vedere se servono tutte e due.
- (V) Project.cpp MAIN_TEMPLATE commento «Senza stile…»; PACKAGE_HEAD data fissa 2026/11/14.
- (A2) fileops::updateMain: un'altra copia della regola di \input (7ª).
- (V/M) Style::classic(): ricostruisce a mano lo stile se la risorsa manca (non manca mai): ramo morto; con V3 classic() serve solo come «stile per le prove».
- (V) Style::load: «formula» → «fulcro» (le descrizioni di prima).
- (A) Style::prefixOf è solo effectivePrefix: uno dei due.
- (A) Style::scan toglie i commenti a mano: c'è già uncommented() in Project.
- (V3) Style::forPrompt «nessuno (article con amsthm)» per name vuoto.
- (N) Settings, Rules: puliti. Settings::topics (D1).
- myprofile è già nella libreria dell'utente (keepMine l'ha messo): la decisione (a) = togliere solo la copia nelle risorse e keepMine.

## StyleSwitch
- (A) libraryHome() ripete dataDir() (terza copia con Profiles e Files); g_libraryHome/setLibraryHome e profiles::setHome servono solo alle prove: basterebbe TEXFIX_DATI anche lì.
- (F) apply() e orphans(): dopo `name = given.isEmpty() ? DEFAULT_STYLE : given` il test `if (!name.isEmpty())` è sempre vero, e `to = Style::classic()` è un valore che non si usa mai. Non senso, va con V3.
- (V3) current(), projectStyle(): ripiego su classic()/DEFAULT_STYLE per un progetto senza stile.
- (F) propose() chiama il modello con la fase "outline" (quella della scaletta della conversione): sbagliata o voluta? Da guardare in Model (la fase sceglie modello e impegno).
- (S6) il prompt della descrizione dello stile è scritto dentro StyleSwitch: i prompt stanno sparsi (Concepts, Sort, Convert, Figures, StyleSwitch, Reorganize, AgentTools) invece che in core/Prompts.
- (A) Files.cpp/StyleSwitch.cpp: blocchi di namespace ripetuti e una dichiarazione in avanti in testa al file solo per l'ordine delle funzioni.

## Blocks, TexSource, TexLog, Pages
- (A1) Blocks ha già la sua espressione dei marcatori (markerRe, privata): le altre copie devono usare questa. Serve esporre isMarker/sourceOf.
- (M3) texsource::gist: confermato morto (era per lo smistamento di prima).
- (A) Pages: renderWithQt (read) e il ramo di ripiego di unite disegnano tutti e due le pagine con QPdfDocument in un QImage: una funzione sola.
- (F) Pages::size di un .docx conta gli a capo dei byte del file zip: la stima di un documento è sbagliata. Va contato sul testo letto (o le pagine).
- (V?) Pages: le miniature «thumb» a 40 dpi «per la scaletta» (da vedere chi le usa ancora).
- (N) TexLog, Blocks::parse/mark: puliti.

## Compiler, SyncTex, History
- (A) Compiler: due compilazioni, una asincrona (la finestra) e compileSync (i lavori), con la stessa logica scritta due volte (dropAux / i remove in fila, il .aux troncato, unwritable). Da tenere tutte e due ma con le parti comuni in funzioni.
- (A) History: hashFile con un suo QCryptographicHash thread_local invece di files::sha1 (che esiste per questo); digest() ne crea un altro.
- (A) History: store/restore e saveCopy/restoreCopy sono la stessa cosa (oggetti per impronta, copia passando da un .tmp) scritta due volte.
- (F, da misurare) History all'apertura calcola l'impronta di ogni file seguito, fonti comprese (PDF fino a 200 MB): con molte scansioni l'apertura rallenta. Le fonti usate non cambiano quasi mai.
- (N) SyncTex: pulito.

## Job, Usage, Model
- (S) JobControl, Site e Step sono dichiarati in Job.h ma implementati in Model.cpp: un Job.cpp.
- (A) L'ora di azzeramento («resets Nov 25 at 4:20am (Europe/Rome)») si legge due volte, con due espressioni e due logiche: usage::resetOf e Model::limit. Una funzione sola (in Usage).
- (S) Le fasi del modello sono stringhe libere sparse ("outline", "transcribe", "map", "integrate", "fix2"…): modelFor/effortFor le confrontano a mano. Una tabella in un posto solo; StyleSwitch::propose usa "outline" (la scaletta) per la descrizione dello stile: funziona (sceglie solo l'impegno), ma il nome inganna.
- (V?) usage::record: «un CLI di prima: una finestra sola» (rateLimitType senza unifiedWindows). Compatibilità con versioni vecchie del CLI claude: si può togliere se il CLI installato è recente (da decidere).
- (N) Model::ask, la pausa per limite/connessione, Slot: puliti e provati.

## Prompts, Snippets, Review
- (D→3) prompts::transcribe: «Only where another lecture starts in the middle of the notes, write \lezione{}{GG/MM/AAAA}» e «the date that opens the notes is not written»: la regola delle date nella trascrizione, da rivedere al passo 3 (le date dentro gli argomenti).
- (A) Prompts.cpp: tre blocchi `namespace tx::prompts`.
- (S6) review::decide ha il suo prompt scritto dentro (e la regola «Rules of this course» presa dal profilo a mano, invece di rules::forPrompt).
- (N, da non togliere) review::doubtFiles: i dubbi di un file che non c'è più valgono per il file che contiene il passo. Il commento lo lega a «Riorganizza», ma serve anche alla collocazione (una lezione scritta come srcN.tex e poi messa in un argomento: il suo file dei dubbi resta srcN.json). Al passo 3 va detto così.
- (N) Snippets: grande ma a sé e provato.

## Figures
- (A) La lettura di un gruppo fra graffe bilanciate è scritta tre volte: Project.cpp braced, Figures.cpp braced, Snippets Tokenizer::group (più drawingSpan::braces e StyleSwitch::definitionOf). Una funzione sola in Project (o in un piccolo modulo «tex»).
- (A) Le liste degli ambienti in cui sta una figura non sono uguali: authored usa {ambiente dello stile, figure, center}, unmarked/adopt {ambiente dello stile, figure}. Una figura dell'autore in `center` non viene adottata.
- (A) crop() e original() calcolano tutti e due il ritaglio dal riquadro con il margine (0,02): una funzione.
- (S6) Il prompt del disegnatore e quello della revisione stanno dentro Figures.
- (N) Il resto (registro, place/drawingSpan, keyOf/styleStamp, adopt, bringImages) è pulito.

## Fix
- (M) fix::lesson riceve `style` e non lo usa (Q_UNUSED): via il parametro.
- (A) fix::said ripete Compiler::summary («1 errore · 2 righe fuori misura»).
- (A) Gli ambienti delle formule in display sono elencati in almeno tre modi diversi: fix::display, fix::paragraph (con cases e tikzpicture), Snippets::mathEnvironments (più flalign, alignat, math…), e Layout (da vedere). Una lista sola.
- (A) fix::lesson cerca il display di un avviso a mano (\[ … \]) e poi, per il modello, con display(): due modi di trovare la stessa formula.

## Layout (letto tutto)
- (S3) Il gesto «cambio la lezione, compilo, guardo, e se non regge rimetto com'era» è scritto a mano almeno sette volte (allunga la pagina, a capo prima del blocco, titolo, pin, shrink, breakBefore, breakInside), ognuna con il suo try/catch che rimette il testo. Fix ne ha già uno (fix::attempt): un'unica prova comune, poi i giri di layout::lesson diventano funzioni.
- (A) whereIs, whereEnds, whereStarts e unitWhere costruiscono lo stesso Where dallo stesso Spot (pagina o colonna, quanto è sceso) quattro volte: una funzione whereOf(spot).
- (A) measure() rifà da sé ciò che fa geometryOf (pdfinfo e la riga «TEXFIX pagina» del log), e chiama pdfinfo una volta in più.
- (A) Togliere la riga di una mossa (con la riga che chiude \scalebox e la riga vuota doppia) è scritto due volte: nel giro che toglie le mosse superate e in decide(«lasciata»).
- (A) L'espressione dei marcatori senza fonte compare quattro volte dentro Layout (moves, lesson, decide, changedBlocks, written): va con A1.
- (A) Le frasi «della colonna / della pagina», «alla colonna dopo / alla pagina dopo», «due colonne / due pagine» si ricostruiscono in ogni giro, e una variabile `side` ha due significati in due punti («colonna» e «della colonna»).
- (V) oldShots rifà un «dopo» senza «pagine» (le pagine in piccolo di prima): va con V6.
- (N) Il resto (decide, reopen, dropAfter, changedBlocks, reset) è coerente con ciò che CLAUDE.md descrive.

## Provenance, Concepts
- (A) «Trova una fonte per nome dentro fonti/»: provenance::sources e review::decide lo fanno ognuno con un QDirIterator. Con il registro e sources::map è una domanda a Sources.
- (A) Provenance e Layout hanno ognuno la sua unitsOf(style) (le unità dei blocchi): una sola, in Style o in Blocks.
- (A1) Provenance::sourceName: un'altra copia della regola «la fonte senza pagina» del marcatore.
- (N) Concepts: cache delle letture per impronta, extract, program: puliti.

## NewLesson
- (F) fuseMessage per argomento scrive `\lezione{N}{}`: la data della destinazione si perde (sort::prepare la passa, ma il ramo per argomento la ignora). Una lezione nuova fusa da più fonti, in un progetto per argomento, perde la data. Con la struttura unica per argomenti (passo 3) è un errore vero: va corretto lì.
- (D) addToMain per data (43 righe), settle con «per data il posto l'ha già dato addToMain», lastFile che legge le lezioni ricordate da Settings::topics.
- (A) salvataggi/procedure.json si legge e si scrive a mano tre volte (settle due volte, addPlacements): una coppia load/save.
- (A) readable() ha le sue liste di documenti e immagini (docx, doc, odt, rtf; heic, heif, tif, tiff), diverse da quelle di Pages (heif manca in Pages): una sola, in Pages.
- (A1) texLectures: un'altra copia dell'espressione dei marcatori.
- (A) Gli include di NewLesson.cpp sono in disordine (due gruppi di Qt, <algorithm> in mezzo).
- (M) newlesson::unite (unire scansioni di una lezione): nessuno la chiama più. Morta, con le sue righe nell'header.
- (M) fuseMessage ha il parametro `main` (le fonti principali) che l'unico chiamante passa sempre vuoto: il ramo «Fonti principali» non si usa.

## Convert (letto tutto)
- (F, grave per il passo 3) Per argomento la conversione scrive la lezione come file a sé (src/srcN.tex), la mette nel documento, ne fa figure, errori e righe e **l'impaginazione su quel file**, e solo alla fine di tutto il lavoro la sposta nel suo argomento (reorganize::place, che cancella srcN.tex). Così: (1) le mosse di impaginazione misurate su srcN.tex restano nel registro sotto un file che non c'è più, e l'argomento ha pagine diverse: l'impaginazione è da rifare e quella fatta è lavoro perso; (2) se il lavoro si ferma prima della fine (limite, «Metti in pausa», chiusura), le lezioni scritte restano file a sé nel documento di un progetto per argomenti; (3) i dubbi restano in srcN.json (li salva doubtFiles). Al passo 3 la collocazione va fatta subito dopo l'assemblaggio, e figure, righe e impaginazione sul file dell'argomento.
- (D/S2) Le fonti vanno in fonti/usate/lezione N/ o «più lezioni»; un .tex con altre lezioni resta in arrivo finché non sono tutte scritte (va con la cartella unica).
- (M) Convert::queue serve solo a sé (il conto «restano lezioni di quel .tex?»); Convert::estimate morta (già M3).
- (A) Convert ha i suoi readJson/writeJson, come Review e Layout (registry/saveRegistry): tre copie di «leggi/scrivi un oggetto JSON».
- (A) blocks::Units{style.boxes(), {figureWrapper, "figure"}} si costruisce in quattro posti (Convert::assemble, newlesson::settle, Layout::unitsOf, Provenance::unitsOf): un metodo di Style.
- (S) Il catch «Stopped e LimitReached si rilanciano, il resto diventa un fallimento» è ripetuto una dozzina di volte fra Convert, Fix, Figures: una funzione che lo dice una volta.

## Plans
- (S) sort::plan crea il piano dei concetti chiamando plans::create con una sezione finta («-» con una voce «-») solo per avere un nome di cartella, poi lo sovrascrive: serve un plans::newId (o create che accetta un documento già fatto).
- (N) Il resto è pulito. I due formati (concetti e piano dell'agente) convivono in hasInstructions: va bene finché esistono tutti e due.

## Run
- (F2, rivista) Se sort::prepare fallisce, run::execute rimette il progetto com'era (restoreCopy): la versione vecchia tolta in prepare torna. F2 resta solo come ordine più pulito, non come falla.
- (F, nuova) Per argomento la conversione colloca le lezioni nuove dentro i file degli argomenti (reorganize::place, alla fine) mentre i compiti dell'agente possono star modificando quegli stessi file: il «mai due sulla stessa lezione» vale fra compiti dell'agente, non fra la conversione e loro. Due scritture sullo stesso file insieme. Con il passo 3 (collocazione subito) diventa più probabile: va messo un turno per file.
- (S5) Cambiare un compito nello stato (`change` + prendi l'array + cambia l'oggetto + rimetti) è scritto quattro volte uguale: una funzione setTask(index, campi).
- (A) La condizione «fermato o in pausa» (stopped || out.converted.stopped || control->stopped() || pausedUntil) è ripetuta tre volte.
- (F, piccola) Il commento «i compiti, due alla volta» è vecchio: sono Model::parallelAgents() (1 o 2).
- (M2) runTasks({"integra", "versione", "piano"}): «versione» non c'è più.

## Worker
- (A) Lanciare il CLI `claude` in stream-json e leggerne le righe (usage::record, limite con l'ora, connessione che manca e awaitOnline, «Ferma» a piccoli passi, il registro della chiamata) è scritto tre volte: Model::ask, worker::run e app/Chat (da vedere). Anche program() (TEXFIX_CLAUDE) è copiato in Model e Worker. Un modulo comune per «un processo claude», con le tre differenze dette come opzioni.
- (F, mia) worker::lines non ha la frase per segnala_dubbio (aggiunto da me): chi guarda il lavoro vede il nome grezzo «mcp__texfix__segnala_dubbio».

## AgentTools
- (M4→M) agent::guardedRules: confermato morto nel programma (solo una prova). Si toglie con la prova.
- (A) agent::serve carica lo stile a mano (classic, poi la descrizione): è styleswitch::current. E rifà da sé il filtro «solo gli strumenti del lavoro» che handle ha già (`only`).
- (A) guarded() e outside() calcolano tutti e due il percorso relativo e canonico di un file: una funzione comune.
- (D) avvia «proponi_argomenti» e la riga del prompt della chat «riorganizzare per argomenti» (D3). checkAction legge Settings::topics.
- (V3) procedureMessage: DEFAULT_STYLE per un progetto senza stile.
- (F3) aggiungi_materiale con «lezione»: diventa argomento/lezione al passo 3.

## Reorganize
- (D2, con una nota) sectionsOf legge i pezzi di un file seguendo i \lezione: oggi serve a «Riorganizza», ma è proprio ciò che il passo 3 deve saper fare (le lezioni dentro un argomento). Non si butta: diventa la base del modulo della struttura.
- (F, per il passo 3) place mette il pezzo sempre in fondo all'argomento, senza guardare la data: con le date dentro gli argomenti va in ordine di data.
- (F, piccola) reorder e anchor trovano gli argomenti per titolo: due argomenti con lo stesso titolo si confondono.
- (A2) Reorganize ha tre copie della regola degli \input (commit, reorder, place).

## Git
- (A) Due regole per «ha un repository»: git::hasRepository (solo .git nella radice) e Project::hasRepository (anche nelle cartelle sopra). E due `git init`: git::init e quello scritto a mano in Project::complete con un QProcess.

## Workspace (1-1700)
- (M1) Con la conversione fuori da «Avvia» spariscono anche: convertFinished, m_outcomeHead, il segnale outcomeReady (da verificare se OutcomeSheet serve ad altro), il ramo di startJob «title == "Scrivo le lezioni" → resume()», resumable() che guarda Convert::interrupted.
- (A) «Trova una fonte per nome»: altre due copie in Workspace (reviewItems::sourcePath, pageImageOf). Con provenance e review::decide fanno quattro QDirIterator per la stessa domanda.
- (A) loadSettings costruisce lo stile del progetto a mano: terza copia di styleswitch::current (con agent::serve).
- (S1) Logica che dovrebbe stare nel motore, dove si prova: le proposte dell'agente (readProposals, acceptProposal, discardProposal: file in salvataggi/proposte), la coda di «Ridisegno le figure» (startFigureJob con il suo pool e i suoi contatori), reviewItems e figureItems (lo stato da mostrare).
- (S) newProject crea il progetto con lo stile di partenza e poi lo cambia con quello scelto, togliendo il primo: Project::create dovrebbe ricevere lo stile.
- (V3) Testi «Ritorno a nessuno stile», «Il progetto è senza stile» in applyStyleWith (name vuoto).
- (M) setProjectRules: nessuno la usa (QML, gesti, chat).
- (S, piccola) startFigureJob riconosce «fermato» confrontando il testo dell'errore con "Lavoro fermato.".

## Workspace (1700-2160)
- (M3) figurePage: confermata morta.
- (S1) reopenMove riscrive a mano salvataggi/impaginazione.json (il registro di Layout) per rimettere una modifica a mano: il registro è di core/Layout, deve passare da una sua funzione (keepManual/restoreManual vanno lì, con il file «prima-della-modifica»).
- (F) decideMove sa se il lavoro in corso tocca questa lezione guardando se il testo dell'avanzamento (m_jobLabel) contiene il nome del file: fragile (un'etichetta che non dice il file, o un nome contenuto in un altro: src1 in src10). Il lavoro deve dire le lezioni che tiene.
- (A) fixAll, paginateLessons, refreshShots, renderFigures, redoFollowing ripetono lo stesso schema (startJob, ciclo con progress, catch Stopped, alla fine checkpoint/refreshTree/filesChanged/say): un aiuto comune accorcerebbe Workspace di qualche centinaio di righe.

## Workspace (2160-2450) e i piani
- (M, nuova) Le «scelte di sezione» dei piani («scelta», «intreccio», con «valori» e «rifai») e la «risposta proposta» delle domande non le crea più nessuno: plans::create (consegna_piano) non le scrive e il piano dei concetti non ha sezioni. Restano solo chi le legge: Workspace::setPlanChoice, i due rami di plans::hasInstructions, SectionChoice in PlanView.qml (due usi). Erano del vecchio «Smista in lezioni». Via tutto.
- (S1) Le modifiche ai piani (setPlanEntry, setPlanChoice, setPlanAnswer, setPlanField, setPlanOrder, setPlanComment, setOutlineNote) sono chirurgia JSON in Workspace: vanno in core/Plans, dove si provano; la stima ricalcolata in setPlanField va con loro.
- (D) agentAction «proponi_argomenti» → proposeTopics.

## Workspace (2450-2920)
- (A) Il resoconto per lezione («2 dubbi, 1 figura da inserire, …») è scritto due volte uguale: convertFinished e runFinished (sparisce con M1).
- (A) Lo svuotamento della finestra del lavoro (dieci m_run…clear()) è scritto due volte: closeProject e startSortPlan. Una funzione.
- (A, piccola) setPace ripete a parole i numeri di Model::setPace (2/4/6 chiamate, 1/2 agenti): se cambiano in un posto, l'altro mente.
- (N) sortJob, startRun, runFinished, resumeRun, undoRun, limited, later, windowsFor: coerenti.

## Workspace (2920-3400): la finestra del lavoro
- (S1) La finestra del lavoro (runEvent, run(), runCall, loadRun, stillRun, saveRunView, lastRunId, e una dozzina di campi m_run…) è un modello a sé dentro Workspace, circa 500 righe: una classe sua (app/RunModel), con Workspace che le passa gli eventi.
- (A) «È in corso» per una chiamata (state in_corso || riprova || connessione) è scritto cinque volte in run().
- (S) roleOf/whatOf ricavano il ruolo di una chiamata dal nome della fase e da pezzi dell'etichetta («#3», « titolo», « correzione», «-02»): la stessa tabella delle fasi di Model (S, Job/Model) dovrebbe dire anche il nome per chi guarda.

## Workspace (3400-fine)
- (D3) proposeTopics, applyTopics, backToLessons, setByTopic: confermati.
- (M, corretta) setProjectRules non è morta: la usa addProjectRule («Ricorda come regola del progetto»). È solo Q_INVOKABLE senza bisogno: diventa privata.
- (S1) restoreManual scrive salvataggi/impaginazione.json con il testo che QML gli passa (il registro di Layout di nuovo scritto fuori da Layout), come reopenMove.
- (A1) moveSpot: un'altra copia dell'espressione dei marcatori.
- (N) git, file, tag di provenienza, dubbi decisi dal modello: puliti.

## app/Chat
- (A) Il permesso a un'azione dell'agente (fuori dal progetto: no; profilo e stile: no per chi scrive; il resto: secondo il modo) si decide in due posti con regole un po' diverse: Chat (la chat) e agent::serve (l'agente dei lavori). Una funzione sola nel motore, agent::permission(root, strumento, input, modo), provata.
- (A) La risposta JSON-RPC a una chiamata di strumento si costruisce a mano quattro volte in Chat (più in AgentTools): una funzione.
- (A) Terza copia del lancio di `claude` con TEXFIX_CLAUDE (con Model e Worker).
- (V, piccola) chats(): «le chat di prima» senza titolo prendono la prima frase: per le chat salvate dalle versioni di prima.
- (A, piccola) answer(): i due rami aggiornano la scheda della domanda nello stesso modo.

## app: main, Theme, Editor, PDF, Formule, LatexText, evidenziazione
- (A) La tabella dei simboli Unicode → LaTeX esiste due volte: Formulas::expand (quella completa) e snippets::greek (più corta, con nomi un po' diversi). Una sola, in core/Snippets.
- (A) «Disegna una pagina di un PDF su carta bianca» è scritto tre volte: PdfPages::requestImage, Pages::renderWithQt, il ripiego di Pages::unite.
- (N) main.cpp (gesti del mouse, segnali), Theme, EditorBackend, PdfBackend, LatexText, LatexHighlighter, LineGutter: puliti.
