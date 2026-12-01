#pragma once
#include "core/Rules.h"
#include "core/Project.h"

#include <QJsonObject>
#include <QMap>
#include <QString>
#include <QStringList>

namespace tx {

// Ciò che il progetto ricorda di sé, in salvataggi/progetto.json: le scelte che valgono per ogni lavoro, le regole
// del progetto, lo stile. Un file solo; lo segue la cronologia.
struct Settings {
    QString writing = "studio";            // come si scrive: studio (da studiare) | fedele (uno a uno)
    QString quality = "bilanciata";        // veloce | bilanciata | massima
    QString scanFigures = "ridisegna";     // figure delle scansioni: ridisegna | ritaglia
    QString texFigures = "tieni";          // figure dei .tex: tieni | ridisegna
    QString layout = "da_sola";            // impaginazione: da_sola (dopo Converti) | a_richiesta
    QString dates = "si";                  // riconosci le date delle lezioni: si | no (senza, ogni pezzo è `\lezione{}{}`)
    rules::Profile profile;                // il profilo del progetto (Project::PROFILE): le regole editoriali del corso
    QString style;                         // lo stile importato (<nome>.sty nella radice); vuoto: nessuno
    QStringList packages;                  // i pacchetti che le figure chiedono oltre lo stile (circuitikz…)
    QStringList carried;                   // le definizioni delle macro dello stile di prima che le lezioni usano ancora
    QString program;                       // il programma o l'indice del corso (in docs/), per l'ordine degli argomenti

    static Settings load(const Project &project);
    bool save(const Project &project) const;

    // I pacchetti che un testo chiede con righe «% package: a, b» (un circuito, una tabella con \toprule): la regola sta
    // solo qui. Le lezioni non scrivono \usepackage: chiedono, e il progetto li carica in texfix.sty.
    static QStringList packagesAsked(const QString &text);
    // Quelli chiesti da `text` che TeX ha e il progetto non carica ancora entrano fra i suoi (progetto.json, texfix.sty).
    // Vero se ne è entrato qualcuno. La chiama la compilazione, prima di compilare (una lezione, o tutte per il documento).
    static bool askPackages(const Project &project, const QString &text);
    // Il pacchetto che porta un ambiente o un comando comune che il documento non ha («circuitikz», «toprule»…), vuoto se
    // non è fra questi: per chiederlo senza modello quando una lezione lo usa senza la riga «% package:».
    static QString packageFor(const QString &name);


    // Le scelte possibili di una voce: valore e nome per l'utente.
    struct Choice {
        QString value, label;
    };
    static QList<Choice> choices(const QString &key);
    QString value(const QString &key) const;
    bool setValue(const QString &key, const QString &value);   // false se la voce o il valore non esistono
};

}
