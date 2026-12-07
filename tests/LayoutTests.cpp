/*---------------------------------------------------------*\
| LayoutTests.cpp                                           |
|                                                           |
|   Tests for the layout parsers. Pass a directory to also  |
|   load every layout file in it and print a summary.       |
|                                                           |
|   SPDX-License-Identifier: GPL-2.0-or-later               |
\*---------------------------------------------------------*/

#include "SignalRGBQMKLayouts.h"
#include "SignalRGBQMKKeyNames.h"

#include <cstdio>
#include <cstring>
#include <string>

static int failures = 0;

#define CHECK(cond)                                                             \
    do                                                                          \
    {                                                                           \
        if(!(cond))                                                             \
        {                                                                       \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);              \
            failures++;                                                         \
        }                                                                       \
    } while(0)

/*---------------------------------------------------------*\
| A synthetic script in the shape of SignalRGB QMK plugins: |
| two variants, commented-out metadata, a regex literal     |
| containing a quote, hex numbers and trailing commas.      |
\*---------------------------------------------------------*/
static const char* TEST_SCRIPT = R"JS(
export function Name() { return "Test Board QMK Keyboard"; }
//export function VendorId() { return 0x1111; }
export function VendorId() { return 0x320F; }
export function ProductId() { return [0x5044, 0x5045]; }
/* const vKeysCommented = [ 99 ]; const vKeyPositionsCommented = [ [0,0] ]; */

const vKeysAnsi =
[
	0, 0x02, 1, // second key uses a hex index
	3,
];
const vKeyNamesAnsi =
[
	"Esc", 'Q', "Say \"hi\"", 'It\'s',
];
const vKeyPositionsAnsi =
[
	[0, 0], [1, 0], [0, 1], [1, 1],
];

let vKeys = [];
let vKeyNames = [];
let vKeyPositions = [];

const vKeysIso = [ 0, 1, 2, 3, 4 ];
const vKeyPositionsIso = [ [0,0], [1,0], [2,0], [0,1], [1,1] ];

function hexToRgb(hex)
{
	const result = /^#?(["a-f\d]{2})$/i.exec(hex);   // regex containing a quote
	return result;
}
)JS";

static void TestStripComments()
{
    std::string out = SignalRGBQMKLayoutDatabase::StripJSComments("a // x \"y\nb /* z */ c \"// not a comment\" d = /'/g; e");

    CHECK(out.find("x") == std::string::npos);
    CHECK(out.find("z") == std::string::npos);
    CHECK(out.find("\"// not a comment\"") != std::string::npos);
    CHECK(out.find("/'/g") != std::string::npos);
    CHECK(out.find(" e") != std::string::npos);
}

static void TestLiteralToJSON()
{
    nlohmann::json value;

    CHECK(SignalRGBQMKLayoutDatabase::JSLiteralToJSON("[ 'a', \"b\", 0x10, [1, 2,], ]", value));
    CHECK(value.size() == 4);
    CHECK(value[0] == "a");
    CHECK(value[2] == 16);
    CHECK(value[3].size() == 2);

    CHECK(SignalRGBQMKLayoutDatabase::JSLiteralToJSON("{ name: 'x', 'pos': [1,2] }", value));
    CHECK(value["name"] == "x");

    CHECK(!SignalRGBQMKLayoutDatabase::JSLiteralToJSON("[ someVariable ]", value));
}

static void TestScriptImport()
{
    std::vector<SignalRGBQMKLayout> layouts;
    std::string                     error;

    CHECK(SignalRGBQMKLayoutDatabase::ParseSignalRGBScript(TEST_SCRIPT, "Test_Board", layouts, error));
    CHECK(layouts.size() == 2);

    if(layouts.size() != 2)
    {
        printf("  error: %s\n", error.c_str());
        return;
    }

    const SignalRGBQMKLayout& ansi = layouts[0];

    CHECK(ansi.id == "Test_Board/Ansi");
    CHECK(ansi.name == "Test Board QMK Keyboard");
    CHECK(ansi.has_vid && ansi.vid == 0x320F);
    CHECK(ansi.pids.size() == 2 && ansi.pids[1] == 0x5045);
    CHECK(ansi.keys.size() == 4);
    CHECK(ansi.keys[1].led_index == 2 && ansi.keys[1].name == "Q");
    CHECK(ansi.keys[2].name == "Say \"hi\"");
    CHECK(ansi.keys[3].name == "It's" && ansi.keys[3].x == 1 && ansi.keys[3].y == 1);
    CHECK(ansi.RequiredLEDCount() == 4);

    const SignalRGBQMKLayout& iso = layouts[1];

    CHECK(iso.id == "Test_Board/Iso");
    CHECK(iso.keys.size() == 5);
    CHECK(iso.keys[4].name == "LED 4");

    CHECK(!SignalRGBQMKLayoutDatabase::ParseSignalRGBScript("export function Name() { return 'x'; }", "empty", layouts, error));
}

static void TestJSONLayout()
{
    std::vector<SignalRGBQMKLayout> layouts;
    std::string                     error;

    nlohmann::json root = nlohmann::json::parse(R"({
        "name": "My Board", "vendor": "Me", "variant": "ISO",
        "vid": "0xFEED", "pid": 4660, "unique_id": [0, 0, 6],
        "keys": [ { "led": 0, "name": "Esc", "x": 0, "y": 0 },
                  { "led": 5, "position": [3, 1] } ]
    })");

    CHECK(SignalRGBQMKLayoutDatabase::ParseJSONLayouts(root, "my_board", layouts, error));
    CHECK(layouts.size() == 1);

    if(layouts.size() == 1)
    {
        CHECK(layouts[0].id == "my_board/ISO");
        CHECK(layouts[0].MatchesUSB(0xFEED, 0x1234));
        CHECK(layouts[0].has_unique_id && layouts[0].unique_id[2] == 6);
        CHECK(layouts[0].keys[1].name == "LED 5" && layouts[0].keys[1].x == 3);
    }

    nlohmann::json bad = nlohmann::json::parse(R"({ "name": "Bad", "keys": [ { "led": 300, "x": 0, "y": 0 } ] })");
    CHECK(!SignalRGBQMKLayoutDatabase::ParseJSONLayouts(bad, "bad", layouts, error));
}

static void TestFindLayout()
{
    SignalRGBQMKLayoutDatabase      db;
    std::vector<SignalRGBQMKLayout> layouts;
    std::string                     error;

    SignalRGBQMKLayoutDatabase::ParseSignalRGBScript(TEST_SCRIPT, "Test_Board", layouts, error);

    nlohmann::json uid_layout = nlohmann::json::parse(R"({
        "name": "UID", "vid": 12815, "pid": 20548, "unique_id": [0, 0, 6],
        "keys": [ { "led": 0, "x": 0, "y": 0 } ] })");
    SignalRGBQMKLayoutDatabase::ParseJSONLayouts(uid_layout, "uid", layouts, error);

    db.Add(layouts);

    const uint8_t uid_none[3]  = { 0, 0, 0 };
    const uint8_t uid_six[3]   = { 0, 0, 6 };

    const SignalRGBQMKLayout* found;

    found = db.FindLayout(0x320F, 0x5044, uid_six, 98, "");
    CHECK(found && found->id == "uid/UID");

    /*-----------------------------------------------------*\
    | Ansi needs 4 LEDs, Iso needs 5: pick the tightest fit |
    \*-----------------------------------------------------*/
    found = db.FindLayout(0x320F, 0x5045, uid_none, 4, "");
    CHECK(found && found->id == "Test_Board/Ansi");

    found = db.FindLayout(0x320F, 0x5044, uid_none, 5, "");
    CHECK(found && found->id == "Test_Board/Iso");

    found = db.FindLayout(0x320F, 0x5044, uid_none, 98, "");
    CHECK(found && found->id == "Test_Board/Iso");

    /*-----------------------------------------------------*\
    | Nothing fits 3 LEDs: fall back to the first candidate |
    \*-----------------------------------------------------*/
    found = db.FindLayout(0x320F, 0x5045, uid_none, 3, "");
    CHECK(found && found->id == "Test_Board/Ansi");

    found = db.FindLayout(0x320F, 0x5044, uid_none, 98, "Test_Board/Iso");
    CHECK(found && found->id == "Test_Board/Iso");

    found = db.FindLayout(0x1234, 0x5678, uid_none, 98, "");
    CHECK(found == nullptr);
}

static void TestJSONRoundTrip()
{
    std::vector<SignalRGBQMKLayout> from_script;
    std::vector<SignalRGBQMKLayout> from_json;
    std::string                     error;

    SignalRGBQMKLayoutDatabase::ParseSignalRGBScript(TEST_SCRIPT, "Test_Board", from_script, error);
    SignalRGBQMKLayoutDatabase::ParseSignalRGBScript("const vKeys = [0, 1]; const vKeyPositions = [[0,0],[1,0]];", "Plain", from_script, error);

    nlohmann::json saved = SignalRGBQMKLayoutDatabase::LayoutsToJSON(from_script);

    CHECK(SignalRGBQMKLayoutDatabase::ParseJSONLayouts(saved, "Test_Board", from_json, error));
    CHECK(from_json.size() == from_script.size());

    if(from_json.size() == from_script.size())
    {
        for(std::size_t i = 0; i < 2; i++)
        {
            CHECK(from_json[i].id == from_script[i].id);
            CHECK(from_json[i].vid == from_script[i].vid && from_json[i].pids == from_script[i].pids);
            CHECK(from_json[i].keys.size() == from_script[i].keys.size());
            CHECK(from_json[i].keys.back().name == from_script[i].keys.back().name);
            CHECK(from_json[i].keys.back().x == from_script[i].keys.back().x);
        }

        CHECK(from_script[2].id == "Plain/default");
        CHECK(from_json[2].variant == "default");
    }

    std::vector<uint16_t> vids;
    std::vector<uint16_t> pids;

    SignalRGBQMKLayoutDatabase::ParseSignalRGBScriptUSBIds(TEST_SCRIPT, vids, pids);
    CHECK(vids.size() == 1 && vids[0] == 0x320F);
    CHECK(pids.size() == 2 && pids[0] == 0x5044);
}

static void TestKeyNames()
{
    CHECK(SignalRGBQMKToOpenRGBKeyName("Esc")         == "Key: Escape");
    CHECK(SignalRGBQMKToOpenRGBKeyName("CapsLock")    == "Key: Caps Lock");
    CHECK(SignalRGBQMKToOpenRGBKeyName("Left Shift")  == "Key: Left Shift");
    CHECK(SignalRGBQMKToOpenRGBKeyName("Left Win")    == "Key: Left Windows");
    CHECK(SignalRGBQMKToOpenRGBKeyName("Left Ctrl")   == "Key: Left Control");
    CHECK(SignalRGBQMKToOpenRGBKeyName("Up Arrow")    == "Key: Up Arrow");
    CHECK(SignalRGBQMKToOpenRGBKeyName("`")           == "Key: `");
    CHECK(SignalRGBQMKToOpenRGBKeyName("+")           == "Key: =");
    CHECK(SignalRGBQMKToOpenRGBKeyName("\\")          == "Key: \\ (ANSI)");
    CHECK(SignalRGBQMKToOpenRGBKeyName("Del")         == "Key: Delete");
    CHECK(SignalRGBQMKToOpenRGBKeyName("Page Down")   == "Key: Page Down");
    CHECK(SignalRGBQMKToOpenRGBKeyName("NumLock")     == "Key: Num Lock");
    CHECK(SignalRGBQMKToOpenRGBKeyName("Num 7")       == "Key: Number Pad 7");
    CHECK(SignalRGBQMKToOpenRGBKeyName("Num +")       == "Key: Number Pad +");
    CHECK(SignalRGBQMKToOpenRGBKeyName("Num Enter")   == "Key: Number Pad Enter");
    CHECK(SignalRGBQMKToOpenRGBKeyName("Num .")       == "Key: Number Pad .");
    CHECK(SignalRGBQMKToOpenRGBKeyName("Screenshot")  == "Key: Print Screen");
    CHECK(SignalRGBQMKToOpenRGBKeyName("Fn")          == "Key: Right Fn");
    CHECK(SignalRGBQMKToOpenRGBKeyName("Q")           == "Key: Q");
    CHECK(SignalRGBQMKToOpenRGBKeyName("UnderGlow3")  == "UnderGlow3");
    CHECK(SignalRGBQMKToOpenRGBKeyName("Key: Space")  == "Key: Space");
}

int main(int argc, char** argv)
{
    TestKeyNames();
    TestStripComments();
    TestLiteralToJSON();
    TestScriptImport();
    TestJSONLayout();
    TestFindLayout();
    TestJSONRoundTrip();

    /*-----------------------------------------------------*\
    | Optional: load a directory of real layout files       |
    \*-----------------------------------------------------*/
    if(argc > 1)
    {
        SignalRGBQMKLayoutDatabase  db;
        std::vector<std::string>    messages;

        db.LoadDirectory(filesystem::u8path(argv[1]), messages);

        for(const std::string& message : messages)
        {
            printf("note: %s\n", message.c_str());
        }

        for(const SignalRGBQMKLayout& layout : db.GetLayouts())
        {
            printf("layout %-60s vid %04X pids %zu keys %3zu needs %u LEDs\n", layout.id.c_str(), layout.vid, layout.pids.size(), layout.keys.size(), layout.RequiredLEDCount());

            std::string unlabeled;

            for(const SignalRGBQMKLayoutKey& key : layout.keys)
            {
                if(SignalRGBQMKToOpenRGBKeyName(key.name).rfind("Key: ", 0) != 0)
                {
                    unlabeled += " [" + key.name + "]";
                }
            }

            if(!unlabeled.empty())
            {
                printf("    unlabeled:%s\n", unlabeled.c_str());
            }
        }
    }

    if(failures == 0)
    {
        printf("All layout tests passed\n");
        return(0);
    }

    printf("%d check(s) failed\n", failures);
    return(1);
}
