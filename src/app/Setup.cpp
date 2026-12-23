#include "Setup.h"

#include "core/Tools.h"

#include <QCoreApplication>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QLocalSocket>
#include <QTextStream>
#include <QVersionNumber>
#include <QtConcurrentRun>

#if defined(Q_OS_UNIX)
#include <unistd.h>
#endif

using namespace tx;

Setup::Setup(QObject *parent) : QObject(parent), m_before(install::installed())
{
    m_folder = m_before.folder.isEmpty() ? install::defaultFolder() : m_before.folder;
    m_desktop = m_before.desktop;
    m_menu = m_before.menu;
}

QString Setup::serverName()
{
#if defined(Q_OS_UNIX)
    return QStringLiteral("texfix-nuovo-%1").arg(::getuid());
#else
    return QStringLiteral("texfix-nuovo-%1").arg(qEnvironmentVariable("USERNAME"));
#endif
}

bool Setup::asked(const QStringList &arguments)
{
    if (arguments.contains("--setup"))
        return true;
#ifdef Q_OS_MACOS
    return QFileInfo(install::payload()).fileName().startsWith("Installa");
#else
    return false;
#endif
}

QString Setup::version() const { return QStringLiteral(TEXFIX_VERSION); }

QString Setup::proposal() const
{
    if (QDir(install::payload()) == QDir(m_before.folder))         // aperto da dov'è installato: non ha da dove copiarsi
        return {};
    const int order = QVersionNumber::compare(QVersionNumber::fromString(m_before.version), QVersionNumber::fromString(version()));
    return order == 0  ? QStringLiteral("Ripara: rimette i file di Texfix com'erano")
           : order < 0 ? QStringLiteral("Aggiorna alla versione %1").arg(version())
                       : QStringLiteral("Torna alla versione %1, più vecchia di quella installata").arg(version());
}

bool Setup::hasMenu() const
{
#ifdef Q_OS_MACOS
    return false;                                                  // un'app in Applicazioni è già dove si cercano le app
#else
    return true;
#endif
}

bool Setup::missing() const
{
    return std::any_of(m_programs.begin(), m_programs.end(), [](const QVariant &p) { return !p.toMap().value("present").toBool(); });
}

void Setup::chooseFolder(const QUrl &url)
{
    m_folder = install::folderFor(url.isLocalFile() ? url.toLocalFile() : url.toString());
    emit changed();
}

bool Setup::appOpen() const
{
    QLocalSocket socket;
    socket.connectToServer(serverName());
    return socket.waitForConnected(300);
}

void Setup::setBusy(bool busy)
{
    m_busy = busy;
    emit changed();
}

void Setup::tell(int percent, const QString &what, const QString &left)
{
    m_percent = percent;
    m_what = what;
    m_left = left;
    emit progress();
}

// ---- i programmi esterni ----

void Setup::runPrograms(const QStringList &arguments, const std::function<void()> &then)
{
    const QString script = m_scripts.filePath("programmi.sh");
    if (!QFileInfo::exists(script))
        QFile::copy(":/installer/programmi.sh", script);
    auto *process = new QProcess(this);
    process->setProcessEnvironment(tools::environment());
    process->setProcessChannelMode(QProcess::ForwardedErrorChannel);
    process->setStandardInputFile(QProcess::nullDevice());         // nessuno risponde: chi chiede qualcosa sbaglia invece di aspettare
    const auto read = [this, process] {
        while (process->canReadLine())
            onLine(QString::fromUtf8(process->readLine()).trimmed());
    };
    connect(process, &QProcess::readyReadStandardOutput, this, read);
    const auto end = [=] { read(); process->deleteLater(); then(); };
    connect(process, &QProcess::finished, this, end);
    connect(process, &QProcess::errorOccurred, this, [=](QProcess::ProcessError error) { if (error == QProcess::FailedToStart) end(); });
    process->start(tools::program("bash"), QStringList{script} + arguments);
}

void Setup::onLine(const QString &line)
{
    if (line.startsWith("!!")) {
        m_failed << line.mid(2);
    } else if (line.startsWith("@@")) {
        const QStringList parts = line.mid(2).split('|');
        const QString left = parts.value(2);
        tell(parts.value(0).toInt(), parts.value(1), left.isEmpty() ? QString() : install::inWords(left.toInt()) + " per questo programma");
    } else if (const QStringList parts = line.split('|'); parts.size() == 3 && parts[1].size() == 1) {
        const bool present = parts[1] == "1";
        m_programs << QVariantMap{{"key", parts[0]}, {"name", parts[2]}, {"present", present}, {"wanted", !present}};
    }
}

void Setup::listPrograms()
{
    m_programs.clear();
    setBusy(true);
    runPrograms({"--elenca"}, [this] { setBusy(false); emit listed(); });
}

void Setup::want(const QString &key, bool wanted)
{
    for (QVariant &p : m_programs)
        if (QVariantMap one = p.toMap(); one.value("key").toString() == key) {
            one["wanted"] = wanted;
            p = one;
        }
    emit changed();
}

void Setup::installPrograms()
{
    QStringList keys;
    for (const QVariant &p : std::as_const(m_programs))
        if (const QVariantMap one = p.toMap(); one.value("wanted").toBool())
            keys << one.value("key").toString();
    const auto finish = [this] { setBusy(false); emit done(); };
    if (keys.isEmpty())
        return finish();
    tell(0, "Programmi che Texfix usa", {});
    runPrograms({"--installa", keys.join(' ')}, finish);
}

// ---- Texfix ----

void Setup::install()
{
    m_problem.clear();
    m_failed.clear();
    tell(0, "Copio Texfix", {});
    setBusy(true);
    m_since.start();
    const install::Record record{m_folder, version(), m_desktop, m_menu};
    QtConcurrent::run([this, record, last = -1]() mutable {
        return install::install(install::payload(), record, [this, &last](double part) {
            const int percent = int(100 * part);
            if (percent == last)
                return;
            last = percent;
            const qint64 spent = m_since.elapsed();                // prima di un secondo la stima non dice niente
            const QString left = spent > 1000 && part > 0.05 && part < 1 ? install::inWords(int(spent / 1000.0 * (1 - part) / part)) : QString();
            QMetaObject::invokeMethod(this, [=, this] { tell(percent, "Copio Texfix", left); });
        });
    }).then(this, [this](const QString &error) {
        m_problem = error;
        if (error.isEmpty())
            return installPrograms();
        setBusy(false);
        emit done();
    });
}

void Setup::uninstall(bool withData)
{
    m_problem.clear();
    tell(0, "Tolgo Texfix", {});
    setBusy(true);
    QtConcurrent::run([withData] { return install::uninstall(withData); }).then(this, [this](const QString &error) {
        m_problem = error;
        tell(100, "Tolgo Texfix", {});
        setBusy(false);
        emit done();
    });
}

void Setup::openApp()
{
#ifdef Q_OS_MACOS
    QProcess::startDetached("/usr/bin/open", {m_folder});
#else
    QProcess::startDetached(install::program(m_folder), {}, QDir::homePath());   // non dalla cartella del Setup, che sta per sparire
#endif
}

int Setup::runSilently(const QStringList &arguments)
{
    const auto value = [&](const QString &name) { const qsizetype i = arguments.indexOf(name); return i < 0 ? QString() : arguments.value(i + 1); };
    QTextStream out(stdout);
    Setup setup;
    if (setup.appOpen()) {
        out << "Texfix è aperto: chiudilo e riprova.\n";
        return 1;
    }
    if (const QString folder = value("--cartella"); !folder.isEmpty())
        setup.chooseFolder(QUrl::fromLocalFile(QDir(folder).absolutePath()));
    for (const QString &key : value("--programmi").split(' ', Qt::SkipEmptyParts))
        setup.m_programs << QVariantMap{{"key", key}, {"wanted", true}};
    QEventLoop loop;
    QObject::connect(&setup, &Setup::done, &loop, &QEventLoop::quit, Qt::QueuedConnection);
    if (arguments.contains("--disinstalla"))
        setup.uninstall(false);
    else
        setup.install();
    loop.exec();
    for (const QString &name : setup.failed())
        out << "Non installato: " << name << "\n";
    out << (setup.problem().isEmpty() ? QStringLiteral("Fatto: %1").arg(setup.folder()) : setup.problem()) << "\n";
    return setup.problem().isEmpty() && setup.failed().isEmpty() ? 0 : 1;
}
