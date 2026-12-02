#pragma once
#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>

namespace tx {

// Una lezione: un file di src/ richiamato dal documento.
struct Lesson {
    QString file;                          // «src/src3.tex», relativo alla radice
    int number = 0;                        // da \lezione{N}{data}; 0 se non c'è
    QString date;
    QString title;                         // il primo \section
};

// Un progetto di appunti: una cartella che si legge e si compila anche senza Texfix (`latexmk` dalla radice).
//   main.tex            il documento: preambolo, e gli \input delle lezioni
//   texfix.sty          ciò che Texfix aggiunge al documento; lo scrive il programma, per intero
//   .latexmkrc          creato se manca; quello dell'utente non si tocca
//   src/ imgs/          le lezioni e le loro immagini
//   fonti/coda|usate/   le fonti da convertire e quelle già usate
//   docs/               documenti di consultazione dell'utente: nessuno li cambia
//   salvataggi/         ciò che Texfix ricorda del progetto; progetto.json dice che la cartella è un progetto
//   build/              tutto ciò che si rifà
class Project {
public:
    static constexpr const char *MAIN = "main.tex";
    static constexpr const char *PACKAGE = "texfix.sty";
    // Lo stile con cui nasce un progetto, finché non se ne sceglie un altro: il documento classico, article con amsthm.
    static constexpr const char *DEFAULT_STYLE = "science_default";
    // Il profilo del progetto, la sua copia (core/Profiles). Un progetto nuovo parte dal Neutro.
    static constexpr const char *PROFILE = "salvataggi/profilo.md";
    static constexpr const char *STATE = "salvataggi/progetto.json";
    // Le fonti: in arrivo (da smistare) e usate, gli originali; i pezzi che Texfix ne ha fatto, sotto le usate.
    static constexpr const char *QUEUE = "fonti/coda";
    static constexpr const char *USED = "fonti/usate";
    static constexpr const char *PIECES = "fonti/usate/pezzi";
    static QString queued(const QString &name) { return QString::fromLatin1(QUEUE) + '/' + name; }   // «fonti/coda/<nome>»
    static bool isQueued(const QString &rel) { return rel.startsWith(QString::fromLatin1(QUEUE) + '/'); }
    static bool isUsed(const QString &rel) { return rel.startsWith(QString::fromLatin1(USED) + '/'); }
    // Il formato dei progetti di questa Texfix: gli argomenti con le lezioni dentro. Un progetto di un altro formato (quelli
    // di prima) non si apre: niente si converte da sé.
    static constexpr int FORMAT = 2;

    Project() = default;
    explicit Project(const QString &root);

    bool isValid() const { return !m_root.isEmpty(); }
    const QString &root() const { return m_root; }
    QString name() const;
    QString path(const QString &relative) const { return m_root + '/' + relative; }
    QString relative(const QString &absolute) const;

    static bool isProject(const QString &dir);
    // Se la cartella è un progetto che questa Texfix non apre (un altro formato), il perché; altrimenti vuoto.
    static QString incompatible(const QString &dir);
    // I file di una cartella che sta per diventare un progetto (relativi, senza i nascosti, in ordine), ognuno con dove
    // lo si propone: «coda» ciò che Texfix sa leggere (Pages::kindOf), «docs» il resto; ciò che è già in docs/ o in
    // fonti/coda/ resta lì.
    static QList<std::pair<QString, QString>> loose(const QString &dir);
    // Una cartella diventa un progetto intero, con lo stile di partenza e il profilo Neutro. Vuota (o che ancora non c'è), o con dei file: placement dice dove va
    // ognuno, «coda» (in arrivo: fonti/coda/, un nome già preso diventa «nome (2)»), «docs» (da consultare, con le sue
    // cartelle) o «lascia»; senza placement una cartella con dei file non si tocca. I file nascosti restano dove sono, e
    // le cartelle che restano vuote si tolgono. Vuoto se è andata; altrimenti il perché. moved: che cosa ha spostato.
    // style: il .sty dello stile scelto (della libreria: con accanto la sua descrizione); vuoto, quello di partenza.
    static QString create(const QString &dir, const QHash<QString, QString> &placement = {}, QStringList *moved = nullptr,
                          const QString &style = {});
    // Aggiunge ciò che manca (cartelle, main.tex, .latexmkrc, il repository) senza toccare ciò che c'è, e riscrive
    // texfix.sty se non è quello di questa versione. Restituisce che cosa ha aggiunto.
    QStringList complete() const;
    // Il testo di texfix.sty: lo stile del progetto e ciò che è di Texfix (\lezione stampa solo la data, se c'è: il numero
    // di lezione non dice niente dentro un argomento).
    // Il .latexmkrc che Texfix scrive in un progetto nuovo: se è ancora quello, le lezioni si misurano con pdflatex
    // direttamente (Compiler::compileSync), senza latexmk.
    static QString defaultLatexmkrc();
    static QString packageText(const QString &style, const QStringList &packages = {}, const QStringList &carried = {});

    // Le lezioni sono una regola sola: gli \input{src/…} non commentati dopo \begin{document} di main.tex, in
    // ordine, sempre con «.tex». Anche quelli che mancano su disco: chi li usa decide.
    QStringList inputs() const;
    static QStringList inputsOf(const QString &mainText);
    // La stessa regola per una riga: la lezione che mette (con «.tex»), o vuoto; i commenti non contano.
    static QString inputIn(QStringView line);
    // La riga di main.tex (dopo \begin{document}) con l'\input di una lezione, o -1.
    static qsizetype inputAt(const QStringList &main, const QString &lesson);
    // Toglie la riga `at` di main.tex e il \clearpage che la segue.
    static void dropInput(QStringList &main, qsizetype at);
    // Le lezioni che ci sono su disco, con numero, data e titolo letti dal file.
    QList<Lesson> lessons() const;
    static Lesson lessonOf(const QString &file, const QString &text);

    bool hasRepository() const;            // la cartella, o una sopra, è un repository git

private:
    QString m_root;
};

// Il testo di una riga senza il suo commento (un % non preceduto da \).
QStringView uncommented(QStringView line);
QString indentOf(const QString &line);      // gli spazi all'inizio della riga, per scrivere una riga nuova allo stesso rientro
// Dove si chiude il gruppo {…} che si apre in `open` (le graffe dentro bilanciate, \{ e \} non contano); -1 se non si
// apre lì o non si chiude.
qsizetype closingBrace(QStringView text, qsizetype open);
// Il contenuto del gruppo {…} che si apre in `open`, con le graffe dentro bilanciate; in *next dove finisce (-1 se non si
// chiude).
QString braced(QStringView text, qsizetype open, qsizetype *next = nullptr);
// Quanto resta aperto in un pezzo di LaTeX, fuori dai commenti: le graffe ({ meno }, \{ e \} non contano) e gli ambienti
// (\begin meno \end; solo quelli nominati, o tutti). Negativo se ne chiude di più. L'unico modo di contarli.
int braceBalance(QStringView text);
int environmentBalance(QStringView text, const QStringList &names = {});
// I comandi di struttura di una riga, fuori dai commenti e a inizio riga: l'unica lettura di \lezione, \section,
// \subsection e \approfondimento (Project, Course, Compiler, TexSource, NewLesson, Sort).
struct LessonMark {                        // \lezione{N}{data}
    bool found = false;
    QString number, date;                  // come sono scritti: il numero può mancare, la data è «gg/mm/aaaa» o niente
    qsizetype start = 0, length = 0;       // dove sta il comando nella riga (il rientro prima resta)
};
LessonMark lessonIn(QStringView line);
struct Heading {                           // \section o \subsection, con o senza asterisco e titolo corto
    bool found = false, starred = false;
    QString title;                         // fra graffe bilanciate; vuoto se non si chiude sulla riga
    qsizetype open = -1;                   // dove si apre la graffa del titolo
};
Heading headingIn(QStringView line, const QString &command = QStringLiteral("section"));
bool isHeading(QStringView line);           // \section, \subsection o \subsubsection
QString deepeningIn(QStringView line);     // il titolo di un \approfondimento; nullo se la riga non lo è

}

namespace tx::fileops {
// Rinomina un file del progetto (percorsi relativi). Se è una lezione, il documento la segue: il suo \input cambia
// nome. Vuoto se è andata; altrimenti il perché.
QString rename(const Project &project, const QString &file, const QString &newName);
// Una copia accanto all'originale, «nome (2).tex». Restituisce il file nuovo (vuoto se non è andata).
QString duplicate(const Project &project, const QString &file);
// Nel Cestino. Una lezione esce anche dal documento.
QString trash(const Project &project, const QString &file);
}
