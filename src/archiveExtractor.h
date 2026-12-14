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

#ifndef ARCHIVEEXTRACTOR_H
#define ARCHIVEEXTRACTOR_H

#include <QString>

namespace ArchiveExtractor
{

// Extract a zip archive into destinationDir, creating it if needed.
bool extractZip(const QString& archivePath, const QString& destinationDir, QString* errorMessage);

// Extract a tar.gz archive into destinationDir, creating it if needed.
bool extractTarGz(const QString& archivePath, const QString& destinationDir, QString* errorMessage);

}

#endif // ARCHIVEEXTRACTOR_H
