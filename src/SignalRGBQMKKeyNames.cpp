/*---------------------------------------------------------*\
| SignalRGBQMKKeyNames.cpp                                  |
|                                                           |
|   Translates SignalRGB key names to OpenRGB key names.    |
|                                                           |
|   SPDX-License-Identifier: GPL-2.0-or-later               |
\*---------------------------------------------------------*/

#include "SignalRGBQMKKeyNames.h"
#include "RGBControllerKeyNames.h"

#include <cctype>
#include <map>

/*---------------------------------------------------------*\
| Lowercase and drop whitespace: "Left Shift", "left shift" |
| and "LeftShift" all become "leftshift".                   |
\*---------------------------------------------------------*/
static std::string Normalize(const std::string& name)
{
    std::string out;

    for(char c : name)
    {
        if(!std::isspace((unsigned char)c))
        {
            out += (char)std::tolower((unsigned char)c);
        }
    }

    return(out);
}

static const std::map<std::string, std::string>& GetKeyNameMap()
{
    static const std::map<std::string, std::string> key_map = []()
    {
        std::map<std::string, std::string> map;

        /*-------------------------------------------------*\
        | OpenRGB's own names, so "Page Up", "Caps Lock",   |
        | "Number Pad 7" etc. match directly                |
        \*-------------------------------------------------*/
        const char* openrgb_names[] =
        {
            KEY_EN_ESCAPE, KEY_EN_F1, KEY_EN_F2, KEY_EN_F3, KEY_EN_F4, KEY_EN_F5, KEY_EN_F6, KEY_EN_F7, KEY_EN_F8,
            KEY_EN_F9, KEY_EN_F10, KEY_EN_F11, KEY_EN_F12, KEY_EN_PRINT_SCREEN, KEY_EN_SCROLL_LOCK, KEY_EN_PAUSE_BREAK,
            KEY_EN_BACK_TICK, KEY_EN_1, KEY_EN_2, KEY_EN_3, KEY_EN_4, KEY_EN_5, KEY_EN_6, KEY_EN_7, KEY_EN_8, KEY_EN_9,
            KEY_EN_0, KEY_EN_MINUS, KEY_EN_EQUALS, KEY_EN_BACKSPACE, KEY_EN_INSERT, KEY_EN_HOME, KEY_EN_PAGE_UP,
            KEY_EN_TAB, KEY_EN_Q, KEY_EN_W, KEY_EN_E, KEY_EN_R, KEY_EN_T, KEY_EN_Y, KEY_EN_U, KEY_EN_I, KEY_EN_O,
            KEY_EN_P, KEY_EN_LEFT_BRACKET, KEY_EN_RIGHT_BRACKET, KEY_EN_ANSI_BACK_SLASH, KEY_EN_DELETE, KEY_EN_END,
            KEY_EN_PAGE_DOWN, KEY_EN_CAPS_LOCK, KEY_EN_A, KEY_EN_S, KEY_EN_D, KEY_EN_F, KEY_EN_G, KEY_EN_H, KEY_EN_J,
            KEY_EN_K, KEY_EN_L, KEY_EN_SEMICOLON, KEY_EN_QUOTE, KEY_EN_POUND, KEY_EN_ANSI_ENTER, KEY_EN_LEFT_SHIFT,
            KEY_EN_ISO_BACK_SLASH, KEY_EN_Z, KEY_EN_X, KEY_EN_C, KEY_EN_V, KEY_EN_B, KEY_EN_N, KEY_EN_M, KEY_EN_COMMA,
            KEY_EN_PERIOD, KEY_EN_FORWARD_SLASH, KEY_EN_RIGHT_SHIFT, KEY_EN_UP_ARROW, KEY_EN_LEFT_CONTROL,
            KEY_EN_LEFT_WINDOWS, KEY_EN_LEFT_FUNCTION, KEY_EN_LEFT_ALT, KEY_EN_SPACE, KEY_EN_RIGHT_ALT,
            KEY_EN_RIGHT_FUNCTION, KEY_EN_RIGHT_WINDOWS, KEY_EN_MENU, KEY_EN_RIGHT_CONTROL, KEY_EN_LEFT_ARROW,
            KEY_EN_DOWN_ARROW, KEY_EN_RIGHT_ARROW, KEY_EN_NUMPAD_LOCK, KEY_EN_NUMPAD_DIVIDE, KEY_EN_NUMPAD_TIMES,
            KEY_EN_NUMPAD_MINUS, KEY_EN_NUMPAD_PLUS, KEY_EN_NUMPAD_PERIOD, KEY_EN_NUMPAD_ENTER, KEY_EN_NUMPAD_EQUAL,
            KEY_EN_NUMPAD_0, KEY_EN_NUMPAD_1, KEY_EN_NUMPAD_2, KEY_EN_NUMPAD_3, KEY_EN_NUMPAD_4, KEY_EN_NUMPAD_5,
            KEY_EN_NUMPAD_6, KEY_EN_NUMPAD_7, KEY_EN_NUMPAD_8, KEY_EN_NUMPAD_9, KEY_EN_MEDIA_PLAY_PAUSE,
            KEY_EN_MEDIA_PREVIOUS, KEY_EN_MEDIA_NEXT, KEY_EN_MEDIA_STOP, KEY_EN_MEDIA_MUTE, KEY_EN_MEDIA_VOLUME_DOWN,
            KEY_EN_MEDIA_VOLUME_UP,
        };

        for(const char* name : openrgb_names)
        {
            std::string full = name;
            std::string bare = full.substr(full.find(": ") + 2);

            map[Normalize(bare)] = full;
        }

        /*-------------------------------------------------*\
        | Names used by SignalRGB plugins                   |
        \*-------------------------------------------------*/
        const std::pair<const char*, const char*> aliases[] =
        {
            { "esc",        KEY_EN_ESCAPE },        { "~",          KEY_EN_BACK_TICK },     { "grave",      KEY_EN_BACK_TICK },
            { "tilde",      KEY_EN_BACK_TICK },     { "+",          KEY_EN_EQUALS },        { "bksp",       KEY_EN_BACKSPACE },
            { "back",       KEY_EN_BACKSPACE },     { "del",        KEY_EN_DELETE },        { "ins",        KEY_EN_INSERT },
            { "pgup",       KEY_EN_PAGE_UP },       { "pgdn",       KEY_EN_PAGE_DOWN },     { "pgdown",     KEY_EN_PAGE_DOWN },
            { "caps",       KEY_EN_CAPS_LOCK },     { "return",     KEY_EN_ANSI_ENTER },    { "\\",         KEY_EN_ANSI_BACK_SLASH },
            { "|",          KEY_EN_ANSI_BACK_SLASH },{ "shift",     KEY_EN_LEFT_SHIFT },    { "lshift",     KEY_EN_LEFT_SHIFT },
            { "rshift",     KEY_EN_RIGHT_SHIFT },   { "ctrl",       KEY_EN_LEFT_CONTROL },  { "lctrl",      KEY_EN_LEFT_CONTROL },
            { "leftctrl",   KEY_EN_LEFT_CONTROL },  { "rctrl",      KEY_EN_RIGHT_CONTROL }, { "rightctrl",  KEY_EN_RIGHT_CONTROL },
            { "win",        KEY_EN_LEFT_WINDOWS },  { "lwin",       KEY_EN_LEFT_WINDOWS },  { "leftwin",    KEY_EN_LEFT_WINDOWS },
            { "windows",    KEY_EN_LEFT_WINDOWS },  { "super",      KEY_EN_LEFT_WINDOWS },  { "gui",        KEY_EN_LEFT_WINDOWS },
            { "lgui",       KEY_EN_LEFT_WINDOWS },  { "cmd",        KEY_EN_LEFT_WINDOWS },  { "rwin",       KEY_EN_RIGHT_WINDOWS },
            { "rightwin",   KEY_EN_RIGHT_WINDOWS }, { "rgui",       KEY_EN_RIGHT_WINDOWS }, { "alt",        KEY_EN_LEFT_ALT },
            { "lalt",       KEY_EN_LEFT_ALT },      { "option",     KEY_EN_LEFT_ALT },      { "ralt",       KEY_EN_RIGHT_ALT },
            { "altgr",      KEY_EN_RIGHT_ALT },     { "fn",         KEY_EN_RIGHT_FUNCTION },{ "fn1",        KEY_EN_RIGHT_FUNCTION },
            { "function",   KEY_EN_RIGHT_FUNCTION },{ "lfn",        KEY_EN_LEFT_FUNCTION }, { "fn2",        KEY_EN_LEFT_FUNCTION },
            { "app",        KEY_EN_MENU },          { "apps",       KEY_EN_MENU },          { "context",    KEY_EN_MENU },
            { "contextmenu",KEY_EN_MENU },          { "spacebar",   KEY_EN_SPACE },         { "up",         KEY_EN_UP_ARROW },
            { "down",       KEY_EN_DOWN_ARROW },    { "left",       KEY_EN_LEFT_ARROW },    { "right",      KEY_EN_RIGHT_ARROW },
            { "prtsc",      KEY_EN_PRINT_SCREEN },  { "prtscn",     KEY_EN_PRINT_SCREEN },  { "printscr",   KEY_EN_PRINT_SCREEN },
            { "printscrn",  KEY_EN_PRINT_SCREEN },  { "screenshot", KEY_EN_PRINT_SCREEN },  { "scrlk",      KEY_EN_SCROLL_LOCK },
            { "scroll",     KEY_EN_SCROLL_LOCK },   { "pause",      KEY_EN_PAUSE_BREAK },   { "break",      KEY_EN_PAUSE_BREAK },
            { "numlk",      KEY_EN_NUMPAD_LOCK },   { "mute",       KEY_EN_MEDIA_MUTE },    { "volumemute", KEY_EN_MEDIA_MUTE },
            { "volup",      KEY_EN_MEDIA_VOLUME_UP },{ "volumeup",  KEY_EN_MEDIA_VOLUME_UP },{ "vol+",      KEY_EN_MEDIA_VOLUME_UP },
            { "voldown",    KEY_EN_MEDIA_VOLUME_DOWN },{ "volumedown", KEY_EN_MEDIA_VOLUME_DOWN },{ "vol-",  KEY_EN_MEDIA_VOLUME_DOWN },
            { "play",       KEY_EN_MEDIA_PLAY_PAUSE },{ "playpause", KEY_EN_MEDIA_PLAY_PAUSE },{ "next",     KEY_EN_MEDIA_NEXT },
            { "nexttrack",  KEY_EN_MEDIA_NEXT },    { "prev",       KEY_EN_MEDIA_PREVIOUS },{ "previous",   KEY_EN_MEDIA_PREVIOUS },
            { "prevtrack",  KEY_EN_MEDIA_PREVIOUS },{ "stop",       KEY_EN_MEDIA_STOP },
            { "pausebreak", KEY_EN_PAUSE_BREAK },   { "backslash",  KEY_EN_ANSI_BACK_SLASH },{ "<",         KEY_EN_ISO_BACK_SLASH },
            { "iso_<",      KEY_EN_ISO_BACK_SLASH },{ "iso\\",      KEY_EN_ISO_BACK_SLASH },{ "iso_#",      KEY_EN_POUND },
            { "isoenter",   KEY_EN_ISO_ENTER },     { "mediaplaypause", KEY_EN_MEDIA_PLAY_PAUSE },{ "medianexttrack", KEY_EN_MEDIA_NEXT },
            { "mediaprevioustrack", KEY_EN_MEDIA_PREVIOUS },{ "mediastop", KEY_EN_MEDIA_STOP },{ "mediamute", KEY_EN_MEDIA_MUTE },
        };

        for(const std::pair<const char*, const char*>& alias : aliases)
        {
            map[alias.first] = alias.second;
        }

        return(map);
    }();

    return(key_map);
}

std::string SignalRGBQMKToOpenRGBKeyName(const std::string& name)
{
    if(name.rfind("Key: ", 0) == 0)
    {
        return(name);
    }

    const std::map<std::string, std::string>& key_map = GetKeyNameMap();
    std::string                               key     = Normalize(name);

    /*-----------------------------------------------------*\
    | Number pad keys: "Num 7", "Numpad +", "NP Enter",     |
    | "KP /" -> "Number Pad 7", ... ("Num Lock" excluded)   |
    \*-----------------------------------------------------*/
    const char* numpad_prefixes[] = { "numberpad", "numpad", "keypad", "num", "np", "kp" };

    for(const char* prefix : numpad_prefixes)
    {
        std::string p = prefix;

        if(key.size() > p.size() && key.compare(0, p.size(), p) == 0)
        {
            std::string rest = key.substr(p.size());

            if(rest == "lock" || rest == "lk")
            {
                break;
            }

            std::map<std::string, std::string>::const_iterator it = key_map.find("numberpad" + rest);

            if(it != key_map.end())
            {
                return(it->second);
            }

            break;
        }
    }

    std::map<std::string, std::string>::const_iterator it = key_map.find(key);

    return(it != key_map.end() ? it->second : name);
}
