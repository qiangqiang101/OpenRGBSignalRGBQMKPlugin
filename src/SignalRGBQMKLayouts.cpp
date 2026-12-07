/*---------------------------------------------------------*\
| SignalRGBQMKLayouts.cpp                                   |
|                                                           |
|   Keyboard layout loading: native JSON layouts and an     |
|   importer for SignalRGB QMK plugin scripts.              |
|                                                           |
|   SPDX-License-Identifier: GPL-2.0-or-later               |
\*---------------------------------------------------------*/

#include "SignalRGBQMKLayouts.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <regex>
#include <sstream>

using json = nlohmann::json;

/*---------------------------------------------------------*\
| SignalRGBQMKLayout                                        |
\*---------------------------------------------------------*/
bool SignalRGBQMKLayout::MatchesUSB(uint16_t match_vid, uint16_t match_pid) const
{
    if(!has_vid || vid != match_vid)
    {
        return(false);
    }

    return(std::find(pids.begin(), pids.end(), match_pid) != pids.end());
}

unsigned int SignalRGBQMKLayout::RequiredLEDCount() const
{
    unsigned int required = 0;

    for(const SignalRGBQMKLayoutKey& key : keys)
    {
        required = std::max(required, key.led_index + 1);
    }

    return(required);
}

bool SignalRGBQMKLayout::FitsLEDCount(unsigned int led_count) const
{
    return(RequiredLEDCount() <= led_count);
}

/*---------------------------------------------------------*\
| Helpers                                                   |
\*---------------------------------------------------------*/
static bool ReadTextFile(const filesystem::path& path, std::string& out)
{
    std::ifstream file(path, std::ios::in | std::ios::binary);

    if(!file)
    {
        return(false);
    }

    std::stringstream ss;
    ss << file.rdbuf();
    out = ss.str();

    /*-----------------------------------------------------*\
    | Strip a UTF-8 BOM                                     |
    \*-----------------------------------------------------*/
    if(out.size() >= 3 && (unsigned char)out[0] == 0xEF && (unsigned char)out[1] == 0xBB && (unsigned char)out[2] == 0xBF)
    {
        out.erase(0, 3);
    }

    return(true);
}

static bool JSONToUInt(const json& value, unsigned long& out)
{
    try
    {
        if(value.is_number_unsigned() || value.is_number_integer())
        {
            long long v = value.get<long long>();

            if(v < 0)
            {
                return(false);
            }

            out = (unsigned long)v;
            return(true);
        }

        if(value.is_number_float())
        {
            double v = value.get<double>();

            if(v < 0)
            {
                return(false);
            }

            out = (unsigned long)v;
            return(true);
        }

        if(value.is_string())
        {
            std::string s = value.get<std::string>();
            std::size_t used = 0;

            out = std::stoul(s, &used, 0);
            return(used == s.size());
        }
    }
    catch(...)
    {
    }

    return(false);
}

static bool JSONToInt(const json& value, int& out)
{
    if(value.is_number())
    {
        out = (int)std::floor(value.get<double>());
        return(true);
    }

    return(false);
}

static std::string PathToUTF8(const filesystem::path& path)
{
    return(path.u8string());
}

/*---------------------------------------------------------*\
| Native JSON layouts                                       |
|                                                           |
| A file holds one layout object, an array of them, or     |
| { "layouts": [ ... ] }. See layouts/README.md.            |
\*---------------------------------------------------------*/
bool SignalRGBQMKLayoutDatabase::ParseJSONLayouts(const json& root, const std::string& source_name, std::vector<SignalRGBQMKLayout>& out, std::string& error)
{
    std::vector<json> entries;

    if(root.is_array())
    {
        entries.assign(root.begin(), root.end());
    }
    else if(root.is_object() && root.contains("layouts") && root["layouts"].is_array())
    {
        entries.assign(root["layouts"].begin(), root["layouts"].end());
    }
    else if(root.is_object())
    {
        entries.push_back(root);
    }
    else
    {
        error = "expected a layout object or array";
        return(false);
    }

    std::vector<SignalRGBQMKLayout> parsed;

    for(std::size_t entry_idx = 0; entry_idx < entries.size(); entry_idx++)
    {
        const json&         entry   = entries[entry_idx];
        SignalRGBQMKLayout  layout;
        std::string         where   = "layout " + std::to_string(entry_idx);

        if(!entry.is_object())
        {
            error = where + ": not an object";
            return(false);
        }

        layout.name     = entry.value("name", "");
        layout.vendor   = entry.value("vendor", "");
        layout.variant  = entry.value("variant", "");
        layout.source   = source_name;

        if(layout.name.empty())
        {
            error = where + ": missing \"name\"";
            return(false);
        }

        where = "layout \"" + layout.name + "\"";

        /*-------------------------------------------------*\
        | USB IDs: numbers or "0x1234" strings, pid may be  |
        | a list                                            |
        \*-------------------------------------------------*/
        if(entry.contains("vid"))
        {
            unsigned long v;

            if(!JSONToUInt(entry["vid"], v) || v > 0xFFFF)
            {
                error = where + ": invalid \"vid\"";
                return(false);
            }

            layout.vid      = (uint16_t)v;
            layout.has_vid  = true;
        }

        if(entry.contains("pid"))
        {
            json pid_list = entry["pid"].is_array() ? entry["pid"] : json::array({ entry["pid"] });

            for(const json& pid : pid_list)
            {
                unsigned long v;

                if(!JSONToUInt(pid, v) || v > 0xFFFF)
                {
                    error = where + ": invalid \"pid\"";
                    return(false);
                }

                layout.pids.push_back((uint16_t)v);
            }
        }

        if(layout.has_vid && layout.pids.empty())
        {
            error = where + ": \"vid\" given without \"pid\"";
            return(false);
        }

        if(entry.contains("unique_id"))
        {
            const json& uid = entry["unique_id"];

            if(!uid.is_array() || uid.size() != 3)
            {
                error = where + ": \"unique_id\" must be an array of 3 bytes";
                return(false);
            }

            for(std::size_t i = 0; i < 3; i++)
            {
                unsigned long v;

                if(!JSONToUInt(uid[i], v) || v > 0xFF)
                {
                    error = where + ": invalid \"unique_id\" byte";
                    return(false);
                }

                layout.unique_id[i] = (uint8_t)v;
            }

            layout.has_unique_id = true;
        }

        if(!entry.contains("keys") || !entry["keys"].is_array() || entry["keys"].empty())
        {
            error = where + ": missing or empty \"keys\" array";
            return(false);
        }

        for(std::size_t key_idx = 0; key_idx < entry["keys"].size(); key_idx++)
        {
            const json&             key_json = entry["keys"][key_idx];
            SignalRGBQMKLayoutKey   key;
            unsigned long           led;
            std::string             key_where = where + " key " + std::to_string(key_idx);

            if(!key_json.is_object() || !key_json.contains("led") || !JSONToUInt(key_json["led"], led) || led > 254)
            {
                error = key_where + ": missing or invalid \"led\" (0-254)";
                return(false);
            }

            key.led_index   = (unsigned int)led;
            key.name        = key_json.value("name", "LED " + std::to_string(led));

            bool has_pos    = false;

            if(key_json.contains("x") && key_json.contains("y"))
            {
                has_pos = JSONToInt(key_json["x"], key.x) && JSONToInt(key_json["y"], key.y);
            }
            else if(key_json.contains("position") && key_json["position"].is_array() && key_json["position"].size() >= 2)
            {
                has_pos = JSONToInt(key_json["position"][0], key.x) && JSONToInt(key_json["position"][1], key.y);
            }

            if(!has_pos || key.x < 0 || key.y < 0)
            {
                error = key_where + ": missing or negative position (\"x\"/\"y\")";
                return(false);
            }

            layout.keys.push_back(key);
        }

        std::string suffix = !layout.variant.empty() ? layout.variant : layout.name;

        layout.id = source_name + "/" + suffix;

        parsed.push_back(layout);
    }

    out.insert(out.end(), parsed.begin(), parsed.end());
    return(true);
}

/*---------------------------------------------------------*\
| SignalRGB script import                                   |
\*---------------------------------------------------------*/
std::string SignalRGBQMKLayoutDatabase::StripJSComments(const std::string& script)
{
    std::string out;
    out.reserve(script.size());

    std::size_t i         = 0;
    char        last_code = 0;  /* Last non-space char outside comments */

    while(i < script.size())
    {
        char c = script[i];
        char n = (i + 1 < script.size()) ? script[i + 1] : 0;

        /*-------------------------------------------------*\
        | Strings                                           |
        \*-------------------------------------------------*/
        if(c == '"' || c == '\'' || c == '`')
        {
            char quote = c;
            out += c;
            i++;

            while(i < script.size() && script[i] != quote)
            {
                if(script[i] == '\\' && i + 1 < script.size())
                {
                    out += script[i++];
                }

                if(quote != '`' && script[i] == '\n')
                {
                    break;      /* Unterminated string, give up on it */
                }

                out += script[i++];
            }

            if(i < script.size() && script[i] == quote)
            {
                out += script[i++];
            }

            last_code = quote;
            continue;
        }

        /*-------------------------------------------------*\
        | Comments                                          |
        \*-------------------------------------------------*/
        if(c == '/' && n == '/')
        {
            while(i < script.size() && script[i] != '\n')
            {
                i++;
            }
            continue;
        }

        if(c == '/' && n == '*')
        {
            std::size_t end = script.find("*/", i + 2);
            i = (end == std::string::npos) ? script.size() : end + 2;
            out += ' ';
            continue;
        }

        /*-------------------------------------------------*\
        | Regex literals: a '/' where an operand is         |
        | expected. They can contain quotes, so copy them   |
        | through without entering string mode.             |
        \*-------------------------------------------------*/
        if(c == '/' && (last_code == 0 || std::strchr("(,=:[!&|?{};", last_code) != nullptr))
        {
            out += script[i++];
            bool in_class = false;

            while(i < script.size() && script[i] != '\n')
            {
                char r = script[i];
                out += r;
                i++;

                if(r == '\\' && i < script.size())
                {
                    out += script[i++];
                    continue;
                }

                if(r == '[') in_class = true;
                else if(r == ']') in_class = false;
                else if(r == '/' && !in_class) break;
            }

            last_code = '/';
            continue;
        }

        if(!std::isspace((unsigned char)c))
        {
            last_code = c;
        }

        out += c;
        i++;
    }

    return(out);
}

/*---------------------------------------------------------*\
| Find the end of a bracketed literal starting at start     |
| (which must be '[' or '{'). Comments must already be      |
| stripped. Returns npos if unbalanced.                     |
\*---------------------------------------------------------*/
static std::size_t FindLiteralEnd(const std::string& text, std::size_t start)
{
    int depth = 0;

    for(std::size_t i = start; i < text.size(); i++)
    {
        char c = text[i];

        if(c == '"' || c == '\'' || c == '`')
        {
            char quote = c;

            for(i++; i < text.size() && text[i] != quote; i++)
            {
                if(text[i] == '\\')
                {
                    i++;
                }
            }
            continue;
        }

        if(c == '[' || c == '{')
        {
            depth++;
        }
        else if(c == ']' || c == '}')
        {
            depth--;

            if(depth == 0)
            {
                return(i);
            }
        }
    }

    return(std::string::npos);
}

bool SignalRGBQMKLayoutDatabase::JSLiteralToJSON(const std::string& literal, json& out)
{
    /*-----------------------------------------------------*\
    | Convert a plain JS array/object literal to JSON:      |
    | single-quoted strings, hex numbers, trailing commas,  |
    | and unquoted object keys.                             |
    \*-----------------------------------------------------*/
    std::string converted;
    converted.reserve(literal.size());

    for(std::size_t i = 0; i < literal.size(); i++)
    {
        char c = literal[i];

        if(c == '"' || c == '\'' || c == '`')
        {
            char quote = c;
            converted += '"';

            for(i++; i < literal.size() && literal[i] != quote; i++)
            {
                char s = literal[i];

                if(s == '\\' && i + 1 < literal.size())
                {
                    char e = literal[++i];

                    if(e == '\'' || e == '`')
                    {
                        converted += e;                 /* \' is not valid JSON */
                    }
                    else
                    {
                        converted += '\\';
                        converted += e;
                    }
                    continue;
                }

                if(s == '"')
                {
                    converted += "\\\"";
                }
                else if(s == '\n')
                {
                    converted += "\\n";
                }
                else if(s == '\t')
                {
                    converted += "\\t";
                }
                else
                {
                    converted += s;
                }
            }

            converted += '"';
            continue;
        }

        if(c == '0' && i + 1 < literal.size() && (literal[i + 1] == 'x' || literal[i + 1] == 'X'))
        {
            std::size_t end = i + 2;

            while(end < literal.size() && std::isxdigit((unsigned char)literal[end]))
            {
                end++;
            }

            converted += std::to_string(std::stoul(literal.substr(i + 2, end - i - 2), nullptr, 16));
            i = end - 1;
            continue;
        }

        if(c == ',')
        {
            std::size_t next = literal.find_first_not_of(" \t\r\n", i + 1);

            if(next != std::string::npos && (literal[next] == ']' || literal[next] == '}'))
            {
                continue;
            }
        }

        /*-------------------------------------------------*\
        | Unquoted object keys: { name: 1 }                 |
        \*-------------------------------------------------*/
        if(std::isalpha((unsigned char)c) || c == '_')
        {
            std::size_t end = i;

            while(end < literal.size() && (std::isalnum((unsigned char)literal[end]) || literal[end] == '_'))
            {
                end++;
            }

            std::string word = literal.substr(i, end - i);
            std::size_t next = literal.find_first_not_of(" \t\r\n", end);

            if(next != std::string::npos && literal[next] == ':')
            {
                converted += "\"" + word + "\"";
            }
            else
            {
                converted += word;  /* true/false/null, or something JSON will reject */
            }

            i = end - 1;
            continue;
        }

        converted += c;
    }

    out = json::parse(converted, nullptr, false);

    return(!out.is_discarded());
}

static std::vector<uint16_t> ParseNumberList(const std::string& text)
{
    std::vector<uint16_t> numbers;
    std::regex            number_regex(R"(0[xX][0-9a-fA-F]+|\d+)");

    for(std::sregex_iterator it(text.begin(), text.end(), number_regex), end; it != end; ++it)
    {
        unsigned long v = std::stoul(it->str(), nullptr, 0);

        if(v <= 0xFFFF)
        {
            numbers.push_back((uint16_t)v);
        }
    }

    return(numbers);
}

/*---------------------------------------------------------*\
| VendorId()/ProductId() of a script with comments already  |
| stripped                                                  |
\*---------------------------------------------------------*/
static void ParseUSBIds(const std::string& code, std::vector<uint16_t>& vids, std::vector<uint16_t>& pids)
{
    std::smatch match;

    if(std::regex_search(code, match, std::regex(R"(function\s+VendorId\s*\(\s*\)\s*\{\s*return\s*([^;}]*))")))
    {
        vids = ParseNumberList(match[1].str());
    }

    if(std::regex_search(code, match, std::regex(R"(function\s+ProductId\s*\(\s*\)\s*\{\s*return\s*([^;}]*))")))
    {
        pids = ParseNumberList(match[1].str());
    }
}

void SignalRGBQMKLayoutDatabase::ParseSignalRGBScriptUSBIds(const std::string& script, std::vector<uint16_t>& vids, std::vector<uint16_t>& pids)
{
    vids.clear();
    pids.clear();

    ParseUSBIds(StripJSComments(script), vids, pids);
}

static std::string HexId(uint16_t value)
{
    char text[8];
    snprintf(text, sizeof(text), "0x%04X", value);
    return(text);
}

json SignalRGBQMKLayoutDatabase::LayoutsToJSON(const std::vector<SignalRGBQMKLayout>& layouts_to_save)
{
    json list = json::array();

    for(const SignalRGBQMKLayout& layout : layouts_to_save)
    {
        json entry;

        entry["name"]       = layout.name;

        if(!layout.vendor.empty())
        {
            entry["vendor"] = layout.vendor;
        }

        /*-------------------------------------------------*\
        | Scripts name an unsuffixed variant "default";     |
        | keep that so the layout ID stays the same         |
        \*-------------------------------------------------*/
        entry["variant"]    = layout.variant.empty() ? "default" : layout.variant;

        if(layout.has_vid)
        {
            json pids = json::array();

            for(uint16_t pid : layout.pids)
            {
                pids.push_back(HexId(pid));
            }

            entry["vid"]    = HexId(layout.vid);
            entry["pid"]    = pids;
        }

        if(layout.has_unique_id)
        {
            entry["unique_id"] = { layout.unique_id[0], layout.unique_id[1], layout.unique_id[2] };
        }

        json keys = json::array();

        for(const SignalRGBQMKLayoutKey& key : layout.keys)
        {
            keys.push_back({ { "led", key.led_index }, { "name", key.name }, { "x", key.x }, { "y", key.y } });
        }

        entry["keys"]       = keys;

        list.push_back(entry);
    }

    return(json{ { "layouts", list } });
}

bool SignalRGBQMKLayoutDatabase::ParseSignalRGBScript(const std::string& script, const std::string& source_name, std::vector<SignalRGBQMKLayout>& out, std::string& error)
{
    std::string code = StripJSComments(script);
    std::smatch match;

    /*-----------------------------------------------------*\
    | Metadata: Name(), VendorId(), ProductId()             |
    \*-----------------------------------------------------*/
    std::string name = source_name;

    if(std::regex_search(code, match, std::regex(R"(function\s+Name\s*\(\s*\)\s*\{\s*return\s*\"([^\"]*)\")"))
    || std::regex_search(code, match, std::regex(R"(function\s+Name\s*\(\s*\)\s*\{\s*return\s*'([^']*)')")))
    {
        name = match[1].str();
    }

    std::vector<uint16_t> vids;
    std::vector<uint16_t> pids;

    ParseUSBIds(code, vids, pids);

    /*-----------------------------------------------------*\
    | Find vKeys<S>/vKeyNames<S>/vKeyPositions<S> (or the   |
    | vLeds* equivalents). Each suffix S is one variant,    |
    | e.g. vKeysProAnsi + vKeyPositionsProAnsi.             |
    \*-----------------------------------------------------*/
    struct Arrays
    {
        json indices;
        json names;
        json positions;
    };

    std::map<std::string, Arrays>   variants;
    std::vector<std::string>        variant_order;
    std::regex                      decl_regex(R"(\b(?:const|let|var)\s+v(Key|Led)(s|Names|Positions)(\w*)\s*=\s*\[)");

    for(std::sregex_iterator it(code.begin(), code.end(), decl_regex), end; it != end; ++it)
    {
        std::size_t open  = (std::size_t)(it->position(0) + it->length(0) - 1);
        std::size_t close = FindLiteralEnd(code, open);

        if(close == std::string::npos)
        {
            continue;
        }

        json value;

        if(!JSLiteralToJSON(code.substr(open, close - open + 1), value) || !value.is_array() || value.empty())
        {
            continue;
        }

        std::string key  = (*it)[1].str() + ":" + (*it)[3].str();
        std::string kind = (*it)[2].str();

        if(variants.find(key) == variants.end())
        {
            variant_order.push_back(key);
        }

        Arrays& arrays = variants[key];

        if(kind == "s")             arrays.indices   = value;
        else if(kind == "Names")    arrays.names     = value;
        else                        arrays.positions = value;
    }

    std::vector<SignalRGBQMKLayout> parsed;

    for(const std::string& key : variant_order)
    {
        const Arrays& arrays = variants[key];

        if(!arrays.indices.is_array() || !arrays.positions.is_array())
        {
            continue;
        }

        std::string         suffix = key.substr(key.find(':') + 1);
        SignalRGBQMKLayout  layout;

        layout.name     = name;
        layout.variant  = suffix;
        layout.source   = source_name;
        layout.id       = source_name + "/" + (suffix.empty() ? "default" : suffix);

        if(!vids.empty() && !pids.empty())
        {
            layout.vid      = vids[0];
            layout.pids     = pids;
            layout.has_vid  = true;
        }

        std::size_t count = std::min(arrays.indices.size(), arrays.positions.size());

        for(std::size_t i = 0; i < count; i++)
        {
            unsigned long           led;
            SignalRGBQMKLayoutKey   key_entry;
            const json&             pos = arrays.positions[i];

            if(!JSONToUInt(arrays.indices[i], led) || led > 254)
            {
                continue;
            }

            if(!pos.is_array() || pos.size() < 2 || !JSONToInt(pos[0], key_entry.x) || !JSONToInt(pos[1], key_entry.y) || key_entry.x < 0 || key_entry.y < 0)
            {
                continue;
            }

            key_entry.led_index = (unsigned int)led;

            if(arrays.names.is_array() && i < arrays.names.size() && arrays.names[i].is_string())
            {
                key_entry.name = arrays.names[i].get<std::string>();
            }
            else
            {
                key_entry.name = "LED " + std::to_string(led);
            }

            layout.keys.push_back(key_entry);
        }

        if(!layout.keys.empty())
        {
            parsed.push_back(layout);
        }
    }

    if(parsed.empty())
    {
        error = "no vKeys/vKeyPositions arrays found (sub-device style plugins are not supported)";
        return(false);
    }

    out.insert(out.end(), parsed.begin(), parsed.end());
    return(true);
}

/*---------------------------------------------------------*\
| Database                                                  |
\*---------------------------------------------------------*/
void SignalRGBQMKLayoutDatabase::Add(const std::vector<SignalRGBQMKLayout>& new_layouts)
{
    layouts.insert(layouts.end(), new_layouts.begin(), new_layouts.end());
}

void SignalRGBQMKLayoutDatabase::LoadDirectory(const filesystem::path& directory, std::vector<std::string>& messages)
{
    std::error_code ec;

    if(!filesystem::is_directory(directory, ec))
    {
        return;
    }

    std::vector<filesystem::path> files;

    for(filesystem::directory_iterator it(directory, ec), end; !ec && it != end; it.increment(ec))
    {
        if(it->is_regular_file(ec))
        {
            files.push_back(it->path());
        }
    }

    std::sort(files.begin(), files.end());

    for(const filesystem::path& file : files)
    {
        std::string ext = PathToUTF8(file.extension());
        std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c){ return (char)std::tolower(c); });

        if(ext != ".json" && ext != ".js")
        {
            continue;
        }

        /*-------------------------------------------------*\
        | A script that was already converted to JSON (e.g. |
        | downloaded) is loaded from the JSON file only     |
        \*-------------------------------------------------*/
        if(ext == ".js")
        {
            filesystem::path converted = file;
            converted.replace_extension(".json");

            if(filesystem::exists(converted, ec))
            {
                continue;
            }
        }

        std::string                     text;
        std::string                     error;
        std::string                     file_name = PathToUTF8(file.filename());
        std::string                     stem      = PathToUTF8(file.stem());
        std::vector<SignalRGBQMKLayout> parsed;
        bool                            ok;

        if(!ReadTextFile(file, text))
        {
            messages.push_back(file_name + ": could not read file");
            continue;
        }

        if(ext == ".json")
        {
            json root = json::parse(text, nullptr, false, true);

            ok = !root.is_discarded();

            if(!ok)
            {
                error = "invalid JSON";
            }
            else
            {
                ok = ParseJSONLayouts(root, stem, parsed, error);
            }
        }
        else
        {
            ok = ParseSignalRGBScript(text, stem, parsed, error);
        }

        if(!ok)
        {
            messages.push_back(file_name + ": " + error);
            continue;
        }

        for(const SignalRGBQMKLayout& layout : parsed)
        {
            if(FindById(layout.id) != nullptr)
            {
                messages.push_back(file_name + ": duplicate layout id " + layout.id + ", skipped");
                continue;
            }

            layouts.push_back(layout);
        }
    }
}

const SignalRGBQMKLayout* SignalRGBQMKLayoutDatabase::FindById(const std::string& id) const
{
    for(const SignalRGBQMKLayout& layout : layouts)
    {
        if(layout.id == id)
        {
            return(&layout);
        }
    }

    return(nullptr);
}

const SignalRGBQMKLayout* SignalRGBQMKLayoutDatabase::FindLayout(uint16_t vid, uint16_t pid, const uint8_t unique_id[3], unsigned int led_count, const std::string& override_id) const
{
    if(!override_id.empty())
    {
        const SignalRGBQMKLayout* layout = FindById(override_id);

        if(layout != nullptr)
        {
            return(layout);
        }
    }

    std::vector<const SignalRGBQMKLayout*> candidates;

    for(const SignalRGBQMKLayout& layout : layouts)
    {
        if(layout.MatchesUSB(vid, pid))
        {
            candidates.push_back(&layout);
        }
    }

    /*-----------------------------------------------------*\
    | 1. Exact unique identifier match                      |
    \*-----------------------------------------------------*/
    for(const SignalRGBQMKLayout* layout : candidates)
    {
        if(layout->has_unique_id && memcmp(layout->unique_id, unique_id, 3) == 0)
        {
            return(layout);
        }
    }

    /*-----------------------------------------------------*\
    | 2. Tightest fit among layouts without a unique        |
    |    identifier, then 3. among all, then 4. the first.  |
    |    Variants usually differ in LED count (e.g. GMMK    |
    |    Pro ANSI 98 vs ISO 99), so the largest layout that |
    |    still fits the firmware's count is the best guess. |
    \*-----------------------------------------------------*/
    for(int pass = 0; pass < 2; pass++)
    {
        const SignalRGBQMKLayout* best = nullptr;

        for(const SignalRGBQMKLayout* layout : candidates)
        {
            if(pass == 0 && layout->has_unique_id)
            {
                continue;
            }

            if(led_count != 0 && !layout->FitsLEDCount(led_count))
            {
                continue;
            }

            if(best == nullptr || (led_count != 0 && layout->RequiredLEDCount() > best->RequiredLEDCount()))
            {
                best = layout;
            }
        }

        if(best != nullptr)
        {
            return(best);
        }
    }

    return(candidates.empty() ? nullptr : candidates[0]);
}
