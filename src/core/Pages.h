#pragma once
#include <QImage>
#include <QString>
#include <QStringList>

class QPdfDocument;

namespace tx {

// Una fonte come la vede il modello: le pagine in immagini (scansioni, PDF, foto) oppure il testo (documenti).
struct Pages {
    QStringList full, thumb;               // percorsi assoluti dei .png: per la trascrizione, per la scaletta
    bool isText = false;
    QString text;
    QStringList figures;                   // le immagini di un documento (relative al progetto), al loro posto nel testo
    QString note;                          // ciò che di un documento non si legge (senza pandoc, una figura emf)

    int count() const { return isText ? 1 : int(full.size()); }
    // Che cos'è una fonte dal suo nome: pagine | testo | tex | altro (non si converte).
    static QString kindOf(const QString &file);
    // Una pagina di un PDF caricato, disegnata a quella misura su carta bianca (le pagine di un PDF sono trasparenti):
    // l'unico modo, per le pagine del modello, i PDF rifatti e la vista. Nulla se non si disegna.
    static QImage onPaper(QPdfDocument &document, int page, const QSize &size);
    // le estensioni (in minuscolo) delle immagini e dei documenti che Texfix legge: l'unica lista
    static const QStringList &images();
    static const QStringList &includable();   // fra le immagini, quelle che LaTeX e il modello leggono così come sono
    static const QStringList &documents();
    // Rende la fonte nella cartella `dir` (ciò che c'è già e non è più vecchio della fonte si riusa). Lancia
    // std::runtime_error se non riesce. Con `root` (la cartella del progetto) un documento si legge con pandoc, con
    // tabelle, formule e figure (in build/lavori/documenti/<impronta>/, i riferimenti relativi al progetto); senza, o
    // senza pandoc, solo il testo.
    static Pages read(const QString &source, const QString &dir, const QString &root = {});
    // Unisce dei PDF in uno (pdfunite). Se poppler non può (un PDF protetto: «Could not merge encrypted files») le pagine
    // si ridisegnano con QtPdf, a 200 punti per pollice, in un PDF nuovo: si legge uguale, il testo non si seleziona più.
    // Un PDF protetto (cifrato, anche solo con la password del proprietario) va ridisegnato anche da solo: l'agente non lo apre.
    static bool unite(const QStringList &pdfs, const QString &target, const QString &work);
    // Il PDF è cifrato (pdfinfo: «Encrypted: yes»): chi non è poppler (l'agente) di solito non lo apre.
    static bool encrypted(const QString &pdf);
    // Quante pagine ha, senza renderla (per la stima del costo); per il testo le righe.
    static int size(const QString &source);
    // Il testo di ogni pagina di un PDF (QtPdf, senza disegnarle); vuoto per una pagina senza testo (una scansione), nessuna
    // pagina se il PDF non si apre.
    static QStringList pageTexts(const QString &pdf);
};

}
