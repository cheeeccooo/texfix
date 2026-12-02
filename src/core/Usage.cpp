#include "core/Usage.h"
#include <QVariantList>
#include <algorithm>
#include <QJsonArray>

#include <QDir>
#include <QFileInfo>

#include "core/Files.h"

#include <QJsonDocument>
#include <QList>
#include <QMutex>
#include <QRegularExpression>
#include <QTimeZone>

namespace tx::usage {

namespace {
QMutex g_mutex;
State g_state;
bool g_loaded = false;
QString g_file;
QList<std::pair<QDateTime, double>> g_samples;     // la finestra di cinque ore: quando, quanto
std::function<void()> g_callback;
Rate g_rate;                                           // quanto sale ogni finestra per un dollaro
double g_cap = 0;
// da dove si misura il prossimo salto di una finestra: l'utilizzo e l'azzeramento di allora, e quanto si è speso da lì
struct Anchor {
    double used = -1;
    QDateTime resets;
    double spent = 0;
};
Anchor g_hoursFrom, g_weekFrom;
QList<double> g_seenHours, g_seenWeek;                  // gli ultimi rapporti osservati, per finestra

// Il rapporto di un insieme di osservazioni. Le finestre sono di tutto l'account: ciò che si usa fuori da Texfix (un'altra
// sessione di Claude) fa salire l'utilizzo senza che Texfix l'abbia speso, mai il contrario; un salto osservato è quindi
// il rapporto vero o di più. Si prende il più basso di un quarto delle ultime osservazioni, non la media (prima, con una
// media mobile, aveva imparato il 10% a dollaro dove la prova generale misurava il 4%).
double lowQuarter(QList<double> seen)
{
    std::sort(seen.begin(), seen.end());
    return seen.isEmpty() ? 0 : seen[(seen.size() - 1) / 4];
}

// un salto abbastanza grande, con abbastanza speso, insegna il rapporto; una finestra azzerata ricomincia
void learn(Anchor &from, const Window &now, double step, double &rate, QList<double> &seenList)
{
    if (!now.known())
        return;
    if (from.used < 0 || from.resets != now.resets || now.used < from.used) {
        from = {now.used, now.resets, 0};
        return;
    }
    if (now.used - from.used < step || from.spent < 0.2)  // abbastanza speso: un salto piccolo è quasi tutto d'altri
        return;
    seenList << (now.used - from.used) / from.spent;
    while (seenList.size() > 12)
        seenList.removeFirst();
    rate = lowQuarter(seenList);
    from = {now.used, now.resets, 0};
}

QVariantList toVariants(const QList<double> &list)
{
    QVariantList out;
    for (double v : list)
        out << v;
    return out;
}

QString file()
{
    if (!g_file.isEmpty())
        return g_file;
    return files::dataDir() + "/utilizzo.json";
}

Window windowOf(const QJsonObject &o)
{
    Window w;
    if (o.contains("utilization"))
        w.used = qBound(0.0, o.value("utilization").toDouble(), 1.0);
    if (o.contains("resetsAt"))
        w.resets = QDateTime::fromSecsSinceEpoch(qint64(o.value("resetsAt").toDouble()));
    w.status = o.value("status").toString();
    if (w.status == "rejected" && !w.known())
        w.used = 1;
    return w;
}

QJsonObject toJson(const Window &w)
{
    QJsonObject o{{"status", w.status}};
    if (w.known())
        o["utilization"] = w.used;
    if (w.resets.isValid())
        o["resetsAt"] = double(w.resets.toSecsSinceEpoch());
    return o;
}

// lo stato ricordato dall'ultima volta (con g_mutex preso)
void load()
{
    if (g_loaded)
        return;
    g_loaded = true;
    const QJsonObject saved = files::readObject(file());
    g_state.hours = windowOf(saved.value("five_hour").toObject());
    g_state.week = windowOf(saved.value("seven_day").toObject());
    g_state.seen = QDateTime::fromString(saved.value("seen").toString(), Qt::ISODate);
    // le osservazioni; un file di prima ha solo il rapporto, imparato con la media: non si tiene
    for (const QJsonValue &v : saved.value("osservati").toObject().value("five_hour").toArray())
        g_seenHours << v.toDouble();
    for (const QJsonValue &v : saved.value("osservati").toObject().value("seven_day").toArray())
        g_seenWeek << v.toDouble();
    g_rate.hours = lowQuarter(g_seenHours);
    g_rate.week = lowQuarter(g_seenWeek);
}
}

QDateTime State::blockedUntil() const
{
    const QDateTime now = QDateTime::currentDateTime();
    QDateTime until;
    for (const Window *w : {&hours, &week})
        if (w->status == "rejected" && w->resets.isValid() && w->resets > now && (!until.isValid() || w->resets > until))
            until = w->resets;
    return until;
}

void record(const QJsonObject &line)
{
    if (line.value("type").toString() == "result" && line.value("total_cost_usd").toDouble() > 0) {
        QMutexLocker lock(&g_mutex);                   // quanto si è speso dall'ultimo campione
        g_hoursFrom.spent += line.value("total_cost_usd").toDouble();
        g_weekFrom.spent += line.value("total_cost_usd").toDouble();
        return;
    }
    if (line.value("type").toString() != "rate_limit_event")
        return;
    const QJsonObject info = line.value("rate_limit_info").toObject();
    const QJsonObject windows = info.value("unifiedWindows").toObject();
    std::function<void()> callback;
    {
        QMutexLocker lock(&g_mutex);
        load();
        if (!windows.isEmpty()) {
            // `/usage` dice l'azzeramento al minuto, o non lo dice: quello esatto di prima resta, se è lo stesso
            auto keep = [](Window now, const Window &before) {
                if (before.resets.isValid() && before.resets > QDateTime::currentDateTime()
                    && (!now.resets.isValid() || qAbs(now.resets.secsTo(before.resets)) < 120))
                    now.resets = before.resets;
                return now;
            };
            if (windows.contains("five_hour"))
                g_state.hours = keep(windowOf(windows.value("five_hour").toObject()), g_state.hours);
            if (windows.contains("seven_day"))
                g_state.week = keep(windowOf(windows.value("seven_day").toObject()), g_state.week);
        } else {                                       // un CLI di prima: una finestra sola, quella che conta ora
            Window w = windowOf(info);
            (info.value("rateLimitType").toString() == "seven_day" ? g_state.week : g_state.hours) = w;
        }
        g_state.seen = QDateTime::currentDateTime();
        if (g_state.hours.known()) {
            // i campioni dell'ultima finestra; se si è azzerata, si ricomincia
            if (!g_samples.isEmpty() && g_samples.last().second > g_state.hours.used + 0.2)
                g_samples.clear();
            g_samples.append({g_state.seen, g_state.hours.used});
            while (g_samples.size() > 2 && g_samples.first().first.secsTo(g_state.seen) > 5 * 3600)
                g_samples.removeFirst();
        }
        learn(g_hoursFrom, g_state.hours, 0.03, g_rate.hours, g_seenHours);
        learn(g_weekFrom, g_state.week, 0.01, g_rate.week, g_seenWeek);
        QDir().mkpath(QFileInfo(file()).path());      // i dati del programma, la prima volta
        files::writeObject(file(), QJsonObject{{"five_hour", toJson(g_state.hours)}, {"seven_day", toJson(g_state.week)},
                                                                         {"seen", g_state.seen.toString(Qt::ISODate)},
                                                                         {"per_dollaro", QJsonObject{{"five_hour", g_rate.hours}, {"seven_day", g_rate.week}}},
                                                                         {"osservati", QJsonObject{{"five_hour", QJsonArray::fromVariantList(toVariants(g_seenHours))},
                                                                                                   {"seven_day", QJsonArray::fromVariantList(toVariants(g_seenWeek))}}}});
        callback = g_callback;
    }
    if (callback)
        callback();
}

// «resets Nov 25 at 4:20am (Europe/Rome)», «resets 4:20am (Europe/Rome)», «resets Nov 30 at 12pm», «resets Nov 20, 7:30pm»
QDateTime resetIn(const QString &text, const QDateTime &now)
{
    static const QRegularExpression at(R"(resets?\s+(?:(?:on\s+)?([A-Za-z]{3})[a-z]*\.?\s+(\d{1,2})(?:,\s*\d{4})?,?\s+(?:at\s+)?)?(\d{1,2})(?::(\d{2}))?\s*(am|pm)(?:\s*\(([^)]+)\))?)",
                                       QRegularExpression::CaseInsensitiveOption);
    const auto m = at.match(text);
    if (!m.hasMatch())
        return {};
    static const QStringList months{"jan", "feb", "mar", "apr", "may", "jun", "jul", "aug", "sep", "oct", "nov", "dec"};
    int hour = m.captured(3).toInt() % 12;
    if (m.captured(5).toLower() == "pm")
        hour += 12;
    const QTimeZone zone = m.captured(6).isEmpty() ? QTimeZone::systemTimeZone() : QTimeZone(m.captured(6).toUtf8());
    const QDateTime here = now.toTimeZone(zone.isValid() ? zone : QTimeZone::systemTimeZone());
    QDate day = here.date();
    if (!m.captured(1).isEmpty()) {
        const int month = int(months.indexOf(m.captured(1).toLower())) + 1;
        if (month <= 0)
            return {};
        day = QDate(here.date().year(), month, m.captured(2).toInt());
        if (day.isValid() && day < here.date().addDays(-1))      // dicembre che si azzera a gennaio
            day = day.addYears(1);
    }
    QDateTime when(day, QTime(hour, m.captured(4).toInt()), here.timeZone());
    if (m.captured(1).isEmpty() && when <= here)               // solo l'ora: oggi, o domani se è già passata
        when = when.addDays(1);
    return when.isValid() ? when.toLocalTime() : QDateTime();
}

QJsonObject fromReport(const QString &text, const QDateTime &now)
{
    QJsonObject windows;
    for (const QString &line : text.split('\n')) {
        static const QRegularExpression used(R"((\d{1,3})\s*%\s*used)");
        const auto m = used.match(line);
        if (!m.hasMatch())
            continue;
        const QString name = line.trimmed().toLower();
        const char *key = name.startsWith("current session") ? "five_hour"
                          : name.startsWith("current week (all models)") || name.startsWith("current week:") ? "seven_day" : nullptr;
        if (!key || windows.contains(QLatin1String(key)))
            continue;
        const double fraction = qBound(0, m.captured(1).toInt(), 100) / 100.0;
        QJsonObject w{{"utilization", fraction}, {"status", fraction >= 1 ? "rejected" : "allowed"}};
        if (const QDateTime reset = resetIn(line.mid(m.capturedEnd()), now); reset.isValid())
            w["resetsAt"] = double(reset.toSecsSinceEpoch());
        windows[QLatin1String(key)] = w;
    }
    if (windows.isEmpty())
        return {};
    return {{"type", "rate_limit_event"}, {"rate_limit_info", QJsonObject{{"unifiedWindows", windows}}}};
}

State current()
{
    QMutexLocker lock(&g_mutex);
    load();
    return g_state;
}

QDateTime runsOutAt(const QDateTime &since)
{
    QMutexLocker lock(&g_mutex);
    QList<std::pair<QDateTime, double>> recent;
    for (const auto &s : std::as_const(g_samples))
        if (s.first >= since)
            recent << s;
    if (recent.size() < 2)
        return {};
    const auto &[t0, u0] = recent.first();
    const auto &[t1, u1] = recent.last();
    const qint64 seconds = t0.secsTo(t1);
    if (seconds < 120 || u1 <= u0)                     // troppo presto per dire un ritmo, o non sale
        return {};
    const double perSecond = (u1 - u0) / double(seconds);
    return t1.addSecs(qint64((1.0 - u1) / perSecond));
}

Rate perDollar()
{
    QMutexLocker lock(&g_mutex);
    load();
    return g_rate;
}

void setCap(double fraction)
{
    QMutexLocker lock(&g_mutex);
    g_cap = fraction > 0 && fraction < 1 ? fraction : 0;
}

double cap()
{
    QMutexLocker lock(&g_mutex);
    return g_cap;
}

QDateTime cappedUntil()
{
    QMutexLocker lock(&g_mutex);
    load();
    if (g_cap <= 0)
        return {};
    const QDateTime now = QDateTime::currentDateTime();
    QDateTime until;
    for (const Window *w : {&g_state.hours, &g_state.week})   // una finestra già azzerata non conta, anche se l'ultimo numero era alto
        if (w->known() && w->used >= g_cap && w->resets.isValid() && w->resets > now && (!until.isValid() || w->resets > until))
            until = w->resets;
    return until;
}

void onChange(std::function<void()> callback)
{
    QMutexLocker lock(&g_mutex);
    g_callback = std::move(callback);
}

void setFile(const QString &path)
{
    QMutexLocker lock(&g_mutex);
    g_file = path;
    g_loaded = false;
    g_state = {};
    g_samples.clear();
    g_rate = {};
    g_hoursFrom = g_weekFrom = {};
    g_seenHours.clear();
    g_seenWeek.clear();
}

}
