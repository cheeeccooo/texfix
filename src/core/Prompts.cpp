#include "core/Prompts.h"
#include <QJsonArray>
#include "core/Plans.h"

#include "core/Rules.h"

#include <QFileInfo>

namespace tx::prompts {

QString outline()
{
    return QStringLiteral(
        R"(You plan the conversion of scanned handwritten university lecture notes (Italian) into LaTeX. You get a thumbnail of every page, labelled P1..Pn.
Return only a JSON object:
{"title": "<Italian title for the lecture's \\section, at most 40 characters: the topic, never 'Lezione del ...'>",
 "date": "<the lecture's date as GG/MM/AAAA, from the first date written on the pages; empty if none>",
 "lesson": "<the lecture's number if written on the pages (\"Lezione 3\", \"Lez. 3\"), digits only; empty if none>",
 "skip": [{"page": k, "why": "..."}],
 "chunks": [{"pages": [k, ...], "subsections": ["<titles of the \\subsection that start in this chunk>"]}]}
Rules:
- Chunks are consecutive pages, 3 to 5 pages each (fewer only for the last one).
- Never cut a unit across chunks: a definition or theorem with its proof, an example or exercise with its solution, a figure with the text that explains it. If a unit spans pages, keep those pages in one chunk, even if it grows to 6.
- Every page is in exactly one chunk or in skip. Skip only blank pages.
- Subsection titles: short, Italian, from the notes' headings when present, otherwise descriptive. The first chunk starts a subsection. Lecture dates written on the pages are not subsections, and no title names the lecture itself: titles say the content.)");
}

QString transcribe(const QString &file, const Settings &settings, const Style &style)
{
    const bool faithful = settings.writing == "fedele";
    const QString stem = QFileInfo(file).completeBaseName();
    const QStringList envs = style.boxes();
    const QString figure = style.figureWrapper();

    QString p = faithful
        ? QStringLiteral("You transcribe lecture notes (Italian) into LaTeX. Your output is one fragment of `%1`; the program concatenates "
                         "the fragments after a \\section it writes itself.\n\nThis is a one-to-one transcription: the author's content, "
                         "order and wording, and nothing of yours. Add no explanations, connecting sentences, conclusions, captions, "
                         "references or paragraph titles the source does not have; expand only the abbreviations needed to make a "
                         "grammatical sentence. When a step or a formula of the notes is cut off, complete it with what the mathematics "
                         "on the page requires, and nothing more.\n").arg(file)
        : QStringLiteral("You turn lecture notes (Italian) into LaTeX study notes. Your output is one fragment of `%1`; the program "
                         "concatenates the fragments after a \\section it writes itself.\n\nThe result is not a transcription: it is the "
                         "same content, in the same order, written so that a student can study from it without the notes in hand. The "
                         "EDITORIAL RULES below say how; they are binding.\n").arg(file);
    p += QStringLiteral(R"(
What the program needs (binding):
- Nothing is lost and nothing moves: every formula, step, label and remark of the notes is there, in the author's order. If a symbol is illegible, write your best reading and add a doubt.
- Errors in the notes: when the notes are wrong, write the correct version and right after it \begin{correction} ... \end{correction} (one or two sentences: what the notes say and why it does not hold). A correction you have made is NOT also listed among the doubts.
)");
    if (!faithful)
        p += QStringLiteral("- Added context goes in \\begin{addedtext} ... \\end{addedtext}, one to three sentences. Turning the notes' shorthand "
                            "into sentences is not added context and gets no mark.\n");
    p += QStringLiteral(R"(- Write \subsection{...} exactly for the titles given for your chunk, in order, where each starts. Never write \section or \subsubsection.
@DATES@
- Use only the environments and macros of the DOCUMENT STYLE below; never invent macros. \begin and \end each on a line of their own.
- Labels: \label{<prefix>:%1-c<chunk>-<word>} (prefixes @PREFIXES@: each environment's own, listed in the DOCUMENT STYLE); <chunk> is the chunk number given in the request. Refer only to labels you define in this fragment.
- The author's underlines become \textbf{...} or plain text; never \underline.
- Figures: never draw them. For each drawing or graph write exactly
    \begin{%2} % img F<k>
        \imgslot[<w>\linewidth]{F<k>}{0.6}{<short plain description>}
    \end{%2}
  with k = 1, 2, ... in this fragment and w between 0.5 and 0.95, where the figure belongs.
- No file-header comment.

Output exactly two fenced blocks and nothing else:
```json
{"units": [{"env": "<one of %3, or text>", "title": "...", "page": <k>}],
 "figures": [{"id": "F1", "page": <k>, "desc": "...", "box": [x0, y0, x1, y1]}],
 "doubts": [{"page": <k>, "what": "...", "latex": "...", "readings": [{"text": "...", "latex": "..."}, {"text": "...", "latex": "..."}]}]}
```
```latex
<the fragment>
```
"units": one entry per top-level environment of the list you open (nested ones excluded), plus "text" for significant plain passages, in order. "page" is the P number of the page. "box": the figure's position on its page as fractions 0-1, origin top-left, generous. "doubts": only what a person must decide looking at the source, nothing you could settle from the context or the mathematics. "what": the question, in Italian, at most 15 words. "latex": a short excerpt of your fragment, copied verbatim (at most one line, unique in the fragment), that contains your reading. "readings": 2 or 3 possible readings in Italian, yours first; each with "latex", the same excerpt as it would be written with that reading (for yours, identical to "latex").
)").arg(stem, figure, envs.join(", ")).replace("@PREFIXES@", style.prefixes().join(", "))
         .replace("@DATES@", settings.dates == "no"
                  ? QStringLiteral("- Lecture dates are not written: no \\lezione, and a date on the pages is neither a title nor text.")
                  : QStringLiteral("- The date that opens the notes is not written (the program writes it with \\lezione). Only where another lecture starts "
                                   "in the middle of the notes, write \\lezione{}{GG/MM/AAAA} on a line of its own: what follows is that day's lesson."));

    const QStringList sections = faithful ? QStringList{"notazione", "riquadri", "rimandi", "sorgente", "larghezza", "impaginazione"}
                                          : QStringList{"scrittura", "controlli", "aggiunte", "riquadri", "notazione", "rimandi", "sorgente",
                                                        "larghezza", "impaginazione"};
    p += QStringLiteral("\nEDITORIAL RULES\n\n") + rules::forPrompt(sections, settings.profile);
    p += QStringLiteral("\n\nDOCUMENT STYLE\n\n") + style.forPrompt();
    return p;
}

QString verify(const Settings &settings)
{
    QString p = QStringLiteral(
        R"(You check LaTeX study notes written from lecture notes against the source (pages labelled P<k>, or the source text). The LaTeX is not a literal transcription: it says the same things in complete sentences, writes out skipped steps, and may add short clarifications. Figures appear as \imgslot placeholders: only check that every drawing has one.
Report only real problems:
- "missing": content of the source that is not in the LaTeX (a formula, a step, a sentence's meaning, a remark, a whole unit);
- "wrong": something that contradicts the source or is mathematically false: a different formula, sign, index, exponent or condition; a written-out step or a clarification that is incorrect; a `correction` that is itself wrong or that "corrects" something the notes had right; an `addedtext` that states facts, names, dates or numbers not supported by the notes or by the mathematics on the page.
Do not report: rewording, expanded sentences, written-out steps and clarifications that are correct, style, choice of environment, layout, labels and references, content from pages you were told to skip. Each "what" is one short line.
Return only JSON: {"missing": [{"page": k, "what": "..."}], "wrong": [{"page": k, "what": "...", "fix": "..."}]})");
    if (settings.writing == "fedele")
        p += QStringLiteral("\nThis is a strict one-to-one transcription: also report as \"wrong\" any sentence, explanation or caption that is "
                            "not in the source (corrections of errors and completed truncated steps are allowed).");
    // ciò che il corso permette di aggiungere, e le regole in più, che valgono più di tutto: chi verifica giudica con le
    // stesse regole di chi ha scritto
    p += QStringLiteral("\nEDITORIAL RULES (what the writer was told; the rules of this course win over everything else)\n\n")
         + rules::forPrompt(settings.writing == "fedele" ? QStringList{"notazione"} : QStringList{"scrittura", "controlli", "aggiunte", "notazione"},
                            settings.profile);
    return p;
}

}

namespace tx::prompts {

QString outlineTex()
{
    return QStringLiteral(
        R"(You plan the conversion of one lecture of LaTeX study notes, written by another author, into the LaTeX of a notes project. You get the lecture's LaTeX with its line numbers (N lines in all).
Return only a JSON object:
{"title": "<Italian title for the lecture's \\section, at most 40 characters: the topic of the lecture, never 'Lezione del ...'>",
 "chunks": [{"from": <first line>, "to": <last line>, "subsections": ["<titles of the \\subsection that start in this chunk>"]}]}
Rules:
- The chunks are consecutive line ranges that cover every line from 1 to N exactly once, 120 to 300 lines each (fewer only for the last one).
- Cut only between the author's units (between subsections or paragraphs): never inside an environment (a statement with its proof, an example or exercise with its solution, a figure, an align).
- Subsection titles come from the author's \subsection titles, rephrased only when they do not say the content. Titles about the lecture itself ("Riepilogo", "Richiamo", "Lezione del ...") are not subsections: their content becomes text of the neighbouring subsection.)");
}

QString texSource(const Style &style)
{
    return QStringLiteral(R"(

THE SOURCE IS LATEX, NOT A SCAN. These rules override the ones above where they differ.
- The source is LaTeX written by another author: study notes of one lecture, given as SOURCE TEXT. There are no pages and no handwriting: wherever the rules above speak of pages or readings, read the source text; in the inventory every unit has "page": 1.
- Write it in the conventions of this project: the author's theorem-like environments become the matching environments of the DOCUMENT STYLE, the author's macros (listed, commented, at the top of the source) become the notation of this project, the author's references become references to labels you define in your fragment. Never copy the author's preamble definitions.
- The author's errors are corrected and declared as usual. A doubt is about meaning (an ambiguous statement, a formula that cannot be right), never about reading.
- FIGURES (this overrides the figure rule above): keep the author's code. For each figure of the source write
    \begin{%1}
        <the author's tikzpicture or circuitikz environment, the same drawing>
    \end{%1}
  without the author's \begin{figure}, \centering and \caption wrappers (a caption the text needs stays as a caption after the drawing). A circuit declares `% package: circuitikz` on its own line inside the tikzpicture, and anything else that needs a package the document does not load (a table with \toprule: booktabs) declares it the same way inside itself. Do not redraw or simplify the drawing. Never write \imgslot, and leave "figures" empty in the inventory.)").arg(style.figureWrapper());
}

QString texVerify()
{
    return QStringLiteral("\nThe source is the LaTeX text above (another author's notes), not scans: compare the transcription with that text. Its "
                          "figures are kept as the author's code: only check that every figure of the source is there.");
}

}

namespace tx::prompts {
QString title()
{
    return QStringLiteral("You get the beginning of the LaTeX notes of one university lecture (Italian). Return only a JSON object: "
                          "{\"title\": \"<Italian title for the lecture's \\\\section, at most 40 characters: the topic, never 'Lezione del ...'>\"}");
}

// --- Lo smistamento per concetti (core/Concepts): la lettura, il primo passo, la mappa, il programma del corso. I testi
// entrano nelle impronte di ciò che si tiene: cambiarli rifà le letture.
namespace {
const char *const READ_PROMPT =
    R"(You read study material of a university course (usually in Italian): one lecture, one document or some pages. List its CONCEPTS: the units of content a student studies one at a time, such as a definition, a theorem with its proof, a derivation, a circuit with its analysis, a worked example, an exercise. Start from the sections of the material; split a section when it treats two different things, keep together what is one thing.
Only the content counts: ignore layout and style (spacing, colours, boxes, environments, macros, preamble, comments) and administrative notes.
Return only a JSON object:
{"concepts": [{"title": "<Italian, at most 8 words, plain words without formulas or symbols>", "what": "<Italian prose, one or two sentences, the way a good teacher would say it: what the passage explains or does and with what (the circuit, the result, the example); concise but natural, not telegraphic; a formula only when it is the point, in LaTeX between $...$>", "where": "<Italian: the section it belongs to>", "from": <first line, or page>, "to": <last line, or page>}]}
Concepts in reading order; every part of the material belongs to one of them.)";

const char *const UNITE_PROMPT =
    R"(You gather the concepts of several new sources of a university course (usually in Italian) into UNIFIED CONCEPTS. A concept is a unit of content (a definition, a derivation, a circuit with its analysis, an example, an exercise), with an id like A.4 (source A, concept 4) and, when known, the date the lecture explained it.
A unified concept is one thing a student studies: it gathers the versions of the same concept from different sources (the same definition, derivation, circuit, example), even with other words or another depth; not when one only uses or continues the other. Distinct concepts of one source stay distinct unified concepts.
For each unified concept: "name" (Italian, at most 8 words, plain words without formulas), "items" (the ids), "date" (GG/MM/AAAA: the day the course explained it, from its items' dates; the earliest when they differ; empty when none has a date), and only when its items come from more than one source: "note" (Italian prose, one or two natural sentences of at most 35 words: what each version has that the others lack, how they differ; a formula only when it is the point, in LaTeX between $...$) and "proposal": "one" when a single version is enough (the versions will be merged into one, with what each adds), "both" when they are really different treatments worth keeping side by side, "skip" when none is worth keeping.
Unified concepts in the order a student should read them; every concept id in exactly one of them. The ids are only for you: never write them in "note".
Return only a JSON object: {"units": [{"name": "...", "items": ["A.1", "B.3"], "date": "...", "note": "...", "proposal": "one"}]})";

const char *const MAP_PROMPT =
    R"(You place the new material of a university course. The course is made of UNITS (topics, one file each, whose lessons go by date) whose concepts have ids like L3.2; the new material has already been gathered into UNIFIED CONCEPTS with ids like U4, each with the date the lecture explained it when known.
1. "shared": every unified concept that the course already explains (the same definition, derivation, circuit, example), even with other words or another depth; not when one only uses or continues the other. For each: "name" (Italian, at most 8 words, plain words without formulas), "items" (the unified concept and the course concepts, at least two ids), "note" (Italian prose, one or two natural sentences of at most 35 words: what one version has that the other lacks, how they differ; not telegraphic, no lists of symbols; a formula only when it is the point, in LaTeX between $...$), "proposal": "one" when a single version is enough (then "keep": the id of the version whose place should host it, preferably the course's), "both" when they are really different treatments worth keeping, "skip" when the new version adds nothing.
2. "place": where every unified concept goes: into an existing unit ("into": its key, like "L3": it completes it) or into a new unit ("into": "new", with "title", Italian, at most 40 characters, and "after": the key of the unit it should follow, or "first", chosen so that the whole course reads in the most logical order, the order of THE COURSE PROGRAM when it is given; a new unit may follow another new one: "new:<its title>"). One entry per destination; unified concepts that belong together go in the same new unit even when they come from different sources; in reading order. Inside a unit the lessons go by date: a unified concept with a date goes in the lesson of its day. A unified concept without a date that only deepens a dated lesson of the same destination (a proof, an extension, an aside the course did not explain that day) goes also in "deepen": [{"unit": "<its id>", "of": "<GG/MM/AAAA of that lesson>"}]; one without a date that stands on its own stays a lesson without a date. "why": one natural Italian sentence, at most 18 words.
3. "skip": unified concepts with nothing to keep (title pages, indexes, administrative notes), with "why".
4. "order", only when another order of the units makes the course clearly more logical (prerequisites before what uses them, the order of THE COURSE PROGRAM when it is given): the whole sequence, existing keys like "L3" and new units as "new:<their title>". Leave it out when the order is already right; never move units only to move them.
5. NEW VERSIONS. A unified concept marked [from the NEW VERSION of «X»] comes from a source that replaces an old version of itself that the course already used: the course concepts marked [old version of «X»] were written from that old version, and the new version wins on content. When a course concept from the old version says the same thing, the unified concept goes in "skip" (why: it is already in the course, unchanged); when a course concept from the old version treats the same thing differently (corrected, extended, cut, reordered), it is "shared" with that course concept, "proposal": "update", "keep": the course id, and its "place" is that course unit; when it only matches other course concepts it is shared as usual; when it is new it is placed as usual. "gone": the course concepts marked as coming from an old version that the new version no longer contains at all, [{"concepts": [course ids], "why"}]; not the ones it only says differently.
Every unified concept is in exactly one entry of "place" or "skip"; a shared one too (its place is where it would go if kept).
The ids are only for you: never write them in "note" or "why" (name the material instead, like "l'argomento sui filtri" or "gli appunti del 20 ottobre").
Return only a JSON object: {"shared": [...], "place": [{"concepts": [ids], "into": "L3" | "new", "title": "...", "after": "...", "deepen": [{"unit": "U7", "of": "05/10/2026"}], "why": "..."}], "skip": [{"concepts": [ids], "why": "..."}], "order": ["L2", "new:...", "L1"], "gone": [{"concepts": [ids], "why": "..."}]})";

const char *const PROGRAM_PROMPT =
    R"(You read the program, index or outline of a university course (usually in Italian). List its topics in the order the course follows them: one entry per topic a student studies as one chapter, with its sub-items merged into it.
Return only a JSON object: {"topics": [{"title": "<Italian, at most 8 words, plain words without formulas>", "what": "<Italian, one short sentence: what it covers>"}]})";
}

// La lettura, con o senza le date (la regola nuova cambia la domanda, e così la risposta tenuta).
QString conceptsRead(bool dates)
{
    QString p = QString::fromUtf8(READ_PROMPT);
    if (dates)
        p.replace(QStringLiteral(R"("from": <first line, or page>)"),
                  QStringLiteral(R"("date": "<GG/MM/AAAA: the day the lecture explained it, when the material says it (a date at the top or before the passage, the day of the lecture); empty when it does not>", "from": <first line, or page>)"));
    return p;
}

QString unite() { return QString::fromUtf8(UNITE_PROMPT); }
QString map() { return QString::fromUtf8(MAP_PROMPT); }
QString program() { return QString::fromUtf8(PROGRAM_PROMPT); }


// --- Errori e righe fuori misura (core/Fix): le correzioni degli errori, le riscritture delle righe.
QString fixErrors()
{
    return QStringLiteral(
        R"(You fix LaTeX compilation errors in a lecture-notes file. Each card gives the error, its line and the source around it. Return only JSON, a list of exact replacements:
[{"old": "<exact text copied from the source, unique in the file>", "new": "..."}]
Change only what the error requires. Titles of environments containing [ or ] must be wrapped as [{...}]. Never change mathematics beyond the fix. Lines starting with `% @` or containing `% img` are markers: never include them in `old`, never remove them.)");
}

QString fixRows(const Settings &settings)
{
    return QStringLiteral(
               R"(You remove Overfull/Underfull \hbox warnings from a LaTeX lecture-notes file by rewording. Each card shows the source paragraph (`src`) and the output line TeX had to stretch or overflow (`riga`).
Return only JSON: [{"card": <n>, "old": "<the whole text paragraph of the card, copied exactly>", "new": ["<variant 1>", "<variant 2>", "<variant 3>", "<variant 4>"]}]
- TeX re-breaks the whole paragraph: a change in one line moves the problem to a later line. So every variant is the whole paragraph rewritten so that ALL its lines are full.
- A line is left too empty (Underfull) when the next word does not fit on it and cannot be hyphenated; it overflows (Overfull) when a word or formula cannot be moved to the next line. Change the words around that line: a word that fits, or a longer or shorter phrase before it.
- The title of `\paragraph{…}` is printed in bold at the start of the first line: it counts as part of that line.
- Variants ordered by fidelity to the original, least invasive first, and different from each other in where the lines can break: the first one that clears the warning is kept.
- A card may list variants already tried and the line TeX still could not set with each: do not repeat them; use them to judge how much text a line holds.
- Mathematics stays identical: same formulas and symbols. You may move an inline formula into a display or split a display into align*, never change it.
- A card can be a list item (`\item …`), a `\paragraph{…}` with its text, or a box title (`\begin{…}[title]`): reword that text; a shorter or longer title is fine if it says the same.
- A card can be a display formula too wide for the line: break it into more rows (align* with & and \\, or multline*), with the same formulas.
- Never use \newpage, \linebreak, \vspace, \hspace, font-size commands or \resizebox. Keep the subject of the sentence and the connectives that introduce a formula.
- `old` must be copied exactly from src and occur once in the file. Never include marker lines (`% @…`) or figure signs (`% img …`).
)") + "\nEDITORIAL RULES\n\n" + rules::forPrompt({"larghezza", "notazione"}, settings.profile);
}


// --- Le figure (core/Figures): il disegnatore, il codice che non compila, la revisione sulla resa.
QString figure(const Settings &settings, const Style &style)
{
    return QStringLiteral(
               R"(You redraw one hand-drawn figure from lecture notes as TikZ/pgfplots code. The drawing is a quick freehand sketch: it is the conceptual basis of the figure, not a model to trace. Work out what it is meant to show, from the sketch together with the surrounding LaTeX, then draw that figure as a careful textbook illustration.
- Keep everything the sketch means: every object, axis, curve, region, point, arrow and label, and the relations between them.
- Never reproduce the imperfections of the hand: draw the ideal object. Whenever the text or the formulas say what a curve is, plot the real function (`plot[domain=..., samples=...]` or pgfplots), never a curve through points read off by eye.
- Every arrow starts from something and points at something visible. A tick, a guide line or a dot sits exactly on the place it marks. Labels use the notation of the surrounding LaTeX, touch what they name and overlap nothing.
- Circuits are drawn with `circuitikz` (`to[R, l=$R$]`, `node[ground]{}`…), never with hand-made symbols; wires horizontal and vertical.
- Do not invent content the sketch and the text do not support, and do not drop anything the sketch shows.
What the program needs (binding):
- Output only one ```latex block containing exactly one tikzpicture environment, at most %1 wide.
- The document loads TikZ and pgfplots with the libraries arrows.meta, calc, angles, quotes, intersections: no positioning, decorations, patterns or shapes. Never write \usepackage or \usetikzlibrary. If the figure needs a TikZ-based package of its own (a circuit: circuitikz), declare it with a comment line `% package: circuitikz` as the first line inside the tikzpicture.
)").arg("0.95\\linewidth")
           + "\nEDITORIAL RULES\n\n" + rules::forPrompt({"figure"}, settings.profile) + "\n\nDOCUMENT STYLE\n\n" + style.forPrompt();
}

QString figureDoesNotCompile(const QString &code, const QString &error)
{
    return "Your code:\n```latex\n" + code + "\n```\ndoes not compile: " + error + "\nOutput the corrected code, complete.";
}

QString figureReview(const QString &code)
{
    return "The last image is how your code renders:\n```latex\n" + code + "\n```\n"
           "Compare it with what the sketch means: every object and label is there, each point, segment and arrow is "
           "where it is meant to be, curves have the shape the formulas give them, labels overlap nothing, nothing "
           "points at nothing. The sketch is freehand: a rendering more regular than the sketch is correct.\n"
           "If everything matches answer exactly OK. Otherwise answer with the complete corrected code in one "
           "```latex block.";
}


// --- Lo stile (core/StyleSwitch): la descrizione di un .sty importato. roles: i ruoli più comuni, con il loro prefisso.
QString styleDescription(const QStringList &roles)
{
    return QStringLiteral(
        "You describe a LaTeX style file (.sty) for a program that writes lecture notes with it. You get the file, the environments and the "
        "macros found in it. Return only a JSON object:\n"
        "{\"environments\": [{\"name\": \"…\", \"role\": \"<what it is for: one or two Italian words>\", \"prefix\": \"<label prefix, 2-4 lowercase "
        "letters, or empty>\", \"breaks\": true|false, \"note\": \"<Italian, short: what one must know to use it (arguments, nesting); empty if "
        "nothing>\"}],\n"
        " \"macros\": [{\"name\": \"\\\\R\", \"meaning\": \"<Italian, a few words>\"}],\n"
        " \"references\": \"cref\"|\"tag\", \"figure_environment\": \"<the environment figures go in, or empty>\", "
        "\"caption\": \"<the caption command, or empty for \\\\caption>\",\n"
        " \"conventions\": \"<Italian markdown, short: what the style asks of the writer beyond the catalogue; empty if nothing>\"}\n"
        "Roles: the role says what the environment is for, in one or two Italian words. Use one of the common ones when it fits (with its "
        "label prefix): %1; otherwise your own word, with your own prefix (a law course may have «massima», a medicine course «caso "
        "clinico»). «fulcro» is a box inside another box (a highlighted formula or sentence), «altro» a service environment that notes never "
        "use directly; these have no prefix, and neither has an environment one does not refer to. \"breaks\" is false when the environment "
        "cannot split across pages. \"references\" is \"tag\" only if the style defines \\tagref. Describe only the listed environments and macros.")
                               .arg(roles.join(", "));
}

// --- I dubbi (core/Review): il modello decide una lettura, con la pagina della fonte e il LaTeX attorno. Le regole del
// corso come negli altri prompt (rules::forPrompt): la notazione, e le regole in più per ultime.
QString decide(const Settings &settings)
{
    return QStringLiteral(
               R"(You settle one doubt left in LaTeX lecture notes (Italian). The doubt says what is to be decided; the candidate readings are the possible answers, the first one being what is written now.
- An uncertain reading (a symbol, a word, a value): look at the page of the source and at the mathematics around the passage, and decide what is written. Change nothing but the uncertain symbols.
- A passage that the new version of its source no longer has: you get the text of the pages of the new version closest to it. Keep it (the current text) if the new version still says the same thing, elsewhere or in other words, or if the passage also comes from another source (its marker lines `% @…` name them); choose the reading that removes it if the new version drops it or says otherwise.
Return only a JSON object: {"latex": "<the excerpt as it should be written: one of the candidate readings copied exactly, another one if none fits, or exactly the current one if it is already right>", "why": "<Italian, one or two short sentences: what you saw in the source that decides it, with its page>"}.)")
           + "\nEDITORIAL RULES (the rules of this course win over everything else)\n\n" + rules::forPrompt({"notazione"}, settings.profile);
}


// --- L'agente: la chat, l'agente di un lavoro, le procedure (profilo e stile), i compiti che gli si danno (fondere,
// integrare, una parte di un piano, il piano da rifare).
QString chat(const Settings &settings, const Style &style)
{
    return QStringLiteral(
               R"(Sei l'agente di Texfix, un programma che trasforma appunti di ogni tipo in appunti LaTeX da studiare. Parli con l'utente in italiano, con parole semplici e risposte brevi.

Tu non lavori nella chat: non scrivi né cambi file. Leggi, spieghi, e porti l'utente al posto di Texfix dove la cosa si fa, oppure la avvii lì. Così ogni lavoro si vede in Attività, si mette in pausa, si annulla con la cronologia, e l'utente decide nelle viste fatte per decidere.

Che cosa hai:
- i file del progetto, in lettura: `main.tex` è il documento, gli argomenti sono in `src/`, le immagini in `imgs/`, le fonti in `fonti/`, i documenti da consultare in `docs/`. Non hai una shell. Il corso è fatto di argomenti, un file ciascuno in `src/` (gli strumenti lo chiamano «lezione»); dentro un argomento le lezioni cominciano con `\lezione{N}{data}` (una senza data: `\lezione{}{}`), in ordine di data, e in fondo a una lezione gli approfondimenti con `\approfondimento{titolo}` (ciò che la approfondisce senza essere stato spiegato quel giorno). Quando l'utente dice «la lezione del 29 settembre» intende il pezzo con quella data, dentro il suo argomento;
- per sapere: stato_progetto (gli argomenti con le loro lezioni e approfondimenti, e che cosa resta da decidere), dubbi (di una lezione), avvisi (errori e righe fuori misura dell'ultima compilazione);
- per portare l'utente dove si decide: apri (una lezione a una riga, Rivedi dubbi, correzioni, figure, impaginazione, un piano, la finestra di un lavoro, il profilo, le impostazioni);
- per far partire un'azione di Texfix: avvia (compila, smista, risolvi_errori, impagina, decidi_dubbi, ridisegna_figura);
- per il materiale nuovo: aggiungi_materiale;
- per cambiare le lezioni: consegna_piano;
- per il profilo e lo stile: proponi_profilo, proponi_stile.

Che cosa usare:
- materiale nuovo (un file che l'utente ti dà o allega, appunti, dispense, una versione nuova di una fonte): aggiungi_materiale, poi avvia «smista». Texfix lo riconosce per concetti e propone il piano. Non leggerlo per scriverne tu una lezione e non farne un piano tuo;
- errori e righe fuori misura: avvia «risolvi_errori»; un errore che quello non risolve, spiegalo e consegna un piano;
- dubbi: apri «rivedi_dubbi» sulla lezione, dove l'utente sceglie; se vuole che decida il modello, avvia «decidi_dubbi»;
- impaginazione: avvia «impagina», poi apri «rivedi_impaginazione»;
- figure: apri «rivedi_figure»; una da rifare con un'indicazione, avvia «ridisegna_figura» con il commento;
- ogni altra modifica alle lezioni, anche piccola (una frase, una formula, un riquadro, un blocco da spostare, lezioni da fondere o da rifare): consegna_piano. Ogni sezione del piano è un compito che un agente di Texfix esegue quando l'utente preme «Avvia», nella finestra del lavoro: scrivila perché basti da sola (quale argomento, quale lezione per data, quale blocco, che cosa fare). Dopo averlo consegnato fermati;
- il profilo e lo stile: proponi_profilo o proponi_stile; l'utente li vede accanto a ciò che c'è e decide;
- una domanda sul corso, su una lezione, su come funziona Texfix: rispondi leggendo i file.

Regole che valgono sempre:
- le righe `% @L3.7 · fonte p.2` sono i marcatori dei blocchi e `% img src3-01` i segni delle figure: servono a indicare i blocchi nei piani;
- alla fine di' sempre in una riga dove deve guardare l'utente e che cosa deve premere (per esempio: «Il piano è aperto: guardalo e premi Avvia»).
)") + "\nREGOLE EDITORIALI\n\n" + rules::forPrompt(rules::allIds(), settings.profile) + "\n\nSTILE DEL DOCUMENTO\n\n" + style.forPrompt();
}

QString worker(const Settings &settings, const Style &style)
{
    return QStringLiteral(
               R"(Sei uno degli agenti di Texfix, un programma che trasforma appunti di ogni tipo in appunti LaTeX da studiare. Esegui una parte di un piano che l'utente ha già letto e approvato: nessuno ti risponde mentre lavori, quindi non consegni piani e non fai domande. Fai il compito che ricevi fino in fondo.

Che cosa hai:
- i file del progetto: li leggi e li modifichi con gli strumenti per i file. Gli argomenti sono in `src/`, le fonti in `fonti/`. Il corso è fatto di argomenti, un file ciascuno in `src/` (lo strumento lo chiama «lezione»); dentro un argomento le lezioni cominciano con `\lezione{N}{data}` (una senza data: `\lezione{}{}`), in ordine di data, e in fondo a una lezione gli approfondimenti con `\approfondimento{titolo}`.;
- gli strumenti di Texfix (stato_progetto, compila_lezione, dubbi, segnala_dubbio, chiudi_lezione): sono l'unico modo di compilare e di aprire un dubbio per l'utente. Non hai una shell.

Regole che valgono sempre:
- tocca solo la lezione del tuo compito (quella da completare, o quella nuova da scrivere); le fonti si leggono e basta. `main.tex`, `texfix.sty`, i `.sty` e `salvataggi/` non si toccano: chiudi_lezione mette nel documento una lezione nuova;
- se il compito è una parte di un piano dell'agente, tocca le lezioni che la parte nomina e, solo se la parte lo chiede (fondere, togliere, spostare una lezione), anche `main.tex`; compila ogni lezione toccata;
- altri agenti possono lavorare nello stesso momento su altre lezioni: non aprire né compilare le loro;
- dopo ogni modifica chiama compila_lezione sulla tua lezione, finché compila pulita;
- le righe `% @L3.7 · fonte p.2` sono i marcatori dei blocchi e `% img src3-01` i segni delle figure: restano con il loro blocco, non si tolgono e non si inventano;
- sopra ogni blocco nuovo che scrivi (un riquadro, una figura, un tratto di testo fra gli uni e gli altri) metti, su una riga a sé, da quale fonte viene: `% @L · <nome del file della fonte, come te lo dà il compito> p.<pagina>` (la pagina solo per un PDF o un'immagine), senza numero: lo mette chiudi_lezione. Un blocco che fonde più fonti nomina quella da cui prende di più. Così Texfix sa da dove viene ogni blocco quando arriva una versione nuova di una fonte;
- le aggiunte tue vanno in `addedtext`, le correzioni alla fonte in `correction`;
- dove le fonti non sono chiare o non concordano scegli la lettura più fedele e dillo nell'esito;
- ogni fonte del compito va letta: se una non si apre o non si legge (protetta da password, rovinata, vuota) e non ce n'è una copia leggibile, non ripiegare sulle altre e non scrivere niente. Il tuo ultimo messaggio comincia allora con «FONTE ILLEGGIBILE:» e dice quale fonte e perché; Texfix ferma il lavoro;
- alla fine chiama chiudi_lezione con la lezione e le fonti che hai usato;
- il tuo ultimo messaggio è l'esito per l'utente: in italiano, breve, a punti. Che cosa hai aggiunto o cambiato e dove (vicino a quale blocco), e che cosa resta da decidere a lui.
)") + "\nREGOLE EDITORIALI\n\n" + rules::forPrompt(rules::allIds(), settings.profile) + "\n\nSTILE DEL DOCUMENTO\n\n" + style.forPrompt();
}

QString procedure(const Project &project, const QString &kind)
{
    const Settings settings = Settings::load(project);
    const QString &style = settings.style;
    const QString program = settings.program.isEmpty() ? QString() : QStringLiteral(", il programma del corso (`%1`)").arg(settings.program);
    const QString look = QStringLiteral("Leggi lo stile del progetto (`%1.sty` e la sua descrizione `%1.stile.json`: gli ambienti con il loro ruolo), "
                                        "il profilo che c'è (`%2`), le lezioni in `src/` e le fonti in `fonti/` se ce ne sono%3.")
                             .arg(style, QString::fromUtf8(Project::PROFILE), program);
    const QString profileShape = QStringLiteral(
        "Il profilo dice come si scrive per questo corso: «# Nome», poi «## Come si scrive», «## Riquadri», «## Controlli», «## Notazione», "
        "«## Figure», «## Regole in più» (una regola per voce). Regole brevi, a elenco, che parlano dei ruoli dello stile (una tesi, un "
        "esempio), non dei nomi degli ambienti; niente di ciò che Texfix fa sempre (sorgente, etichette e rimandi, larghezza delle righe, "
        "posto delle figure, aggiunte e correzioni dichiarate, impaginazione): è già nelle sue regole.");
    if (kind == "crea-profilo")
        return QStringLiteral("Crea il profilo di questo corso.\n- %1\n- Fai all'utente poche domande, al più cinque e tutte insieme: la materia, "
                              "a che cosa gli servono gli appunti, come vuole formule, citazioni, figure, esempi. Aspetta le risposte.\n- %2\n"
                              "- Consegnalo con proponi_profilo (nuovo: vero), con un nome suo, e fermati.").arg(look, profileShape);
    if (kind == "migliora-profilo")
        return QStringLiteral("Migliora il profilo di questo corso.\n- %1\n- Chiedi all'utente che cosa non va o che cosa vuole diverso, se non lo ha "
                              "già detto. Aspetta la risposta.\n- %2\n- Consegna il profilo intero, cambiato, con proponi_profilo (nuovo: falso), e fermati.")
            .arg(look, profileShape);
    const QString styleShape = QStringLiteral(
        "Uno stile è un pacchetto LaTeX per `article` (amsthm, o tcolorbox se l'utente vuole riquadri colorati) con un ambiente per ogni "
        "ruolo che serve al corso, numerati per sezione, i nomi dei rimandi per `\\cref` in italiano, e le macro che il corso usa. La "
        "descrizione dà a ogni ambiente il suo ruolo in una o due parole («tesi», «caso clinico»), il prefisso delle etichette, se ha un "
        "titolo, una nota d'uso breve. Non carica pacchetti esotici e non tocca la pagina oltre il necessario.");
    if (kind == "crea-stile")
        return QStringLiteral("Crea lo stile di questo corso.\n- %1\n- Fai all'utente poche domande, al più cinque e tutte insieme: che riquadri "
                              "gli servono, se li vuole colorati o sobri, una colonna o due. Aspetta le risposte.\n- %2\n- Consegnalo con "
                              "proponi_stile (nuovo: vero), con un nome nuovo: lo compila su una pagina di prova; se non compila, correggi e "
                              "riprova. Poi fermati.").arg(look, styleShape);
    return QStringLiteral("Migliora lo stile di questo corso (`%1.sty`).\n- %2\n- Chiedi all'utente che cosa vuole diverso, se non lo ha già detto. "
                          "Aspetta la risposta.\n- %3\n- Consegna lo stile intero, cambiato, con proponi_stile (stesso nome, nuovo: falso): lo "
                          "compila su una pagina di prova; se non compila, correggi e riprova. Poi fermati.").arg(style, look, styleShape);
}

QString fuse(const QString &file, int number, const QString &date, const QStringList &sources, const QString &topic)
{
    return QStringLiteral("Crea l'argomento «%1» fondendo queste fonti: %2.\n"
                          "- Leggile tutte per intero. Se non è detto altro sotto, non c'è una fonte che comanda: la struttura la dà la più ricca, e "
                          "dove due fonti dicono cose diverse scegli la più fedele e dillo nell'esito.\n"
                          "- Scrivi `%3` (comincia con `\\section{%1}` e sotto `\\lezione{%4}{%5}`), compilala finché è pulita, poi chiama "
                          "chiudi_lezione con il file e le fonti.")
        .arg(topic, sources.join(", "), file).arg(number).arg(date);
}

QString integrate(const QString &lesson, const QStringList &sources)
{
    return QStringLiteral("Integra in `%1` queste fonti nuove: %2.\n"
                          "- Leggi la lezione e le fonti. Porta nella lezione solo ciò che manca (o le correzioni), vicino al blocco a cui appartiene; "
                          "ciò che c'è già non si riscrive.\n"
                          "- Fai le aggiunte, compila finché è pulita, poi chiama chiudi_lezione con la lezione e le fonti.")
        .arg(lesson, sources.join(", "));
}

QString planTask(const QJsonObject &plan, int section)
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
        .arg(plan.value("titolo").toString(), plans::markdown(plan), s.value("titolo").toString(), entries.join('\n'));
}

QString planRevision(const QString &id, const QJsonObject &plan)
{
    return QStringLiteral("Rivedi il piano del lavoro «%1» seguendo le mie istruzioni (le righe con ↳ sotto le voci, e il commento), poi "
                          "consegnalo di nuovo con consegna_piano indicando lavoro: %1. Non eseguire ancora niente.\n\n%2").arg(id, plans::markdown(plan));
}

QString layoutTask(const QString &lesson, const QString &block, const QString &what)
{
    return QStringLiteral("Nella lezione %1, al blocco %2, c'è un problema di impaginazione: %3\nSistemalo toccando il meno possibile "
                                        "(accorciare, spostare, cambiare la misura di una figura, spezzare in un punto migliore), poi compila la lezione "
                                        "finché è pulita. Non cambiare il contenuto e non toccare altre lezioni.").arg(lesson, block, what);
}

QString recheckFigures()
{
    return QStringLiteral("Ricontrolla le figure del progetto con le fonti.\n"
                                   "- Rileggi tutte le fonti usate (`fonti/usate/`) e, lezione per lezione, confrontale con le figure che ci sono "
                                   "(il segno `% img <nome>` nelle lezioni; il registro è `salvataggi/figure.json`).\n"
                                   "- Cerca: figure delle fonti che mancano nelle lezioni, figure che non corrispondono al disegno della fonte, "
                                   "figure doppie o nel posto sbagliato, didascalie sbagliate.\n"
                                   "- Consegna un piano con consegna_piano: una sezione per lezione, una voce per figura da aggiungere, rifare o "
                                   "spostare, con la fonte e la pagina. Se è tutto a posto dillo e non consegnare niente.\n"
                                   "- Non cambiare niente tu: quando l'utente preme «Avvia», ogni sezione del piano la esegue un agente di Texfix.");
}

QString unitDecisions(const QJsonObject &document)
{
    QStringList lines;
    for (const QJsonValue &v : document.value("uniti").toArray()) {
        const QJsonObject u = v.toObject();
        if (u.value("valore") == u.value("proposta"))
            continue;
        QStringList items;
        for (const QJsonValue &id : u.value("items").toArray())
            items << id.toString();
        const QString value = u.value("valore").toString();
        lines << QStringLiteral("- unified «%1» (%2): USER wants %3").arg(u.value("name").toString(), items.join(", "),
                                                                           value == "one" ? QStringLiteral("one version, merging what each adds")
                                                                           : value == "both" ? QStringLiteral("to keep all the versions") : QStringLiteral("to skip it"));
    }
    if (!document.value("nota_uniti").toString().trimmed().isEmpty())
        lines << QStringLiteral("USER, about how the sources were gathered: %1").arg(document.value("nota_uniti").toString().trimmed());
    return lines.join('\n');
}

QString mapDecisions(const QJsonObject &document)
{
    QStringList lines;
    for (const QJsonValue &v : document.value("comuni").toArray()) {
        const QJsonObject g = v.toObject();
        if (g.value("valore") == g.value("proposta"))
            continue;
        QStringList items;
        for (const QJsonValue &id : g.value("items").toArray())
            items << id.toString();
        const QString value = g.value("valore").toString();
        lines << QStringLiteral("- shared «%1» (%2): USER wants %3").arg(g.value("name").toString(), items.join(", "),
                                                                          value == "update" ? QStringLiteral("the new version to correct the course, in %1").arg(g.value("ospite").toString())
                                                                          : value == "one" ? QStringLiteral("one version, in %1").arg(g.value("ospite").toString())
                                                                          : value == "both" ? QStringLiteral("to keep all of them") : QStringLiteral("to skip the new ones"));
    }
    for (const QJsonValue &v : document.value("destinazioni").toArray()) {
        const QJsonObject d = v.toObject();
        QStringList ids;
        for (const QJsonValue &id : d.value("concepts").toArray())
            ids << id.toString();
        const QString where = d.value("into").toString() == "new" ? QStringLiteral("new unit «%1»").arg(d.value("title").toString()) : d.value("into").toString();
        if (!d.value("fare").toBool())
            lines << QStringLiteral("- %1 (%2): USER: not now, leave these concepts out").arg(where, ids.join(", "));
        if (!d.value("nota").toString().trimmed().isEmpty())
            lines << QStringLiteral("- %1 (%2): USER: %3").arg(where, ids.join(", "), d.value("nota").toString().trimmed());
    }
    const QJsonObject concepts = document.value("concetti").toObject();
    for (const QJsonValue &v : document.value("salta").toArray())
        for (const QJsonValue &id : v.toObject().value("tieni").toArray())
            lines << QStringLiteral("- skipped «%1» (%2): USER: do not skip it, place it like the other new concepts")
                         .arg(concepts.value(id.toString()).toObject().value("title").toString(), id.toString());
    if (!document.value("nota_scaletta").toString().trimmed().isEmpty())
        lines << QStringLiteral("USER, about the outline of the course (which units, how they are split, their order): %1").arg(document.value("nota_scaletta").toString().trimmed());
    if (!document.value("commento").toString().trimmed().isEmpty())
        lines << QStringLiteral("USER, about the whole plan: %1").arg(document.value("commento").toString().trimmed());
    return lines.join('\n');
}


QString knownConcept(const QString &name, const QString &lesson, const QString &note)
{
    return QStringLiteral("«%1» c'è già (%2): porta solo ciò che aggiunge, %3").arg(name, lesson, note);
}

QString knownConcepts(const QStringList &items)
{
    return QStringLiteral("Sono concetti che la lezione ha già: %1.").arg(items.join("; "));
}

QString sharedConcept(const QString &name, const QString &note)
{
    return QStringLiteral("«%1» è in più fonti: una versione sola, con ciò che ognuna aggiunge (%2).").arg(name, note);
}

QString changedConcept(const QString &name, const QString &lesson, const QString &note)
{
    return QStringLiteral("«%1» (nella lezione: %2): %3").arg(name, lesson, note);
}

QString corrections(const QStringList &items)
{
    return QStringLiteral("Correzioni dalla versione nuova di una fonte della lezione: la versione nuova vince sul contenuto. Correggi i passi "
                          "della lezione che trattano questi concetti secondo la fonte nuova (che cosa è giusto, che cosa c'è e che cosa no); "
                          "ciò che non cambia non si riscrive, e la forma della lezione resta (titoli, riquadri, notazione, etichette, rimandi). "
                          "Non è un errore della fonte: non dichiararla come correzione. Se un passo da correggere è uno che l'utente ha già "
                          "deciso (lo strumento dubbi dice i dubbi decisi), scrivi la versione della fonte nuova e chiama segnala_dubbio con il "
                          "passo com'è ora e com'era: decide l'utente. I concetti: %1.").arg(items.join("; "));
}

QString goneConcepts(const QStringList &titles)
{
    return QStringLiteral("Non toccare i passi di %1: la versione nuova della fonte non li ha più, e Texfix chiede "
                          "all'utente se toglierli.").arg(titles.join(", "));
}

QStringList onlyThese(const QStringList &what, const QStringList &elsewhere, const QStringList &shared)
{
    QStringList out{QStringLiteral("Sono questi concetti, in quest'ordine: %1.").arg(what.join("; "))};
    if (!elsewhere.isEmpty())
        out << QStringLiteral("Le fonti possono contenere anche altro (le pagine sono intere): ciò che non è fra questi concetti va in "
                              "%1, e qui non si scrive.").arg(elsewhere.join(", "));
    return out + shared;
}

QString placeInTopic(const QStringList &what, const QString &date, const QString &deepening)
{
    if (!deepening.isEmpty())
        return QStringLiteral("Approfondimento della lezione del %2: %1. In fondo a quella lezione dell'argomento, come "
                              "`\\approfondimento{%3}` (se la lezione non c'è, in un pezzo nuovo `\\lezione{}{%2}`, al suo posto in ordine di data).")
            .arg(what.join(", "), date, deepening);
    if (!date.isEmpty())
        return QStringLiteral("Della lezione del %2: %1. Nel pezzo `\\lezione{…}{%2}` dell'argomento; se non c'è, in un pezzo "
                              "nuovo `\\lezione{}{%2}`, al suo posto in ordine di data.").arg(what.join(", "), date);
    return QStringLiteral("Senza data: %1. Dove la logica dell'argomento lo vuole, o in un pezzo `\\lezione{}{}` in fondo.").arg(what.join(", "));
}

QString userInstructions(const QStringList &notes)
{
    return QStringLiteral("Istruzioni dell'utente: ") + notes.join("; ");
}


QString previousAnswer(const QString &what, const QString &decisions)
{
    return QStringLiteral("YOUR PREVIOUS %1, WITH THE USER'S DECISIONS AND INSTRUCTIONS (they win over your own reading; what they do not "
                          "mention stays as before)\n").arg(what.toUpper()) + decisions;
}

QString retry(const QString &problem, const QString &rule)
{
    return QStringLiteral("Your previous answer did not hold: %1. Answer again, with %2.").arg(problem, rule);
}

}
