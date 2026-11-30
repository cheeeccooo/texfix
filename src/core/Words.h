#pragma once
#include <QDate>
#include <QDateTime>
#include <QString>

// Le parole che il programma dice all'utente, scritte in un posto solo: i plurali («1 dubbio», «3 dubbi»), i costi
// («1,23»), le date a parole («5 ottobre 2026»). La data come dato («05/10/2026», quella di \lezione) la legge e la scrive
// core/Course (dateOf, dateText).
namespace tx::words {

QString plural(int n, const char *one, const char *many);
QString dollars(double amount);                    // «1,23», senza il simbolo
QString number(double value, int decimals);        // «12,5»
QString day(const QDate &date, bool year = true);  // «5 ottobre 2026», «5 ottobre»
QString when(const QDateTime &at);                 // quando si potrà: «alle 14:30», «domani alle 02:21», «il 21/11 alle 09:00»
QString stamp(const QDateTime &at);                // quando è stato, in un elenco: «21 nov, 14:30»

}
