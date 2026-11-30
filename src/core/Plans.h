#pragma once
#include "core/Project.h"

#include <QJsonObject>
#include <QList>

// I lavori con un punto di controllo: l'agente consegna un piano (con uno strumento), l'utente lo sistema e lo
// approva, «Avvia» lo esegue come un lavoro (core/Run: un compito dell'agente per sezione) e l'esito resta nel piano. Ogni lavoro è una cartella salvataggi/lavori/<nome>/ con piano.json;
// chiuso, resta solo un file in salvataggi/esiti/. Ogni modifica dell'utente al piano è salvata subito.
//
// piano.json: titolo, riepilogo, stato (piano | in_corso | esito), sezioni [{titolo, voci [{testo, fare, nota}], scelta}],
// domande [{testo, opzioni [..], risposta, proposta}], commento, esito. La scelta di una sezione (facoltativa) è
// {opzioni [..], valori [..], valore, rifai [..]}: un valore in «rifai» chiede di rifare il piano, come una risposta
// diversa dalla «proposta».
namespace tx::plans {

constexpr const char *FOLDER = "salvataggi/lavori";    // un lavoro con un piano: <FOLDER>/<nome>/piano.json
constexpr const char *OUTCOMES = "salvataggi/esiti";   // i lavori chiusi, un file ciascuno
// Un percorso relativo dentro una delle due cartelle (senza allocare: lo chiede la cronologia per ogni file)
inline bool isIn(const QString &rel, const char *folder)
{
    const QLatin1String f(folder);
    return rel.size() > f.size() && rel.startsWith(f) && rel.at(f.size()) == u'/';
}
inline bool isOutcome(const QString &rel) { return isIn(rel, OUTCOMES); }

struct Info {
    QString id, title, state;
};
QList<Info> open(const Project &project);
QJsonObject load(const Project &project, const QString &id);
bool save(const Project &project, const QString &id, const QJsonObject &plan);
// Un piano nuovo da ciò che consegna l'agente (titolo, riepilogo, sezioni con le voci, domande con le opzioni).
// Un nome libero per un lavoro nuovo (l'ora, con «b» se c'è già).
QString newId(const Project &project);
QString create(const Project &project, const QJsonObject &delivered, QString *error = nullptr);
void discard(const Project &project, const QString &id);
// Chiude un lavoro eseguito: l'esito e sotto il piano seguito, in salvataggi/esiti/. Restituisce il file.
QString archive(const Project &project, const QString &id);

bool hasInstructions(const QJsonObject &plan);         // una nota, un commento, una risposta cambiata: «Rivedi piano»
// Le modifiche dell'utente a un piano, una per una sul file (la vista non tocca il piano annidato: gli elenchi che riceve
// sono copie). Vero se il piano è cambiato; un valore che non vale per quel campo non cambia niente.
bool setEntry(const Project &project, const QString &id, int section, int entry, const QString &key, const QJsonValue &value);   // fare, nota
bool setAnswer(const Project &project, const QString &id, int question, const QString &answer);   // una delle sue opzioni
bool setOrder(const Project &project, const QString &id, bool keep);
bool setText(const Project &project, const QString &id, const QString &key, const QString &text);   // commento, nota_scaletta
QString markdown(const QJsonObject &plan);             // il piano da leggere
// Il compito di una sezione con voci da fare, per l'agente di un lavoro (core/Run, core/Worker): «Avvia» la esegue lì.
// Ciò che si dice all'agente della chat per rifare il piano con le istruzioni dell'utente.

}
