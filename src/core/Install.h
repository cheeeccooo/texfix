#pragma once
#include <QString>

#include <functional>

// L'installazione di Texfix su macOS e Linux, fatta da Texfix stesso quando si apre come Setup (su Windows la fa Inno Setup,
// installer/Texfix.iss). Qui i file e le icone; la finestra è app/Setup, i programmi esterni installer/programmi.sh.
namespace tx::install {

// Dov'è installato, che versione, e le icone messe: `installazione.json` nella cartella dei dati.
struct Record {
    QString folder;                        // Texfix.app sul Mac; la cartella con bin/, lib/… su Linux
    QString version;
    bool desktop = true;
    bool menu = true;
};
// Ciò che c'è già (cartella vuota: niente). Un'installazione buttata via a mano non conta.
Record installed();

// Ciò che si copia: il pacchetto da cui gira questo programma.
QString payload();
QString program(const QString &folder);
// `folder` contiene questo Texfix: solo allora si sostituisce o si cancella.
bool isTexfix(const QString &folder);
// Dove proporre di installare la prima volta, e la cartella vera di una scelta dall'utente («/Applications» →
// «/Applications/Texfix.app»).
QString defaultFolder();
QString folderFor(const QString &chosen);
// Perché lì non si può installare, a parole; vuoto se si può.
QString objection(const QString &folder);

using Progress = std::function<void(double part)>;
// Copia il pacchetto accanto a `record.folder` e solo alla fine lo mette al posto di quello di prima: interrotta, resta
// com'era. Mette o toglie le icone, annota, e toglie l'installazione di prima se era altrove. Torna l'errore a parole.
QString install(const QString &source, const Record &record, const Progress &progress);
// Toglie Texfix e le sue icone; preferenze e libreria solo con `withData`. I progetti mai.
QString uninstall(bool withData);

// «mancano circa 20 secondi»: le stesse parole del Setup di Windows.
QString inWords(int seconds);

}
