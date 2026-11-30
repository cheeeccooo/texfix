#include "core/History.h"
#include "core/Files.h"
#include "core/Plans.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>

namespace tx {

namespace {
const qint64 MAX_FILE = 200LL * 1024 * 1024;
const char *const HOME = "build/cronologia";
const char *const FIRST = "Com'era all'apertura";
const char *const BY_HAND = "Modifiche a mano";

QString hashFile(const QString &path) { return files::sha1File(path); }

// Un contenuto nel deposito degli oggetti, se non c'è già (copiato a parte e poi rinominato: mai a metà).
bool keep(const QString &file, const QString &object)
{
    if (QFileInfo::exists(object))
        return true;
    QDir().mkpath(QFileInfo(object).absolutePath());
    return QFile::copy(file, object + ".tmp") && QFile::rename(object + ".tmp", object);
}
// Un file rimesso com'era nel deposito (scritto a parte e poi al posto suo). Vero se l'ha rimesso.
bool putBack(const QString &object, const QString &file)
{
    if (!QFileInfo::exists(object))
        return false;                                  // un contenuto perso: il file resta com'è
    QDir().mkpath(QFileInfo(file).absolutePath());
    const QString temp = file + ".texfix-tmp";
    QFile::remove(temp);
    if (!QFile::copy(object, temp))
        return false;
    QFile::remove(file);
    return QFile::rename(temp, file);
}

// I file seguiti, relativi alla radice; con `infos` anche ciò che la lettura della cartella sa già di loro (data e
// dimensione: la cronologia non chiede di nuovo al disco)
QStringList trackedFiles(const QString &root, QList<QFileInfo> *infos = nullptr)
{
    QStringList out;
    const QDir dir(root);
    for (const QFileInfo &info : dir.entryInfoList({"main.tex", ".latexmkrc", "*.sty", "*.stile.json"}, QDir::Files | QDir::Hidden)) {
        out << info.fileName();
        if (infos)
            *infos << info;
    }
    for (const char *sub : {"src", "imgs", "fonti", "salvataggi"}) {
        for (QDirIterator it(root + '/' + sub, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories); it.hasNext();) {
            const QString file = dir.relativeFilePath(it.next());
            if (it.fileName().startsWith('.') || it.fileInfo().size() > MAX_FILE)
                continue;
            if (file.startsWith("salvataggi/chat/") || plans::isIn(file, plans::FOLDER) || plans::isOutcome(file))
                continue;
            out << file;
            if (infos)
                *infos << it.fileInfo();
        }
    }
    return out;
}

QString nowText() { return QDateTime::currentDateTime().toString("dd/MM HH:mm"); }
}

History::History(const QString &root) : m_root(root)
{
    QDir(m_root + '/' + HOME).removeRecursively();     // quella rimasta da una chiusura sbagliata
    append(scan(), QString::fromUtf8(FIRST));
}

History::~History() { QDir(m_root + '/' + HOME).removeRecursively(); }

QString History::objectPath(const QString &hash) const
{
    return QStringLiteral("%1/%2/%3/%4").arg(m_root, QString::fromUtf8(HOME), hash.left(2), hash);
}

History::State History::scan()
{
    State state;
    QHash<QString, Seen> seen;
    QList<QFileInfo> infos;
    const QStringList tracked = trackedFiles(m_root, &infos);
    for (qsizetype i = 0; i < tracked.size(); ++i) {
        const QString &file = tracked[i];
        const QFileInfo &info = infos[i];
        Seen entry = m_seen.value(file);
        const qint64 size = info.size(), modified = info.lastModified().toMSecsSinceEpoch();
        if (entry.hash.isEmpty() || entry.size != size || entry.modified != modified)
            entry = {size, modified, hashFile(info.filePath())};
        if (entry.hash.isEmpty())
            continue;
        state.insert(file, entry.hash);
        seen.insert(file, entry);
    }
    m_seen = seen;
    return state;
}

void History::store(const State &state) const
{
    for (auto it = state.begin(); it != state.end(); ++it)
        keep(m_root + '/' + it.key(), objectPath(it.value()));
}

// I file come nel passo: si scrive solo ciò che è diverso, si tolgono i file seguiti che lì non c'erano.
QStringList History::restore(const State &target, const State &now) const
{
    QStringList changed;
    for (auto it = now.begin(); it != now.end(); ++it) {
        if (!target.contains(it.key())) {
            QFile::remove(m_root + '/' + it.key());
            changed << it.key();
        }
    }
    for (auto it = target.begin(); it != target.end(); ++it) {
        if (now.value(it.key()) == it.value())
            continue;
        if (putBack(objectPath(it.value()), m_root + '/' + it.key()))
            changed << it.key();
    }
    changed.sort();
    return changed;
}

bool History::append(const State &now, const QString &title)
{
    if (m_cursor >= 0 && m_steps[m_cursor].files == now)
        return false;
    store(now);
    m_steps.erase(m_steps.begin() + m_cursor + 1, m_steps.end());   // ciò che era «avanti» non c'è più
    m_steps << Entry{title, nowText(), now};
    m_cursor = int(m_steps.size()) - 1;
    forget();
    return true;
}

void History::forget()
{
    if (m_steps.size() <= KEEP)
        return;
    const int drop = int(m_steps.size()) - KEEP;
    m_steps.erase(m_steps.begin(), m_steps.begin() + drop);
    m_cursor = qMax(0, m_cursor - drop);
    QSet<QString> used;
    for (const Entry &step : std::as_const(m_steps))
        for (const QString &hash : step.files)
            used.insert(hash);
    for (QDirIterator it(m_root + '/' + HOME, QDir::Files, QDirIterator::Subdirectories); it.hasNext();) {
        it.next();
        if (!used.contains(it.fileName()))
            QFile::remove(it.filePath());
    }
}

History::Outcome History::jump(const State &now, int target, const QString &what, bool back)
{
    Outcome outcome;
    outcome.changed = restore(m_steps[target].files, now);
    m_cursor = target;
    outcome.ok = true;
    outcome.message = QStringLiteral("%1: %2.").arg(back ? "Annullato" : "Ripetuto", what);
    return outcome;
}

bool History::record(const QString &title) { return append(scan(), title); }

History::Outcome History::undo()
{
    const State now = scan();
    append(now, QString::fromUtf8(BY_HAND));           // se ci sono modifiche a mano, si annullano quelle
    if (m_cursor <= 0)
        return {false, QStringLiteral("Niente da annullare."), {}};
    return jump(now, m_cursor - 1, m_steps[m_cursor].title, true);
}

History::Outcome History::redo()
{
    const State now = scan();
    if (append(now, QString::fromUtf8(BY_HAND)))
        return {false, QStringLiteral("Hai cambiato dei file dopo l'annullamento: non c'è più niente da ripetere."), {}};
    if (m_cursor + 1 >= m_steps.size())
        return {false, QStringLiteral("Niente da ripetere."), {}};
    return jump(now, m_cursor + 1, m_steps[m_cursor + 1].title, false);
}

History::Outcome History::goTo(int index)
{
    if (index < 0 || index >= m_steps.size())
        return {false, QStringLiteral("Quel passo non c'è più."), {}};
    const State now = scan();
    const bool byHand = append(now, QString::fromUtf8(BY_HAND));
    if (byHand && index >= m_cursor)                   // i passi avanti sono appena spariti
        return {false, QStringLiteral("Hai cambiato dei file dopo l'annullamento: non c'è più niente da ripetere."), {}};
    if (index == m_cursor)
        return {false, QStringLiteral("Sei già lì."), {}};
    const bool back = index < m_cursor;
    const QString what = back && m_cursor - index > 1 ? QStringLiteral("torno a «%1»").arg(m_steps[index].title)
                                                      : m_steps[back ? m_cursor : index].title;
    return jump(now, index, what, back);
}

QList<History::Step> History::steps() const
{
    QList<Step> out;
    for (const Entry &step : m_steps)
        out << Step{step.title, step.when};
    return out;
}

QString History::undoTitle()
{
    if (m_steps[m_cursor].files != scan())
        return QString::fromUtf8(BY_HAND);
    return m_cursor > 0 ? m_steps[m_cursor].title : QString();
}

QString History::redoTitle()
{
    if (m_cursor + 1 >= m_steps.size() || m_steps[m_cursor].files != scan())
        return {};
    return m_steps[m_cursor + 1].title;
}

}

namespace tx {

QString History::digest()
{
    const State state = scan();
    QStringList keys = state.keys();
    keys.sort();
    QCryptographicHash hash(QCryptographicHash::Sha1);
    for (const QString &key : std::as_const(keys))
        hash.addData((key + '=' + state.value(key) + '\n').toUtf8());
    return QString::fromLatin1(hash.result().toHex());
}

void History::renameFirst(const QString &title)
{
    if (!m_steps.isEmpty())
        m_steps.first().title = title;
}

}

namespace tx {

bool History::saveCopy(const QString &root, const QString &dir)
{
    QJsonObject files;
    for (const QString &file : trackedFiles(root)) {
        const QString hash = hashFile(root + '/' + file);
        if (hash.isEmpty())
            continue;
        if (!keep(root + '/' + file, QStringLiteral("%1/oggetti/%2/%3").arg(dir, hash.left(2), hash)))
            return false;
        files.insert(file, hash);
    }
    QFile out(dir + "/stato.json");
    return out.open(QIODevice::WriteOnly | QIODevice::Truncate) && out.write(QJsonDocument(files).toJson()) > 0;
}

QStringList History::changedSince(const QString &root, const QString &dir)
{
    const QJsonObject saved = files::readObject(dir + "/stato.json");
    QStringList out;
    for (const QString &file : trackedFiles(root))
        if (saved.value(file).toString() != hashFile(root + '/' + file))
            out << file;
    return out;
}

QStringList History::restoreCopy(const QString &root, const QString &dir, const QStringList &only)
{
    QFile in(dir + "/stato.json");
    if (!in.open(QIODevice::ReadOnly))
        return {};
    const QJsonObject saved = QJsonDocument::fromJson(in.readAll()).object();
    QStringList changed;
    for (const QString &file : trackedFiles(root)) {
        if (!saved.contains(file) && (only.isEmpty() || only.contains(file)) && QFile::remove(root + '/' + file))
            changed << file;
    }
    for (auto it = saved.begin(); it != saved.end(); ++it) {
        if (!only.isEmpty() && !only.contains(it.key()))
            continue;
        const QString file = root + '/' + it.key(), hash = it.value().toString();
        if (hashFile(file) == hash)
            continue;
        if (putBack(QStringLiteral("%1/oggetti/%2/%3").arg(dir, hash.left(2), hash), file))
            changed << it.key();
    }
    // le cartelle rimaste vuote in fonti/usate (tolte le fonti che c'erano) si tolgono
    {
        QStringList dirs;
        for (QDirIterator it(root + "/fonti/usate", QDir::Dirs | QDir::NoDotAndDotDot, QDirIterator::Subdirectories); it.hasNext();)
            dirs << it.next();
        std::sort(dirs.begin(), dirs.end(), [](const QString &a, const QString &b) { return a.size() > b.size(); });
        for (const QString &d : std::as_const(dirs))
            QDir().rmdir(d);                           // solo se vuota
    }
    changed.sort();
    return changed;
}

}
