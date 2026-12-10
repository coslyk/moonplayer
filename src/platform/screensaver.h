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

#ifndef SCREENSAVER_H
#define SCREENSAVER_H

namespace ScreenSaver {

// Prevent the screen from turning off (and the system from sleeping).
// Only state transitions are applied; repeated calls are no-ops.
// Must be called from the GUI thread.
void setInhibited(bool inhibited);

}

#endif // SCREENSAVER_H
