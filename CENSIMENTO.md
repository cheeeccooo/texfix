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
