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

#ifndef UTILS_H
#define UTILS_H

#include <QObject>
#include <QUrl>
#include <QtQml/qqml.h>

class Utils : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(int colorScheme READ colorScheme NOTIFY colorSchemeChanged)

public:
    explicit Utils(QObject *parent = nullptr);

    // Effective platform color scheme: 0 = unknown, 1 = light, 2 = dark
    int colorScheme() const;

    // Request an explicit color scheme: 0 = follow system, 1 = light, 2 = dark
    Q_INVOKABLE static void setColorScheme(int scheme);

    // Get environment variable
    Q_INVOKABLE static QString environmentVariable(const QString& env);

    // Get mouse double-click interval in milliseconds
    Q_INVOKABLE static int mouseDoubleClickInterval(void);

    // Paths
    Q_INVOKABLE static QUrl homeLocation(void);
    Q_INVOKABLE static QUrl movieLocation(void);
    Q_INVOKABLE static QUrl musicLocation(void);
    Q_INVOKABLE static QUrl desktopLocation(void);
    Q_INVOKABLE static QUrl downloadLocation(void);

Q_SIGNALS:
    void colorSchemeChanged();
};

#endif  // UTILS_H
