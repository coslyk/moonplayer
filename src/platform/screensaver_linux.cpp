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

#include "screensaver.h"
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusReply>
#include <QDebug>

// Cookie returned by the inhibitor; 0 means "not inhibited".
static uint s_cookie = 0;
static bool s_useGnome = false;

static uint inhibitFreedesktop(void)
{
    QDBusMessage msg = QDBusMessage::createMethodCall(
        QStringLiteral("org.freedesktop.ScreenSaver"),
        QStringLiteral("/org/freedesktop/ScreenSaver"),
        QStringLiteral("org.freedesktop.ScreenSaver"),
        QStringLiteral("Inhibit"));
    msg << QStringLiteral("MoonPlayer") << QStringLiteral("Playing video");
    QDBusReply<uint> reply = QDBusConnection::sessionBus().call(msg);
    return reply.isValid() ? reply.value() : 0;
}

static uint inhibitGnome(void)
{
    QDBusMessage msg = QDBusMessage::createMethodCall(
        QStringLiteral("org.gnome.SessionManager"),
        QStringLiteral("/org/gnome/SessionManager"),
        QStringLiteral("org.gnome.SessionManager"),
        QStringLiteral("Inhibit"));
    // flags: 8 == GTK_APPLICATION_INHIBIT_IDLE (inhibit the session being idle)
    msg << QStringLiteral("MoonPlayer") << 0u
        << QStringLiteral("Playing video") << 8u;
    QDBusReply<uint> reply = QDBusConnection::sessionBus().call(msg);
    return reply.isValid() ? reply.value() : 0;
}

void ScreenSaver::setInhibited(bool inhibited)
{
    if (inhibited && s_cookie == 0)
    {
        s_cookie = inhibitFreedesktop();
        s_useGnome = (s_cookie == 0);
        if (s_cookie == 0)
            s_cookie = inhibitGnome();
        if (s_cookie == 0)
            qWarning("Failed to inhibit the screen saver");
    }
    else if (!inhibited && s_cookie != 0)
    {
        QDBusMessage msg = QDBusMessage::createMethodCall(
            s_useGnome ? QStringLiteral("org.gnome.SessionManager")
                       : QStringLiteral("org.freedesktop.ScreenSaver"),
            s_useGnome ? QStringLiteral("/org/gnome/SessionManager")
                       : QStringLiteral("/org/freedesktop/ScreenSaver"),
            s_useGnome ? QStringLiteral("org.gnome.SessionManager")
                       : QStringLiteral("org.freedesktop.ScreenSaver"),
            QStringLiteral("UnInhibit"));
        msg << s_cookie;
        QDBusConnection::sessionBus().call(msg, QDBus::NoBlock);
        s_cookie = 0;
    }
}
