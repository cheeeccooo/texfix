# Censimento del codice (passo 1 di PIANO.md)

29/11/2026. Solo lettura: niente è stato cambiato. Serve alla pulizia (passo 2) e all'ottimizzazione (passo 7).

## Come è stato fatto

**Prima un giro automatico:**
- chi usa ogni funzione dichiarata negli header;
- che cosa di `Workspace` usano QML e i gesti;
- le parole che segnano «per data» e i progetti di prima;
- le funzioni più lunghe di ogni modulo.

**Poi la lettura di tutte le righe:**
- del motore (`src/core`, 39 moduli);
- del programma (`src/app`, `Workspace.cpp` intero compreso);
- del QML (43 file);
- delle prove solo la struttura: che cosa prova ognuna e quali funzioni chiama. Si riscrivono al passo 2 insieme a ciò che provano.

**Le dimensioni:** motore 15 900 righe, programma 6 800, QML 9 100, prove 3 900.

**Le decisioni dell'utente** (29/11/2026, sulle domande della prima stesura):
1. `myprofile` resta un profilo dell'utente nella libreria (c'è già); esce dalle risorse del programma.
2. Le fonti usate in due cartelle sole: `fonti/usate/` per gli originali, `fonti/usate/pezzi/` per le figlie (S2).
3. `Workspace` si divide al passo 7, non al 2.

**I tipi** (come in PIANO.md):

| Sigla | Che cosa | Che cosa se ne fa |
|---|---|---|
| (V) | i progetti di prima | via |
| (D) | ciò che esiste solo per «per data» | via (la data rinasce al passo 3, dentro gli argomenti) |
| (M) | codice morto | via |
| (A) | da accorpare | un posto solo |
| (S) | da semplificare | dire in meno |
| (F) | falle e non sensi | correggere |

Il passo indica dove si fa: **2** pulizia, **3** argomenti con le date, **4** smistamento in due passi, **6** versioni,
**7** ottimizzazione.

---

## (V) I progetti di prima

| # | Dove | Che cosa | Che cosa fare | Passo |
|---|---|---|---|---|
| V1 | `Project::FORMAT`, `isProject` | Un progetto si riconosce da `progetto.json`, senza guardare il formato. | `FORMAT = 2`; l'apertura rifiuta con un messaggio chiaro ogni altro formato, senza toccare niente. | 2 |
| V2 | `Project::complete` | Dà `science_default` a chi non ha uno stile, `myprofile` con le «regole» di prima a chi non ha un profilo. | Via; `complete` riscrive solo `texfix.sty` e le cartelle che mancano. | 2 |
| V3 | `DEFAULT_STYLE` (9 usi), `Style::classic` come ripiego, i rami «senza stile» (StyleSwitch `current`, `apply`, `orphans`, `projectStyle`; `procedureMessage`; `acceptProposal`; `Style::forPrompt` «nessuno»; i testi «Il progetto è senza stile» di `applyStyleWith`; `packageText`) | Un progetto può non avere stile. | Un progetto ha sempre uno stile. `classic()` resta solo se serve alle prove. | 2 |
| V4 | `Profiles::keepMine`, `profili/myprofile.profilo.md`, la chiamata in `Workspace::open` | `myprofile` nella libreria per i progetti di prima. | Via tutto (decisione 1). | 2 |
| V5 | `sources::map` | Le figlie senza registro riconosciute dal nome «A · posto» e dalle righe `% da`. | Via con le due prove che la usano. | 2 |
| V6 | `layout::shownPages`, `oldShots` («senza `pagine`») | Le pagine in piccolo fatte prima di `pagine`. | Via. | 2 |
| V7 | `History::restoreCopy` | Toglie le cartelle vuote in `fonti/usate` (di una lezione tolta). | Con S2 resta solo per `pezzi/`: da ridurre. | 2 |
| V8 | SPEC §2 e D1, i casi [C] dei formati di prima, §3.5 «per data» | Documenti di ciò che non c'è più. | Si riscrivono le parti. | 2 |
| V9 | `Style::load`, `styleswitch::propose` | Il ruolo «formula» delle descrizioni di prima diventa «fulcro». | Via la traduzione nel caricamento (nella risposta del modello può restare). | 2 |
| V10 | `Chat::chats` | Una chat salvata senza titolo (le versioni di prima) prende la prima frase. | Via. | 2 |
| V11 | `usage::record` | «Un CLI di prima»: una finestra sola, senza `unifiedWindows`. | Compatibilità con versioni vecchie del CLI `claude`, non di Texfix: **si tiene** finché non si sa quale CLI c'è. | — |

## (D) Per data

| # | Dove | Che cosa | Che cosa fare | Passo |
|---|---|---|---|---|
| D1 | `Settings::topics`, `byTopic()` (78 usi in 20 file), la chiave `argomenti` di `progetto.json`; `newlesson::lastFile`, che legge le lezioni ricordate lì | La scelta fra le due strutture e la memoria per tornare per data. | Via la chiave e `byTopic()`: ogni ramo tiene il lato «argomento». File per file, con le prove a ogni file. | 2 |
| D2 | `reorganize::toLessons`, `sections`, `propose`, `toTopics`, `commit`, `startByTopic` | «Riorganizza per argomenti» e il ritorno per data. | Via. Restano `place`, `anchor`, `reorder` e **`sectionsOf`**, che legge i pezzi di un file seguendo i `\lezione`: è ciò che serve al passo 3 (S8). | 2 |
| D3 | `Workspace`: `proposeTopics`, `applyTopics`, `backToLessons`, `setByTopic`, `outlineReady`, `newProject(…, byTopic, …)`. QML: `OutlineSheet`, il `programSheet` di Main (il primo passaggio per argomento), «Organizzazione» in SettingsSheet, «Come si organizza» in ProfileSheet (e «Crea il progetto» che la aspetta), le due voci «Riorganizza…» del menu Progetto, i testi doppi in ConceptPlan (sei) e ProjectPanel; nel motore `checkAction` «proponi_argomenti» e la riga del prompt della chat | Tutta l'interfaccia della scelta. | Via. ProfileSheet chiede profilo, stile, programma e (passo 3) «Riconosci le date». | 2 |
| D4 | `Convert` (una lezione-file con numero e data, `Wanted` senza argomento), `newlesson::addToMain` per data, `settle` («per data il posto l'ha già dato addToMain»), le cartelle `lezione N/` e `più lezioni/` | Una lezione nuova come file a sé, nel documento per data. | Al passo 2 restano i rami per argomento; al passo 3 la conversione scrive un pezzo che la collocazione mette nell'argomento (F7). | 2-3 |
| D5 | `Project::packageText(…, byTopic)` | Due versioni di `\lezione`, la seconda ottenuta **sostituendo pezzi del codice LaTeX** con `QString::replace`. | Una versione sola, scritta com'è (con `\approfondimento` al passo 3). | 2-3 |
| D6 | `concepts::map` e la lettura del corso («BY LECTURES / BY TOPICS», le chiavi `L%1`, il paragrafo sulle lezioni senza data) | Due prompt in uno. | Uno per argomenti; il passo 4 lo riscrive. | 2-4 |
| D7 | `sources::map` `owns`: la cartella «lezione N» | Una fonte usata è di una lezione se sta nella sua cartella. | Solo marcatori e registro (S2). | 2 |
| D8 | Gesti `per-data`, `argomenti`, `applica-argomenti`, `nuovo-argomenti`, `inizio-organizza` e CLAUDE.md che li elenca | Le prove senza mani di ciò che sparisce. | Via; `nuovo` crea per argomenti. | 2 |
| D9 | Prove `reorganizeCourse`, `addToMainOrder` (la parte per data), `topicChain`, `topicOrder`, `sortByTopic`, `createProject` e le altre con `startByTopic`/`toLessons`/`toTopics` | Le prove delle due strutture. | Si tolgono o si riducono al caso per argomenti. | 2 |
| D10 | `prompts::transcribe`: «la data che apre gli appunti non si scrive», «`\lezione{}{data}` dove comincia un'altra lezione» | La regola delle date nella trascrizione. | Si rivede con le date dentro gli argomenti. | 3 |

## (M) Codice morto

| # | Dove | Che cosa | Passo |
|---|---|---|---|
| M1 | `Workspace::convert`, `convertFinished`, `m_converting`, `m_outcomeHead`, il segnale `outcomeReady` e `OutcomeSheet.qml`, il ramo di `resume()` senza lavoro, `resumable()` con `Convert::interrupted`, il ramo «Scrivo le lezioni» di `startJob`, `Convert::interrupted` | Una conversione fuori da «Avvia», di prima di `core/Run` (vedi F1). | 2 |
| M2 | Il compito `"versione"`: `runTasks` in Run, `kindLabel` in RunView | Nessuno lo crea più. | 2 |
| M3 | `texsource::gist`, `Style::undecided`, `Convert::estimate`, `Workspace::figurePage`, la proprietà `Workspace::jobLog`, `agent::guardedRules` (solo una prova) | Mai usati nel programma. | 2 |
| M4 | `newlesson::unite` | Unire scansioni di una lezione: nessuno la chiama. | 2 |
| M5 | `fuseMessage(…, main, …)` | Il ramo «Fonti principali»: l'unico chiamante passa sempre vuoto. | 2 |
| M6 | Le «scelte di sezione» dei piani (`scelta`, `intreccio` con `valori` e `rifai`) e la «risposta proposta» delle domande: `Workspace::setPlanChoice`, due rami di `plans::hasInstructions`, `SectionChoice` in PlanView (due usi), la clausola `intreccio` di `answered`, e in PlanView la riga «il piano del materiale» (`tipo === "materiale"`), che non si vede mai perché quel piano lo mostra ConceptPlan | Erano del vecchio «Smista in lezioni»: nessuno le crea più. | 2 |
| M7 | `Workspace::conceptSurvey` e il gesto `mappa` | Una lettura dei concetti senza piano, di quando si sviluppava la mappa. | 2 |
| M8 | Gesti doppi: `profilo-salva` e `salva-profilo` (Main), `avvia-materiale` e `avvia-piano` (ProjectView) | Due nomi per la stessa cosa. Uno di ciascuno. | 2 |
| M9 | `fix::lesson(…, style, …)` con `Q_UNUSED(style)`; `Workspace::isLesson` e `setProjectRules` come `Q_INVOKABLE` (le usa solo Workspace); `ProjectView.save` e `saveAll` uguali | Parametri e porte che non servono. | 7 |

## (A) Da accorpare

| # | Dove | Che cosa | Passo |
|---|---|---|---|
| A1 | L'espressione dei marcatori dei blocchi: Blocks ha la sua (privata), e ce ne sono altre **dodici** (NewLesson ×2, Concepts, Sources, Provenance, Layout ×5, Workspace ×2, Reorganize), più i `contains("% @L")` | Ognuna con piccole differenze (la pagina obbligatoria o no). | 7 |
| A2 | La regola degli `\input{src/…}` di `main.tex`: **sette** copie (Project ×2 con `fileops::updateMain`, Compiler, Reorganize ×3, `addToMain`) | Leggere, mettere e togliere un `\input` (con il suo `\clearpage`). | 7 |
| A3 | Il titolo `\section`: quattro espressioni (Project, Compiler, TexSource, Reorganize) | | 7 |
| A4 | «Di quale lezione è questa fonte»: `sources::map`, `newlesson::namedBy`, le cartelle di Convert e `settle` | Una regola: Sources. | 2 |
| A5 | Dove va una fonte usata: Convert, `settle`, `sort::prepare` | `sources::archive`, con S2. | 2 |
| A6 | `in-arrivo.json` e `in-arrivo-versioni.json` | Un file, un oggetto per file in arrivo. | 4 |
| A7 | Una versione nuova: `versionOf` (per nome) e `chosenVersions` (per scelta), cuciti in `sort::plan` | `sources::versionOf`. Fatto (passo 6): una regola sola, la scelta e poi il nome, anche in `prepare` (che prima guardava solo il nome). | 6 |
| A8 | La cartella dei dati del programma: `files::dataDir`, `profiles::home`, `styleswitch::libraryHome` (con `setHome` e `setLibraryHome` solo per le prove) | Una sola; le prove usano `TEXFIX_DATI`. | 7 |
| A9 | La lettura fra graffe bilanciate: `Project::braced`, `Figures::braced`, `Snippets::group`, `drawingSpan::braces`, `definitionOf` | Una funzione «tex». | 7 |
| A10 | I simboli Unicode → LaTeX: `Formulas::expand` (completa), `snippets::greek`, `ConceptPlan.pretty` (JS) | Una tabella nel motore; il JS resta per i titoli. | 7 |
| A11 | Lanciare il CLI `claude` in stream-json e leggerne le righe (utilizzo, limite con l'ora, connessione, «Ferma», registro): **tre** volte, in `Model::ask`, `worker::run`, `Chat`; `TEXFIX_CLAUDE` copiato tre volte | Un modulo «processo claude», con le differenze come opzioni. | 7 |
| A12 | Il permesso a un'azione dell'agente: Chat (la chat) e `agent::serve` (i lavori), con regole un po' diverse; `guarded` e `outside` rifanno lo stesso percorso canonico | `agent::permission(root, strumento, input, modo)`, provata. | 7 |
| A13 | «Leggi/scrivi un oggetto JSON»: Convert, Review, Layout (`registry`), procedure.json in NewLesson (tre volte), le risposte JSON-RPC (Chat ×4, AgentTools) | Due funzioni in Files. | 7 |
| A14 | L'ora di azzeramento («resets … (Europe/Rome)»): `usage::resetOf` e `Model::limit`, due espressioni e due logiche | Una, in Usage. | 7 |
| A15 | Una pagina di PDF su carta bianca: `PdfPages::requestImage`, `Pages::renderWithQt`, il ripiego di `Pages::unite` | Una funzione in Pages. | 7 |
| A16 | `blocks::Units{boxes, {figureWrapper, "figure"}}`: Convert, `settle`, `Layout::unitsOf`, `Provenance::unitsOf` | Un metodo di Style. | 7 |
| A17 | Compiler: la compilazione asincrona e `compileSync` scrivono due volte `.aux` troncato, `dropAux`, `unwritable`; `fix::said` ripete `Compiler::summary` | Le parti comuni in funzioni. | 7 |
| A18 | History: `store/restore` e `saveCopy/restoreCopy` (oggetti per impronta, copia via `.tmp`) due volte; `hashFile` con un suo `QCryptographicHash` invece di `files::sha1` | | 7 |
| A19 | Gli ambienti delle formule in display, tre liste diverse (`fix::display`, `fix::paragraph`, `Snippets::mathEnvironments`) | Una lista. | 7 |
| A20 | «Trova una fonte per nome in fonti/»: quattro `QDirIterator` (Provenance, `review::decide`, `Workspace::reviewItems`, `pageImageOf`) | Una domanda a Sources (il registro). | 2 |
| A21 | Due regole per «ha un repository» (`git::hasRepository` solo la radice, `Project::hasRepository` anche sopra) e due `git init` | | 7 |
| A22 | Lo schema dei lavori in Workspace (`startJob`, il ciclo con l'avanzamento, `catch Stopped`, alla fine `checkpoint`/`refreshTree`/`filesChanged`/`say`): fixAll, paginateLessons, refreshShots, renderFigures, redoFollowing, decideDoubts | Un aiuto comune. | 7 |
| A23 | «È in corso» per una chiamata (`in_corso` o `riprova` o `connessione`): cinque volte in `Workspace::run`, altre in RunView | | 7 |
| A24 | Lo stile del progetto costruito a mano: `Workspace::loadSettings` e `agent::serve`, mentre c'è `styleswitch::current` | | 7 |
| A25 | Le liste di documenti e immagini: `newlesson::readable` e `Pages` (heif c'è solo in una) | | 7 |
| A26 | Lo svuotamento della finestra del lavoro (dieci `m_run…clear()`): `closeProject` e `startSortPlan`; il resoconto per lezione: `convertFinished` e `runFinished` | | 7 |
| A27 | Le coppie profilo → stile (Neutro → `default`…) scritte a mano in ProfileSheet; i numeri della velocità ripetuti a parole in `setPace`; LayoutView ha un suo Choice uguale a TxChoice | | 7 |
| A28 | Blocchi di namespace ripetuti uno dopo l'altro nello stesso file (Files, StyleSwitch, Prompts, Figures, Layout, Style) e include in disordine (NewLesson) | Solo ordine. | 7 |

## (S) Da semplificare

| # | Dove | Che cosa | Che cosa fare | Passo |
|---|---|---|---|---|
| S1 | `Workspace.cpp`: 3 889 righe, 201 funzioni | Fa tutto, e la sua logica non ha prove del motore. | Nel motore, dove si prova: lo stato delle lezioni di `refreshTree`; le modifiche ai piani (`setPlan…`); le proposte dell'agente (`readProposals`, `accept`/`discardProposal`); la coda di «Ridisegno le figure»; ciò che Rivedi mostra (`reviewItems`, `figureItems`). In una classe sua del programma: la finestra del lavoro (`runEvent`, `run`, `runCall`, `loadRun`, `stillRun`, `saveRunView`…, circa 500 righe). Al registro dell'impaginazione si accede solo da Layout (oggi lo scrivono anche `reopenMove`, `restoreManual` e il JavaScript della modifica a mano). | 7 |
| S2 | Le cartelle delle fonti usate (`lezione N/`, `più lezioni/`, `smistate/`, `precedenti/`) | Una seconda verità accanto ai marcatori. | `fonti/usate/` e `fonti/usate/pezzi/` (decisione 2). Tocca Convert, `settle`, `prepare`, Sources, l'albero, la cronologia. | 2 |
| S3 | `layout::lesson` (576 righe) | «Cambia la lezione, compila, guarda, se non regge rimetti com'era» scritto a mano sette volte, ognuna con il suo try/catch; il Where costruito quattro volte; `measure` che rifà `geometryOf`; la riga di una mossa tolta in due posti. | Una prova comune (c'è già `fix::attempt`), `whereOf(spot)`, un giro per funzione. Nessun cambiamento di comportamento: le prove di impaginazione devono passare identiche. | 7 |
| S4 | `sort::prepare` (421), `sort::plan` (226), `Convert::run` (388), `Convert::plan` (338) | Grandi e intrecciate. | Si riscrivono al passo 4. | 4 |
| S5 | `run::execute` (410) | Fasi, riprese, stato insieme; cambiare un compito nello stato è scritto quattro volte uguale. | Le fasi in funzioni, `setTask(index, campi)`. | 7 |
| S6 | I prompt sparsi in Concepts, Sort (le note all'agente), Convert, Figures (disegnatore e revisione), StyleSwitch, Review (`decide`, con le «regole del corso» prese a mano), AgentTools, Workspace (`layoutToAgent`, `recheckFigures`) | Testo per il modello mescolato alla logica. | In `core/Prompts` (o accanto, ma in un posto). | 4-7 |
| S7 | `packageText` | Vedi D5. | | 2-3 |
| S8 | `core/Reorganize` dopo D2 | Restano `place`, `anchor`, `reorder`, `sectionsOf`. | Un modulo «struttura del corso» (argomenti, lezioni con data, approfondimenti). | 3 |
| S9 | `JobControl`, `Site`, `Step` | Dichiarati in Job.h, implementati in Model.cpp. | Un Job.cpp. | 7 |
| S10 | Le fasi del modello (`"outline"`, `"transcribe"`, `"map"`, `"integrate"`, `"fix2"`…) | Stringhe libere confrontate a mano in `modelFor`/`effortFor`, e ancora in `Workspace::roleOf/whatOf` (il nome per chi guarda, ricavato anche da pezzi dell'etichetta). StyleSwitch usa «outline» per descrivere uno stile. | Una tabella: fase → modello, impegno, nome per chi guarda. | 7 |
| S11 | Il catch «Stopped e LimitReached si rilanciano, il resto diventa un fallimento», una dozzina di volte (Convert, Fix, Figures, Workspace) | | Una funzione. | 7 |
| S12 | `sort::plan` crea il piano con una sezione finta («-») solo per avere un nome | | `plans::newId`. | 4 |
| S13 | `Workspace::newProject` crea il progetto con lo stile di partenza e poi lo cambia | | `Project::create` riceve lo stile. | 7 |
| S14 | LayoutView `nameOf` ricava il nome del blocco tagliando la frase italiana della mossa | Una frase cambiata nel motore rompe il nome in silenzio. | La mossa porta il suo nome (Layout lo calcola già). | 7 |
| S15 | ConceptPlan `units`: l'ordine della scaletta ricostruito in JavaScript dagli `after` | Logica che il motore ha già. | Il piano la porta fatta. | 4 |

## (F) Falle e non sensi

| # | Dove | Che cosa | Che cosa fare | Passo |
|---|---|---|---|---|
| F1 | `Workspace::resume` senza un lavoro di «Avvia» (M1) | Riprende una conversione senza la copia per «Annulla tutto il lavoro» e senza la sua finestra: un secondo modo di lavorare, contro SPEC §3.4. | Si toglie (M1). | 2 |
| F2 | `sort::prepare` toglie la versione vecchia prima di fare i pezzi | Rivisto: se `prepare` fallisce, `run::execute` rimette il progetto com'era, quindi non si perde niente. Resta solo una questione d'ordine. | Tenuto com'è (passo 6): togliendola prima, i pezzi nuovi prendono i nomi delle figlie tolte; se `prepare` fallisce il progetto torna com'era. | 6 |
| F3 | «Aggiungi materiale a questa lezione…» (`chosenLessons`, `aggiungi_materiale` con `lezione`) | Con le lezioni dentro gli argomenti la parola e la regola non tornano. | «a questo argomento», ed eventualmente a una lezione dentro l'argomento. | 3 |
| F4 | `sources::map` | Una figlia con più genitori, quando la versione nuova di uno la sostituisce, sembra figlia della nuova. | Fatto (passo 6): `sources::replace` fa genitore la versione nuova, ricordando la vecchia (`prima`, «al posto di …» in Gestisci fonti), e le lezioni del registro la seguono. | 6 |
| F5 | `refreshTree` | Rilegge a ogni aggiornamento dubbi, correzioni, mosse, figure e la mappa delle fonti; nessuna misura in `tests/misure.txt` la copre. | Una misura in `texfix_bench`, poi si decide. | 7 |
| F6 | `files::bare` | Il commento diceva che toglie « (2)», ma non lo fa, ed è giusto: « (2)» è il nome che `freeName` dà a un file **diverso** con lo stesso nome. Sbagliato era il commento. | Corretto il commento (passo 2). | 2 |
| F7 | `Convert::run` per argomento (**grave per il passo 3**) | La lezione nuova si scrive come file a sé (`src/srcN.tex`), lì si fanno figure, errori, righe e **impaginazione**, e solo alla fine del lavoro si sposta nell'argomento (`place`, che cancella il file). Le mosse restano nel registro sotto un file che non c'è più, e l'argomento va rimpaginato. Un lavoro fermato a metà lascia lezioni-file a sé in un progetto per argomenti. | Collocare subito dopo l'assemblaggio, e fare figure, righe e impaginazione sul file dell'argomento. | 3 |
| F8 | `run::execute` per argomento | La conversione colloca le lezioni nuove nei file degli argomenti mentre un compito dell'agente può star modificando lo stesso file: «mai due sulla stessa lezione» vale solo fra i compiti. Con F7 risolta diventa più probabile. | Un turno per file, anche per la conversione. | 3 |
| F9 | `newlesson::fuseMessage` per argomento | Scrive `\lezione{N}{}`: la data della destinazione si perde (`prepare` la passa, il ramo per argomento la ignora). | Con la data. | 3 |
| F10 | `Workspace::decideMove` | Sa se il lavoro in corso tocca questa lezione cercando il nome del file nel testo dell'avanzamento (`m_jobLabel`): `src1` è contenuto in `src10`, e un'etichetta può non dire il file. | Il lavoro dichiara le lezioni che tiene. | 7 |
| F11 | QML: le immagini con `"file://" + percorso` in sei posti (RunView, ChatPane, ImageView, FiguresView ×2, LayoutView) | Su Windows «C:/…» diventa «file://C:/…», un indirizzo non valido; solo alcuni passano da `encodeURI` (un «#» in un allegato rompe l'indirizzo). | `Workspace.fileUrl(percorso)` con `QUrl::fromLocalFile`. | 2 |
| F12 | `Pages::size` | Di un `.docx` conta gli a capo dei byte dello zip: la stima di un documento è sbagliata. | Contare sul testo letto. | 4 |
| F13 | Le figure | `figures::authored` cerca le figure anche in `center`, `unmarked`/`adopt` no: una figura dell'autore in `center` non entra nel registro. | Una lista sola (A). | 7 |
| F14 | `worker::lines` | Non ha la frase per `segnala_dubbio` (aggiunto il 28/11): chi guarda il lavoro vede il nome grezzo. | La frase. | 2 |
| F15 | `reorganize::place` | Mette il pezzo sempre in fondo all'argomento, senza guardare la data. | In ordine di data. | 3 |
| F16 | `reorder`, `anchor` | Trovano gli argomenti per titolo: due con lo stesso titolo si confondono. | Per file. | 3 |
| F17 | Piccole | `run::execute` dice «i compiti, due alla volta» (sono 1 o 2, secondo la velocità); FiguresView dice «G rigenera» ma la scorciatoia G non c'è; ChatPane vuota dice «chiedi all'agente di cambiare…», ma l'agente consegna un piano. | Correggere i testi. | 2 |

## (R) Le revisioni: dubbi, correzioni, figure, impaginazione

Aggiunte il 29/11/2026, su richiesta dell'utente: interfaccia, funzionamento, ⌘Z, fluidità. Dalla lettura di
`ReviewDeck`, `ReviewView`, `FiguresView`, `LayoutView`, `ProjectView` e delle funzioni di `Workspace` che chiamano;
non ancora provate a mano (al passo 3 bis si fanno con un progetto di prova che ha dubbi, figure e mosse).

| # | Tipo | Che cosa | Che cosa fare | Passo |
|---|---|---|---|---|
| R1 | F | **Una decisione si perde.** Entrare in una revisione non salva le schede; la decisione scrive la lezione su disco, ma un editor con modifiche in sospeso non la rilegge, e salvandolo la sovrascrive in silenzio. | Le schede si salvano quando si apre una revisione e prima di ogni decisione; un editor con modifiche in sospeso il cui file cambia su disco lo dice invece di sovrascrivere. | 2 |
| R2 | F | *(fatto, passo 3 bis)* **Una decisione e un lavoro sulla stessa lezione.** Scegliere una lettura, riaprire un dubbio, tenere o togliere un'aggiunta non guardano se un lavoro sta scrivendo quella lezione (lo fa solo `decideMove`, e male: F10): il lavoro può riscrivere il file e la scelta sparisce, mentre il registro dice che è fatta. | Una regola sola per tutte le decisioni: la lezione che un lavoro tiene ha le scelte spente, con il perché. Va con F10. | 3 bis |
| R3 | F | Accettare o riaprire una figura (anche tutte) non è un passo della cronologia: ⌘Z la annulla come «Modifiche a mano» e il menu Modifica dice di annullare il passo prima. | Un passo «Figura accettata» / «Figure accettate». | 2 |
| R4 | ⌘Z | Dopo ⌘Z o ⇧⌘Z in una revisione non si vede che cosa è tornato indietro: l'evidenza resta sull'elemento dopo, e in Rivedi impaginazione la scheda aperta può diventare un'altra (R6). | La revisione evidenzia e porta in vista l'elemento cambiato; la barra dice «Annullato: Dubbio deciso (lezione 3, dubbio 2)». | 3 bis |
| R5 | fluidità | Ogni decisione fa: due passi di cronologia, `refreshTree` intero (dubbi, correzioni, mosse, figure e fonti di tutto il progetto: F5), `filesChanged` (ogni editor rilegge il suo file) e **due** riletture di tutta la revisione (su `filesChanged` e su `treeChanged`); i dubbi cercano ognuno la sua fonte camminando in `fonti/usate` (A20). | Una decisione rilegge solo la sua lezione (la revisione e il conto nell'albero), una volta; una misura in `texfix_bench` per «una decisione, dal clic alla vista». | 3 bis |
| R6 | F | Rivedi impaginazione tiene la scheda aperta per **posizione** fra le mosse: quando le mosse cambiano (ricalcolate dopo una decisione, tolte) la scheda aperta diventa un'altra, e «alla prossima da decidere» si calcola sull'elenco di prima. | Per chiave (lezione e blocco), come `ReviewDeck`. | 3 bis |
| R7 | fluidità | La panoramica dell'impaginazione rifà tutte le schede a ogni rilettura (il modello è un array nuovo) e le pagine in piccolo hanno `cache: false`: ogni decisione rilegge dal disco tutte le immagini. | Le schede per chiave (un `ListModel` come in `ReviewDeck`); l'immagine con l'impronta nell'indirizzo, così la cache vale. | 3 bis |
| R8 | fluidità | `ReviewView.reload` riusa le righe di prima per **posizione**: un elemento in più in cima rifà tutti quelli sotto (e le loro formule); `FiguresView.reload` non ne riusa nessuna. | Per chiave, in tutte e due. | 3 bis |
| R9 | interfaccia | I tasti non sono gli stessi: in dubbi, correzioni e figure ↑ ↓ cambiano elemento e ← → lezione; in impaginazione ← → cambiano scheda, ↑ ↓ niente, e la lezione non si cambia; S è «Decidi tu» in una e «all'agente» nell'altra. FiguresView dice «G rigenera» (F17). | Gli stessi tasti nelle quattro (↑ ↓ elemento, ← → lezione, Esc l'elenco; A accetta, R riapre, M a mano, S al modello o all'agente); Rivedi impaginazione tiene la sua panoramica con le pagine, ma con lo stesso modo di muoversi. | 3 bis |
| R10 | interfaccia | Con le lezioni dentro gli argomenti (passo 3) le revisioni sono per file: l'elenco va per argomento, con la lezione di ogni elemento. | Con il passo 3. | 3 |
| R11 | S | Il nome di un blocco in Rivedi impaginazione si ricava tagliando la frase della mossa (S14). | La mossa porta il suo nome. | 3 bis |

---

## Che cosa entra nel passo 2

V1-V10, D1-D9 (ciò che si toglie; ciò che rinasce come data va al passo 3), M1-M8, S2 con A4, A5 e A20, F1, F6, F11, F14
F17, R1 e R3. Il resto va ai passi indicati. Ogni gruppo è un commit a sé.

## Passo 7: com'è andato (30/11/2026)

| Voce | Esito |
|---|---|
| A1 | Fatto: i marcatori si leggono solo in Blocks (`markerOf`, `sourceName`, `sourcesNamed`). Restano due `contains("% @")` in Fix, che non leggono un marcatore: impediscono di sostituire un testo che ne contiene. |
| A2 | Fatto: `Project::inputIn`, `inputAt`, `dropInput`. |
| A3 | Tenuto: le quattro espressioni fanno quattro cose (il titolo, il conteggio dei numerati, le lezioni dei `.tex` d'autore, l'inizio del file). |
| A8 | Fatto: `files::dataDir` per tutto; le prove cambiano `TEXFIX_DATI` (`DataDir`). |
| A9 | Fatto per le tre che cercano la graffa che chiude (`closingBrace`); `drawingSpan` e `definitionOf` contano quanto resta aperto, un'altra cosa. |
| A10 | Fatto: `snippets::unicodeMath`; `pretty` in JavaScript resta per i titoli. |
| A11 | Fatto in parte, di proposito: in comune programma, messaggio e attesa (`Model::program`, `userLine`, `await`). Le tre strade restano: una risposta intera, un flusso con gli strumenti, una chat asincrona. |
| A12 | Fatto: `agent::permission`, provata. |
| A13 | Fatto: `files::readObject`, `writeObject` (86 posti). |
| A14 | Fatto: `usage::resetIn`. |
| A15 | Fatto: `Pages::onPaper`. |
| A16 | Fatto: `Style::units()`. |
| A17 | Fatto: `dropAux` e `Compiler::said` in comune. |
| A18 | Fatto: `keep` e `putBack`; `files::sha1File`. |
| A19 | Fatto: `snippets::displayEnvironments`. |
| A21 | Fatto: un `git init` (`git::init`); le due regole restano, ognuna con il suo perché (un repository suo solo fuori da uno di sopra; il version control solo con il proprio). |
| A22 | Fatto dove la forma è quella: `eachOne` e `jobDone` per errori e righe, impaginazione, dubbi decisi dal modello. |
| A23 | Fatto: `live`; una chiamata che aspettava la connessione diventa interrotta come le altre. |
| A24 | Era già fatto: `styleswitch::current` nei due posti. |
| A25 | Fatto: `Pages::images`, `documents`, con heif. |
| A26 | Fatto: `clearRunView`; `convertFinished` non c'era più. |
| A27 | Fatto: `profiles::styleOf`, `Model::paceWords`, TxChoice in LayoutView. |
| A28 | Fatto: i namespace uniti, gli include di NewLesson in ordine. |
| S1 | Fatto: nel motore le modifiche ai piani, le proposte dell'agente, il riassunto di una lezione per l'albero, tutte provate (`planEdits`, `agentProposals`, `lessonSummary`); Workspace in tre file (2 070, 1 067, 610 righe) con la stessa interfaccia per QML: una classe a sé per la finestra del lavoro avrebbe cambiato tutte le viste. Le revisioni (`reviewItems`, `figureItems`) e la coda delle figure restano nel programma. |
| S3 | Fatto il punto principale: le sette prove passano da `attempt`, e le prove dell'impaginazione sono identiche. Il resto (il Where costruito più volte, `measure` che rifà `geometryOf`) resta. |
| S5 | Fatto: `setTask`. |
| S9 | Fatto: Job.cpp. |
| S10 | Fatto: le fasi e il loro nome per chi guarda in Model, con quelle che arrivavano in inglese. |
| S11 | Fatto: `rethrowStops()`. |
| S13 | Tenuto: lo stile scelto si importa con la sua procedura; passarlo a `Project::create` farebbe dipendere il progetto dalla libreria degli stili. |
| S14 | Era già fatto al passo 3 bis (R11). |
| F5 | Misurato: 44 ms per l'albero di 30 lezioni, che dopo il passo 3 bis si rifà solo a vista ferma; tenuto, con la misura in `tests/misure.txt`. |
| F10 | Era già fatto al passo 3 bis (`held`). |
| F13 | Fatto: una lista degli ambienti delle figure, con `center`. |

Trovato strada facendo: «Avvia» non impaginava gli argomenti scritti dall'agente (ora sì, alla fine, se il progetto vuole
l'impaginazione da sola: `runPaginatesTouched`).


## Passo 7 bis: com'è andato (30/11/2026)

Ciò che il passo 7 aveva fatto a metà o tenuto, rifatto per intero (il dettaglio è in PIANO.md, passo 7 bis):

| Voce | Esito |
|---|---|
| S1 | Fatto: la finestra del lavoro in una classe sua (`app/RunWindow`); ciò che mostrano le revisioni e la coda delle figure nel motore (`review::shown`, `figures::placed`, `figures::Queue`); il registro dell'impaginazione solo da Layout. |
| S3 | Fatto: `whereOf`, la geometria letta una volta, `findSign`/`removeSign`, un giro per funzione (`layout::Pass`). |
| S6 | Fatto: tutto il testo che il modello legge in `core/Prompts`; chi verifica ha le regole del corso. |
| S13 | Fatto: il progetto nasce con lo stile scelto. |
| A11 | Fatto: `Model::Lines`, `Model::limitIn`. |
| A22 | Fatto per i tre lavori che mancavano. |
| M9 | Fatto. |
| I quasi-doppioni | Accorpati in una funzione ciascuno, con le sviste che nascondevano (segni delle figure, protezioni di Fix, figure in `center`, date, costi e plurali, titoli, graffe, repository, ciò che apre un blocco, un centinaio di espressioni regolari, liste di formati e cartelle, funzioni copiate, la rilettura delle revisioni in QML). |
| SPEC | Riletta riga per riga: il doppio clic sul divisore mancava; SPEC aggiornata alle decisioni; due domande per l'utente. |
