#include "core/Install.h"

#include "core/Files.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QSettings>
#include <QStandardPaths>

namespace tx::install {

namespace {

#ifdef Q_OS_MACOS
constexpr bool mac = true;
#else
constexpr bool mac = false;
#endif
const QString desktopName = QStringLiteral("it.checco.texfix.desktop");

QString recordPath() { return files::dataDir() + "/installazione.json"; }
QString desktopIcon()
{
    const QString desktop = QStandardPaths::writableLocation(QStandardPaths::DesktopLocation);
    return desktop + (mac ? QStringLiteral("/Texfix") : "/" + desktopName);
}
QString menuEntry() { return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/applications/" + desktopName; }

// La voce di un menu di Linux. Nei valori di Exec le virgolette e i caratteri speciali vanno protetti.
QString desktopEntry(const QString &folder)
{
    QString exec = program(folder);
    for (const char c : {'\\', '"', '`', '$'})
        exec.replace(QChar(c), QStringLiteral("\\") + c);
    exec.replace('\\', "\\\\").replace('%', "%%");
    exec = '"' + exec + '"';
    return "[Desktop Entry]\nType=Application\nName=Texfix\nComment=Appunti di un corso in LaTeX\nExec=" + exec + " %f\nIcon=" + folder
           + "/share/texfix.png\nTerminal=false\nCategories=Education;Office;\nStartupWMClass=Texfix\nActions=disinstalla;\n\n"
             "[Desktop Action disinstalla]\nName=Disinstalla Texfix\nExec=" + exec + " --setup\n";
}

void removeIcon(const QString &path, const QString &folder)
{
    const QFileInfo info(path);                            // solo la nostra: un file con lo stesso nome non è detto che lo sia
    const bool ours = mac ? info.isSymLink() && info.readSymLink() == folder : info.exists() && files::read(path).contains("Icon=" + folder + "/");
    if (ours)
        QFile::remove(path);
}

void placeIcon(const QString &path, const QString &folder, bool wanted)
{
    if (!wanted)
        return removeIcon(path, folder);
    if (mac) {
        removeIcon(path, folder);
        QFile::link(folder, path);                         // se c'è già altro con quel nome non riesce, e resta com'era
        return;
    }
    QDir().mkpath(QFileInfo(path).absolutePath());
    files::write(path, desktopEntry(folder));
    QFile::setPermissions(path, QFile::permissions(path) | QFile::ExeOwner | QFile::ExeUser);   // senza, il desktop non la apre
}

// Copia un albero con i suoi link (i framework del Mac ne sono pieni) e i permessi. I byte si riscrivono, non si clonano i
// file: così si sa a che punto si è, e gli attributi di ciò che è stato scaricato restano sul Setup.
QString copyTree(const QString &source, const QString &target, const Progress &progress)
{
    QStringList entries;
    qint64 total = 0, done = 0;
    QDirIterator it(source, QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QFileInfo info = it.nextFileInfo();
        entries << info.filePath();
        total += info.isSymLink() || info.isDir() ? 0 : info.size();
    }
    if (!QDir().mkpath(target))
        return QStringLiteral("Non riesco a creare «%1».").arg(target);
    QByteArray buffer(1 << 20, Qt::Uninitialized);
    for (const QString &path : std::as_const(entries)) {
        const QFileInfo info(path);
        const QString to = target + path.mid(source.size());
        QDir().mkpath(QFileInfo(to).absolutePath());
        bool ok = true;
        if (info.isSymLink()) {
            ok = QFile::link(info.readSymLink(), to);
        } else if (info.isDir()) {
            ok = QDir().mkpath(to);
        } else {
            QFile in(path), out(to);
            ok = in.open(QIODevice::ReadOnly) && out.open(QIODevice::WriteOnly);
            while (ok && !in.atEnd()) {
                const qint64 n = in.read(buffer.data(), buffer.size());
                ok = n >= 0 && out.write(buffer.constData(), n) == n;
                done += n;
                if (ok && progress && total > 0)
                    progress(double(done) / total);
            }
            ok = ok && out.flush();
            out.close();
            ok = ok && out.setPermissions(info.permissions() | QFile::WriteOwner);
        }
        if (!ok)
            return QStringLiteral("Non riesco a copiare «%1»: forse il disco è pieno.").arg(info.fileName());
    }
    return {};
}

}

QString payload()
{
    QDir dir(QCoreApplication::applicationDirPath());
#if defined(Q_OS_MACOS)
    dir.cd("../..");                                       // Texfix.app/Contents/MacOS
#elif !defined(Q_OS_WIN)
    dir.cdUp();                                            // bin
#endif
    return dir.absolutePath();
}

QString program(const QString &folder)
{
#if defined(Q_OS_MACOS)
    return folder + "/Contents/MacOS/Texfix";
#elif defined(Q_OS_WIN)
    return folder + "/Texfix.exe";
#else
    return folder + "/bin/Texfix";
#endif
}

bool isTexfix(const QString &folder)
{
    if (folder.isEmpty())                                  // non si guarda il programma: se manca, è da riparare
        return false;
    if (mac)                                               // la vecchia Texfix si chiama anche lei Texfix.app
        return files::read(folder + "/Contents/Info.plist").contains("it.checco.texfix.nuovo");
    return QFileInfo(QFileInfo(program(folder)).absolutePath() + "/microtex").isDir();
}

Record installed()
{
    const QJsonObject o = files::readObject(recordPath());
    Record r{o.value("cartella").toString(), o.value("versione").toString(), o.value("scrivania").toBool(true), o.value("menu").toBool(true)};
    return isTexfix(r.folder) ? r : Record{};
}

QString defaultFolder()
{
    if (!mac)
        return QDir::homePath() + "/.local/opt/Texfix";
    return QFileInfo("/Applications").isWritable() ? QStringLiteral("/Applications/Texfix.app") : QDir::homePath() + "/Applications/Texfix.app";
}

QString folderFor(const QString &chosen)
{
    const QString name = mac ? QStringLiteral("Texfix.app") : QStringLiteral("Texfix");
    const QString clean = QDir::cleanPath(chosen);
    return QFileInfo(clean).fileName() == name ? clean : QDir::cleanPath(clean + "/" + name);
}

QString objection(const QString &folder)
{
    if (!QDir::isAbsolutePath(folder))
        return QStringLiteral("Scegli una cartella.");
    const QFileInfo info(folder);
    if (info.exists() && !isTexfix(folder) && !(info.isDir() && QDir(folder).isEmpty(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot)))
        return QStringLiteral("Lì c'è già un altro «%1», che non è questo Texfix: scegli un'altra cartella.").arg(info.fileName());
    QString parent = info.absolutePath();
    while (!QFileInfo::exists(parent) && QFileInfo(parent).absolutePath() != parent)
        parent = QFileInfo(parent).absolutePath();
    if (!QFileInfo(parent).isDir() || !QFileInfo(parent).isWritable())
        return QStringLiteral("In questa cartella non posso scrivere: scegline un'altra.");
    return {};
}

QString install(const QString &source, const Record &record, const Progress &progress)
{
    if (const QString no = objection(record.folder); !no.isEmpty())
        return no;
    if (QDir(source) == QDir(record.folder))
        return QStringLiteral("Questo è il Texfix già installato: per ripararlo o aggiornarlo apri il Setup scaricato.");
    const Record before = installed();
    const QString fresh = record.folder + ".nuovo", old = record.folder + ".vecchio";
    QDir(fresh).removeRecursively();
    if (const QString error = copyTree(source, fresh, progress); !error.isEmpty()) {
        QDir(fresh).removeRecursively();
        return error;
    }
    QDir(old).removeRecursively();
    const bool replacing = QFileInfo::exists(record.folder);
    if ((replacing && !QDir().rename(record.folder, old)) || !QDir().rename(fresh, record.folder)) {
        if (replacing && !QFileInfo::exists(record.folder))
            QDir().rename(old, record.folder);
        QDir(fresh).removeRecursively();
        return QStringLiteral("Non riesco a mettere Texfix in «%1».").arg(record.folder);
    }
    QDir(old).removeRecursively();

    if (!before.folder.isEmpty() && QDir(before.folder) != QDir(record.folder)) {
        removeIcon(desktopIcon(), before.folder);
        QDir(before.folder).removeRecursively();
    }
    placeIcon(desktopIcon(), record.folder, record.desktop);
    if (!mac)                                              // sul Mac un'app in Applicazioni è già dove si cercano le app
        placeIcon(menuEntry(), record.folder, record.menu);
    QDir().mkpath(files::dataDir());
    files::writeObject(recordPath(), {{"cartella", record.folder}, {"versione", record.version}, {"scrivania", record.desktop}, {"menu", record.menu}});
    return {};
}

QString uninstall(bool withData)
{
    const Record r = installed();
    if (r.folder.isEmpty())
        return QStringLiteral("Texfix non è installato.");
    if (!QDir(r.folder).removeRecursively())
        return QStringLiteral("Non riesco a togliere «%1».").arg(r.folder);
    removeIcon(desktopIcon(), r.folder);
    if (!mac)
        removeIcon(menuEntry(), r.folder);
    QFile::remove(recordPath());
    if (withData) {
        QDir(files::dataDir()).removeRecursively();
        if (!qEnvironmentVariableIsSet("TEXFIX_DATI")) {   // anche le preferenze di quando stavano altrove
            QSettings native;
            native.setFallbacksEnabled(false);
            native.clear();
        }
    }
    return {};
}

QString inWords(int seconds)
{
    if (seconds < 5)
        return QStringLiteral("mancano pochi secondi");
    if (seconds < 60)
        return QStringLiteral("mancano circa %1 secondi").arg((seconds + 4) / 5 * 5);
    if (seconds < 90)
        return QStringLiteral("manca circa 1 minuto");
    return QStringLiteral("mancano circa %1 minuti").arg((seconds + 30) / 60);
}

}
