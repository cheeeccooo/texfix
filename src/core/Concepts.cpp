#include "core/Concepts.h"

#include "core/Files.h"
#include "core/NewLesson.h"
#include "core/Settings.h"
#include "core/Sources.h"
#include "core/TexSource.h"

#include <QLocale>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSet>

#include <atomic>
#include <future>

namespace tx::concepts {

namespace {
const char *const READ_PROMPT =
    R"(You read study material of a university course (usually in Italian): one lecture, one document or some pages. List its CONCEPTS: the units of content a student studies one at a time, such as a definition, a theorem with its proof, a derivation, a circuit with its analysis, a worked example, an exercise. Start from the sections of the material; split a section when it treats two different things, keep together what is one thing.
Only the content counts: ignore layout and style (spacing, colours, boxes, environments, macros, preamble, comments) and administrative notes.
Return only a JSON object:
{"concepts": [{"title": "<Italian, at most 8 words, plain words without formulas or symbols>", "what": "<Italian prose, one or two sentences, the way a good teacher would say it: what the passage explains or does and with what (the circuit, the result, the example); concise but natural, not telegraphic; a formula only when it is the point, in LaTeX between $...$>", "where": "<Italian: the section it belongs to>", "from": <first line, or page>, "to": <last line, or page>}]}
Concepts in reading order; every part of the material belongs to one of them.)";

const char *const MAP_PROMPT =
    R"(You compare the concepts of a university course with the concepts of new material, to decide where the new material goes. A concept is a unit of content (a definition, a derivation, a circuit with its analysis, an example, an exercise), with an id. The course is made of UNITS (lectures, or topics) whose concepts have ids like L3.2; the new material is made of SOURCES whose concepts have ids like A.4.
1. "shared": every concept that appears in more than one place, in the course and in the new material, or in two new sources. Two concepts are shared when they explain the same thing (the same definition, derivation, circuit, example), even with other words or another depth; not when one only uses or continues the other. For each: "name" (Italian, at most 8 words, plain words without formulas), "items" (the ids, at least two), "note" (Italian prose, one or two natural sentences of at most 35 words: what one version has that the other lacks, how they differ; not telegraphic, no lists of symbols; a formula only when it is the point, in LaTeX between $...$), "proposal": "one" when a single version is enough (then "keep": the id of the version whose place should host it, preferably the course's), "both" when they are really different treatments worth keeping, "skip" when the new versions add nothing.
2. "place": where every new concept goes as its own content: into an existing unit ("into": its key, like "L3": it completes it) or into a new unit ("into": "new", with "title", Italian, at most 40 characters; in a course by lectures, "date" GG/MM/AAAA if the sources give it, else empty, and for a new lecture without a date "after": the key of the lecture it logically follows, or "first"; in a course by topics, always "after": the key of the unit it should follow, or "first", chosen so that the whole course reads in the most logical order, the order of THE COURSE PROGRAM when it is given). One entry per destination; concepts that belong together go in the same new unit even when they come from different sources; concepts in reading order. "why": one natural Italian sentence, at most 18 words.
Material without a date, in a course by lectures, is sorted by logic, not put at the end: its concepts go into the lectures they complete; only what no lecture covers becomes a new lecture, with its "after".
3. "skip": new concepts with nothing to keep (title pages, indexes, administrative notes), with "why".
4. "order", only in a course by topics and only when another order of the units makes the course clearly more logical (prerequisites before what uses them, the order of THE COURSE PROGRAM when it is given): the whole sequence, existing keys like "L3" and new units as "new:<their title>". Leave it out when the order is already right; never move units only to move them.
5. NEW VERSIONS. A source marked NEW VERSION replaces an old version of itself that the course already used: the course concepts marked [old version of «X»] were written from that old version, and the new version wins on content. For each concept of a new version: when a course concept from its old version says the same thing, it goes in "skip" (why: it is already in the course, unchanged); when a course concept from its old version treats the same thing differently (corrected, extended, cut, reordered), it is "shared" with that course concept, "proposal": "update", "keep": the course id, and its "place" is that course unit; when it only matches other course concepts it is shared as usual; when it is new it is placed as usual (into the unit it completes, or into a new unit; a lecture the new version adds becomes a new lecture with its own date). "gone": the course concepts marked as coming from an old version that the new version no longer contains at all, [{"concepts": [course ids], "why"}]; not the ones it only says differently.
Every new concept is in exactly one entry of "place" or "skip"; a shared new concept too (its place is where it would go if kept).
The ids are only for you: never write them in "note" or "why" (name the material instead, like "la lezione 5" or "gli appunti del 20 ottobre").
Return only a JSON object: {"shared": [...], "place": [{"concepts": [ids], "into": "L3" | "new", "title": "...", "date": "...", "after": "...", "why": "..."}], "skip": [{"concepts": [ids], "why": "..."}], "order": ["L2", "new:...", "L1"], "gone": [{"concepts": [ids], "why": "..."}]})";

const char *const PROGRAM_PROMPT =
    R"(You read the program, index or outline of a university course (usually in Italian). List its topics in the order the course follows them: one entry per topic a student studies as one chapter, with its sub-items merged into it.
Return only a JSON object: {"topics": [{"title": "<Italian, at most 8 words, plain words without formulas>", "what": "<Italian, one short sentence: what it covers>"}]})";

QString hashOf(const QByteArray &bytes) { return QString::fromLatin1(files::sha1(bytes).left(16)); }

// La risposta del modello, con gli id dati da Texfix in ordine.
Holder parse(Holder h, const QJsonObject &answer)
{
    int n = 0;
    for (const QJsonValue &v : answer.value("concepts").toArray()) {
        const QJsonObject c = v.toObject();
        if (c.value("title").toString().trimmed().isEmpty())
            continue;
        h.concepts << Concept{QStringLiteral("%1.%2").arg(h.key).arg(++n), c.value("title").toString().trimmed(), c.value("what").toString().trimmed(),
                              c.value("where").toString().trimmed(), c.value("from").toInt(), c.value("to").toInt()};
    }
    if (h.concepts.isEmpty())
        h.failure = QStringLiteral("il modello non ha trovato concetti");
    return h;
}

// Chiede e tiene: la stessa domanda sullo stesso materiale non si ripaga.
QJsonObject askKept(const Project &project, Model &model, const QString &cacheKey, const QStringList &parts, const QString &tag)
{
    const QString cache = project.path("build/lavori/concetti/" + cacheKey + ".json");
    const QJsonObject kept = QJsonDocument::fromJson(files::read(cache).toUtf8()).object();
    if (!kept.value("concepts").toArray().isEmpty())
        return kept;
    QJsonObject answer;
    for (int attempt = 0; attempt < 2 && answer.value("concepts").toArray().isEmpty(); ++attempt) {
        const QString reply = model.ask("concepts", QString::fromUtf8(READ_PROMPT), parts, tag);
        try {
            answer = Model::json(reply).toObject();
        } catch (const std::exception &) {
            answer = {};
        }
    }
    if (!answer.value("concepts").toArray().isEmpty())
        files::write(cache, QString::fromUtf8(QJsonDocument(answer).toJson()));
    return answer;
}
}

QString textOf(const Project &project, const QString &source)
{
    const texsource::Ref ref = texsource::parseSpec(source);
    const QString path = project.path(ref.path), kind = Pages::kindOf(ref.path);
    if (kind == "tex") {
        const QString document = files::read(path);
        return ref.date.isValid() ? texsource::workerText(document, ref.date, ref.nth) : texsource::body(document);
    }
    if (kind == "testo")
        return Pages::read(path, project.path("build/lavori/concetti/testi"), project.root()).text;
    return {};
}

QString extract(const QString &text, const QList<std::pair<int, int>> &ranges)
{
    const QStringList lines = text.split('\n');
    const int n = int(lines.size());
    int run = 0, longest = 0, runs = 0;                // la corsa più lunga di righe senza una vuota, e quante sono
    for (const QString &line : lines) {
        if (line.trimmed().isEmpty()) {
            run = 0;
        } else if (++run == 1) {
            ++runs;
        }
        longest = qMax(longest, run);
    }
    const bool paragraphs = runs > 1 && longest <= PARAGRAPH_LINES;   // un blocco solo: nessun paragrafo
    QList<bool> take(n, false);
    for (auto [from, to] : ranges) {
        if (from <= 0 || to <= 0) {                    // dove sta non si sa: tutto
            take.fill(true);
            break;
        }
        int a = qBound(1, from, n) - 1, b = qBound(a + 1, to, n) - 1;
        while (a < b && lines[a].trimmed().isEmpty())  // le righe vuote ai bordi non sono del concetto
            ++a;
        while (b > a && lines[b].trimmed().isEmpty())
            --b;
        if (lines[a].trimmed().isEmpty())              // solo righe vuote: niente
            continue;
        while (paragraphs && a > 0 && !lines[a - 1].trimmed().isEmpty())
            --a;                                       // dall'inizio del paragrafo
        while (paragraphs && b + 1 < n && !lines[b].trimmed().isEmpty() && !lines[b + 1].trimmed().isEmpty())
            ++b;                                       // fino alla sua fine
        for (int i = a; i <= b; ++i)
            take[i] = true;
    }
    QStringList out;
    bool gap = false;
    for (int i = 0; i < n; ++i) {
        if (take[i]) {
            if (gap && !out.isEmpty())
                out << QString();
            out << lines[i];
            gap = false;
        } else {
            gap = true;
        }
    }
    return out.join('\n');
}

Holder fromText(const Project &project, Model &model, const QString &key, const QString &name, const QString &source, const QString &text, bool course)
{
    QStringList numbered;
    const QStringList lines = text.split('\n');
    for (qsizetype i = 0; i < lines.size(); ++i)
        numbered << QStringLiteral("%1| %2").arg(i + 1, 4).arg(lines[i]);
    const QString body = QStringLiteral("MATERIAL «%1» (%2 lines, numbered)\n%3").arg(name).arg(lines.size()).arg(numbered.join('\n'));
    const QJsonObject answer = askKept(project, model, hashOf(QByteArray(READ_PROMPT) + body.toUtf8()), {body}, key);
    return parse(Holder{key, name, source, course, {}, {}}, answer);
}

Holder fromPages(const Project &project, Model &model, const QString &key, const QString &name, const QString &source, const Pages &pages)
{
    QStringList parts;
    QByteArray seen = READ_PROMPT;
    for (int p = 0; p < pages.count(); ++p) {
        parts << QStringLiteral("P%1").arg(p + 1) << pages.full.value(p);
        QFile f(pages.full.value(p));
        if (f.open(QIODevice::ReadOnly))
            seen += f.readAll();
    }
    parts << QStringLiteral("MATERIAL «%1»: %2 pages; \"from\" and \"to\" are pages.").arg(name).arg(pages.count());
    const QJsonObject answer = askKept(project, model, hashOf(seen), parts, key);
    return parse(Holder{key, name, source, false, {}, {}}, answer);
}

QStringList program(const Project &project, Model &model)
{
    const QString file = Settings::load(project).program;
    if (file.isEmpty() || !QFileInfo::exists(project.path(file)))
        return {};
    QStringList parts;
    QByteArray seen = PROGRAM_PROMPT;
    const QString kind = Pages::kindOf(file), path = project.path(file);
    try {
        if (kind == "tex" || kind == "testo") {
            const QString text = kind == "tex" ? texsource::body(files::read(path))
                                               : Pages::read(path, project.path("build/lavori/concetti/programma"), project.root()).text;
            parts << "THE PROGRAM\n" + text;
            seen += text.toUtf8();
        } else if (kind == "pagine") {
            const Pages pages = Pages::read(path, project.path("build/lavori/concetti/programma"));
            for (int p = 0; p < pages.count(); ++p) {
                parts << QStringLiteral("P%1").arg(p + 1) << pages.full.value(p);
                QFile f(pages.full.value(p));
                if (f.open(QIODevice::ReadOnly))
                    seen += f.readAll();
            }
        } else {
            return {};
        }
    } catch (const std::runtime_error &) {           // un programma che non si legge: si va avanti senza
        return {};
    }
    const QString cache = project.path("build/lavori/concetti/programma-" + hashOf(seen) + ".json");
    QJsonObject answer = QJsonDocument::fromJson(files::read(cache).toUtf8()).object();
    if (answer.value("topics").toArray().isEmpty()) {
        try {
            answer = Model::json(model.ask("program", QString::fromUtf8(PROGRAM_PROMPT), parts, "programma")).toObject();
        } catch (const LimitReached &) {
            throw;
        } catch (const Stopped &) {
            throw;
        } catch (const std::exception &) {
            answer = {};
        }
        if (!answer.value("topics").toArray().isEmpty())
            files::write(cache, QString::fromUtf8(QJsonDocument(answer).toJson()));
    }
    QStringList out;
    for (const QJsonValue &v : answer.value("topics").toArray()) {
        const QJsonObject t = v.toObject();
        if (!t.value("title").toString().trimmed().isEmpty())
            out << QStringLiteral("%1. %2: %3").arg(out.size() + 1).arg(t.value("title").toString().trimmed(), t.value("what").toString().trimmed());
    }
    return out;
}

QJsonObject map(Model &model, const QList<Holder> &course, const QList<Holder> &fresh, bool byTopic, QString *failure, const QString &previous,
                const QStringList &program, const QHash<QString, QString> &oldOf, const QHash<QString, QString> &versionOf)
{
    QStringList request;
    if (!program.isEmpty())
        request << "THE COURSE PROGRAM (the order the course follows)" << program << QString();
    request << QStringLiteral("THE COURSE, BY %1").arg(byTopic ? "TOPICS" : "LECTURES");
    for (const Holder &h : course) {
        request << QStringLiteral("UNIT %1: %2").arg(h.key, h.name);
        for (const Concept &c : h.concepts)
            request << QStringLiteral("- %1 %2: %3").arg(c.id, c.title, c.what)
                           + (oldOf.contains(c.id) ? QStringLiteral(" [old version of «%1»]").arg(oldOf.value(c.id)) : QString());
    }
    if (course.isEmpty())
        request << "(no units yet)";
    request << QString() << "THE NEW MATERIAL";
    QSet<QString> fresh_ids, all_ids;
    for (const Holder &h : course)
        for (const Concept &c : h.concepts)
            all_ids.insert(c.id);
    for (const Holder &h : fresh) {
        request << QStringLiteral("SOURCE %1: %2").arg(h.key, h.name)
                       + (versionOf.contains(h.key) ? QStringLiteral(" (NEW VERSION of «%1», which the course already used)").arg(versionOf.value(h.key)) : QString());
        for (const Concept &c : h.concepts) {
            request << QStringLiteral("- %1 %2: %3").arg(c.id, c.title, c.what);
            fresh_ids.insert(c.id);
            all_ids.insert(c.id);
        }
    }
    // la risposta torna se ogni concetto nuovo ha un posto solo, e gli id esistono; altrimenti si chiede di nuovo, dicendo che cosa
    auto check = [&](const QJsonObject &answer) -> QString {
        QHash<QString, int> placed;
        for (const char *part : {"place", "skip"})
            for (const QJsonValue &e : answer.value(part).toArray())
                for (const QJsonValue &id : e.toObject().value("concepts").toArray())
                    ++placed[id.toString()];
        QStringList wrong;
        for (const QString &id : std::as_const(fresh_ids))
            if (placed.value(id) != 1)
                wrong << id;
        for (const QJsonValue &s : answer.value("shared").toArray())
            for (const QJsonValue &id : s.toObject().value("items").toArray())
                if (!all_ids.contains(id.toString()))
                    wrong << id.toString();
        if (answer.value("place").toArray().isEmpty() && !fresh_ids.isEmpty())
            return QStringLiteral("no place");
        return wrong.isEmpty() ? QString() : QStringLiteral("these ids are missing, repeated or unknown: %1").arg(wrong.join(", "));
    };
    QJsonObject answer;
    QString problem;
    for (int attempt = 0; attempt < 2; ++attempt) {
        QStringList parts{request.join('\n')};
        if (!previous.isEmpty())
            parts << "YOUR PREVIOUS MAP, WITH THE USER'S DECISIONS AND INSTRUCTIONS (they win over your own reading; what they do not mention stays as before)\n" + previous;
        if (!problem.isEmpty())
            parts << QStringLiteral("Your previous answer did not hold: %1. Answer again, with every new concept in exactly one entry of place or skip.").arg(problem);
        const QString reply = model.ask("map", QString::fromUtf8(MAP_PROMPT), parts, "mappa");
        try {
            answer = Model::json(reply).toObject();
        } catch (const std::exception &) {
            answer = {};
        }
        problem = answer.isEmpty() ? QStringLiteral("not a JSON object") : check(answer);
        if (problem.isEmpty())
            return answer;
    }
    if (failure)
        *failure = QStringLiteral("la mappa dei concetti non torna (%1)").arg(problem);
    return answer;
}

QJsonObject Survey::toJson() const
{
    auto holders = [](const QList<Holder> &list) {
        QJsonArray out;
        for (const Holder &h : list) {
            QJsonArray concepts;
            for (const Concept &c : h.concepts)
                concepts.append(QJsonObject{{"id", c.id}, {"title", c.title}, {"what", c.what}, {"where", c.where}, {"from", c.from}, {"to", c.to}});
            out.append(QJsonObject{{"key", h.key}, {"name", h.name}, {"source", h.source}, {"concepts", concepts}, {"failure", h.failure}});
        }
        return out;
    };
    QJsonObject unreadJson;
    for (auto it = unread.begin(); it != unread.end(); ++it)
        unreadJson.insert(it.key(), it.value());
    return QJsonObject{{"course", holders(course)}, {"fresh", holders(fresh)}, {"known", QJsonArray::fromStringList(known)},
                       {"map", map}, {"failure", failure}, {"unread", unreadJson}, {"cost", cost}};
}

Survey survey(const Project &project, const QString &quality, const QStringList &files, JobControl *control, const QString &previous,
              const QHash<QString, QString> &versions)
{
    Survey out;
    Model model(quality, project.root(), control);
    const bool byTopic = Settings::load(project).byTopic();
    const QLocale italian(QLocale::Italian);
    // che cosa leggere: le lezioni del corso, e di ogni fonte ciò che il corso non contiene già tale e quale
    struct Job {
        QString key, name, source, text;
        Pages pages;
        bool course = false, isPages = false;
    };
    QList<Job> jobs;
    QHash<QString, QString> lessonName;
    const QList<Lesson> lessons = project.lessons();
    for (qsizetype i = 0; i < lessons.size(); ++i) {
        const QString key = QStringLiteral("L%1").arg(byTopic ? int(i + 1) : lessons[i].number);
        const QString name = byTopic ? QStringLiteral("Argomento %1 · %2").arg(i + 1).arg(lessons[i].title)
                                     : QStringLiteral("Lezione %1 · %2").arg(lessons[i].number).arg(lessons[i].title);
        lessonName.insert(lessons[i].file, name);
        jobs << Job{key, name, lessons[i].file, files::read(project.path(lessons[i].file)), {}, true, false};
    }
    int letter = 0;
    auto nextKey = [&] {
        QString key;
        for (int n = letter++; ; n = n / 26 - 1) {
            key.prepend(QChar('A' + n % 26));
            if (n < 26)
                break;
        }
        return key;
    };
    for (const QString &file : files) {
        const QString path = project.path(file), base = QFileInfo(file).completeBaseName(), kind = Pages::kindOf(file);
        try {
            if (kind == "tex") {
                const QString document = files::read(path);
                const QList<newlesson::TexLecture> lectures = newlesson::texLectures(project, file);
                if (lectures.isEmpty()) {
                    jobs << Job{nextKey(), base, file, textOf(project, file), {}, false, false};
                    continue;
                }
                for (const newlesson::TexLecture &t : lectures) {
                    const QString name = QStringLiteral("%1 · %2%3").arg(base, italian.toString(t.lesson.date, "d MMMM"),
                                                                         t.lesson.nth > 1 ? QStringLiteral(" (la %1ª)").arg(t.lesson.nth) : QString());
                    if (!t.in.isEmpty())
                        out.known << QStringLiteral("%1: già nel corso, tale e quale (%2)").arg(name, lessonName.value(t.in));
                    else
                        jobs << Job{nextKey(), name, t.spec, textOf(project, t.spec), {}, false, false};
                }
            } else if (kind == "testo") {
                jobs << Job{nextKey(), base, file, textOf(project, file), {}, false, false};
            } else if (kind == "pagine") {
                QFile f(path);
                if (!f.open(QIODevice::ReadOnly))
                    throw std::runtime_error("non riesco ad aprire il file");
                Job job{nextKey(), base, file, {}, {}, false, true};
                job.pages = Pages::read(path, project.path("build/lavori/converti/" + hashOf(f.readAll()).left(12) + "/pagine"));
                jobs << job;
            }
        } catch (const std::exception &e) {            // un file che non si legge resta fuori, gli altri vanno avanti
            out.unread.insert(file, QString::fromUtf8(e.what()));
        }
    }
    // tutti insieme (Model ne fa girare al più PARALLEL)
    QList<Holder> read(jobs.size());
    std::vector<std::future<void>> running;
    std::atomic<int> done{0};
    for (qsizetype i = 0; i < jobs.size(); ++i)
        running.push_back(std::async(std::launch::async, [&, i] {
            const Job &j = jobs[i];
            try {
                read[i] = j.isPages ? fromPages(project, model, j.key, j.name, j.source, j.pages)
                                    : fromText(project, model, j.key, j.name, j.source, j.text, j.course);
            } catch (const Stopped &) {
                read[i] = Holder{j.key, j.name, j.source, j.course, {}, QStringLiteral("fermato")};
            } catch (const std::exception &e) {
                read[i] = Holder{j.key, j.name, j.source, j.course, {}, QString::fromUtf8(e.what())};
            }
            if (control)
                control->progress(0.85 * ++done / jobs.size(), QStringLiteral("leggo i concetti: %1").arg(j.name));
        }));
    for (auto &r : running)
        r.get();
    if (control)
        control->check();
    // una fonte nuova senza concetti resta fuori (con tutte le lezioni del suo .tex: il file è uno), le altre vanno avanti;
    // una lezione del corso che non si legge ferma la mappa, che senza di lei metterebbe le cose nel posto sbagliato
    for (const Holder &h : std::as_const(read))
        if (!h.course && !h.failure.isEmpty()) {
            const QString file = texsource::parseSpec(h.source).path;
            out.unread.insert(file, out.unread.contains(file) ? out.unread.value(file) + "; " + h.failure : h.failure);
        }
    for (const Holder &h : std::as_const(read)) {
        if (h.course) {
            if (!h.failure.isEmpty())
                out.failure += QStringLiteral("%1: %2. ").arg(h.name, h.failure);
            out.course << h;
        } else if (!out.unread.contains(texsource::parseSpec(h.source).path)) {
            out.fresh << h;
        }
    }
    auto limited = [control] {                         // il limite, o la rete che non torna: un motivo solo, non uno per file
        return control->pausedForConnection() ? QStringLiteral("Manca la connessione a internet: riprova quando torna. I concetti già letti restano.")
                                              : QStringLiteral("Limite di utilizzo di Claude raggiunto: si può riprendere %1. I concetti già letti restano.")
                                                    .arg(Model::when(control->pausedUntil()));
    };
    if (control && control->pausedUntil().isValid())
        out.failure = limited();
    if (!out.fresh.isEmpty() && out.failure.isEmpty()) {
        if (control)
            control->progress(0.9, QStringLiteral("cerco le intersezioni"));
        // le versioni nuove: quali concetti del corso vengono dalla vecchia (i blocchi che la nominano, lei o una sua figlia)
        QHash<QString, QString> oldOf, versionOf;
        if (!versions.isEmpty()) {
            const sources::Map family = sources::map(project, byTopic);
            QHash<QString, QString> nameOfBare;        // il nome nudo di una fonte della famiglia vecchia → il nome della versione
            for (auto it = versions.begin(); it != versions.end(); ++it) {
                const QString name = QFileInfo(it.key()).completeBaseName();
                for (const sources::Original &o : family.originals)
                    if (o.file == it.value()) {
                        nameOfBare.insert(files::bare(o.name), name);
                        for (int c : o.children)
                            nameOfBare.insert(files::bare(family.children[c].name), name);
                    }
                for (const Holder &h : std::as_const(out.fresh))
                    if (texsource::parseSpec(h.source).path == it.key())
                        versionOf.insert(h.key, name);
            }
            static const QRegularExpression marker(R"(^% @L\d+\.\d+ · (.+?)(?: (?:pp?\.|r\.)\s*[\d-]+)?\s*$)");
            for (const Holder &h : std::as_const(out.course)) {
                const QStringList lines = files::read(project.path(h.source)).split('\n');
                QStringList from(lines.size());        // di ogni riga, la versione vecchia da cui viene il suo blocco (vuoto: altro)
                QString now;
                for (qsizetype i = 0; i < lines.size(); ++i) {
                    if (const auto m = marker.match(lines[i]); m.hasMatch())
                        now = nameOfBare.value(files::bare(m.captured(1)));
                    from[i] = now;
                }
                for (const Concept &c : h.concepts)
                    for (int l = qMax(1, c.from); l <= qMin(int(lines.size()), qMax(c.from, c.to)); ++l)
                        if (!from[l - 1].isEmpty()) {
                            oldOf.insert(c.id, from[l - 1]);
                            break;
                        }
            }
        }
        QString failure;
        try {
            out.map = map(model, out.course, out.fresh, byTopic, &failure, previous, program(project, model), oldOf, versionOf);
        } catch (const LimitPause &) {
            failure = limited();
        }
        out.failure = failure;
    }
    out.cost = model.cost();
    files::write(project.path("build/lavori/concetti/ultima-mappa.json"), QString::fromUtf8(QJsonDocument(out.toJson()).toJson()));
    return out;
}

}
