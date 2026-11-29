#include "core/Course.h"

#include "core/Files.h"

#include <QDate>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMap>
#include <QRegularExpression>

using RE = QRegularExpression;

namespace tx::course {

namespace {
// gli argomenti nuovi nati da place, per titolo: anchor e chi riordina li ritrovano anche con titoli uguali ad altri
constexpr const char *NEW_TOPICS = "salvataggi/procedure.json";

const RE &lessonLine()
{
    static const RE re(R"(^(\s*)\\lezione\s*\{\s*(\d*)\s*\}\s*\{([^}]*)\})");
    return re;
}
const RE &deepeningLine()
{
    static const RE re(R"(^\s*\\approfondimento\s*\{(.*)\}\s*$)");
    return re;
}
const RE &inputLine()
{
    static const RE re(R"(\\input\{\s*(src/[^}\s]+)\s*\})");
    return re;
}
bool isSection(const QString &line) { return line.trimmed().startsWith("\\section"); }
bool isSubsection(const QString &line) { return line.trimmed().startsWith("\\subsection"); }

QString titleOf(const QString &line)
{
    static const RE re(R"(\\subsection\*?\s*(?:\[[^\]]*\])?\s*\{(.*)\}\s*$)");
    return re.match(line.trimmed()).captured(1);
}

QDate dateOf(const QString &text) { return QDate::fromString(text.trimmed(), "dd/MM/yyyy"); }

// Le sezioni di un file, seguendo i \lezione che incontra (in un argomento ce n'è più d'uno).
QList<Section> sectionsOf(const QString &file, const QStringList &lines)
{
    QList<Section> out;
    int lesson = 0, index = 0;
    QString date;
    for (const QString &line : lines) {               // ciò che sta prima del primo \lezione è già di quella lezione
        if (const auto m = lessonLine().match(line); m.hasMatch()) {
            lesson = m.captured(2).toInt();
            date = m.captured(3).trimmed();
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
            lesson = m.captured(2).toInt();
            date = m.captured(3).trimmed();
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

// La riga \input di un file in main.tex, o -1.
qsizetype inputAt(const QStringList &main, const QString &file)
{
    for (qsizetype i = 0; i < main.size(); ++i) {
        const auto m = inputLine().match(uncommented(main[i]).toString());
        if (m.hasMatch() && (m.captured(1) == file || m.captured(1) + ".tex" == file))
            return i;
    }
    return -1;
}

void rememberTopic(const Project &project, const QString &title, const QString &file)
{
    QJsonObject saved = QJsonDocument::fromJson(files::read(project.path(NEW_TOPICS)).toUtf8()).object();
    QJsonObject topics = saved.value("argomenti_nuovi").toObject();
    topics.insert(title.trimmed(), file);
    saved["argomenti_nuovi"] = topics;
    files::write(project.path(NEW_TOPICS), QString::fromUtf8(QJsonDocument(saved).toJson()));
}

void trimEnd(QStringList &lines)
{
    while (!lines.isEmpty() && lines.last().trimmed().isEmpty())
        lines.removeLast();
}
}

QList<Piece> pieces(const QString &text)
{
    QList<Piece> out;
    const QStringList lines = text.split('\n');
    for (int i = 0; i < int(lines.size()); ++i) {
        if (const auto m = lessonLine().match(lines[i]); m.hasMatch()) {
            if (!out.isEmpty())
                out.last().last = i - 1;
            out << Piece{m.captured(2).toInt(), m.captured(3).trimmed(), i, i, {}};
        } else if (const auto d = deepeningLine().match(lines[i]); d.hasMatch() && !out.isEmpty()) {
            out.last().deepenings << d.captured(1).trimmed();
        }
    }
    if (!out.isEmpty())
        out.last().last = int(lines.size()) - 1;
    for (Piece &p : out)                               // le righe vuote in fondo non sono del pezzo
        while (p.last > p.first && lines[p.last].trimmed().isEmpty())
            --p.last;
    return out;
}

QList<Section> sections(const Project &project)
{
    QList<Section> out;
    for (const QString &file : project.inputs())
        if (QFileInfo::exists(project.path(file)))
            out += sectionsOf(file, files::read(project.path(file)).split('\n'));
    return out;
}

QString place(const Project &project, const QString &lesson, const Where &where, QString *placed)
{
    const QString text = files::read(project.path(lesson));
    if (text.isEmpty())
        return QStringLiteral("Non trovo %1.").arg(lesson);
    const Lesson info = Project::lessonOf(lesson, text);
    // il contenuto: tutto ciò che segue il \section, con il \lezione in testa (se non c'è, lo si scrive)
    QStringList lines = text.split('\n');
    const qsizetype head = std::find_if(lines.begin(), lines.end(), isSection) - lines.begin();
    if (head < lines.size())
        lines.remove(0, head + 1);
    while (!lines.isEmpty() && lines.first().trimmed().isEmpty())
        lines.removeFirst();
    if (lines.isEmpty() || !lessonLine().match(lines.first()).hasMatch())
        lines.prepend(QStringLiteral("\\lezione{%1}{%2}").arg(info.number > 0 ? QString::number(info.number) : QString(), info.date));
    trimEnd(lines);
    const auto mine = lessonLine().match(lines.first());
    const int number = mine.captured(2).toInt();
    const QString date = mine.captured(3).trimmed();
    QStringList body = lines.mid(1);                   // senza il \lezione: ciò che si unisce a un pezzo che c'è
    while (!body.isEmpty() && body.first().trimmed().isEmpty())
        body.removeFirst();
    if (!where.deepening.isEmpty()) {                  // il titolo di un approfondimento è il suo \approfondimento: un primo
        static const QRegularExpression subsection(R"(^\s*\\subsection\*?\{)");   // \subsection prima del testo si toglie
        for (qsizetype i = 0; i < body.size(); ++i) {
            const QString t = body[i].trimmed();
            if (t.isEmpty() || t.startsWith('%'))
                continue;
            if (subsection.match(body[i]).hasMatch())
                body.removeAt(i);
            break;
        }
    }

    QStringList main = files::read(project.path(Project::MAIN)).split('\n');
    QString target = where.topic;
    if (target.isEmpty() && where.title.trimmed().size() > 0)   // un argomento nuovo già nato (un'altra lezione dello stesso piano)
        target = newTopic(project, where.title);
    if (target.isEmpty()) {                            // un argomento nuovo, con il primo nome libero
        int k = 1;
        while (QFileInfo::exists(project.path(QStringLiteral("src/arg%1.tex").arg(k))))
            ++k;
        target = QStringLiteral("src/arg%1.tex").arg(k);
        const QString title = where.title.trimmed().isEmpty() ? info.title : where.title.trimmed();
        QStringList written = lines;
        if (!where.deepening.isEmpty())                // un approfondimento senza la sua lezione: il pezzo del suo giorno, con lui solo
            written = QStringList{lines.first(), QString(), QStringLiteral("\\approfondimento{%1}").arg(where.deepening)} + body;
        if (!files::write(project.path(target), QStringLiteral("\\section{%1}\n\n%2\n").arg(title, written.join('\n'))))
            return QStringLiteral("Non riesco a scrivere %1.").arg(target);
        const QStringList inputs = project.inputs();
        qsizetype at = where.after.isEmpty() ? -1 : where.after == "^" ? (inputs.isEmpty() ? -1 : inputAt(main, inputs.first())) : inputAt(main, where.after);
        if (where.after == "^" && at >= 0) {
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
        rememberTopic(project, title, target);
    } else {
        const QString existing = files::read(project.path(target));
        if (existing.isEmpty())
            return QStringLiteral("Non trovo l'argomento %1.").arg(target);
        QStringList all = existing.split('\n');
        trimEnd(all);
        const QList<Piece> there = pieces(all.join('\n'));
        const QDate when = dateOf(date);
        // il pezzo della stessa lezione: la stessa data; senza data, per un approfondimento, lo stesso numero
        const Piece *same = nullptr;
        for (const Piece &p : there)
            if ((when.isValid() && dateOf(p.date) == when) || (!when.isValid() && !where.deepening.isEmpty() && number > 0 && p.number == number))
                same = &p;
        QStringList insert;
        qsizetype at = all.size();
        if (same) {
            if (!where.deepening.isEmpty()) {          // in fondo al pezzo, dopo i suoi approfondimenti
                at = same->last + 1;
                insert << QString() << QStringLiteral("\\approfondimento{%1}").arg(where.deepening) << body;
            } else {                                   // in fondo al pezzo, prima dei suoi approfondimenti
                at = same->last + 1;
                for (int i = same->first; i <= same->last; ++i)
                    if (deepeningLine().match(all[i]).hasMatch()) {
                        at = i;
                        while (at > same->first + 1 && all[at - 1].trimmed().isEmpty())
                            --at;
                        break;
                    }
                insert << QString() << body;
            }
        } else {
            // un pezzo nuovo: prima del primo con una data più tardi o senza data (quelli senza data stanno in fondo);
            // senza data, in fondo
            if (when.isValid())
                for (const Piece &p : there)
                    if (const QDate d = dateOf(p.date); !d.isValid() || d > when) {
                        at = p.first;
                        break;
                    }
            insert << QString();
            if (!where.deepening.isEmpty())
                insert << lines.first() << QString() << QStringLiteral("\\approfondimento{%1}").arg(where.deepening) << body;
            else
                insert << lines;
            if (at < all.size())
                insert << QString();
        }
        for (qsizetype i = 0; i < insert.size(); ++i)
            all.insert(at + i, insert[i]);
        // niente righe vuote doppie dove si è cucito
        QStringList tidy;
        for (const QString &line : std::as_const(all))
            if (!(line.trimmed().isEmpty() && !tidy.isEmpty() && tidy.last().trimmed().isEmpty()))
                tidy << line;
        trimEnd(tidy);
        if (!files::write(project.path(target), tidy.join('\n') + '\n'))
            return QStringLiteral("Non riesco a scrivere %1.").arg(target);
    }
    // via la lezione dal documento
    if (const qsizetype at = inputAt(main, lesson); at >= 0) {
        main.removeAt(at);
        if (at < main.size() && main[at].trimmed() == "\\clearpage")
            main.removeAt(at);
    }
    files::write(project.path(Project::MAIN), main.join('\n'));
    if (target != lesson)
        QFile::remove(project.path(lesson));
    if (placed)
        *placed = target;
    return {};
}

QString newTopic(const Project &project, const QString &title)
{
    const QString file = QJsonDocument::fromJson(files::read(project.path(NEW_TOPICS)).toUtf8()).object()
                             .value("argomenti_nuovi").toObject().value(title.trimmed()).toString();
    return !file.isEmpty() && project.inputs().contains(file) ? file : QString();
}

bool reorder(const Project &project, const QStringList &files)
{
    QStringList main = files::read(project.path(Project::MAIN)).split('\n');
    QList<qsizetype> places;                           // le righe degli argomenti nominati, nell'ordine del documento
    QHash<QString, QString> lineOf;                    // file → la sua riga \input
    bool body = false;
    for (qsizetype i = 0; i < main.size(); ++i) {
        const QStringView code = uncommented(main[i]);
        body = body || code.contains(QLatin1String("\\begin{document}"));
        const auto m = body ? inputLine().matchView(code) : QRegularExpressionMatch();
        if (!m.hasMatch())
            continue;
        QString file = m.captured(1);
        if (!file.endsWith(".tex"))
            file += ".tex";
        if (files.contains(file) && !lineOf.contains(file)) {
            places << i;
            lineOf.insert(file, main[i]);
        }
    }
    QStringList wanted;
    for (const QString &file : files)
        if (lineOf.contains(file) && !wanted.contains(file))
            wanted << file;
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
    auto placed = [&](const QString &title) { return newTopic(project, title); };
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

int renumber(const Project &project)
{
    const QStringList inputs = project.inputs();
    QMap<QDate, int> rank;                             // le date del corso, in ordine
    QHash<QString, QStringList> textOf;
    for (const QString &file : inputs) {
        const QStringList lines = files::read(project.path(file)).split('\n');
        textOf.insert(file, lines);
        for (const QString &line : lines)
            if (const auto m = lessonLine().match(line); m.hasMatch())
                if (const QDate d = dateOf(m.captured(3)); d.isValid())
                    rank.insert(d, 0);
    }
    int n = 0;
    for (auto it = rank.begin(); it != rank.end(); ++it)
        it.value() = ++n;
    int changed = 0;
    for (const QString &file : inputs) {
        QStringList lines = textOf.value(file);
        bool touched = false;
        for (QString &line : lines) {
            const auto m = lessonLine().match(line);
            if (!m.hasMatch())
                continue;
            const QDate d = dateOf(m.captured(3));
            const QString number = d.isValid() ? QString::number(rank.value(d)) : QString();
            if (m.captured(2) == number)
                continue;
            line.replace(m.capturedStart(), m.capturedLength(), QStringLiteral("%1\\lezione{%2}{%3}").arg(m.captured(1), number, m.captured(3)));
            touched = true;
            ++changed;
        }
        if (touched)
            files::write(project.path(file), lines.join('\n'));
    }
    return changed;
}

}
