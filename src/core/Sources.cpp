#include "core/Sources.h"
#include "core/Files.h"

#include <QDate>
#include <QDir>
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

// «x (2).tex» → «x.tex»: il nome che un file aveva prima che uno spostamento gliene desse uno libero
QString plainName(const QString &name)
{
    static const QRegularExpression copy(R"( \(\d+\)(?=\.[^.]*$|$))");
    QString out = name;
    return out.remove(copy);
}

QJsonObject registry(const Project &project)
{
    return QJsonDocument::fromJson(files::read(project.path(REGISTRY)).toUtf8()).object().value("figlie").toObject();
}

struct Found {
    QString file, name, folder;
    bool arriving = false;
};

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

void remember(const Project &project, const QString &child, const QList<Parent> &parents, const QString &purpose)
{
    QJsonObject all = QJsonDocument::fromJson(files::read(project.path(REGISTRY)).toUtf8()).object();
    QJsonObject children = all.value("figlie").toObject();
    QJsonArray from;
    for (const Parent &p : parents)
        from.append(QJsonObject{{"nome", p.name}, {"pagine", p.pages}, {"concetti", QJsonArray::fromStringList(p.concepts)}});
    children.insert(QFileInfo(child).fileName(), QJsonObject{{"genitori", from}, {"per", purpose},
                                                             {"creata", QDate::currentDate().toString(Qt::ISODate)}});
    all["figlie"] = children;
    files::write(project.path(REGISTRY), QString::fromUtf8(QJsonDocument(all).toJson()));
}

void forget(const Project &project, const QStringList &children)
{
    if (children.isEmpty())
        return;
    QJsonObject all = QJsonDocument::fromJson(files::read(project.path(REGISTRY)).toUtf8()).object();
    QJsonObject known = all.value("figlie").toObject();
    for (const QString &name : children) {
        known.remove(name);
        known.remove(plainName(name));
    }
    all["figlie"] = known;
    files::write(project.path(REGISTRY), QString::fromUtf8(QJsonDocument(all).toJson()));
}

Map map(const Project &project, bool byTopic, const QHash<QString, QString> &texts)
{
    // ciò che c'è: le fonti usate (le versioni sostituite a parte) e ciò che è in arrivo
    QList<Found> found;
    QList<std::pair<QString, QString>> previous;       // (relativo, nome) delle versioni sostituite
    auto collect = [&](const char *dir, bool arriving) {
        for (QDirIterator it(project.path(dir), QDir::Files, QDirIterator::Subdirectories); it.hasNext();) {
            const QString path = it.next();
            if (it.fileName().startsWith('.'))
                continue;
            if (path.contains("/precedenti/")) {
                previous.append({project.relative(path), it.fileName()});
                continue;
            }
            found << Found{project.relative(path), it.fileName(), QFileInfo(path).dir().dirName(), arriving};
        }
    };
    collect("fonti/usate", false);
    collect("fonti/coda", true);
    std::sort(found.begin(), found.end(), [](const Found &a, const Found &b) { return a.name.localeAwareCompare(b.name) < 0; });

    // chi è figlio: chi ha il registro, o (prima del registro) un nome «genitore · posto» con il genitore fra le usate
    const QJsonObject known = registry(project);
    Map out;
    QList<Found> legacy;                               // i nomi con « · » senza registro: si decide dopo, con gli originali
    QList<QJsonObject> entries;
    for (const Found &f : std::as_const(found)) {
        QJsonObject entry = known.value(f.name).toObject();
        if (entry.isEmpty())
            entry = known.value(plainName(f.name)).toObject();
        if (!entry.isEmpty()) {
            Child c{f.file, f.name, f.arriving, {}, entry.value("per").toString(), entry.value("creata").toString(), {}};
            for (const QJsonValue &v : entry.value("genitori").toArray()) {
                const QJsonObject p = v.toObject();
                QStringList concepts;
                for (const QJsonValue &t : p.value("concetti").toArray())
                    concepts << t.toString();
                c.parents << Parent{p.value("nome").toString(), {}, p.value("pagine").toString(), concepts};
            }
            out.children << c;
        } else if (f.name.contains(QStringLiteral(" · "))) {
            legacy << f;
        } else if (!f.arriving) {
            out.originals << Original{f.file, f.name, f.folder, {}, {}, {}};
        }
    }
    // l'originale di un nome: lo stesso file, poi lo stesso nome senza « (2)», poi lo stesso nome senza estensione
    auto originalOf = [&](const QString &name, bool stemOnly) -> int {
        for (int pass = 0; pass < 3; ++pass)
            for (qsizetype i = 0; i < out.originals.size(); ++i) {
                const QString have = out.originals[i].name;
                if (stemOnly ? files::bare(have) == files::bare(name + ".x")
                    : pass == 0 ? have == name : pass == 1 ? plainName(have) == plainName(name) : files::bare(have) == files::bare(name))
                    return int(i);
            }
        return -1;
    };
    static const QRegularExpression from(R"(^% da (.+?)\s*$)", QRegularExpression::MultilineOption);
    for (const Found &f : std::as_const(legacy)) {
        QStringList stems{f.name.section(QStringLiteral(" · "), 0, 0)};
        if (stems.first() == QStringLiteral("insieme") && f.name.endsWith(".tex", Qt::CaseInsensitive)) {
            stems.clear();
            for (auto it = from.globalMatch(files::read(project.path(f.file))); it.hasNext();)
                if (const QString stem = it.next().captured(1).section(QStringLiteral(" · "), 0, 0); !stems.contains(stem))
                    stems << stem;
        }
        QList<Parent> parents;
        for (const QString &stem : std::as_const(stems))
            if (const int at = originalOf(stem, true); at >= 0)
                parents << Parent{out.originals[at].name, {}, {}, {}};
        if (!parents.isEmpty())
            out.children << Child{f.file, f.name, f.arriving, parents, f.name.section(QStringLiteral(" · "), 1).section('.', 0, -2), {}, {}};
        else if (!f.arriving)
            out.originals << Original{f.file, f.name, f.folder, {}, {}, {}};
    }
    auto byName = [](const auto &a, const auto &b) { return a.name.localeAwareCompare(b.name) < 0; };
    std::sort(out.originals.begin(), out.originals.end(), byName);
    std::sort(out.children.begin(), out.children.end(), byName);
    for (qsizetype c = 0; c < out.children.size(); ++c)
        for (Parent &p : out.children[c].parents)
            if (const int at = originalOf(p.name, false); at >= 0) {
                p.file = out.originals[at].file;
                if (!out.originals[at].children.contains(int(c)))
                    out.originals[at].children << int(c);
            }
    for (const auto &[file, name] : std::as_const(previous))   // «2026-11-20 appunti.pdf» accanto all'originale
        for (Original &o : out.originals)
            if (QFileInfo(file).dir().path().section('/', 0, -2) == QFileInfo(o.file).path()
                && (name.mid(11) == o.name || plainName(name.mid(11)) == o.name))
                o.previous << file;
    for (Original &o : out.originals)
        std::sort(o.previous.begin(), o.previous.end(), std::greater<>());

    // le lezioni: chi le nomina nei marcatori dei blocchi; per data anche la cartella «lezione N»
    static const QRegularExpression marker(R"(^% @L\d+\.\d+ · (.+?)(?: (?:pp?\.|r\.)\s*[\d-]+)?\s*$)", QRegularExpression::MultilineOption);
    for (const Lesson &lesson : project.lessons()) {
        const QString text = texts.contains(lesson.file) ? texts.value(lesson.file) : files::read(project.path(lesson.file));
        QSet<QString> named, pieces;                   // pieces: gli originali dei pezzi («derivate · Derivate.tex» → derivate)
        for (auto it = marker.globalMatch(text); it.hasNext();) {
            const QString source = it.next().captured(1);
            named << files::bare(source);
            if (source.contains(QStringLiteral(" · ")))
                pieces << files::bare(source.section(QStringLiteral(" · "), 0, 0) + ".x");
        }
        const QString folder = QStringLiteral("lezione %1").arg(lesson.number);
        auto owns = [&](const QString &name, const QString &file) {
            return named.contains(files::bare(name)) || (!byTopic && lesson.number > 0 && QFileInfo(file).dir().dirName() == folder);
        };
        for (Child &c : out.children)
            if (!c.arriving && owns(c.name, c.file))
                c.lessons << lesson.file;
        for (Original &o : out.originals)
            if (owns(o.name, o.file) || (o.folder == QStringLiteral("smistate") && pieces.contains(files::bare(o.name)))
                || std::any_of(o.children.begin(), o.children.end(), [&](int c) { return out.children[c].lessons.contains(lesson.file); }))
                o.lessons << lesson.file;
    }
    return out;
}

}
