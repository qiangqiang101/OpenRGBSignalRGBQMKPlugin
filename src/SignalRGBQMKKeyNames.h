/*---------------------------------------------------------*\
| SignalRGBQMKKeyNames.h                                    |
|                                                           |
|   Translates SignalRGB key names ("Esc", "Left Shift",    |
|   "Num 7") to OpenRGB's standard key names ("Key:         |
|   Escape", ...) so OpenRGB's LED view can label them.     |
|                                                           |
|   SPDX-License-Identifier: GPL-2.0-or-later               |
\*---------------------------------------------------------*/

#pragma once

#include <string>

/*---------------------------------------------------------*\
| Returns the OpenRGB key name for a SignalRGB key name, or |
| the name unchanged if it isn't a recognized key (e.g.     |
| "UnderGlow3" or macro keys).                              |
\*---------------------------------------------------------*/
std::string SignalRGBQMKToOpenRGBKeyName(const std::string& name);
