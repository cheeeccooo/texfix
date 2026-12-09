#include "core/Course.h"
#include "core/Words.h"

#include "core/Files.h"

#include <QDate>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMap>
#include <QLocale>
#include <QRegularExpression>

using RE = QRegularExpression;

namespace tx::course {

namespace {
// gli argomenti nuovi nati da place, per titolo: anchor e chi riordina li ritrovano anche con titoli uguali ad altri
constexpr const char *NEW_TOPICS = "salvataggi/procedure.json";

bool isSection(const QString &line) { return headingIn(line).found; }
bool isSubsection(const QString &line) { return headingIn(line, "subsection").found; }
QString titleOf(const QString &line) { return headingIn(line, "subsection").title; }


// Le sezioni di un file, seguendo i \lezione che incontra (in un argomento ce n'è più d'uno).
QList<Section> sectionsOf(const QString &file, const QStringList &lines)
{
    QList<Section> out;
    int lesson = 0, index = 0;
    QString date;
    for (const QString &line : lines) {               // ciò che sta prima del primo \lezione è già di quella lezione
        if (const LessonMark m = lessonIn(line); m.found) {
            lesson = m.number.toInt();
            date = m.date;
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
        if (const LessonMark m = lessonIn(line); m.found) {
            close();                                   // una lezione nuova chiude la sezione di prima
            lesson = m.number.toInt();
            date = m.date;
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


void rememberTopic(const Project &project, const QString &title, const QString &file)
{
    files::updateObject(project.path(NEW_TOPICS), [&](QJsonObject &saved) {
        QJsonObject topics = saved.value("argomenti_nuovi").toObject();
        topics.insert(title.trimmed(), file);
        saved["argomenti_nuovi"] = topics;
    });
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
        if (const LessonMark m = lessonIn(lines[i]); m.found) {
            if (!out.isEmpty())
                out.last().last = i - 1;
            out << Piece{m.number.toInt(), m.date, i, i, {}};
        } else if (const QString d = deepeningIn(lines[i]); !d.isNull() && !out.isEmpty()) {
            out.last().deepenings << d;
        }
    }
    if (!out.isEmpty())
        out.last().last = int(lines.size()) - 1;
    for (Piece &p : out)                               // le righe vuote in fondo non sono del pezzo
        while (p.last > p.first && lines[p.last].trimmed().isEmpty())
            --p.last;
    return out;
}

QDate dateOf(const QString &text) { return QDate::fromString(text.trimmed(), "dd/MM/yyyy"); }
QString dateText(const QDate &date) { return date.toString("dd/MM/yyyy"); }

QString pieceAt(const QList<Piece> &pieces, int line)
{
    if (pieces.size() < 2)
        return {};
    for (const Piece &p : pieces)
        if (line - 1 >= p.first && line - 1 <= p.last)
            return nameOf(p);
    return {};
}

QString nameOf(const Piece &piece)
{
    const QDate date = dateOf(piece.date);
    if (!date.isValid())
        return piece.date.isEmpty() ? QStringLiteral("Senza data") : piece.date;
    const QString when = words::day(date);
    return piece.number > 0 ? QStringLiteral("Lezione %1 · %2").arg(piece.number).arg(when) : when;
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
    if (lines.isEmpty() || !lessonIn(lines.first()).found)
        lines.prepend(QStringLiteral("\\lezione{%1}{%2}").arg(info.number > 0 ? QString::number(info.number) : QString(), info.date));
    trimEnd(lines);
    const LessonMark mine = lessonIn(lines.first());
    const int number = mine.number.toInt();
    const QString date = mine.date;
    QStringList body = lines.mid(1);                   // senza il \lezione: ciò che si unisce a un pezzo che c'è
    while (!body.isEmpty() && body.first().trimmed().isEmpty())
        body.removeFirst();
    if (!where.deepening.isEmpty()) {                  // il titolo di un approfondimento è il suo \approfondimento: un primo
        for (qsizetype i = 0; i < body.size(); ++i) {
            const QString t = body[i].trimmed();
            if (t.isEmpty() || t.startsWith('%'))
                continue;
            if (isSubsection(body[i]))                 // \subsection prima del testo si toglie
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
        qsizetype at = where.after.isEmpty() ? -1 : where.after == "^" ? (inputs.isEmpty() ? -1 : Project::inputAt(main, inputs.first())) : Project::inputAt(main, where.after);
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
                    if (!deepeningIn(all[i]).isNull()) {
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
    Project::dropInput(main, Project::inputAt(main, lesson));
    files::write(project.path(Project::MAIN), main.join('\n'));
    if (target != lesson)
        QFile::remove(project.path(lesson));
    if (placed)
        *placed = target;
    return {};
}

QString newTopic(const Project &project, const QString &title)
{
    const QString file = files::readObject(project.path(NEW_TOPICS))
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
        body = body || uncommented(main[i]).contains(QLatin1String("\\begin{document}"));
        const QString file = body ? Project::inputIn(main[i]) : QString();
        if (file.isEmpty())
            continue;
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
            if (const LessonMark m = lessonIn(line); m.found)
                if (const QDate d = dateOf(m.date); d.isValid())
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
            const LessonMark m = lessonIn(line);
            if (!m.found)
                continue;
            const QDate d = dateOf(m.date);
            const QString number = d.isValid() ? QString::number(rank.value(d)) : QString();
            if (m.number == number)
                continue;
            line.replace(m.start, m.length, QStringLiteral("\\lezione{%1}{%2}").arg(number, m.date));
            touched = true;
            ++changed;
        }
        if (touched)
            files::write(project.path(file), lines.join('\n'));
    }
    return changed;
}

namespace {
// I nomi che Texfix dà ai file degli argomenti: «src/arg4.tex». Un file che l'utente ha chiamato a modo suo non si tocca.
const QRegularExpression &ourName()
{
    static const RE re(R"(^src/arg(\d+)\.tex$)");
    return re;
}

// Un JSON con i nomi vecchi al posto dei nuovi: le chiavi e i testi che sono proprio un nome di file (nient'altro).
QJsonValue renamed(const QJsonValue &value, const QHash<QString, QString> &map, bool *changed)
{
    if (value.isString()) {
        const auto it = map.constFind(value.toString());
        if (it == map.cend())
            return value;
        *changed = true;
        return *it;
    }
    if (value.isArray()) {
        QJsonArray out;
        for (const QJsonValue &v : value.toArray())
            out.append(renamed(v, map, changed));
        return out;
    }
    if (value.isObject()) {
        QJsonObject out;
        const QJsonObject in = value.toObject();
        for (auto it = in.begin(); it != in.end(); ++it) {
            const QString key = map.value(it.key(), it.key());
            *changed = *changed || key != it.key();
            out.insert(key, renamed(it.value(), map, changed));
        }
        return out;
    }
    return value;
}

// Sposta dei file o delle cartelle in due tempi (prima a un nome di passaggio): i nomi si scambiano anche in giro.
bool moveAll(const Project &project, const QHash<QString, QString> &paths)
{
    QHash<QString, QString> parked;
    int k = 0;
    for (auto it = paths.cbegin(); it != paths.cend(); ++it) {
        if (!QFileInfo::exists(project.path(it.key())))
            continue;
        const QString temp = QFileInfo(it.key()).path() + QStringLiteral("/.rinumera-%1-%2").arg(k++).arg(QFileInfo(it.key()).fileName());
        if (!QDir().rename(project.path(it.key()), project.path(temp)))
            return false;
        parked.insert(temp, it.value());
    }
    bool ok = true;
    for (auto it = parked.cbegin(); it != parked.cend(); ++it) {
        QDir().mkpath(QFileInfo(project.path(it.value())).path());
        ok = QDir().rename(project.path(it.key()), project.path(it.value())) && ok;
    }
    return ok;
}
}

QHash<QString, QString> numbering(const Project &project)
{
    const QStringList inputs = project.inputs();
    QHash<QString, QString> out;
    for (qsizetype i = 0; i < inputs.size(); ++i) {
        const QString wanted = QStringLiteral("src/arg%1.tex").arg(i + 1);
        if (ourName().match(inputs[i]).hasMatch() && inputs[i] != wanted && !out.contains(inputs[i]) && inputs.count(inputs[i]) == 1)
            out.insert(inputs[i], wanted);
    }
    // un nome voluto che c'è già e non si libera (un file fuori dal documento, o dell'utente): quel file resta com'è, e così
    // chi voleva il suo nome
    for (bool again = true; again;) {
        again = false;
        for (auto it = out.begin(); it != out.end(); ++it)
            if (QFileInfo::exists(project.path(it.value())) && !out.contains(it.value())) {
                out.erase(it);
                again = true;
                break;
            }
    }
    return out;
}

QString renameTopics(const Project &project, const QHash<QString, QString> &map)
{
    if (map.isEmpty())
        return {};
    for (auto it = map.cbegin(); it != map.cend(); ++it) {
        if (!QFileInfo::exists(project.path(it.key())))
            return QStringLiteral("«%1» non c'è.").arg(it.key());
        if (QFileInfo::exists(project.path(it.value())) && !map.contains(it.value()))
            return QStringLiteral("«%1» c'è già.").arg(QFileInfo(it.value()).fileName());
    }
    // i file, e ciò che porta il loro nome: i dubbi, le pagine e i testi misurati dell'impaginazione
    QHash<QString, QString> paths = map, kept;
    auto stem = [](const QString &file) { return QFileInfo(file).completeBaseName(); };
    for (auto it = map.cbegin(); it != map.cend(); ++it) {
        paths.insert(QStringLiteral("salvataggi/dubbi/%1.json").arg(stem(it.key())), QStringLiteral("salvataggi/dubbi/%1.json").arg(stem(it.value())));
        paths.insert(QStringLiteral("build/impaginazione/%1").arg(stem(it.key())), QStringLiteral("build/impaginazione/%1").arg(stem(it.value())));
    }
    // un nome voluto che c'è già senza la sua lezione: i dubbi rimasti senza lezione si uniscono a quelli che arrivano; le
    // pagine dell'impaginazione si buttano (sono di una lezione che non c'è più), i testi misurati restano (cronologia)
    for (auto it = map.cbegin(); it != map.cend(); ++it) {
        if (map.contains(it.value()))
            continue;
        const QString doubts = project.path(QStringLiteral("salvataggi/dubbi/%1.json").arg(stem(it.value())));
        if (QFileInfo::exists(doubts)) {
            const QString mine = project.path(QStringLiteral("salvataggi/dubbi/%1.json").arg(stem(it.key())));
            QJsonObject all = files::readObject(mine);
            QJsonArray list = all.value("dubbi").toArray();
            for (const QJsonValue &v : files::readObject(doubts).value("dubbi").toArray())
                list.append(v);
            all["dubbi"] = list;
            if (!files::writeObject(mine, all) || !QFile::remove(doubts))
                return QStringLiteral("Non riesco a unire i dubbi di «%1».").arg(QFileInfo(it.value()).fileName());
        }
        const QDir pages(project.path(QStringLiteral("build/impaginazione/%1").arg(stem(it.value()))));
        if (pages.exists()) {
            const QString mine = project.path(QStringLiteral("build/impaginazione/%1").arg(stem(it.key())));
            QDir().mkpath(mine);
            for (const QString &name : pages.entryList({"misurata-*.tex"}, QDir::Files))
                if (!QFileInfo::exists(mine + '/' + name))
                    QFile::copy(pages.filePath(name), mine + '/' + name);
            QDir(pages).removeRecursively();
        }
    }
    if (!moveAll(project, paths))
        return QStringLiteral("Non riesco a rinominare i file degli argomenti.");
    // i testi misurati restano anche sotto il nome di prima: tornando indietro con la cronologia (che non tocca build/) la
    // lezione ritrova la sua impronta. Hanno l'impronta nel nome: stanno insieme a quelli di un'altra lezione senza danno
    for (auto it = map.cbegin(); it != map.cend(); ++it) {
        const QDir now(project.path(QStringLiteral("build/impaginazione/%1").arg(stem(it.value()))));
        const QString then = project.path(QStringLiteral("build/impaginazione/%1").arg(stem(it.key())));
        for (const QString &name : now.entryList({"misurata-*.tex"}, QDir::Files)) {
            QDir().mkpath(then);
            if (!QFileInfo::exists(then + '/' + name))
                QFile::copy(now.filePath(name), then + '/' + name);
        }
        // ciò che la lezione da sola ha compilato porta il nome vecchio anche dentro (SyncTeX): si rifà
        for (const QString &name : {stem(it.key()), stem(it.value())})
            for (const QString &file : QDir(project.path("build/lezioni")).entryList({name + ".*"}, QDir::Files))
                QFile::remove(project.path("build/lezioni/" + file));
    }
    // main.tex: le righe \input, tutte in un giro (un nome nuovo può essere il vecchio di un altro)
    QStringList main = files::read(project.path(Project::MAIN)).split('\n');
    for (QString &line : main) {
        const QString in = Project::inputIn(line);
        if (!map.contains(in))
            continue;
        const RE input(QStringLiteral(R"(\\input\{\s*%1(\.tex)?\s*\})").arg(RE::escape(in.chopped(4))));
        line.replace(input, QStringLiteral("\\input{%1}").arg(map.value(in)));
    }
    files::write(project.path(Project::MAIN), main.join('\n'));
    // ciò che Texfix ricorda per lezione: ogni JSON in salvataggi/, e lo stato delle compilazioni
    QStringList records{project.path("build/stato-lezioni.json")};
    for (QDirIterator it(project.path("salvataggi"), {"*.json"}, QDir::Files, QDirIterator::Subdirectories); it.hasNext();)
        records << it.next();
    for (const QString &path : std::as_const(records)) {
        QJsonParseError error;
        const QJsonDocument doc = QJsonDocument::fromJson(files::read(path).toUtf8(), &error);
        if (error.error != QJsonParseError::NoError)
            continue;
        bool changed = false;
        const QJsonValue now = renamed(doc.isArray() ? QJsonValue(doc.array()) : QJsonValue(doc.object()), map, &changed);
        if (changed)
            files::writeBytes(path, (now.isArray() ? QJsonDocument(now.toArray()) : QJsonDocument(now.toObject())).toJson());
    }
    return {};
}

}
