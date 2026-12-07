/*---------------------------------------------------------*\
| SignalRGBQMKLayoutFetcher.h                               |
|                                                           |
|   Finds the SignalRGB QMK plugin script for a keyboard in |
|   the SRGBmods/qmk-plugins repository and saves its       |
|   layouts as JSON in the layouts folder.                  |
|                                                           |
|   SPDX-License-Identifier: GPL-2.0-or-later               |
\*---------------------------------------------------------*/

#pragma once

#include <atomic>
#include <cstdint>
#include <string>
#include <vector>

#include "filesystem.h"

#define SIGNALRGB_QMK_LAYOUT_REPO   "SRGBmods/qmk-plugins"

enum SignalRGBQMKFetchResult
{
    SIGNALRGB_QMK_FETCH_SAVED,          /* Layout file(s) saved                 */
    SIGNALRGB_QMK_FETCH_NOT_FOUND,      /* Repository has no script for the IDs */
    SIGNALRGB_QMK_FETCH_FAILED,         /* Network or file error                */
};

/*---------------------------------------------------------*\
| Downloads a URL into body. Uses WinHTTP on Windows and    |
| the curl command elsewhere.                               |
\*---------------------------------------------------------*/
bool SignalRGBQMKHttpGet(const std::string& url, std::string& body, std::string& error);

class SignalRGBQMKLayoutFetcher
{
public:
    /*-----------------------------------------------------*\
    | index_file caches the VID/PIDs of every script in the |
    | repository, so later searches only download scripts  |
    | that changed. It must not be inside layouts_dir.      |
    \*-----------------------------------------------------*/
    SignalRGBQMKLayoutFetcher(const filesystem::path& layouts_dir, const filesystem::path& index_file);

    /*-----------------------------------------------------*\
    | Saves every script matching vid/pid as <stem>.json.   |
    | saved_files gets the file names; error explains a     |
    | FAILED result. Stops early when cancel becomes true.  |
    \*-----------------------------------------------------*/
    SignalRGBQMKFetchResult Fetch(uint16_t vid, uint16_t pid, const std::atomic<bool>& cancel, std::vector<std::string>& saved_files, std::string& error);

private:
    filesystem::path        layouts_dir;
    filesystem::path        index_file;
};
