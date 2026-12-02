#include "core/Job.h"
#include <vector>
#include <QMutex>
#include <QThread>
#include <atomic>
#include <thread>
#include "core/Words.h"
#include "core/Model.h"
#include "core/Tools.h"
#include "core/Usage.h"

#include <QDateTime>
#include <QJsonObject>

// JobControl, Site e Step: il controllo di un lavoro che gira in un thread suo, il cantiere del thread, i passi senza modello.
namespace tx {

void rethrowStops()
{
    try {
        throw;
    } catch (const Stopped &) {
        throw;
    } catch (const LimitReached &) {
        throw;
    } catch (...) {
    }
}

void JobControl::stop()
{
    m_stopped.store(true);
    QMutexLocker lock(&m_mutex);
    for (const qint64 pid : std::as_const(m_pids))
        tools::stopGroup(pid);
}

void JobControl::track(qint64 pid)
{
    QMutexLocker lock(&m_mutex);
    m_pids << pid;
    if (m_stopped.load())
        tools::stopGroup(pid);
}

void JobControl::untrack(qint64 pid)
{
    QMutexLocker lock(&m_mutex);
    m_pids.removeAll(pid);
}

void JobControl::pause(const QDateTime &until, const QString &message, bool connection)
{
    const qint64 at = until.isValid() ? until.toMSecsSinceEpoch() : QDateTime::currentMSecsSinceEpoch() + 30 * 60 * 1000;
    qint64 before = m_pausedUntil.load();
    while (at > before && !m_pausedUntil.compare_exchange_weak(before, at)) {
    }
    if (at <= before)
        return;                                        // un'altra chiamata l'ha già detto
    m_pauseConnection.store(connection);
    if (connection)
        log(QStringLiteral("Manca la connessione da più di %1 minuti: finisco ciò che è in corso e mi fermo; si riprende quando torna (%2)")
                .arg(Model::OFFLINE_WAIT / 60000).arg(message.simplified()));
    else if (m_pauseCap.load())
        log(QStringLiteral("L'utilizzo di Claude è arrivato al tetto dei lavori: finisco ciò che è in corso e mi fermo; riprendo %1 (%2)")
                .arg(words::when(QDateTime::fromMSecsSinceEpoch(at)), message.simplified()));
    else
        log(QStringLiteral("Limite di utilizzo raggiunto: finisco ciò che è in corso e mi fermo; si può riprendere %1 (%2)")
                .arg(words::when(QDateTime::fromMSecsSinceEpoch(at)), message.simplified()));
    if (onPause)
        onPause(QDateTime::fromMSecsSinceEpoch(at), connection);
}

void JobControl::waitingOnline(bool on)
{
    const int now = on ? ++m_waitingOnline : --m_waitingOnline;
    if (on && now == 1)
        log(QStringLiteral("Manca la connessione: aspetto che torni, poi rifaccio le chiamate"));
    if (!on && now == 0 && !m_pausedUntil.load())
        log(QStringLiteral("La connessione è tornata"));
    if (onOffline && ((on && now == 1) || (!on && now == 0)))
        onOffline(on);
}

void JobControl::checkLimit()
{
    if (m_pausedUntil.load() == 0)
        if (const QDateTime capped = usage::cappedUntil(); capped.isValid()) {
            m_pauseCap.store(true);                    // prima della pausa: chi la sente sa già perché
            pause(capped, QStringLiteral("tetto dei lavori al %1%").arg(qRound(usage::cap() * 100)));
        }
    if (m_pausedUntil.load() > 0)
        throw LimitPause();
}

QDateTime JobControl::pausedUntil() const
{
    const qint64 at = m_pausedUntil.load();
    return at > 0 ? QDateTime::fromMSecsSinceEpoch(at) : QDateTime();
}

namespace {
thread_local QString t_site;
}

Site::Site(const QString &key) : m_previous(t_site) { t_site = key; }
Site::~Site() { t_site = m_previous; }
QString Site::current() { return t_site; }

namespace {
thread_local bool t_covered = false;
}

Step::Step(JobControl *control, const QString &text, bool covers) : m_control(control), m_text(text), m_covers(covers)
{
    if (!m_control)
        return;
    m_id = m_control->nextCall();
    m_site = Site::current();
    m_start = QDateTime::currentMSecsSinceEpoch();
    m_open = true;
    if (m_covers) {
        m_previous = t_covered;
        t_covered = true;
    }
    send(QStringLiteral("in_corso"), {});
}

Step::~Step()
{
    if (m_open)
        send(QStringLiteral("fermato"), {});
    if (m_control && m_covers)
        t_covered = m_previous;
}

void Step::done(const QString &outcome, bool ok)
{
    if (!m_open)
        return;
    m_open = false;
    send(ok ? QStringLiteral("fatto") : QStringLiteral("fallito"), outcome);
}

bool Step::covered() { return t_covered; }

void Step::send(const QString &state, const QString &outcome) const
{
    QJsonObject e{{"tipo", "passo"}, {"id", m_id}, {"cantiere", m_site}, {"testo", m_text}, {"stato", state}, {"inizio", double(m_start)},
                  {"secondi", (QDateTime::currentMSecsSinceEpoch() - m_start) / 1000.0}};
    if (!outcome.isEmpty())
        e["esito"] = outcome;
    m_control->event(e);
}


void parallelFor(int count, const std::function<void(int)> &each)
{
    const int workers = qBound(1, QThread::idealThreadCount() - 1, count);
    std::atomic<int> next{0};
    std::atomic<bool> broken{false};
    std::exception_ptr failure;
    QMutex failureLock;
    auto work = [&] {
        while (!broken) {
            const int i = next++;
            if (i >= count)
                return;
            try {
                each(i);
            } catch (...) {
                broken = true;
                const QMutexLocker locked(&failureLock);
                if (!failure)
                    failure = std::current_exception();
                return;
            }
        }
    };
    std::vector<std::thread> threads;
    for (int t = 1; t < workers; ++t)
        threads.emplace_back(work);
    work();
    for (std::thread &t : threads)
        t.join();
    if (failure)
        std::rethrow_exception(failure);
}
}
