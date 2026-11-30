#pragma once
#include "core/Project.h"

#include <QDateTime>
#include <QHash>
#include <QJsonObject>
#include <QList>
#include <QVariantMap>

// La finestra del lavoro di «Avvia» (qml/RunView.qml): ciò che chi guarda vede. In testa ciò che serve anche a chi
// orchestra il lavoro (Workspace: avviare, riprendere, annullare, archiviare); il resto (cantieri, chiamate, passi, flussi)
// lo tengono gli eventi del lavoro (event) e si salva in vista.json (save), da cui si rilegge alla riapertura (loadView).
class RunWindow {
public:
    QString id, state;                     // il piano; in_corso, fermato, interrotto, finito (vuoto: nessun lavoro)
    QDateTime until;                       // fermo fino a quando (il limite, il tetto)
    bool connection = false, cap = false;  // fermo perché mancava la connessione, o al tetto dei lavori
    double estimate = 0;
    qint64 started = 0, worked = 0;        // quando è ripartito (0: fermo); il tempo lavorato prima
    QVariantMap outcome;

    void clear();                          // la finestra vuota: cantieri, chiamate, passi, flussi, esito
    void loadView(const tx::Project &project);   // la vista salvata del lavoro `id`, com'era (ciò che era a metà aspetta)
    void still();                          // il lavoro non gira: ciò che era a metà torna da fare
    int lastId() const;                    // il numero più alto fra chiamate e passi: chi riprende continua da lì
    void save(const tx::Project &project) const;
    void event(const QJsonObject &e);      // un evento del lavoro: cantieri, chiamate, flussi, passi
    // Ciò che la finestra mostra (Workspace.run in QML); title il nome del lavoro, e la pausa che il lavoro sta facendo.
    QVariantMap view(const tx::Project &project, const QString &title, const QDateTime &pausedUntil, bool pauseConnection, bool pauseCap,
                     bool offline) const;
    QVariantMap call(const tx::Project &project, int callId) const;   // una chiamata per intero (Workspace.runCall)

private:
    QList<QVariantMap> m_sites, m_calls;
    QHash<QString, int> m_siteAt;          // chiave del cantiere → posto in m_sites
    QHash<int, int> m_callAt;              // id della chiamata → posto in m_calls
    QHash<QString, QString> m_lessonSite;  // «src7» → la chiave del suo cantiere (per le chiamate senza cantiere)
    QHash<int, QVariantList> m_streams;    // il flusso delle chiamate dell'agente in corso
    QList<QVariantMap> m_steps;            // i passi che non sono chiamate (compilazioni, prove), gli ultimi tenuti
    QHash<int, int> m_stepAt;              // id del passo → posto in m_steps
};
