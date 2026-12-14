/* Copyright 2013-2020 Yikun Liu <cos.lyk@gmail.com>
 *
 * This program is free software: you can redistribute it
 * and/or modify it under the terms of the GNU General Public License as
 * published by the Free Software Foundation, either version 3 of the
 * License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be
 * useful, but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU General
 * Public License for more details.
 *
 * You should have received a copy of the GNU General Public License along
 * with this program. If not, see http://www.gnu.org/licenses/.
 */

#include "archiveExtractor.h"
#include <QByteArray>
#include <QDir>
#include <QFile>
#include <QFileInfo>
// QZipReader moved from QtGui to QtCore in Qt 6.6
#if __has_include(<QtCore/private/qzipreader_p.h>)
#  include <QtCore/private/qzipreader_p.h>
#else
#  include <QtGui/private/qzipreader_p.h>
#endif
#include <cstring>
#include <zlib.h>

namespace
{

const int kTarBlockSize = 512;

// Reject empty, absolute, drive-lettered and parent-traversing paths
bool isSafeRelativePath(const QString& path)
{
    if (path.isEmpty())
        return false;

    QString normalized = path;
    normalized.replace(QLatin1Char('\\'), QLatin1Char('/'));
    if (normalized.startsWith(QLatin1Char('/')))
        return false;
    if (normalized.size() >= 2 && normalized.at(1) == QLatin1Char(':'))
        return false;

    const QStringList parts = normalized.split(QLatin1Char('/'));
    for (const QString& part : parts)
    {
        if (part == QLatin1String(".."))
            return false;
    }
    return true;
}

void setError(QString* errorMessage, const QString& message)
{
    if (errorMessage)
        *errorMessage = message;
}

QString tarString(const char* field, int length)
{
    QByteArray raw(field, length);
    const int nulPos = raw.indexOf('\0');
    if (nulPos >= 0)
        raw.truncate(nulPos);
    return QString::fromUtf8(raw);
}

qint64 parseOctal(const char* field, int length)
{
    QByteArray raw(field, length);
    const int nulPos = raw.indexOf('\0');
    if (nulPos >= 0)
        raw.truncate(nulPos);
    bool ok = false;
    const qint64 value = raw.trimmed().toLongLong(&ok, 8);
    return ok ? value : 0;
}

QString parsePaxPath(const QByteArray& data)
{
    QString path;
    int pos = 0;
    while (pos < data.size())
    {
        const int space = data.indexOf(' ', pos);
        if (space < 0)
            break;

        bool ok = false;
        const int length = data.mid(pos, space - pos).toInt(&ok);
        if (!ok || length <= 0 || pos + length > data.size())
            break;

        const int valueStart = space + 1;
        const int valueLength = pos + length - valueStart - 1; // exclude trailing '\n'
        if (valueLength >= 0)
        {
            const QByteArray record = data.mid(valueStart, valueLength);
            if (record.startsWith(QByteArrayLiteral("path=")))
                path = QString::fromUtf8(record.mid(5));
        }
        pos += length;
    }
    return path;
}

bool decompressGzip(const QByteArray& input, QByteArray* output, QString* errorMessage)
{
    z_stream stream;
    std::memset(&stream, 0, sizeof(stream));
    if (inflateInit2(&stream, 15 + 32) != Z_OK)
    {
        setError(errorMessage, QStringLiteral("Cannot initialize zlib."));
        return false;
    }

    stream.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(input.constData()));
    stream.avail_in = static_cast<uInt>(input.size());

    QByteArray result;
    char buffer[65536];
    int ret = Z_OK;
    while (ret != Z_STREAM_END)
    {
        stream.next_out = reinterpret_cast<Bytef*>(buffer);
        stream.avail_out = sizeof(buffer);
        ret = inflate(&stream, Z_NO_FLUSH);
        if (ret != Z_OK && ret != Z_STREAM_END)
        {
            inflateEnd(&stream);
            setError(errorMessage, QStringLiteral("Invalid or truncated tar.gz archive."));
            return false;
        }

        result.append(buffer, static_cast<int>(sizeof(buffer) - stream.avail_out));
        if (ret == Z_OK && stream.avail_in == 0 && stream.avail_out == sizeof(buffer))
        {
            inflateEnd(&stream);
            setError(errorMessage, QStringLiteral("Invalid or truncated tar.gz archive."));
            return false;
        }
    }

    inflateEnd(&stream);
    *output = result;
    return true;
}

bool writeFile(const QString& fullPath, const char* data, qint64 size, int mode)
{
    QDir().mkpath(QFileInfo(fullPath).absolutePath());
    QFile file(fullPath);
    if (!file.open(QIODevice::WriteOnly))
        return false;
    if (file.write(data, size) != size)
        return false;
    file.close();
#ifndef Q_OS_WIN
    if (mode & 0111)
    {
        file.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner |
                            QFile::ReadGroup | QFile::ExeGroup |
                            QFile::ReadOther | QFile::ExeOther);
    }
#else
    Q_UNUSED(mode);
#endif
    return true;
}

} // namespace


bool ArchiveExtractor::extractZip(const QString& archivePath, const QString& destinationDir,
                                  QString* errorMessage)
{
    QZipReader reader(archivePath);
    if (!reader.isReadable())
    {
        setError(errorMessage, QStringLiteral("Cannot open archive \"%1\".").arg(archivePath));
        return false;
    }

    const QList<QZipReader::FileInfo> entries = reader.fileInfoList();
    for (const QZipReader::FileInfo& entry : entries)
    {
        if (!isSafeRelativePath(entry.filePath))
        {
            setError(errorMessage, QStringLiteral("Unsafe archive path: %1").arg(entry.filePath));
            return false;
        }
    }

    if (!QDir().mkpath(destinationDir))
    {
        setError(errorMessage, QStringLiteral("Failed to create directory \"%1\".").arg(destinationDir));
        return false;
    }

    for (const QZipReader::FileInfo& entry : entries)
    {
        const QString fullPath = QDir(destinationDir).filePath(entry.filePath);

        if (entry.isDir)
        {
            if (!QDir().mkpath(fullPath))
            {
                setError(errorMessage, QStringLiteral("Failed to create directory \"%1\".").arg(fullPath));
                return false;
            }
            continue;
        }
        if (entry.isSymLink)
            continue;

        QDir().mkpath(QFileInfo(fullPath).absolutePath());
        QFile file(fullPath);
        if (!file.open(QIODevice::WriteOnly))
        {
            setError(errorMessage, QStringLiteral("Failed to create \"%1\".").arg(fullPath));
            return false;
        }

        const QByteArray data = reader.fileData(entry.filePath);
        if (file.write(data) != data.size())
        {
            setError(errorMessage, QStringLiteral("Failed to write \"%1\".").arg(fullPath));
            return false;
        }
        file.close();

#ifndef Q_OS_WIN
        if (entry.permissions.testFlag(QFile::ExeOwner) ||
            entry.permissions.testFlag(QFile::ExeGroup) ||
            entry.permissions.testFlag(QFile::ExeOther))
        {
            file.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner |
                                QFile::ReadGroup | QFile::ExeGroup |
                                QFile::ReadOther | QFile::ExeOther);
        }
#endif
    }

    return true;
}


bool ArchiveExtractor::extractTarGz(const QString& archivePath, const QString& destinationDir,
                                    QString* errorMessage)
{
    QFile archive(archivePath);
    if (!archive.open(QIODevice::ReadOnly))
    {
        setError(errorMessage, QStringLiteral("Cannot open archive \"%1\".").arg(archivePath));
        return false;
    }
    const QByteArray compressed = archive.readAll();
    archive.close();

    QByteArray tarData;
    if (!decompressGzip(compressed, &tarData, errorMessage))
        return false;

    qint64 offset = 0;
    QString pendingName;
    QString paxPath;

    while (offset + kTarBlockSize <= tarData.size())
    {
        const char* header = tarData.constData() + offset;

        bool isZeroBlock = true;
        for (int i = 0; i < kTarBlockSize; ++i)
        {
            if (header[i] != 0)
            {
                isZeroBlock = false;
                break;
            }
        }
        if (isZeroBlock)
            break;

        const QString headerName = tarString(header, 100);
        const QString prefix = tarString(header + 345, 155);
        const qint64 mode = parseOctal(header + 100, 8);
        const qint64 size = parseOctal(header + 124, 12);
        const char type = header[156];

        if (size < 0 || offset + kTarBlockSize + size > tarData.size())
        {
            setError(errorMessage, QStringLiteral("Invalid or truncated tar.gz archive."));
            return false;
        }

        const char* data = header + kTarBlockSize;
        const qint64 paddedSize = ((size + kTarBlockSize - 1) / kTarBlockSize) * kTarBlockSize;

        if (type == 'L')
        {
            QByteArray raw(data, static_cast<int>(size));
            const int nulPos = raw.indexOf('\0');
            if (nulPos >= 0)
                raw.truncate(nulPos);
            pendingName = QString::fromUtf8(raw);
        }
        else if (type == 'x')
        {
            const QString parsedPath = parsePaxPath(QByteArray(data, static_cast<int>(size)));
            if (!parsedPath.isEmpty())
                paxPath = parsedPath;
        }
        else if (type == '0' || type == '\0' || type == '7' || type == '5')
        {
            QString name = headerName;
            if (!prefix.isEmpty())
                name = prefix + QLatin1Char('/') + headerName;
            if (!paxPath.isEmpty())
                name = paxPath;
            else if (!pendingName.isEmpty())
                name = pendingName;

            if (!isSafeRelativePath(name))
            {
                setError(errorMessage, QStringLiteral("Unsafe archive path: %1").arg(name));
                return false;
            }

            const QString fullPath = QDir(destinationDir).filePath(name);
            if (type == '5')
            {
                if (!QDir().mkpath(fullPath))
                {
                    setError(errorMessage, QStringLiteral("Failed to create directory \"%1\".").arg(fullPath));
                    return false;
                }
            }
            else
            {
                if (!writeFile(fullPath, data, size, static_cast<int>(mode)))
                {
                    setError(errorMessage, QStringLiteral("Failed to write \"%1\".").arg(fullPath));
                    return false;
                }
            }

            pendingName.clear();
            paxPath.clear();
        }
        else
        {
            // Long link, global pax header, links and special entries: skip
            pendingName.clear();
            paxPath.clear();
        }

        offset += kTarBlockSize + paddedSize;
    }

    return true;
}
