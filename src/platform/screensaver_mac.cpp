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
#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/pwr_mgt/IOPMLib.h>

static IOPMAssertionID s_assertion = kIOPMNullAssertionID;

void ScreenSaver::setInhibited(bool inhibited)
{
    if (inhibited && s_assertion == kIOPMNullAssertionID)
    {
        IOPMAssertionCreateWithName(kIOPMAssertionTypeNoDisplaySleep,
                                    kIOPMAssertionLevelOn,
                                    CFSTR("MoonPlayer is playing video"),
                                    &s_assertion);
    }
    else if (!inhibited && s_assertion != kIOPMNullAssertionID)
    {
        IOPMAssertionRelease(s_assertion);
        s_assertion = kIOPMNullAssertionID;
    }
}
