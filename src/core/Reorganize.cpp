#include "core/Reorganize.h"

#include "core/Files.h"

#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>

using RE = QRegularExpression;

namespace tx::reorganize {

namespace {
const RE &lessonLine()
{
    static const RE re(R"(^\s*\\lezione\s*\{\s*(\d*)\s*\}\s*\{([^}]*)\})");
    return re;
}
bool isSection(const QString &line) { return line.trimmed().startsWith("\\section"); }
bool isSubsection(const QString &line) { return line.trimmed().startsWith("\\subsection"); }

QString titleOf(const QString &line)
{
    static const RE re(R"(\\subsection\*?\s*(?:\[[^\]]*\])?\s*\{(.*)\}\s*$)");
    return re.match(line.trimmed()).captured(1);
}

// Le sezioni di un file, seguendo i \lezione che incontra (in un file per argomenti ce n'è più d'uno).
QList<Section> sectionsOf(const QString &file, const QStringList &lines)
{
    QList<Section> out;
    int lesson = 0, index = 0;
    QString date;
    for (const QString &line : lines) {               // ciò che sta prima del primo \lezione è già di quella lezione
        if (const auto m = lessonLine().match(line); m.hasMatch()) {
            lesson = m.captured(1).toInt();
            date = m.captured(2).trimmed();
            break;
        }
    }
    Section current;
    bool open = false;
    auto close = [&] {
        while (!current.lines.isEmpty() && current.lines.last().trimmed().isEmpty())
            current.lines.removeLast();
        bool content = false;
        for (const QString &line : std::as_const(current.lines))
            content = content || !line.trimmed().isEmpty();
        if (open && content)
            out << current;
        open = false;
    };
    for (const QString &line : lines) {
        if (isSection(line))
            continue;
        if (const auto m = lessonLine().match(line); m.hasMatch()) {
            close();                                   // una lezione nuova chiude la sezione di prima
            lesson = m.captured(1).toInt();
            date = m.captured(2).trimmed();
            continue;
        }
        if (isSubsection(line) || !open) {
            if (!open && line.trimmed().isEmpty())
                continue;
            close();
            current = Section{QStringLiteral("%1#%2").arg(file).arg(++index), lesson, date,
                              isSubsection(line) ? titleOf(line) : QStringLiteral("(inizio della lezione)"), {}};
            open = true;
        }
        current.lines << line;
    }
    close();
    return out;
}
}

QList<Section> sections(const Project &project)
{
    QList<Section> out;
    for (const QString &file : project.inputs())
        if (QFileInfo::exists(project.path(file)))
            out += sectionsOf(file, files::read(project.path(file)).split('\n'));
    return out;
}

bool reorder(const Project &project, const QStringList &titles)
{
    QStringList main = files::read(project.path(Project::MAIN)).split('\n');
    static const RE input(R"(\\input\{\s*(src/[^}\s]+)\s*\})");
    QHash<QString, QString> titleOf;
    for (const Lesson &l : project.lessons())
        titleOf.insert(l.file, l.title.trimmed());
    QList<qsizetype> places;                           // le righe degli argomenti nominati, nell'ordine del documento
    QHash<QString, QString> lineOf;                    // titolo → la sua riga \input
    bool body = false;
    for (qsizetype i = 0; i < main.size(); ++i) {
        const QStringView code = uncommented(main[i]);
        body = body || code.contains(QLatin1String("\\begin{document}"));
        const auto m = body ? input.matchView(code) : QRegularExpressionMatch();
        if (!m.hasMatch())
            continue;
        QString file = m.captured(1);
        if (!file.endsWith(".tex"))
            file += ".tex";
        const QString title = titleOf.value(file);
        if (!title.isEmpty() && titles.contains(title) && !lineOf.contains(title)) {
            places << i;
            lineOf.insert(title, main[i]);
        }
    }
    QStringList wanted;
    for (const QString &title : titles)
        if (lineOf.contains(title.trimmed()) && !wanted.contains(title.trimmed()))
            wanted << title.trimmed();
    bool changed = false;
    for (qsizetype k = 0; k < places.size() && k < wanted.size(); ++k) {
        const QString line = lineOf.value(wanted[k]);
        changed = changed || main[places[k]] != line;
        main[places[k]] = line;
    }
    return changed && files::write(project.path(Project::MAIN), main.join('\n'));
}

QString anchor(const Project &project, const QStringList &group, int rank, const QString &after)
{
    if (rank < 0 || rank >= group.size())
        return after;
    static const RE waiting(R"(^src/src\d+\.tex$)");
    const QList<Lesson> lessons = project.lessons();
    auto placed = [&](const QString &title) -> QString {
        for (const Lesson &l : lessons)
            if (!title.trimmed().isEmpty() && l.title.trimmed() == title.trimmed() && !waiting.match(l.file).hasMatch())
                return l.file;
        return {};
    };
    for (int i = rank - 1; i >= 0; --i)
        if (const QString file = placed(group[i]); !file.isEmpty())
            return file;
    const QStringList inputs = project.inputs();
    for (int i = rank + 1; i < group.size(); ++i)
        if (const QString file = placed(group[i]); !file.isEmpty()) {
            const qsizetype k = inputs.indexOf(file);
            return k <= 0 ? QStringLiteral("^") : inputs[k - 1];
        }
    return after;
}

QString place(const Project &project, const QString &lesson, const QString &topic, const QString &title, const QString &after)
{
    const QString text = files::read(project.path(lesson));
    const Lesson info = Project::lessonOf(lesson, text);
    if (text.isEmpty())
        return QStringLiteral("Non trovo %1.").arg(lesson);
    // il contenuto: tutto ciò che segue il \section (la riga \lezione resta in testa, o la si scrive)
    QStringList lines = text.split('\n');
    const qsizetype head = std::find_if(lines.begin(), lines.end(), isSection) - lines.begin();
    if (head < lines.size())
        lines.remove(0, head + 1);
    static const RE mark(R"(^\s*\\lezione\s*\{)");
    if (!std::any_of(lines.begin(), lines.end(), [](const QString &l) { return mark.match(l).hasMatch(); }))
        lines.prepend(QStringLiteral("\\lezione{%1}{%2}").arg(info.number).arg(info.date));
    while (!lines.isEmpty() && lines.last().trimmed().isEmpty())
        lines.removeLast();

    QStringList main = files::read(project.path(Project::MAIN)).split('\n');
    static const RE input(R"(\\input\{\s*(src/[^}\s]+)\s*\})");
    auto inputAt = [&](const QString &file) -> qsizetype {
        for (qsizetype i = 0; i < main.size(); ++i) {
            const auto m = input.match(uncommented(main[i]).toString());
            if (m.hasMatch() && (m.captured(1) == file || m.captured(1) + ".tex" == file))
                return i;
        }
        return -1;
    };
    QString target = topic;
    if (target.isEmpty()) {                            // un argomento nuovo, con il primo nome libero
        int k = 1;
        while (QFileInfo::exists(project.path(QStringLiteral("src/arg%1.tex").arg(k))))
            ++k;
        target = QStringLiteral("src/arg%1.tex").arg(k);
        if (!files::write(project.path(target), QStringLiteral("\\section{%1}\n\n%2\n").arg(title.trimmed().isEmpty() ? info.title : title.trimmed(), lines.join('\n'))))
            return QStringLiteral("Non riesco a scrivere %1.").arg(target);
        const QStringList inputs = project.inputs();
        qsizetype at = after.isEmpty() ? -1 : after == "^" ? (inputs.isEmpty() ? -1 : inputAt(inputs.first())) : inputAt(after);
        if (after == "^" && at >= 0) {
            // in testa: prima del primo argomento
        } else if (at >= 0) {
            ++at;
            if (at < main.size() && main[at].trimmed() == "\\clearpage")
                ++at;
        } else {
            at = std::find_if(main.begin(), main.end(), [](const QString &l) { return l.trimmed() == "\\end{document}"; }) - main.begin();
        }
        main.insert(at, QStringLiteral("\\input{%1}").arg(target));
        main.insert(at + 1, QStringLiteral("\\clearpage"));
    } else {
        const QString existing = files::read(project.path(target));
        if (existing.isEmpty())
            return QStringLiteral("Non trovo l'argomento %1.").arg(target);
        if (!files::write(project.path(target), existing.trimmed() + "\n\n" + lines.join('\n') + '\n'))
            return QStringLiteral("Non riesco a scrivere %1.").arg(target);
    }
    // via la lezione dal documento
    if (const qsizetype at = inputAt(lesson); at >= 0) {
        main.removeAt(at);
        if (at < main.size() && main[at].trimmed() == "\\clearpage")
            main.removeAt(at);
    }
    files::write(project.path(Project::MAIN), main.join('\n'));
    QFile::remove(project.path(lesson));
    return {};
}

}
