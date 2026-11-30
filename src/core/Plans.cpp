#include "core/Plans.h"

#include "core/Files.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>

namespace tx::plans {

namespace {
QString dir(const Project &project, const QString &id) { return project.path("salvataggi/lavori/" + id); }
}

QList<Info> open(const Project &project)
{
    QList<Info> out;
    for (const QString &id : QDir(project.path("salvataggi/lavori")).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
        const QJsonObject plan = load(project, id);
        if (!plan.isEmpty())
            out << Info{id, plan.value("titolo").toString(), plan.value("stato").toString()};
    }
    return out;
}

QJsonObject load(const Project &project, const QString &id)
{
    return files::readObject(dir(project, id) + "/piano.json");
}

bool save(const Project &project, const QString &id, const QJsonObject &plan)
{
    return files::writeObject(dir(project, id) + "/piano.json", plan);
}

QString create(const Project &project, const QJsonObject &delivered, QString *error)
{
    QJsonArray sections;
    int items = 0;
    for (const QJsonValue &s : delivered.value("sezioni").toArray()) {
        QJsonArray entries;
        for (const QJsonValue &v : s.toObject().value("voci").toArray()) {
            const QString text = v.isString() ? v.toString() : v.toObject().value("testo").toString();
            if (!text.trimmed().isEmpty())
                entries.append(QJsonObject{{"testo", text.trimmed()}, {"fare", true}, {"nota", ""}});
        }
        items += entries.size();
        if (!entries.isEmpty())
            sections.append(QJsonObject{{"titolo", s.toObject().value("titolo").toString()}, {"voci", entries}});
    }
    if (delivered.value("titolo").toString().trimmed().isEmpty() || items == 0) {
        if (error)
            *error = QStringLiteral("Un piano ha un titolo e almeno una sezione con una voce.");
        return {};
    }
    QJsonArray questions;
    for (const QJsonValue &q : delivered.value("domande").toArray())
        if (!q.toObject().value("testo").toString().isEmpty())
            questions.append(QJsonObject{{"testo", q.toObject().value("testo")}, {"opzioni", q.toObject().value("opzioni").toArray()}, {"risposta", ""}});
    const QString id = newId(project);
    save(project, id, QJsonObject{{"titolo", delivered.value("titolo").toString().trimmed()}, {"riepilogo", delivered.value("riepilogo").toString()},
                                  {"stato", "piano"}, {"sezioni", sections}, {"domande", questions}, {"commento", ""}});
    return id;
}

QString newId(const Project &project)
{
    QString id = QDateTime::currentDateTime().toString("yyyyMMdd-HHmmss");
    while (QFileInfo::exists(dir(project, id)))
        id += 'b';
    return id;
}

void discard(const Project &project, const QString &id)
{
    if (!id.isEmpty())
        QDir(dir(project, id)).removeRecursively();
}

bool hasInstructions(const QJsonObject &plan)
{
    if (!plan.value("commento").toString().trimmed().isEmpty() || !plan.value("nota_scaletta").toString().trimmed().isEmpty())
        return true;
    for (const QJsonValue &s : plan.value("sezioni").toArray())
        for (const QJsonValue &v : s.toObject().value("voci").toArray())
            if (!v.toObject().value("nota").toString().trimmed().isEmpty())
                return true;
    // il piano dei concetti: un'istruzione sotto una destinazione, una versione da smistare come materiale nuovo
    for (const QJsonValue &d : plan.value("destinazioni").toArray())
        if (!d.toObject().value("nota").toString().trimmed().isEmpty())
            return true;
    // una versione nuova letta in un modo (al posto della vecchia, o come materiale a sé) e ora voluta nell'altro: la mappa si
    // rifà (saltarla no: «Avvia» la lascia in arrivo)
    for (const QJsonValue &v : plan.value("versioni").toArray()) {
        const QString value = v.toObject().value("valore").toString();
        if (value != "salta" && value != v.toObject().value("letta").toString("porta"))
            return true;
    }
    for (const QJsonValue &u : plan.value("uniti").toArray())             // il primo passo: una scelta diversa da quella proposta
        if (u.toObject().value("valore") != u.toObject().value("proposta"))
            return true;
    if (!plan.value("nota_uniti").toString().trimmed().isEmpty())
        return true;
    for (const QJsonValue &s : plan.value("salta").toArray())             // una parte da saltare che l'utente tiene
        if (!s.toObject().value("tieni").toArray().isEmpty())
            return true;
    return false;
}

QString markdown(const QJsonObject &plan)
{
    QStringList lines{"## " + plan.value("titolo").toString(), QString()};
    if (!plan.value("riepilogo").toString().isEmpty())
        lines << plan.value("riepilogo").toString() << QString();
    for (const QJsonValue &s : plan.value("sezioni").toArray()) {
        lines << "### " + s.toObject().value("titolo").toString() << QString();
        for (const QJsonValue &v : s.toObject().value("voci").toArray()) {
            const QJsonObject entry = v.toObject();
            lines << QStringLiteral("- [%1] %2").arg(entry.value("fare").toBool() ? "x" : " ", entry.value("testo").toString());
            if (!entry.value("nota").toString().trimmed().isEmpty())
                lines << "  ↳ " + entry.value("nota").toString().trimmed();
        }
        lines << QString();
    }
    for (const QJsonValue &q : plan.value("domande").toArray())
        lines << QStringLiteral("- %1 **%2**").arg(q.toObject().value("testo").toString(),
                                                    q.toObject().value("risposta").toString().isEmpty() ? QStringLiteral("(senza risposta)") : q.toObject().value("risposta").toString());
    if (!plan.value("commento").toString().trimmed().isEmpty())
        lines << QString() << "Commento: " + plan.value("commento").toString().trimmed();
    return lines.join('\n').trimmed() + '\n';
}

QString taskMessage(const QJsonObject &plan, int section)
{
    const QJsonObject s = plan.value("sezioni").toArray().at(section).toObject();
    QStringList entries;
    for (const QJsonValue &v : s.value("voci").toArray()) {
        const QJsonObject entry = v.toObject();
        if (!entry.value("fare").toBool())
            continue;
        entries << "- " + entry.value("testo").toString();
        if (!entry.value("nota").toString().trimmed().isEmpty())
            entries << "  ↳ " + entry.value("nota").toString().trimmed();
    }
    return QStringLiteral("Esegui la tua parte del piano «%1», che l'utente ha letto e approvato. Il piano intero, per capire che cosa fanno "
                          "gli altri compiti (le voci con [x] si fanno, quelle con [ ] no; le risposte alle domande valgono):\n\n%2\n"
                          "LA TUA PARTE: «%3»\n%4\n\nFai solo questa parte. Quando ogni lezione che hai toccato compila pulita, il tuo ultimo "
                          "messaggio è l'esito della tua parte.")
        .arg(plan.value("titolo").toString(), markdown(plan), s.value("titolo").toString(), entries.join('\n'));
}

QString reviseMessage(const QString &id, const QJsonObject &plan)
{
    return QStringLiteral("Rivedi il piano del lavoro «%1» seguendo le mie istruzioni (le righe con ↳ sotto le voci, e il commento), poi "
                          "consegnalo di nuovo con consegna_piano indicando lavoro: %1. Non eseguire ancora niente.\n\n%2").arg(id, markdown(plan));
}

QString archive(const Project &project, const QString &id)
{
    const QJsonObject plan = load(project, id);
    if (plan.isEmpty())
        return {};
    QString title = plan.value("titolo").toString();
    title.replace('/', '-').remove(':');
    const QString file = files::freeName(project.path(QStringLiteral("salvataggi/esiti/%1 — %2.md").arg(QDateTime::currentDateTime().toString("yyyy-MM-dd HH.mm"), title)));
    files::write(file, QStringLiteral("# %1\n\n%2\n\n---\n\nIl piano seguito:\n\n%3").arg(plan.value("titolo").toString(), plan.value("esito").toString().trimmed(), markdown(plan)));
    discard(project, id);
    return file;
}


bool setEntry(const Project &project, const QString &id, int section, int entry, const QString &key, const QJsonValue &value)
{
    QJsonObject plan = load(project, id);
    QJsonArray sections = plan.value("sezioni").toArray();
    QJsonObject s = sections.at(section).toObject();
    QJsonArray entries = s.value("voci").toArray();
    if ((key != "fare" && key != "nota") || entry < 0 || entry >= entries.size())
        return false;
    QJsonObject e = entries.at(entry).toObject();
    e[key] = value;
    entries[entry] = e;
    s["voci"] = entries;
    sections[section] = s;
    plan["sezioni"] = sections;
    return save(project, id, plan);
}

bool setAnswer(const Project &project, const QString &id, int question, const QString &answer)
{
    QJsonObject plan = load(project, id);
    QJsonArray questions = plan.value("domande").toArray();
    QJsonObject q = questions.at(question).toObject();
    if (!q.value("opzioni").toArray().contains(answer))
        return false;
    q["risposta"] = answer;
    questions[question] = q;
    plan["domande"] = questions;
    return save(project, id, plan);
}

bool setOrder(const Project &project, const QString &id, bool keep)
{
    QJsonObject plan = load(project, id);
    if (!plan.contains("ordine"))
        return false;
    QJsonObject order = plan.value("ordine").toObject();
    order["valore"] = keep;
    plan["ordine"] = order;
    return save(project, id, plan);
}

bool setText(const Project &project, const QString &id, const QString &key, const QString &text)
{
    QJsonObject plan = load(project, id);
    if (plan.isEmpty() || (key != "commento" && key != "nota_scaletta"))
        return false;
    plan[key] = text;
    return save(project, id, plan);
}

}
