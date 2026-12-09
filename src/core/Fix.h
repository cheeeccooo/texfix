#pragma once
#include "core/Model.h"
#include "core/Project.h"
#include "core/Settings.h"
#include "core/Style.h"

// Errori di compilazione e righe fuori misura di una lezione. Gli errori li sistema il modello; per le righe prima le
// mosse che non costano (i disegni più larghi della colonna ridotti alla sua larghezza, le formule spezzate, il paragrafo
// spezzato a una fine di frase), poi il modello, che riscrive il paragrafo in più varianti. Ogni mossa si misura
// compilando: resta solo se toglie avvisi senza aggiungerne. Un disegno non va mai al modello come testo.
namespace tx::fix {

struct Result {
    int errorsBefore = 0, errorsAfter = 0;
    int rowsBefore = 0, rowsAfter = 0;
    int byMoves = 0, byModel = 0;          // righe sistemate senza modello, e dal modello
    QString failure;                       // la lezione non si è potuta compilare
    QStringList small;                     // i disegni ridotti alla colonna a meno di tre quarti: «arg10.tex riga 65 (62%)»
    bool changed() const { return errorsAfter != errorsBefore || rowsAfter != rowsBefore; }
};

Result lesson(const Project &project, const Settings &settings, Model &model, const QString &file, JobControl *control);
// Più lezioni insieme, una per processore (parallelFor): `done(i, risultato)` a ogni lezione finita, dal suo thread.
QList<Result> lessons(const Project &project, const Settings &settings, Model &model, const QStringList &files, JobControl *control,
                      const std::function<void(int, const Result &)> &done = {});

// Una formula in display troppo larga, spezzata senza modello: il contenuto di un \[…\] (senza allineamenti suoi) diventa
// un `align*` che va a capo a ogni segno di relazione (a = b = c), o un `multline*` spezzato a un + o a un − fuori dalle
// parentesi se la relazione è una sola. Vuoto se non c'è un punto in cui spezzare.
QString splitDisplay(const QString &content);

// Il paragrafo di testo che contiene le righe first..last (da 1): la prima e l'ultima riga; {0, 0} se non è testo.
std::pair<int, int> paragraph(const QStringList &lines, int first, int last);

}
