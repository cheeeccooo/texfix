// La finestra del lavoro di «Avvia»: ciò che chi guarda vede (cantieri, chiamate, passi, flussi, esito), dagli eventi del
// lavoro; si salva in vista.json e si rilegge alla riapertura. L'orchestrazione (avviare, riprendere, annullare) è di Workspace.
#include "RunWindow.h"

#include "core/Files.h"
#include "core/Model.h"
#include "core/Run.h"
#include "core/TexSource.h"
#include "core/Words.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>

using namespace tx;

namespace {
// una chiamata ancora in corso: lavora, si rifà, o aspetta che torni la connessione
bool live(const QVariant &state) { return state == "in_corso" || state == "riprova" || state == "connessione"; }
const QStringList CONVERT_PHASES{"Scaletta", "Blocchi", "Lezione", "Figure", "Errori e righe", "Impaginazione"};
}

void RunWindow::clear()
{
    m_sites.clear();
    m_calls.clear();
    m_siteAt.clear();
    m_callAt.clear();
    m_lessonSite.clear();
    m_streams.clear();
    m_steps.clear();
    m_stepAt.clear();
    outcome.clear();
}

void RunWindow::loadView(const Project &project)
{
    const QJsonObject view = files::readObject(run::folder(project, id) + "/vista.json");
    started = 0;
    worked = qint64(view.value("lavorato").toDouble());
    for (const QJsonValue &v : view.value("cantieri").toArray()) {
        QVariantMap site = v.toObject().toVariantMap();
        m_siteAt.insert(site.value("key").toString(), int(m_sites.size()));
        if (!site.value("file").toString().isEmpty())
            m_lessonSite.insert(QFileInfo(site.value("file").toString()).completeBaseName(), site.value("key").toString());
        m_sites << site;
    }
    for (const QJsonValue &v : view.value("chiamate").toArray()) {
        QVariantMap call = v.toObject().toVariantMap();
        if (live(call.value("state")))
            call["state"] = "interrotta";
        m_callAt.insert(call.value("id").toInt(), int(m_calls.size()));
        m_calls << call;
    }
    for (const QJsonValue &v : view.value("passi").toArray()) {
        m_stepAt.insert(v.toObject().value("id").toInt(), int(m_steps.size()));
        m_steps << v.toObject().toVariantMap();
    }
    still();
    outcome = view.value("esito").toObject().toVariantMap();
    if (state == "interrotto" && outcome.isEmpty())
        outcome = QVariantMap{{"lines", QStringList{QStringLiteral("Il lavoro si è interrotto con la chiusura del programma: ciò che è fatto resta, "
                                                                         "e si riprende da lì con «Riprendi».")}}};
}

void RunWindow::still()
{
    // il lavoro non gira: ciò che era a metà aspetta la ripresa (quanto è fatto resta, e conta)
    for (QVariantMap &site : m_sites) {
        if (site.value("state") != "in_corso")
            continue;
        site["state"] = "da_fare";
        QVariantList phases = site.value("phases").toList();
        for (QVariant &p : phases) {
            QVariantMap m = p.toMap();
            if (m.value("state") == "in_corso")
                m["state"] = "da_fare";
            p = m;
        }
        site["phases"] = phases;
    }
    for (QVariantMap &call : m_calls)
        if (live(call.value("state")))
            call["state"] = "interrotta";
    for (QVariantMap &step : m_steps)
        if (step.value("state") == "in_corso")
            step["state"] = "interrotto";
}

int RunWindow::lastId() const
{
    int last = 0;
    for (const QVariantMap &call : m_calls)
        last = qMax(last, call.value("id").toInt());
    for (const QVariantMap &step : m_steps)
        last = qMax(last, step.value("id").toInt());
    return last;
}

void RunWindow::save(const Project &project) const
{
    if (id.isEmpty() || run::load(project, id).isEmpty())
        return;
    QJsonArray sites, calls, steps;
    for (const QVariantMap &site : m_sites)
        sites.append(QJsonObject::fromVariantMap(site));
    for (const QVariantMap &call : m_calls)
        calls.append(QJsonObject::fromVariantMap(call));
    for (const QVariantMap &step : m_steps)
        steps.append(QJsonObject::fromVariantMap(step));
    QDir().mkpath(run::folder(project, id));
    files::write(run::folder(project, id) + "/vista.json",
                 QString::fromUtf8(QJsonDocument(QJsonObject{{"lavorato", double(worked + (started > 0 ? QDateTime::currentMSecsSinceEpoch() - started : 0))}, {"cantieri", sites},
                                                             {"chiamate", calls}, {"passi", steps}, {"esito", QJsonObject::fromVariantMap(outcome)}})
                                       .toJson(QJsonDocument::Compact)));
}

void RunWindow::event(const QJsonObject &e)
{
    const QString type = e.value("tipo").toString();
    if (type == "cantiere") {
        QString key = e.value("chiave").toString();
        if (!m_siteAt.contains(key) && m_siteAt.contains(texsource::parseSpec(key).path))
            key = texsource::parseSpec(key).path;      // una lezione di un .tex: il cantiere è il file
        if (!m_siteAt.contains(key)) {
            const QString kind = e.value("genere").toString("converti");
            QVariantList phases;
            for (const QString &name : kind == "converti" ? CONVERT_PHASES : QStringList{"Agente"})
                phases << QVariantMap{{"name", name}, {"state", "da_fare"}, {"done", 0}, {"total", 0}};
            m_siteAt.insert(key, int(m_sites.size()));
            m_sites << QVariantMap{{"key", key}, {"kind", kind}, {"title", e.value("titolo").toString()}, {"state", "da_fare"}, {"phases", phases}};
        }
        QVariantMap &site = m_sites[m_siteAt.value(key)];
        if (e.contains("file") && !e.value("file").toString().isEmpty()) {
            site["file"] = e.value("file").toString();
            m_lessonSite.insert(QFileInfo(e.value("file").toString()).completeBaseName(), key);
        }
        if (e.contains("numero"))
            site["number"] = e.value("numero").toInt();
        if (!e.value("titolo").toString().isEmpty())
            site["title"] = e.value("titolo").toString();
        const QString phase = e.value("fase").toString(), state = e.value("stato").toString();
        if (phase == "Fine" || phase.isEmpty()) {
            site["state"] = state;
            if (phase == "Fine" && state == "fatta") {  // finito: ciò che non è stato fatto da sé era da saltare
                QVariantList phases = site.value("phases").toList();
                for (QVariant &p : phases) {
                    QVariantMap m = p.toMap();
                    if (m.value("state") == "da_fare" || m.value("state") == "in_corso")
                        m["state"] = m.value("state") == "in_corso" ? "fatta" : "saltata";
                    p = m;
                }
                site["phases"] = phases;
            }
        } else {
            QVariantList phases = site.value("phases").toList();
            for (QVariant &p : phases) {
                QVariantMap m = p.toMap();
                if (m.value("name") != phase)
                    continue;
                m["state"] = state;
                if (e.contains("totale"))
                    m["total"] = e.value("totale").toInt();
                if (e.contains("fatti"))
                    m["done"] = e.value("fatti").toInt();
                if (e.contains("piu"))
                    m["done"] = m.value("done").toInt() + e.value("piu").toInt();
                if (e.contains("nota"))
                    m["note"] = e.value("nota").toString();
                if (m.value("total").toInt() > 0 && m.value("done").toInt() >= m.value("total").toInt() && m.value("state") == "in_corso")
                    m["state"] = "fatta";                   // tutti i blocchi scritti
                p = m;
            }
            site["phases"] = phases;
            if (site.value("state") == "da_fare" || site.value("state") == "fatta")
                site["state"] = "in_corso";
        }
        if (e.contains("motivo") && !e.value("motivo").toString().isEmpty())
            site["failure"] = e.value("motivo").toString();
        if (e.contains("esito"))
            site["outcome"] = e.value("esito").toString();
    } else if (type == "chiamata") {
        const int id = e.value("id").toInt();
        QString key = e.value("cantiere").toString();
        if (!key.isEmpty() && !m_siteAt.contains(key) && m_siteAt.contains(texsource::parseSpec(key).path))
            key = texsource::parseSpec(key).path;
        if (key.isEmpty()) {                           // una chiamata partita da un thread senza cantiere: dalla lezione nell'etichetta
            static const QRegularExpression lesson(R"(^((?:src|arg)\d+))");
            key = m_lessonSite.value(lesson.match(e.value("etichetta").toString()).captured(1));
        }
        if (!m_callAt.contains(id)) {
            m_callAt.insert(id, int(m_calls.size()));
            m_calls << QVariantMap{{"id", id}};
        }
        QVariantMap &call = m_calls[m_callAt.value(id)];
        const QString stage = e.value("fase").toString(), tag = e.value("etichetta").toString();
        call["site"] = key;
        call["role"] = Model::roleOf(stage, tag);
        call["what"] = Model::whatOf(stage, tag);
        call["tag"] = tag;
        call["model"] = e.value("modello").toString().contains("opus") ? QStringLiteral("Opus") : QStringLiteral("Sonnet");
        const QString effort = e.value("impegno").toString();
        call["effort"] = effort == "low" ? QStringLiteral("basso") : effort == "medium" ? QStringLiteral("medio") : effort == "high" ? QStringLiteral("alto") : effort;
        call["state"] = e.value("stato").toString();
        call["started"] = e.value("inizio").toDouble();
        if (e.contains("secondi"))
            call["seconds"] = e.value("secondi").toDouble();
        if (e.contains("costo"))
            call["cost"] = e.value("costo").toDouble();
        call["error"] = e.value("motivo").toString();
        call["connection"] = e.value("connessione").toBool();
        if (!live(e.value("stato").toString()))
            m_streams.remove(id);                   // finita: il flusso intero sta nel suo registro
    } else if (type == "passo") {
        const int id = e.value("id").toInt();
        QString key = e.value("cantiere").toString();
        if (!key.isEmpty() && !m_siteAt.contains(key) && m_siteAt.contains(texsource::parseSpec(key).path))
            key = texsource::parseSpec(key).path;
        if (!m_stepAt.contains(id)) {
            const int STEPS_KEPT = 600;                // i più vecchi, finiti, se ne vanno: la vista resta leggera
            if (m_steps.size() >= STEPS_KEPT) {
                qsizetype i = 0;
                while (i < m_steps.size() && m_steps.size() >= STEPS_KEPT) {
                    if (m_steps[i].value("state") == "in_corso")
                        ++i;
                    else
                        m_steps.removeAt(i);
                }
                m_stepAt.clear();
                for (qsizetype i = 0; i < m_steps.size(); ++i)
                    m_stepAt.insert(m_steps[i].value("id").toInt(), int(i));
            }
            m_stepAt.insert(id, int(m_steps.size()));
            m_steps << QVariantMap{{"id", id}};
        }
        QVariantMap &step = m_steps[m_stepAt.value(id)];
        step["site"] = key;
        step["text"] = e.value("testo").toString();
        step["state"] = e.value("stato").toString();
        step["started"] = e.value("inizio").toDouble();
        step["seconds"] = e.value("secondi").toDouble();
        step["outcome"] = e.value("esito").toString();
    } else if (type == "flusso") {
        const int id = e.value("id").toInt();
        QVariantList &stream = m_streams[id];
        stream << e.value("riga").toObject().toVariantMap();
        if (stream.size() > 600)
            stream.removeFirst();
        if (m_callAt.contains(id))
            m_calls[m_callAt.value(id)]["last"] = e.value("riga").toObject().value("testo").toString().simplified().left(160);
    }
}

QVariantMap RunWindow::view(const Project &project, const QString &title, const QDateTime &pausedUntil, bool pauseConnection, bool pauseCap, bool offline) const
{
    if (id.isEmpty())
        return {};
    QVariantList sites, calls;
    double progress = 0, cost = 0;
    int active = 0;
    // che cosa fa ora ogni cantiere: i passi e le chiamate in corso, nell'ordine in cui sono partiti
    QList<QVariantMap> running;
    for (const QVariantMap &step : m_steps)
        if (step.value("state") == "in_corso")
            running << QVariantMap{{"site", step.value("site")}, {"started", step.value("started")}, {"text", step.value("text")}};
    for (const QVariantMap &call : m_calls) {
        if (!live(call.value("state")))
            continue;
        const QString what = call.value("role").toString() + (call.value("what").toString().isEmpty() ? QString() : " · " + call.value("what").toString());
        const QString text = call.value("state") == "connessione" ? what + QStringLiteral(": aspetta che torni la connessione")
                           : call.value("role") == "Agente" ? (call.value("last").toString().isEmpty() ? QStringLiteral("L'agente lavora") : "Agente: " + call.value("last").toString())
                                                          : QStringLiteral("%1, al modello (%2)").arg(what, call.value("model").toString());
        running << QVariantMap{{"site", call.value("site")}, {"started", call.value("started")}, {"text", text}};
    }
    std::stable_sort(running.begin(), running.end(), [](const QVariantMap &a, const QVariantMap &b) { return a.value("started").toDouble() < b.value("started").toDouble(); });
    QHash<QString, QStringList> doing;
    for (const QVariantMap &r : std::as_const(running))
        doing[r.value("site").toString()] << r.value("text").toString();
    for (const QVariantMap &site : m_sites) {
        QVariantMap s = site;
        double part = 0;
        const QString state = site.value("state").toString();
        if (state == "fatta" || state == "fallita") {
            part = 1;
        } else if (site.value("kind") == "converti") {
            static const QHash<QString, double> weight{{"Scaletta", 0.1}, {"Blocchi", 0.55}, {"Lezione", 0.05}, {"Figure", 0.1}, {"Errori e righe", 0.12}, {"Impaginazione", 0.08}};
            for (const QVariant &p : site.value("phases").toList()) {
                const QVariantMap m = p.toMap();
                const double w = weight.value(m.value("name").toString());
                if (m.value("state") == "fatta" || m.value("state") == "saltata")
                    part += w;
                else if (m.value("total").toInt() > 0)            // a metà (anche fermato): quanto è fatto
                    part += w * qMin(1.0, m.value("done").toDouble() / m.value("total").toDouble());
            }
        } else if (state == "in_corso") {
            part = 0.4;
        }
        progress += part;
        s["title"] = site.value("title").toString();   // senza il numero: è provvisorio, si rifà alla fine in ordine di data
        s["now"] = doing.value(site.value("key").toString());
        sites << s;
    }
    QHash<QString, QString> titles;
    for (const QVariant &s : std::as_const(sites))
        titles.insert(s.toMap().value("key").toString(), s.toMap().value("title").toString());
    // le chiamate: quelle in corso in cima, poi le altre dalla più recente
    QList<QVariantMap> ordered = m_calls;
    std::stable_sort(ordered.begin(), ordered.end(), [](const QVariantMap &a, const QVariantMap &b) {
        const bool ra = live(a.value("state")),
                   rb = live(b.value("state"));
        if (ra != rb)
            return ra;
        return a.value("id").toInt() > b.value("id").toInt();
    });
    for (QVariantMap call : std::as_const(ordered)) {
        cost += call.value("cost").toDouble();
        active += live(call.value("state"));
        call["siteTitle"] = titles.value(call.value("site").toString());
        calls << call;
    }
    // l'attività: chiamate e passi insieme, quelli in corso in cima, poi dal più recente
    QList<QVariantMap> together;
    for (QVariant c : std::as_const(calls)) {
        QVariantMap m = c.toMap();
        m["kind"] = "chiamata";
        together << m;
    }
    for (QVariantMap step : m_steps) {
        step["kind"] = "passo";
        step["siteTitle"] = titles.value(step.value("site").toString());
        together << step;
    }
    std::stable_sort(together.begin(), together.end(), [](const QVariantMap &a, const QVariantMap &b) {
        const bool ra = live(a.value("state")),
                   rb = live(b.value("state"));
        if (ra != rb)
            return ra;
        return a.value("started").toDouble() > b.value("started").toDouble();
    });
    QVariantList activity;
    for (const QVariantMap &m : std::as_const(together))
        activity << m;
    // in alto: che cosa si fa adesso, cantiere per cantiere (i passi senza cantiere sono del lavoro)
    QVariantList now;
    for (const QVariant &s : std::as_const(sites))
        if (!s.toMap().value("now").toStringList().isEmpty())
            now << QVariantMap{{"title", s.toMap().value("title")}, {"key", s.toMap().value("key")}, {"text", s.toMap().value("now").toStringList().join(QStringLiteral(" — "))}};
    if (!doing.value(QString()).isEmpty())
        now.prepend(QVariantMap{{"title", QStringLiteral("Lavoro")}, {"key", QString()}, {"text", doing.value(QString()).join(QStringLiteral(" — "))}});
    QString shown = state;
    if (shown == "in_corso" && pausedUntil.isValid())
        shown = QStringLiteral("in_pausa");
    const QDateTime when = shown == "in_pausa" ? pausedUntil : until;
    return QVariantMap{{"id", id}, {"title", title}, {"state", shown},
                       {"until", when.isValid() ? words::when(when) : QString()},
                       {"untilPassed", when.isValid() && when <= QDateTime::currentDateTime()},
                       {"connection", shown == "in_pausa" ? pauseConnection : connection}, {"offline", offline && shown == "in_corso"},
                       {"cap", shown == "in_pausa" ? pauseCap : cap},
                       {"sessionStart", double(started)}, {"worked", double(worked)}, {"cost", cost}, {"estimate", estimate},
                       {"progress", m_sites.isEmpty() ? 0.0 : progress / m_sites.size()}, {"active", active}, {"sites", sites}, {"calls", calls}, {"activity", activity}, {"now", now}, {"steps", int(m_steps.size())},
                       {"outcome", outcome}, {"canUndo", QFileInfo::exists(run::folder(project, id) + "/prima/stato.json")}};
}

QVariantMap RunWindow::call(const Project &project, int callId) const
{
    if (id.isEmpty())
        return {};
    const QJsonObject record = files::readObject(QStringLiteral("%1/%2.json").arg(run::recordsDir(project, id)).arg(callId));
    QVariantList parts;
    for (const QJsonValue &v : record.value("parti").toArray()) {
        const QJsonObject p = v.toObject();
        parts << (p.contains("immagine") ? QVariantMap{{"image", p.value("immagine").toString()}} : QVariantMap{{"text", p.value("testo").toString()}});
    }
    QVariantList stream = m_streams.value(callId);
    if (stream.isEmpty())
        for (const QJsonValue &v : record.value("flusso").toArray())
            stream << v.toObject().toVariantMap();
    return QVariantMap{{"found", !record.isEmpty()}, {"system", record.value("istruzioni").toString()}, {"parts", parts},
                       {"response", record.value("risposta").toString()}, {"stream", stream}, {"error", record.value("motivo").toString()}};
}
