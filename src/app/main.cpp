// Texfix: una finestra sola in Qt Quick sul motore (src/core), chiamato direttamente.
//   Texfix [cartella]                                apre il progetto (senza: la pagina di benvenuto)
//   Texfix --strumenti-progetto <cartella>          gli strumenti dell'agente di un lavoro (li lancia il CLI `claude`)
//   Texfix --setup                                  l'installazione, su macOS e Linux (Setup::runSilently: senza finestre)
//   Texfix [cartella] --foto f.png [--gesti "…"] [--dimensione LxA]
//                                                    prova senza mani: esegue i gesti, fotografa la finestra ed esce
#include "Chat.h"
#include "PdfBackend.h"
#include "Setup.h"
#include "Theme.h"
#include "Workspace.h"
#include "core/AgentTools.h"
#include "core/Tools.h"

#include <QCommandLineParser>
#include <QDir>
#include <QGuiApplication>
#include <QIcon>
#include <QLocalServer>
#include <QLocalSocket>
#include <QMouseEvent>
#include <QWheelEvent>
#include <QQmlApplicationEngine>
#include <QQmlEngineExtensionPlugin>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTimer>
#include <QTest>
#ifdef Q_OS_WIN
#include <windows.h>
#endif

Q_IMPORT_QML_PLUGIN(TexfixStylePlugin)    // lo stile dei controlli (qml/style)

#ifdef Q_OS_UNIX
#include <QSocketNotifier>
#include <csignal>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace {

// Il trackpad (Mac): in un gesto la lista somma lo spostamento dall'inizio, anche quello oltre il bordo, dove resta ferma;
// e un gesto nuovo cominciato mentre lo slancio di prima non è finito arriva come il suo seguito. Arrivati in cima o in
// fondo e tornati indietro, la lista non si muoveva finché la somma non rientrava. Quando la direzione si inverte il gesto
// riparte da dove è la lista (ScrollBegin), per tutte le liste.
class TrackpadReversal : public QObject
{
public:
    using QObject::QObject;

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (event->type() != QEvent::Wheel || !qobject_cast<QQuickWindow *>(watched))
            return false;
        const auto *wheel = static_cast<QWheelEvent *>(event);
        const QPoint delta = wheel->pixelDelta();
        const bool going = wheel->phase() == Qt::ScrollUpdate || wheel->phase() == Qt::ScrollMomentum;
        const bool reversed = going && (qint64(delta.y()) * m_last.y() < 0 || qint64(delta.x()) * m_last.x() < 0);
        if (delta.x() != 0)
            m_last.setX(delta.x());
        if (delta.y() != 0)
            m_last.setY(delta.y());
        if (!reversed)
            return false;
        QWheelEvent begin(wheel->position(), wheel->globalPosition(), delta, wheel->angleDelta(), wheel->buttons(), wheel->modifiers(),
                          Qt::ScrollBegin, wheel->inverted(), wheel->source(), wheel->pointingDevice());
        begin.setTimestamp(wheel->timestamp());
        QCoreApplication::sendEvent(watched, &begin);
        return true;
    }

private:
    QPoint m_last;                                     // l'ultimo spostamento non nullo, per asse
};

// Un'istanza sola: se Texfix è già aperto gli passa la cartella e torna true.
bool handedToRunningApp(const QString &folder)
{
    QLocalSocket socket;
    socket.connectToServer(Setup::serverName());
    if (!socket.waitForConnected(300))
        return false;
    socket.write(folder.toUtf8());
    socket.waitForBytesWritten(1000);
    socket.disconnectFromServer();
    return true;
}

void listenForRequests(QQuickWindow *window)
{
    QLocalServer::removeServer(Setup::serverName());           // quello rimasto da una chiusura sbagliata
    auto *server = new QLocalServer(window);
    QObject::connect(server, &QLocalServer::newConnection, window, [server, window] {
        QLocalSocket *socket = server->nextPendingConnection();
        QObject::connect(socket, &QLocalSocket::disconnected, window, [socket, window] {
            const QString folder = QString::fromUtf8(socket->readAll());
            socket->deleteLater();
            const QString answer = folder.isEmpty() ? QString() : Workspace::instance()->openFolder(folder);
            if (answer == "prepara")
                emit Workspace::instance()->prepareAsked(folder);   // non è un progetto: il foglio dell'inizio
            else if (!answer.isEmpty())
                emit Workspace::instance()->noticeAsked(answer);
            window->raise();
            window->requestActivate();
        });
    });
    server->listen(Setup::serverName());
}

// La prova senza mani: un gesto alla volta, ognuno quando il programma è fermo; poi la foto.
void runHandsFree(QQuickWindow *window, QStringList gestures, const QString &photo)
{
    auto *timer = new QTimer(window);
    timer->setInterval(350);
    qint64 waitUntil = 0;
    QObject::connect(timer, &QTimer::timeout, window, [=]() mutable {
        // «aspetta N», «foto-ora FILE» e «ferma» non aspettano che il programma sia fermo: per vedere (e mettere in pausa)
        // un lavoro mentre gira
        if (QDateTime::currentMSecsSinceEpoch() < waitUntil)
            return;
        const QString next = gestures.isEmpty() ? QString() : gestures.first().trimmed();
        if (next == "ferma") {
            gestures.takeFirst();
            Workspace::instance()->stop();
            return;
        }
        if (next.startsWith("aspetta ")) {
            gestures.takeFirst();
            waitUntil = QDateTime::currentMSecsSinceEpoch() + qint64(next.section(' ', 1, 1).toDouble() * 1000);
            return;
        }
        if (next.startsWith("foto-ora ")) {
            gestures.takeFirst();
            window->grabWindow().save(next.section(' ', 1));
            return;
        }
        if ((Workspace::instance()->busy() && !Chat::instance()->waiting()) || Workspace::instance()->readingTree())
            return;
        if (!gestures.isEmpty()) {
            const QString gesture = gestures.takeFirst().trimmed();
            if (gesture.startsWith("clic ") || gesture.startsWith("doppio ")) {   // un clic vero del mouse (o due di fila) in X Y, in punti
                const QPointF at(gesture.section(' ', 1, 1).toDouble(), gesture.section(' ', 2, 2).toDouble());
                for (int n = gesture.startsWith("doppio ") ? 2 : 1; n > 0; --n) {
                    QMouseEvent press(QEvent::MouseButtonPress, at, window->mapToGlobal(at), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
                    QCoreApplication::sendEvent(window, &press);
                    QMouseEvent release(QEvent::MouseButtonRelease, at, window->mapToGlobal(at), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
                    QCoreApplication::sendEvent(window, &release);
                }
                return;
            }
            if (gesture.startsWith("passa ") || gesture.startsWith("destro ")) {   // il puntatore fermo su X Y; «destro»: un clic col tasto destro
                const QPointF at(gesture.section(' ', 1, 1).toDouble(), gesture.section(' ', 2, 2).toDouble());
                QMouseEvent move(QEvent::MouseMove, at, window->mapToGlobal(at), Qt::NoButton, Qt::NoButton, Qt::NoModifier);
                QCoreApplication::sendEvent(window, &move);
                if (gesture.startsWith("destro ")) {
                    QMouseEvent press(QEvent::MouseButtonPress, at, window->mapToGlobal(at), Qt::RightButton, Qt::RightButton, Qt::NoModifier);
                    QCoreApplication::sendEvent(window, &press);
                    QMouseEvent release(QEvent::MouseButtonRelease, at, window->mapToGlobal(at), Qt::RightButton, Qt::NoButton, Qt::NoModifier);
                    QCoreApplication::sendEvent(window, &release);
                }
                return;
            }
            if (gesture.startsWith("tasto ")) {        // un tasto vero, come dalla tastiera (passa dalle scorciatoie): «tasto Down»
                const QKeySequence key = QKeySequence::fromString(gesture.section(' ', 1));
                if (!key.isEmpty())
                    QTest::keyClick(window, key[0].key(), key[0].keyboardModifiers());
                return;
            }
            if (gesture.startsWith("rotella ")) {      // la rotella del mouse nel punto X Y: PASSI in giù (negativi: in su)
                const QPointF at(gesture.section(' ', 1, 1).toDouble(), gesture.section(' ', 2, 2).toDouble());
                const int steps = gesture.section(' ', 3, 3).toInt();
                QWheelEvent wheel(at, window->mapToGlobal(at), QPoint(0, -steps * 40), QPoint(0, -steps * 120), Qt::NoButton, Qt::NoModifier,
                                  Qt::NoScrollPhase, false);
                QCoreApplication::sendEvent(window, &wheel);
                return;
            }
            if (gesture.startsWith("trackpad ")) {     // un gesto del trackpad nel punto X Y: gli spostamenti in punti, separati da
                // virgole (negativi: in giù), uno per evento, tutti nello stesso gesto come quando lo slancio non è finito
                const QPointF at(gesture.section(' ', 1, 1).toDouble(), gesture.section(' ', 2, 2).toDouble());
                const QStringList deltas = gesture.section(' ', 3, 3).split(',');
                ulong time = 1000;
                for (qsizetype i = 0; i < deltas.size(); ++i) {
                    const int d = deltas[i].toInt();
                    QWheelEvent wheel(at, window->mapToGlobal(at), QPoint(0, d), QPoint(0, d * 3), Qt::NoButton, Qt::NoModifier,
                                      i == 0 ? Qt::ScrollBegin : Qt::ScrollUpdate, false, Qt::MouseEventSynthesizedBySystem);
                    wheel.setTimestamp(time += 16);
                    QCoreApplication::sendEvent(window, &wheel);
                }
                QWheelEvent end(at, window->mapToGlobal(at), QPoint(), QPoint(), Qt::NoButton, Qt::NoModifier, Qt::ScrollEnd, false, Qt::MouseEventSynthesizedBySystem);
                end.setTimestamp(time += 16);
                QCoreApplication::sendEvent(window, &end);
                return;
            }
            emit Workspace::instance()->gesture(gesture.section(' ', 0, 0), gesture.section(' ', 1));
            return;
        }
        timer->stop();
        QTimer::singleShot(900, window, [=] {           // il tempo di disegnare le pagine del PDF
            const bool saved = window->grabWindow().save(photo);
            QCoreApplication::exit(saved ? 0 : 1);
        });
    });
    timer->start();
}

}

#ifdef Q_OS_UNIX
// Chiuso da fuori (il terminale, il sistema che si spegne, kill): come chiudere la finestra. Così un lavoro si ferma e
// i suoi processi (latexmk, gli agenti) non restano a lavorare sul progetto senza il programma. Il gestore scrive solo
// un byte su una coppia di socket; il resto lo fa il ciclo degli eventi.
int quitPipe[2] = {-1, -1};
void onQuitSignal(int)
{
    const char byte = 1;
    [[maybe_unused]] const auto written = ::write(quitPipe[1], &byte, 1);
}
void quitOnSignals(QCoreApplication &app)
{
    if (::socketpair(AF_UNIX, SOCK_STREAM, 0, quitPipe) != 0)
        return;
    auto *notifier = new QSocketNotifier(quitPipe[0], QSocketNotifier::Read, &app);
    QObject::connect(notifier, &QSocketNotifier::activated, &app, [notifier] {
        notifier->setEnabled(false);
        char byte;
        [[maybe_unused]] const auto read = ::read(quitPipe[0], &byte, 1);
        QCoreApplication::quit();
    });
    struct sigaction action = {};
    action.sa_handler = onQuitSignal;
    sigemptyset(&action.sa_mask);
    action.sa_flags = SA_RESTART;
    for (int signal : {SIGTERM, SIGINT, SIGHUP})
        sigaction(signal, &action, nullptr);
}
#endif

int main(int argc, char *argv[])
{
    // il passacarte degli strumenti dell'agente: senza finestra
    for (int i = 1; i + 1 < argc; ++i) {
        if (QByteArray(argv[i]) == "--strumenti") {
            QCoreApplication relay(argc, argv);
            return Chat::relay(QString::fromUtf8(argv[i + 1]));
        }
        if (QByteArray(argv[i]) == "--strumenti-progetto") {    // gli strumenti dell'agente di un lavoro, sul progetto su disco
            QCoreApplication tools(argc, argv);
            return tx::agent::serve(QString::fromUtf8(argv[i + 1]));
        }
    }
    const auto identify = [] {
        QCoreApplication::setOrganizationName("Texfix");
        QCoreApplication::setOrganizationDomain("texfix.checco.it");
        QCoreApplication::setApplicationName("Texfix (nuovo)");
        tx::tools::adoptPath();
    };
    for (int i = 1; i < argc; ++i)
        if (QByteArray(argv[i]) == "--senza-finestre") {
            QCoreApplication setup(argc, argv);
            identify();
            return Setup::runSilently(setup.arguments());
        }
    QGuiApplication app(argc, argv);
#ifndef Q_OS_MACOS
    app.setWindowIcon(QIcon(":/icone/texfix.png"));        // sul Mac l'icona è quella del pacchetto
    QGuiApplication::setDesktopFileName("it.checco.texfix");   // Linux: la voce del menu che ha l'icona (core/Install)
#endif
    app.installEventFilter(new TrackpadReversal(&app));
    identify();
#ifdef Q_OS_UNIX
    quitOnSignals(app);
#endif

    QCommandLineParser parser;
    parser.addPositionalArgument("cartella", "Il progetto da aprire.");
    parser.addOptions({{"setup", "Installa, aggiorna o disinstalla Texfix (macOS e Linux)."},
                       {"foto", "Fotografa la finestra ed esce.", "file"},
                       {"gesti", "Gesti da eseguire prima della foto, separati da «;».", "gesti"},
                       {"dimensione", "La misura della finestra, LxA.", "LxA"}});
    parser.addHelpOption();
    parser.process(app);
    const QString folder = parser.positionalArguments().isEmpty() ? QString() : QDir(parser.positionalArguments().first()).absolutePath();
    const QString photo = parser.value("foto");
    const bool setup = Setup::asked(app.arguments());
    if (!setup && photo.isEmpty() && handedToRunningApp(folder))
        return 0;
#ifdef Q_OS_WIN
    CreateMutexW(nullptr, FALSE, L"Texfix-aperto");   // il Setup (installer/Texfix.iss) sa così che Texfix è aperto; si chiude con lui
#endif

    QQuickStyle::setStyle("TexfixStyle");          // menu e suggerimenti di Texfix; il resto è Basic
    QQmlApplicationEngine engine;
    engine.addImageProvider("pdf", new PdfPages);
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app, [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.loadFromModule("Texfix", setup ? "SetupWindow" : "Main");
    auto *window = engine.rootObjects().isEmpty() ? nullptr : qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    if (!window)
        return 1;
    if (const QStringList size = parser.value("dimensione").split('x'); size.size() == 2)
        window->resize(size[0].toInt(), size[1].toInt());

    if (!folder.isEmpty()) {
        const QString answer = Workspace::instance()->openFolder(folder);
        if (answer == "prepara")
            emit Workspace::instance()->prepareAsked(folder);
        else if (!answer.isEmpty())
            emit Workspace::instance()->noticeAsked(answer);
    }
    if (photo.isEmpty() && !setup)
        listenForRequests(window);
    else if (!photo.isEmpty())
        runHandsFree(window, parser.value("gesti").split(';', Qt::SkipEmptyParts), photo);
    return app.exec();
}
