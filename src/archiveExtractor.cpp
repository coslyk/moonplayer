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

namespace
{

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
