/*---------------------------------------------------------*\
| SignalRGBQMKLog.h                                         |
|                                                           |
|   Logging through the plugin API into OpenRGB's log.      |
|   Level values match LogManager.h's LL_* enum.            |
|                                                           |
|   SPDX-License-Identifier: GPL-2.0-or-later               |
\*---------------------------------------------------------*/

#pragma once

#include "OpenRGBPluginInterface.h"

enum
{
    SRGBQMK_LL_ERROR    = 1,
    SRGBQMK_LL_WARNING  = 2,
    SRGBQMK_LL_INFO     = 3,
    SRGBQMK_LL_VERBOSE  = 4,
};

#define SRGBQMK_LOG(api, level, fmt, ...)                                                   \
    do                                                                                      \
    {                                                                                       \
        if((api) != nullptr)                                                                \
        {                                                                                   \
            (api)->LogEntry(__FILE__, __LINE__, (level), "[SignalRGB QMK] " fmt, ##__VA_ARGS__); \
        }                                                                                   \
    } while(0)
