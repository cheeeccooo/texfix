#pragma once
#include <QByteArray>
#include <QJsonObject>
#include <QString>

#include <functional>

// Letture e scritture dei file del progetto. Ogni scrittura è sicura: o il file nuovo intero, o quello di prima.
namespace tx::files {

QString read(const QString &path, bool *ok = nullptr);
bool write(const QString &path, const QString &text);
bool writeBytes(const QString &path, const QByteArray &data);

// Un nome libero accanto a `path`: «nome.pdf», poi «nome (2).pdf», «nome (3).pdf»…
QString freeName(const QString &path);
// Il nome di una fonte per ritrovarla: senza maiuscole, punteggiatura ed estensione («notes_LabSS (1).pdf» e
// «notes_LabSS_1.pdf» sono la stessa). Il numero di « (2)» resta: è il nome che `freeName` dà a un file diverso con lo
// stesso nome. La regola sta solo qui.
QString bare(const QString &name);
// La cartella dei dati del programma (librerie, utilizzo, stime): `TEXFIX_DATI` nelle prove dell'interfaccia.
QString dataDir();
// Un file JSON con un oggetto: letto (vuoto se non c'è o non si legge), scritto in modo sicuro e leggibile.
QJsonObject readObject(const QString &path, bool *ok = nullptr);
bool writeObject(const QString &path, const QJsonObject &object);
// Leggi, cambia, riscrivi, sotto un lucchetto solo per tutto il programma: chi scrive lo stesso file da più thread (la
// conversione e gli agenti di un lavoro) non si cancella a vicenda ciò che l'altro ha appena scritto.
bool updateObject(const QString &path, const std::function<void(QJsonObject &)> &change);
// L'impronta SHA-1 in esadecimale. Un oggetto per thread: QCryptographicHash::hash, con OpenSSL, ricarica il fornitore a
// ogni chiamata e costa cento volte di più (SPEC §3.7 [C]).
QByteArray sha1(const QByteArray &data);
// L'impronta corta che Texfix scrive nei nomi e nei registri: le prime `length` cifre esadecimali dello sha1. La lunghezza
// è di chi la scrive (un'impronta già su disco non cambia lunghezza: le memorie fatte si perderebbero).
QString footprint(const QByteArray &data, int length = 12);
// Due file con gli stessi byte.
bool sameBytes(const QString &a, const QString &b);
// La stessa impronta di un file, letto a pezzi (non tutto in memoria); vuota se non si apre.
QString sha1File(const QString &path);

}
