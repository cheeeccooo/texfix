#include "core/Settings.h"

#include "core/Files.h"
#include "core/Tools.h"

#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMutex>
#include <QRegularExpression>

namespace tx {

namespace {
QString Settings::*member(const QString &key)
{
    if (key == "scrittura")
        return &Settings::writing;
    if (key == "qualita")
        return &Settings::quality;
    if (key == "figure_scansioni")
        return &Settings::scanFigures;
    if (key == "figure_tex")
        return &Settings::texFigures;
    if (key == "impaginazione")
        return &Settings::layout;
    if (key == "date")
        return &Settings::dates;
    return nullptr;
}
const char *const KEYS[] = {"scrittura", "qualita", "figure_scansioni", "figure_tex", "impaginazione", "date"};
}

QList<Settings::Choice> Settings::choices(const QString &key)
{
    if (key == "scrittura")
        return {{"studio", "Da studiare"}, {"fedele", "Fedele"}};
    if (key == "qualita")
        return {{"veloce", "Veloce"}, {"bilanciata", "Bilanciata"}, {"massima", "Massima"}};
    if (key == "figure_scansioni")
        return {{"ridisegna", "Ridisegna"}, {"ritaglia", "Ritaglia dalla fonte"}};
    if (key == "figure_tex")
        return {{"tieni", "Tieni il codice"}, {"ridisegna", "Ridisegna"}};
    if (key == "impaginazione")
        return {{"da_sola", "Da sola"}, {"a_richiesta", "Quando lo chiedo"}};
    if (key == "date")
        return {{"si", "Sì"}, {"no", "No"}};
    return {};
}

QString Settings::value(const QString &key) const
{
    const auto m = member(key);
    return m ? this->*m : QString();
}

bool Settings::setValue(const QString &key, const QString &value)
{
    const auto m = member(key);
    if (!m)
        return false;
    for (const Choice &choice : choices(key)) {
        if (choice.value == value) {
            this->*m = value;
            return true;
        }
    }
    return false;
}

Settings Settings::load(const Project &project)
{
    Settings s;
    const QJsonObject root = files::readObject(project.path(Project::STATE));
    const QJsonObject choices = root.value("impostazioni").toObject();
    for (const char *key : KEYS)
        s.setValue(key, choices.value(QLatin1String(key)).toString());   // un valore sconosciuto lascia il predefinito
    s.profile = rules::Profile::parse(files::read(project.path(Project::PROFILE)));
    s.style = root.value("stile").toString();
    s.program = root.value("programma").toString();
    for (const QJsonValue &name : root.value("pacchetti").toArray())
        s.packages << name.toString();
    for (const QJsonValue &line : root.value("macro_portate").toArray())
        s.carried << line.toString();
    return s;
}

bool Settings::save(const Project &project) const
{
    QJsonObject choices;
    for (const char *key : KEYS)
        choices.insert(QLatin1String(key), value(key));
    QJsonObject root{{"formato", Project::FORMAT}, {"impostazioni", choices}};
    if (!style.isEmpty())
        root.insert("stile", style);
    if (!program.isEmpty())
        root.insert("programma", program);
    if (!packages.isEmpty())
        root.insert("pacchetti", QJsonArray::fromStringList(packages));
    if (!carried.isEmpty())
        root.insert("macro_portate", QJsonArray::fromStringList(carried));
    return files::writeObject(project.path(Project::STATE), root);
}

QStringList Settings::packagesAsked(const QString &text)
{
    QStringList out;
    if (!text.contains(QLatin1String("package:")))     // la via corta: quasi nessuna lezione ne chiede
        return out;
    static const QRegularExpression asked(R"(^\s*%\s*package:\s*(.+)$)", QRegularExpression::MultilineOption);
    for (auto it = asked.globalMatch(text); it.hasNext();)
        for (const QString &name : it.next().captured(1).split(',', Qt::SkipEmptyParts))
            if (!out.contains(name.trimmed()))
                out << name.trimmed();
    return out;
}

bool Settings::askPackages(const Project &project, const QString &text)
{
    const QStringList asked = packagesAsked(text);
    if (asked.isEmpty())
        return false;
    static QMutex lock;                                // la conversione e gli agenti compilano insieme
    static QHash<QString, bool> known;                 // c'è in TeX? (kpsewhich, una volta per nome)
    const QMutexLocker locked(&lock);
    Settings saved = load(project);
    bool added = false;
    static const QRegularExpression name("^[A-Za-z][A-Za-z0-9-]*$");
    for (const QString &package : asked) {
        if (saved.packages.contains(package) || !name.match(package).hasMatch())
            continue;
        // un nome che TeX non conosce romperebbe tutto il documento: si lascia stare, l'errore resta nella lezione
        if (!known.contains(package))
            known.insert(package, !tools::run("kpsewhich", {package + ".sty"}, project.root()).text.trimmed().isEmpty());
        if (!known.value(package))
            continue;
        saved.packages << package;
        added = true;
    }
    if (added) {
        saved.save(project);
        project.complete();                            // texfix.sty con i pacchetti nuovi
    }
    return added;
}

QString Settings::packageFor(const QString &name)
{
    static const QHash<QString, QString> known{{"circuitikz", "circuitikz"}, {"tikzcd", "tikz-cd"}, {"toprule", "booktabs"},
                                               {"midrule", "booktabs"}, {"bottomrule", "booktabs"}, {"cmidrule", "booktabs"},
                                               {"tabularx", "tabularx"}, {"longtable", "longtable"}, {"multicols", "multicol"},
                                               {"wrapfigure", "wrapfig"}, {"subfigure", "subcaption"}, {"forest", "forest"}};
    return known.value(name);
}

}
