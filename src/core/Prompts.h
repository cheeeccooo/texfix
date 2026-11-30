#pragma once
#include "core/Project.h"
#include "core/Settings.h"

#include <QJsonObject>
#include "core/Style.h"

// I prompt dei worker. Ognuno ha tre parti: quella strutturale (qui: ciò che il programma si aspetta di ricevere),
// le regole editoriali (Preferenze e progetto) e le convenzioni dello stile. Nessuna parte ripete le altre.
namespace tx::prompts {

QString outline();                         // la scaletta di una fonte a pagine
QString title();                           // il titolo di una lezione che non ha avuto una scaletta
QString outlineTex();                      // la scaletta di una lezione di un .tex: blocchi di righe
QString texSource(const Style &style);     // in coda alla trascrizione, quando la fonte è un .tex
QString texVerify();                       // in coda alla verifica, quando la fonte è un .tex
QString transcribe(const QString &file, const Settings &settings, const Style &style);
QString verify(const Settings &settings);

// Lo smistamento per concetti: la lettura di una lezione o di una fonte (con la data di ogni concetto, se si riconoscono
// le date), il primo passo (le fonti fra loro), la mappa (contro il corso), il programma del corso.
QString conceptsRead(bool dates);
QString unite();
QString map();
QString program();
// Errori e righe fuori misura: le correzioni esatte degli errori, le riscritture di una riga troppo larga.
QString fixErrors();
QString fixRows(const Settings &settings);
// Le figure: il disegnatore (TikZ da uno schizzo), il codice che non compila, la revisione sulla resa.
QString figure(const Settings &settings, const Style &style);
QString figureDoesNotCompile(const QString &code, const QString &error);
QString figureReview(const QString &code);
// Lo stile importato: la descrizione del .sty (ruoli, prefissi, macro, convenzioni). I dubbi: la lettura decisa dal modello.
QString styleDescription(const QStringList &roles);
QString decide(const Settings &settings);
// L'agente: il prompt della chat e quello dell'agente di un lavoro; il messaggio di una procedura (crea-profilo,
// migliora-profilo, crea-stile, migliora-stile); i compiti: fondere fonti in una lezione nuova, integrare fonti in una
// lezione, eseguire una parte di un piano, rifare un piano con le istruzioni dell'utente.
QString chat(const Settings &settings, const Style &style);
QString worker(const Settings &settings, const Style &style);
QString procedure(const Project &project, const QString &kind);
QString fuse(const QString &file, int number, const QString &date, const QStringList &sources, const QString &topic);
QString integrate(const QString &lesson, const QStringList &sources);
QString planTask(const QJsonObject &plan, int section);
QString planRevision(const QString &id, const QJsonObject &plan);
// L'agente su una mossa di impaginazione (dalla revisione: «all'agente»); la procedura «Ricontrolla con le fonti».
QString layoutTask(const QString &lesson, const QString &block, const QString &what);
QString recheckFigures();
// Il piano dei concetti. Le decisioni e le istruzioni dell'utente come le legge il modello a «Rivedi piano»: sul primo
// passo (i concetti uniti: se ce ne sono, il primo passo si rifà) e sul secondo (la mappa, che si rifà sempre).
QString unitDecisions(const QJsonObject &plan);
// La risposta di prima con le decisioni dell'utente (what: «unified concepts», «map»); una risposta che non torna, da rifare
// (rule: com'è fatta una che torna).
QString previousAnswer(const QString &what, const QString &decisions);
QString retry(const QString &problem, const QString &rule);
QString mapDecisions(const QJsonObject &plan);
// Le note ai compiti dell'agente che «Avvia» prepara: un concetto che il corso ha già (knownConcept, poi tutti insieme in
// knownConcepts), che è in più fonti (sharedConcept), che la versione nuova di una fonte cambia (changedConcept, poi
// corrections) o non ha più (goneConcepts); quali concetti prendere dalle fonti (onlyThese: what in ordine, gli altri
// posti, le note dei concetti in più fonti); dove va un pezzo nell'argomento (il giorno, l'approfondimento); le
// istruzioni dell'utente.
QString knownConcept(const QString &name, const QString &lesson, const QString &note);
QString knownConcepts(const QStringList &items);
QString sharedConcept(const QString &name, const QString &note);
QString changedConcept(const QString &name, const QString &lesson, const QString &note);
QString corrections(const QStringList &items);
QString goneConcepts(const QStringList &titles);
QStringList onlyThese(const QStringList &what, const QStringList &elsewhere, const QStringList &shared);
QString placeInTopic(const QStringList &what, const QString &date, const QString &deepening);
QString userInstructions(const QStringList &notes);

}
