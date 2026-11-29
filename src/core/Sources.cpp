#include "core/Sources.h"
#include "core/Files.h"

#include <QDate>
#include <QDir>
#include <QFile>
#include <QDirIterator>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSet>

#include <algorithm>

namespace tx::sources {

namespace {
QJsonObject registry(const Project &project)
{
    return QJsonDocument::fromJson(files::read(project.path(REGISTRY)).toUtf8()).object().value("figlie").toObject();
}

struct Found {
    QString file, name;
    bool arriving = false;
};

bool sameBytes(const QString &a, const QString &b)
{
    QFile x(a), y(b);
    return x.size() == y.size() && x.open(QIODevice::ReadOnly) && y.open(QIODevice::ReadOnly) && x.readAll() == y.readAll();
}
}

void usedBy(const Project &project, const QStringList &names, const QString &lesson)
{
    if (names.isEmpty() || lesson.isEmpty())
        return;
    QJsonObject all = QJsonDocument::fromJson(files::read(project.path(REGISTRY)).toUtf8()).object();
    QJsonObject used = all.value("lezioni").toObject();   // il nome di una fonte → le lezioni scritte da lei
    for (const QString &name : names) {
        QJsonArray lessons = used.value(name).toArray();
        if (!lessons.contains(lesson))
            lessons.append(lesson);
        used.insert(name, lessons);
    }
    all["lezioni"] = used;
    files::write(project.path(REGISTRY), QString::fromUtf8(QJsonDocument(all).toJson()));
}

QHash<QString, QString> chosenVersions(const Project &project)
{
    QHash<QString, QString> out;
    const QJsonObject saved = QJsonDocument::fromJson(files::read(project.path(CHOSEN_VERSIONS)).toUtf8()).object();
    for (auto it = saved.begin(); it != saved.end(); ++it)
        if (QFileInfo::exists(project.path(it.key())) && QFileInfo::exists(project.path(it.value().toString())))
            out.insert(it.key(), it.value().toString());
    return out;
}

void chooseVersion(const Project &project, const QString &file, const QString &used)
{
    QHash<QString, QString> chosen = chosenVersions(project);
    chosen.insert(file, used);
    QJsonObject saved;
    for (auto it = chosen.begin(); it != chosen.end(); ++it)
        saved.insert(it.key(), it.value());
    files::write(project.path(CHOSEN_VERSIONS), QString::fromUtf8(QJsonDocument(saved).toJson()));
}

Version versionOf(const Project &project, const QString &file)
{
    Version out;
    const QString path = QFileInfo(file).isAbsolute() ? file : project.path(file);
    const QFileInfo info(path);
    if (!info.isFile() || info.absoluteFilePath().startsWith(project.path("fonti/usate/")))
        return out;
    if (const QString used = chosenVersions(project).value(project.relative(path)); !used.isEmpty())
        return Version{used, sameBytes(path, project.path(used))};
    const QString bare = files::bare(info.fileName()), suffix = info.suffix().toLower();
    for (QDirIterator it(project.path("fonti/usate"), QDir::Files); it.hasNext();) {     // gli originali: un pezzo non ha versioni
        const QString used = it.next();
        if (files::bare(it.fileName()) != bare || QFileInfo(used).suffix().toLower() != suffix)
            continue;
        out.used = project.relative(used);
        out.identical = sameBytes(path, used);
        if (out.identical)
            break;                                     // una identica vince: non si aggiunge due volte
    }
    return out;
}

QStringList replace(const Project &project, const QString &used, const QString &fresh)
{
    const QString oldName = QFileInfo(used).fileName(), newName = QFileInfo(fresh).fileName();
    const Map family = map(project);
    QStringList dropped;
    QJsonObject all = QJsonDocument::fromJson(files::read(project.path(REGISTRY)).toUtf8()).object();
    QJsonObject children = all.value("figlie").toObject();
    for (const Original &o : family.originals) {
        if (o.file != used)
            continue;
        for (int c : o.children) {
            const Child &child = family.children[c];
            const bool others = std::any_of(child.parents.begin(), child.parents.end(), [&](const Parent &p) { return p.file != used; });
            if (!others) {                             // veniva solo dalla vecchia: via
                if (QFile::remove(project.path(child.file)))
                    dropped << child.name;
                children.remove(child.name);
                continue;
            }
            // viene anche da altri originali: resta, e la sua parte della vecchia ora è della nuova (si riunisce con lei)
            QJsonObject entry = children.value(child.name).toObject();
            QJsonArray parents = entry.value("genitori").toArray();
            for (qsizetype i = 0; i < parents.size(); ++i)
                if (QJsonObject p = parents[i].toObject(); p.value("nome").toString() == oldName) {
                    p["nome"] = newName;
                    p["prima"] = oldName;
                    parents[i] = p;
                }
            entry["genitori"] = parents;
            children.insert(child.name, entry);
        }
    }
    all["figlie"] = children;
    // le lezioni scritte dalla vecchia (o dalle figlie tolte) ora sono della nuova
    QJsonObject lessons = all.value("lezioni").toObject();
    QJsonArray moved = lessons.take(oldName).toArray();
    for (const QString &name : std::as_const(dropped))
        for (const QJsonValue &l : lessons.take(name).toArray())
            if (!moved.contains(l))
                moved.append(l);
    if (!moved.isEmpty()) {
        QJsonArray mine = lessons.value(newName).toArray();
        for (const QJsonValue &l : std::as_const(moved))
            if (!mine.contains(l))
                mine.append(l);
        lessons.insert(newName, mine);
    }
    all["lezioni"] = lessons;
    files::write(project.path(REGISTRY), QString::fromUtf8(QJsonDocument(all).toJson()));
    QFile::remove(project.path(used));
    return dropped;
}

QStringList usedIn(const Project &project, const QString &lesson)
{
    const QJsonObject used = QJsonDocument::fromJson(files::read(project.path(REGISTRY)).toUtf8()).object().value("lezioni").toObject();
    QStringList out;
    for (auto it = used.begin(); it != used.end(); ++it)
        if (it.value().toArray().contains(lesson))
            out << it.key();
    return out;
}

QString pageRanges(QList<int> pages)
{
    std::sort(pages.begin(), pages.end());
    pages.erase(std::unique(pages.begin(), pages.end()), pages.end());
    QStringList out;
    for (qsizetype i = 0; i < pages.size();) {
        qsizetype j = i;
        while (j + 1 < pages.size() && pages[j + 1] == pages[j] + 1)
            ++j;
        out << (j == i ? QString::number(pages[i]) : QStringLiteral("%1-%2").arg(pages[i]).arg(pages[j]));
        i = j + 1;
    }
    return out.join(", ");
}

QString freshName(const Project &project, const QString &name)
{
    QSet<QString> taken;
    for (const char *dir : {"fonti/coda", "fonti/usate"})
        for (QDirIterator it(project.path(dir), QDir::Files, QDirIterator::Subdirectories); it.hasNext();) {
            it.next();
            taken.insert(it.fileName());
        }
    const QFileInfo info(name);
    QString out = name;
    for (int n = 2; taken.contains(out); ++n)
        out = QStringLiteral("%1 (%2).%3").arg(info.completeBaseName()).arg(n).arg(info.suffix());
    return QStringLiteral("fonti/coda/") + out;
}

void remember(const Project &project, const QString &child, const QList<Parent> &parents, const QString &purpose,
              const QList<UnitRef> &units)
{
    QJsonObject all = QJsonDocument::fromJson(files::read(project.path(REGISTRY)).toUtf8()).object();
    QJsonObject children = all.value("figlie").toObject();
    QJsonArray from;
    for (const Parent &p : parents)
        from.append(QJsonObject{{"nome", p.name}, {"pagine", p.pages}, {"concetti", QJsonArray::fromStringList(p.concepts)}});
    QJsonObject entry{{"genitori", from}, {"per", purpose}, {"creata", QDate::currentDate().toString(Qt::ISODate)}};
    if (!units.isEmpty()) {
        QJsonArray list;
        for (const UnitRef &u : units)
            list.append(QJsonObject{{"nome", u.name}, {"anche", QJsonArray::fromStringList(u.also)}});
        entry["uniti"] = list;
    }
    children.insert(QFileInfo(child).fileName(), entry);
    all["figlie"] = children;
    files::write(project.path(REGISTRY), QString::fromUtf8(QJsonDocument(all).toJson()));
}

void forget(const Project &project, const QStringList &children)
{
    if (children.isEmpty())
        return;
    QJsonObject all = QJsonDocument::fromJson(files::read(project.path(REGISTRY)).toUtf8()).object();
    QJsonObject known = all.value("figlie").toObject();
    for (const QString &name : children)
        known.remove(name);
    all["figlie"] = known;
    files::write(project.path(REGISTRY), QString::fromUtf8(QJsonDocument(all).toJson()));
}

Map map(const Project &project, const QHash<QString, QString> &texts)
{
    // ciò che c'è: le fonti usate (originali e pezzi) e ciò che è in arrivo
    QList<Found> found;
    auto collect = [&](const char *dir, bool arriving) {
        for (QDirIterator it(project.path(dir), QDir::Files, QDirIterator::Subdirectories); it.hasNext();) {
            const QString path = it.next();
            if (!it.fileName().startsWith('.'))
                found << Found{project.relative(path), it.fileName(), arriving};
        }
    };
    collect("fonti/usate", false);
    collect("fonti/coda", true);
    std::sort(found.begin(), found.end(), [](const Found &a, const Found &b) { return a.name.localeAwareCompare(b.name) < 0; });

    // chi è figlio: chi ha il registro; gli altri usati sono originali
    const QJsonObject known = registry(project);
    Map out;
    for (const Found &f : std::as_const(found)) {
        const QJsonObject entry = known.value(f.name).toObject();
        if (!entry.isEmpty()) {
            Child c{f.file, f.name, f.arriving, {}, entry.value("per").toString(), entry.value("creata").toString(), {}, {}};
            for (const QJsonValue &v : entry.value("genitori").toArray()) {
                const QJsonObject p = v.toObject();
                QStringList concepts;
                for (const QJsonValue &t : p.value("concetti").toArray())
                    concepts << t.toString();
                c.parents << Parent{p.value("nome").toString(), {}, p.value("pagine").toString(), concepts, p.value("prima").toString()};
            }
            for (const QJsonValue &v : entry.value("uniti").toArray()) {
                QStringList also;
                for (const QJsonValue &a : v.toObject().value("anche").toArray())
                    also << a.toString();
                c.units << UnitRef{v.toObject().value("nome").toString(), also};
            }
            out.children << c;
        } else if (!f.arriving) {
            out.originals << Original{f.file, f.name, {}, {}};
        }
    }
    auto byName = [](const auto &a, const auto &b) { return a.name.localeAwareCompare(b.name) < 0; };
    std::sort(out.originals.begin(), out.originals.end(), byName);
    std::sort(out.children.begin(), out.children.end(), byName);
    for (qsizetype c = 0; c < out.children.size(); ++c)
        for (Parent &p : out.children[c].parents)
            for (Original &o : out.originals)
                if (o.name == p.name) {
                    p.file = o.file;
                    if (!o.children.contains(int(c)))
                        o.children << int(c);
                }

    // le lezioni: chi le nomina nei marcatori dei blocchi; un originale anche attraverso le figlie
    static const QRegularExpression marker(R"(^% @L\d+\.\d+ · (.+?)(?: (?:pp?\.|r\.)\s*[\d-]+)?\s*$)", QRegularExpression::MultilineOption);
    QHash<QString, QSet<QString>> recorded;            // lezione → le fonti che il registro dice
    {
        const QJsonObject used = QJsonDocument::fromJson(files::read(project.path(REGISTRY)).toUtf8()).object().value("lezioni").toObject();
        for (auto it = used.begin(); it != used.end(); ++it)
            for (const QJsonValue &l : it.value().toArray())
                recorded[l.toString()] << files::bare(it.key());
    }
    for (const Lesson &lesson : project.lessons()) {
        const QString text = texts.contains(lesson.file) ? texts.value(lesson.file) : files::read(project.path(lesson.file));
        QSet<QString> named = recorded.value(lesson.file);
        for (auto it = marker.globalMatch(text); it.hasNext();)
            named << files::bare(it.next().captured(1));
        for (Child &c : out.children)
            if (!c.arriving && named.contains(files::bare(c.name)))
                c.lessons << lesson.file;
        for (Original &o : out.originals)
            if (named.contains(files::bare(o.name))
                || std::any_of(o.children.begin(), o.children.end(), [&](int c) { return out.children[c].lessons.contains(lesson.file); }))
                o.lessons << lesson.file;
    }
    return out;
}

QString archive(const Project &project, const QString &file)
{
    const QString from = project.path(file), name = QFileInfo(file).fileName();
    if (!QFileInfo::exists(from))
        return {};
    QJsonObject all = QJsonDocument::fromJson(files::read(project.path(REGISTRY)).toUtf8()).object();
    QJsonObject children = all.value("figlie").toObject();
    const bool piece = children.contains(name);
    const QString dir = project.path(piece ? "fonti/usate/pezzi" : "fonti/usate");
    QDir().mkpath(dir);
    QString to = dir + '/' + name;
    if (QFileInfo::exists(to)) {
        if (sameBytes(from, to)) {                     // lo stesso file: non si tiene due volte
            QFile::remove(from);
            return project.relative(to);
        }
        to = files::freeName(to);
    }
    if (!QFile::rename(from, to))
        return {};
    const QString now = QFileInfo(to).fileName();
    if (now != name) {                                 // un nome libero: il registro lo segue
        if (piece) {
            children.insert(now, children.take(name));
        } else {                                       // solo le figlie ancora in arrivo sono sue: le usate sono del file di prima
            for (auto it = children.begin(); it != children.end(); ++it) {
                if (!QFileInfo::exists(project.path("fonti/coda/" + it.key())))
                    continue;
                QJsonObject entry = it->toObject();
                QJsonArray parents = entry.value("genitori").toArray();
                for (qsizetype i = 0; i < parents.size(); ++i)
                    if (QJsonObject p = parents[i].toObject(); p.value("nome").toString() == name) {
                        p["nome"] = now;
                        parents[i] = p;
                    }
                entry["genitori"] = parents;
                *it = entry;
            }
        }
        all["figlie"] = children;
        files::write(project.path(REGISTRY), QString::fromUtf8(QJsonDocument(all).toJson()));
    }
    return project.relative(to);
}

QString find(const Project &project, const QString &name)
{
    if (name.isEmpty() || name.contains('/'))
        return {};
    for (const char *dir : {"fonti/usate/", "fonti/usate/pezzi/", "fonti/coda/"})
        if (const QString rel = QString::fromUtf8(dir) + name; QFileInfo::exists(project.path(rel)))
            return rel;
    return {};
}

}
