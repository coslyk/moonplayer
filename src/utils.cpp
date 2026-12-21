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

#include "utils.h"
#include <QGuiApplication>
#include <QStandardPaths>
#include <QStyleHints>


Utils::Utils(QObject *parent) : QObject(parent)
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    connect(QGuiApplication::styleHints(), &QStyleHints::colorSchemeChanged,
            this, &Utils::colorSchemeChanged);
#endif
}

int Utils::colorScheme() const
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    return static_cast<int>(QGuiApplication::styleHints()->colorScheme());
#else
    return 0;
#endif
}

void Utils::setColorScheme(int scheme)
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
    Qt::ColorScheme colorScheme = Qt::ColorScheme::Unknown;
    if (scheme == 1)
        colorScheme = Qt::ColorScheme::Light;
    else if (scheme == 2)
        colorScheme = Qt::ColorScheme::Dark;
    QGuiApplication::styleHints()->setColorScheme(colorScheme);
#else
    Q_UNUSED(scheme)
#endif
}


QString Utils::environmentVariable(const QString& env)
{
    return QString::fromUtf8(qgetenv(env.toUtf8().constData()));
}

int Utils::mouseDoubleClickInterval(void)
{
    return QGuiApplication::styleHints()->mouseDoubleClickInterval();
}


// Locations

static QUrl standardLocationUrl(QStandardPaths::StandardLocation location)
{
    return QUrl::fromLocalFile(QStandardPaths::writableLocation(location));
}

QUrl Utils::desktopLocation()
{
    return standardLocationUrl(QStandardPaths::DesktopLocation);
}

QUrl Utils::downloadLocation()
{
    return standardLocationUrl(QStandardPaths::DownloadLocation);
}

QUrl Utils::homeLocation()
{
    return standardLocationUrl(QStandardPaths::HomeLocation);
}

QUrl Utils::movieLocation()
{
    return standardLocationUrl(QStandardPaths::MoviesLocation);
}

QUrl Utils::musicLocation()
{
    return standardLocationUrl(QStandardPaths::MusicLocation);
}