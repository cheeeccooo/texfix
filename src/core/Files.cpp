#include "core/Files.h"

#include <QJsonDocument>

#include <QCryptographicHash>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMutex>
#include <QSaveFile>
#include <QStandardPaths>

namespace tx::files {

QString read(const QString &path, bool *ok)
{
    QFile f(path);
    const bool opened = f.open(QIODevice::ReadOnly);
    if (ok)
        *ok = opened;
    return opened ? QString::fromUtf8(f.readAll()) : QString();
}

bool write(const QString &path, const QString &text) { return writeBytes(path, text.toUtf8()); }

bool writeBytes(const QString &path, const QByteArray &data)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly))
        return false;
    f.write(data);
    return f.commit();
}

QString freeName(const QString &path)
{
    if (!QFileInfo::exists(path))
        return path;
    const QFileInfo fi(path);
    const bool dir = fi.isDir();
    const QString stem = fi.path() + '/' + (dir ? fi.fileName() : fi.completeBaseName());
    const QString ext = dir || fi.suffix().isEmpty() ? QString() : '.' + fi.suffix();
    for (int n = 2;; ++n) {
        const QString candidate = QStringLiteral("%1 (%2)%3").arg(stem).arg(n).arg(ext);
        if (!QFileInfo::exists(candidate))
            return candidate;
    }
}

}

namespace tx::files {
QString bare(const QString &name)
{
    QString stem = name.section('/', -1);
    if (const qsizetype dot = stem.lastIndexOf('.'); dot > 0)
        stem.truncate(dot);
    QString out;
    for (const QChar c : stem.toLower())
        if (c.isLetterOrNumber())
            out += c;
    return out;
}

QByteArray sha1(const QByteArray &data)
{
    thread_local QCryptographicHash hash(QCryptographicHash::Sha1);
    hash.reset();
    hash.addData(data);
    return hash.result().toHex();
}

QString footprint(const QByteArray &data, int length)
{
    return QString::fromLatin1(sha1(data).left(length));
}

bool sameBytes(const QString &a, const QString &b)
{
    QFile x(a), y(b);
    return x.size() == y.size() && x.open(QIODevice::ReadOnly) && y.open(QIODevice::ReadOnly) && x.readAll() == y.readAll();
}

QString sha1File(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    thread_local QCryptographicHash hash(QCryptographicHash::Sha1);
    hash.reset();
    hash.addData(&file);
    return QString::fromLatin1(hash.result().toHex());
}

QJsonObject readObject(const QString &path, bool *ok) { return QJsonDocument::fromJson(read(path, ok).toUtf8()).object(); }
bool writeObject(const QString &path, const QJsonObject &object) { return write(path, QString::fromUtf8(QJsonDocument(object).toJson())); }

bool updateObject(const QString &path, const std::function<void(QJsonObject &)> &change)
{
    static QRecursiveMutex lock;                       // ricorsivo: un cambiamento può chiamare chi ne fa un altro
    const QMutexLocker locked(&lock);
    QJsonObject object = readObject(path);
    change(object);
    return writeObject(path, object);
}

QString dataDir()
{
    const QString data = qEnvironmentVariable("TEXFIX_DATI");          // per le prove dell'interfaccia: dati a parte
    return data.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) : data;
}
}
