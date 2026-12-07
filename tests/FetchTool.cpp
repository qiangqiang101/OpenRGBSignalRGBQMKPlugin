/*---------------------------------------------------------*\
| FetchTool.cpp                                             |
|                                                           |
|   Downloads the layouts for a VID/PID from the SignalRGB  |
|   QMK plugin repository, like the plugin does when it     |
|   finds a keyboard without a layout.                      |
|                                                           |
|   Usage: SignalRGBQMKFetchTool VVVV PPPP <output dir>     |
|                                                           |
|   SPDX-License-Identifier: GPL-2.0-or-later               |
\*---------------------------------------------------------*/

#include "SignalRGBQMKLayoutFetcher.h"
#include "SignalRGBQMKLayouts.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>

int main(int argc, char** argv)
{
    if(argc != 4)
    {
        printf("Usage: %s VVVV PPPP <output dir>\n", argv[0]);
        return(2);
    }

    uint16_t            vid         = (uint16_t)strtoul(argv[1], nullptr, 16);
    uint16_t            pid         = (uint16_t)strtoul(argv[2], nullptr, 16);
    filesystem::path    out_dir     = filesystem::u8path(argv[3]);
    filesystem::path    layouts_dir = out_dir / "layouts";
    std::error_code     ec;

    filesystem::create_directories(layouts_dir, ec);

    SignalRGBQMKLayoutFetcher   fetcher(layouts_dir, out_dir / "repo_index.json");
    std::atomic<bool>           cancel { false };
    std::vector<std::string>    saved;
    std::string                 error;

    auto                        start   = std::chrono::steady_clock::now();
    SignalRGBQMKFetchResult     result  = fetcher.Fetch(vid, pid, cancel, saved, error);
    long long                   ms      = (long long)std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count();

    printf("result %d after %lld ms%s%s\n", (int)result, ms, error.empty() ? "" : ": ", error.c_str());

    for(const std::string& file : saved)
    {
        printf("saved %s\n", file.c_str());
    }

    SignalRGBQMKLayoutDatabase  db;
    std::vector<std::string>    messages;

    db.LoadDirectory(layouts_dir, messages);

    for(const std::string& message : messages)
    {
        printf("note: %s\n", message.c_str());
    }

    for(const SignalRGBQMKLayout& layout : db.GetLayouts())
    {
        printf("layout %s: %zu keys, needs %u LEDs\n", layout.id.c_str(), layout.keys.size(), layout.RequiredLEDCount());
    }

    return(result == SIGNALRGB_QMK_FETCH_SAVED ? 0 : 1);
}
