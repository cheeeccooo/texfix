#pragma once
#include "core/Install.h"

#include <QElapsedTimer>
#include <QObject>
#include <QProcess>
#include <QQmlEngine>
#include <QTemporaryDir>
#include <QUrl>
#include <QVariantList>

// L'installazione di Texfix su macOS e Linux come la vede la sua finestra (qml/SetupWindow.qml): che cosa c'è già, le scelte,
// l'avanzamento. I file li mette core/Install, i programmi esterni installer/programmi.sh.
class Setup : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(QString version READ version CONSTANT)
    Q_PROPERTY(QString before READ before NOTIFY changed)          // la versione installata, vuota se non c'è
    Q_PROPERTY(QString proposal READ proposal NOTIFY changed)      // «Aggiorna alla versione…», «Ripara…»; vuota se si può solo disinstallare
    Q_PROPERTY(bool hasMenu READ hasMenu CONSTANT)
    Q_PROPERTY(QString folder READ folder NOTIFY changed)
    Q_PROPERTY(bool desktop MEMBER m_desktop NOTIFY changed)
    Q_PROPERTY(bool menu MEMBER m_menu NOTIFY changed)
    Q_PROPERTY(QVariantList programs READ programs NOTIFY changed) // {key, name, present, wanted}
    Q_PROPERTY(bool missing READ missing NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(int percent READ percent NOTIFY progress)
    Q_PROPERTY(QString what READ what NOTIFY progress)
    Q_PROPERTY(QString left READ left NOTIFY progress)
    Q_PROPERTY(QString problem READ problem NOTIFY changed)
    Q_PROPERTY(QStringList failed READ failed NOTIFY changed)      // i programmi che non si sono installati

public:
    explicit Setup(QObject *parent = nullptr);

    // Il canale su cui risponde Texfix aperto (main.cpp): un'istanza sola, e il Setup non lo tocca mentre ci si lavora.
    static QString serverName();
    // Texfix si apre come Setup: glielo si dice, o è l'app «Installa Texfix» del Mac.
    static bool asked(const QStringList &arguments);
    // Senza finestre (CI, script): `--setup --senza-finestre [--cartella D] [--programmi "git tex"] [--disinstalla]`.
    static int runSilently(const QStringList &arguments);

    QString version() const;
    QString before() const { return m_before.folder.isEmpty() ? QString() : m_before.version; }
    QString proposal() const;
    bool hasMenu() const;
    QString folder() const { return m_folder; }
    QVariantList programs() const { return m_programs; }
    bool missing() const;
    bool busy() const { return m_busy; }
    int percent() const { return m_percent; }
    QString what() const { return m_what; }
    QString left() const { return m_left; }
    QString problem() const { return m_problem; }
    QStringList failed() const { return m_failed; }

    Q_INVOKABLE void chooseFolder(const QUrl &url);
    Q_INVOKABLE QString objection() const { return tx::install::objection(m_folder); }
    Q_INVOKABLE bool appOpen() const;
    Q_INVOKABLE void listPrograms();
    Q_INVOKABLE void want(const QString &key, bool wanted);
    Q_INVOKABLE void install();                                    // Texfix, poi i programmi scelti; alla fine `done`
    Q_INVOKABLE void uninstall(bool withData);
    Q_INVOKABLE void openApp();

signals:
    void changed();
    void progress();
    void listed();
    void done();

private:
    void setBusy(bool busy);
    void tell(int percent, const QString &what, const QString &left);
    void runPrograms(const QStringList &arguments, const std::function<void()> &then);
    void onLine(const QString &line);
    void installPrograms();

    tx::install::Record m_before;
    QString m_folder;
    bool m_desktop = true, m_menu = true, m_busy = false;
    QVariantList m_programs;
    int m_percent = 0;
    QString m_what, m_left, m_problem;
    QStringList m_failed;
    QTemporaryDir m_scripts;
    QElapsedTimer m_since;
};
