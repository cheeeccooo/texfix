#include "core/Words.h"

#include <QLocale>

namespace tx::words {

QString plural(int n, const char *one, const char *many)
{
    return QStringLiteral("%1 %2").arg(n).arg(QString::fromUtf8(n == 1 ? one : many));
}

QString dollars(double amount) { return number(amount, 2); }

QString number(double value, int decimals) { return QLocale(QLocale::Italian).toString(value, 'f', decimals); }

QString day(const QDate &date, bool year) { return QLocale(QLocale::Italian).toString(date, year ? "d MMMM yyyy" : "d MMMM"); }

QString when(const QDateTime &at)
{
    const QDateTime local = at.toLocalTime();
    const QDate today = QDate::currentDate();
    const QString time = local.toString("HH:mm");
    if (local.date() == today)
        return QStringLiteral("alle %1").arg(time);
    if (local.date() == today.addDays(1))
        return QStringLiteral("domani alle %1").arg(time);
    return QStringLiteral("il %1 alle %2").arg(local.toString("dd/MM"), time);
}

QString stamp(const QDateTime &at) { return QLocale(QLocale::Italian).toString(at, "d MMM, HH:mm"); }

}
