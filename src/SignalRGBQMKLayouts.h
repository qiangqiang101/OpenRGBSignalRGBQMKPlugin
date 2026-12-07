/*---------------------------------------------------------*\
| SignalRGBQMKLayouts.h                                     |
|                                                           |
|   Keyboard layouts (LED index -> key name and position).  |
|   The SignalRGB firmware only reports an LED count, so    |
|   layouts come from JSON files or are imported from       |
|   SignalRGB QMK plugin scripts (.js).                     |
|                                                           |
|   SPDX-License-Identifier: GPL-2.0-or-later               |
\*---------------------------------------------------------*/

#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>
#include "filesystem.h"

struct SignalRGBQMKLayoutKey
{
    unsigned int    led_index   = 0;    /* Firmware LED index   */
    std::string     name;
    int             x           = 0;
    int             y           = 0;
};

struct SignalRGBQMKLayout
{
    std::string                         id;             /* "<file stem>/<variant>"      */
    std::string                         name;
    std::string                         vendor;
    std::string                         variant;
    std::string                         source;         /* File the layout came from    */

    uint16_t                            vid             = 0;
    std::vector<uint16_t>               pids;
    bool                                has_vid         = false;

    bool                                has_unique_id   = false;
    uint8_t                             unique_id[3]    = { 0, 0, 0 };

    std::vector<SignalRGBQMKLayoutKey>  keys;

    bool                                MatchesUSB(uint16_t vid, uint16_t pid) const;
    bool                                FitsLEDCount(unsigned int led_count) const;
    unsigned int                        RequiredLEDCount() const;
};

class SignalRGBQMKLayoutDatabase
{
public:
    /*-----------------------------------------------------*\
    | Load every *.json and *.js file in a directory.       |
    | Problems are appended to messages, never thrown.      |
    \*-----------------------------------------------------*/
    void                                LoadDirectory(const filesystem::path& directory, std::vector<std::string>& messages);

    void                                Add(const std::vector<SignalRGBQMKLayout>& new_layouts);
    void                                Clear()                 { layouts.clear(); }
    const std::vector<SignalRGBQMKLayout>& GetLayouts() const   { return layouts; }
    const SignalRGBQMKLayout*           FindById(const std::string& id) const;

    /*-----------------------------------------------------*\
    | Choose a layout for a device. An override ID (from    |
    | settings) wins; otherwise VID/PID match, preferring a |
    | matching unique identifier, then layouts that fit the |
    | reported LED count.                                   |
    \*-----------------------------------------------------*/
    const SignalRGBQMKLayout*           FindLayout(uint16_t vid, uint16_t pid, const uint8_t unique_id[3], unsigned int led_count, const std::string& override_id) const;

    /*-----------------------------------------------------*\
    | Parsers, exposed for testing                          |
    \*-----------------------------------------------------*/
    static bool                         ParseJSONLayouts(const nlohmann::json& json, const std::string& source_name, std::vector<SignalRGBQMKLayout>& out, std::string& error);
    static bool                         ParseSignalRGBScript(const std::string& script, const std::string& source_name, std::vector<SignalRGBQMKLayout>& out, std::string& error);
    static void                         ParseSignalRGBScriptUSBIds(const std::string& script, std::vector<uint16_t>& vids, std::vector<uint16_t>& pids);

    /*-----------------------------------------------------*\
    | Layouts in the JSON layout file format. Loading the   |
    | result from "<stem>.json" gives the same layout IDs   |
    | as the script "<stem>.js".                            |
    \*-----------------------------------------------------*/
    static nlohmann::json               LayoutsToJSON(const std::vector<SignalRGBQMKLayout>& layouts_to_save);

    /*-----------------------------------------------------*\
    | Helpers, exposed for testing                          |
    \*-----------------------------------------------------*/
    static std::string                  StripJSComments(const std::string& script);
    static bool                         JSLiteralToJSON(const std::string& literal, nlohmann::json& out);

private:
    std::vector<SignalRGBQMKLayout>     layouts;
};
