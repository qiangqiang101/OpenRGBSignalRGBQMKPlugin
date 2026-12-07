/*---------------------------------------------------------*\
| SignalRGBQMKProtocol.cpp                                  |
|                                                           |
|   Raw HID driver for keyboards running QMK firmware with  |
|   the SignalRGB protocol.                                 |
|                                                           |
|   SPDX-License-Identifier: GPL-2.0-or-later               |
\*---------------------------------------------------------*/

#include "SignalRGBQMKProtocol.h"

#include <algorithm>
#include <cstring>

using namespace std::chrono_literals;

/*---------------------------------------------------------*\
| Reconnect at most this often after a write failure        |
\*---------------------------------------------------------*/
static const auto RECONNECT_INTERVAL    = 2s;
static const int  COMMAND_TIMEOUT_MS    = 150;

/*---------------------------------------------------------*\
| hidapi strings are wchar_t (UTF-16 on Windows, UTF-32 on  |
| Linux/macOS). Convert to UTF-8.                           |
\*---------------------------------------------------------*/
static std::string WideToUTF8(const wchar_t* str)
{
    std::string out;

    if(str == nullptr)
    {
        return(out);
    }

    for(std::size_t i = 0; str[i] != 0; i++)
    {
        uint32_t cp = (uint32_t)str[i];

        if(sizeof(wchar_t) == 2 && cp >= 0xD800 && cp <= 0xDBFF && str[i + 1] >= 0xDC00 && str[i + 1] <= 0xDFFF)
        {
            cp = 0x10000 + ((cp - 0xD800) << 10) + ((uint32_t)str[i + 1] - 0xDC00);
            i++;
        }

        if(cp < 0x80)
        {
            out += (char)cp;
        }
        else if(cp < 0x800)
        {
            out += (char)(0xC0 | (cp >> 6));
            out += (char)(0x80 | (cp & 0x3F));
        }
        else if(cp < 0x10000)
        {
            out += (char)(0xE0 | (cp >> 12));
            out += (char)(0x80 | ((cp >> 6) & 0x3F));
            out += (char)(0x80 | (cp & 0x3F));
        }
        else
        {
            out += (char)(0xF0 | (cp >> 18));
            out += (char)(0x80 | ((cp >> 12) & 0x3F));
            out += (char)(0x80 | ((cp >> 6) & 0x3F));
            out += (char)(0x80 | (cp & 0x3F));
        }
    }

    return(out);
}

std::string SignalRGBQMKVersion::ToString() const
{
    return(std::to_string(major) + "." + std::to_string(minor) + "." + std::to_string(patch));
}

bool SignalRGBQMKVersion::AtLeast(uint8_t maj, uint8_t min, uint8_t pat) const
{
    if(major != maj) return(major > maj);
    if(minor != min) return(minor > min);
    return(patch >= pat);
}

std::vector<SignalRGBQMKHIDInfo> SignalRGBQMKController::Enumerate()
{
    std::vector<SignalRGBQMKHIDInfo> result;

    hid_init();

    hid_device_info* devs = hid_enumerate(0, 0);

    for(hid_device_info* cur = devs; cur != nullptr; cur = cur->next)
    {
        if(cur->usage_page != SIGNALRGB_QMK_USAGE_PAGE || cur->usage != SIGNALRGB_QMK_USAGE)
        {
            continue;
        }

        SignalRGBQMKHIDInfo entry;

        entry.path          = cur->path ? cur->path : "";
        entry.vid           = cur->vendor_id;
        entry.pid           = cur->product_id;
        entry.manufacturer  = WideToUTF8(cur->manufacturer_string);
        entry.product       = WideToUTF8(cur->product_string);
        entry.serial        = WideToUTF8(cur->serial_number);

        /*-------------------------------------------------*\
        | Some platforms list the same interface twice      |
        \*-------------------------------------------------*/
        bool duplicate = std::any_of(result.begin(), result.end(), [&](const SignalRGBQMKHIDInfo& e){ return(e.path == entry.path); });

        if(!duplicate && !entry.path.empty())
        {
            result.push_back(entry);
        }
    }

    hid_free_enumeration(devs);

    return(result);
}

SignalRGBQMKController::SignalRGBQMKController(const SignalRGBQMKHIDInfo& hid_info) : info(hid_info)
{
}

SignalRGBQMKController::~SignalRGBQMKController()
{
    std::lock_guard<std::mutex> lock(dev_mutex);
    CloseLocked();
}

bool SignalRGBQMKController::OpenLocked()
{
    if(dev == nullptr)
    {
        dev = hid_open_path(info.path.c_str());
    }

    return(dev != nullptr);
}

void SignalRGBQMKController::CloseLocked()
{
    if(dev != nullptr)
    {
        hid_close(dev);
        dev = nullptr;
    }

    streaming = false;
}

bool SignalRGBQMKController::WriteLocked(const uint8_t* payload, std::size_t length)
{
    if(dev == nullptr)
    {
        return(false);
    }

    /*-----------------------------------------------------*\
    | QMK raw HID has no report IDs, so hidapi needs a 0x00 |
    | report ID prefix in front of the 32 byte payload.     |
    \*-----------------------------------------------------*/
    uint8_t buf[SIGNALRGB_QMK_PACKET_SIZE + 1] = { 0 };

    memcpy(&buf[1], payload, std::min<std::size_t>(length, SIGNALRGB_QMK_PACKET_SIZE));

    if(hid_write(dev, buf, sizeof(buf)) < 0)
    {
        CloseLocked();
        return(false);
    }

    return(true);
}

void SignalRGBQMKController::DrainLocked()
{
    /*-----------------------------------------------------*\
    | Discard pending input: stream error replies, and the  |
    | duplicate reply some VIA builds send per command.     |
    \*-----------------------------------------------------*/
    uint8_t buf[SIGNALRGB_QMK_PACKET_SIZE + 1];

    while(dev != nullptr)
    {
        int read = hid_read_timeout(dev, buf, sizeof(buf), 0);

        if(read <= 0)
        {
            break;
        }

        if(buf[1] == SIGNALRGB_QMK_ERROR_LED_BOUNDS || buf[1] == SIGNALRGB_QMK_ERROR_LED_COUNT)
        {
            error_replies++;
        }
    }
}

bool SignalRGBQMKController::TransactLocked(uint8_t command, uint8_t* reply, int timeout_ms)
{
    DrainLocked();

    uint8_t request[SIGNALRGB_QMK_PACKET_SIZE] = { command };

    if(!WriteLocked(request, sizeof(request)))
    {
        return(false);
    }

    auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeout_ms);

    while(dev != nullptr)
    {
        int remaining = (int)std::chrono::duration_cast<std::chrono::milliseconds>(deadline - std::chrono::steady_clock::now()).count();

        if(remaining <= 0)
        {
            return(false);
        }

        uint8_t buf[SIGNALRGB_QMK_PACKET_SIZE + 1] = { 0 };
        int     read                               = hid_read_timeout(dev, buf, sizeof(buf), remaining);

        if(read < 0)
        {
            CloseLocked();
            return(false);
        }

        if(read == 0)
        {
            return(false);
        }

        /*-------------------------------------------------*\
        | hidapi strips the 0x00 report ID, so byte 0 is    |
        | the echoed command ID.                            |
        \*-------------------------------------------------*/
        if(buf[0] == command)
        {
            memcpy(reply, buf, SIGNALRGB_QMK_PACKET_SIZE);
            return(true);
        }

        /*-------------------------------------------------*\
        | VIA answers unknown commands with 0xFF: this is a |
        | VIA keyboard without SignalRGB support.           |
        \*-------------------------------------------------*/
        if(buf[0] == SIGNALRGB_QMK_VIA_UNHANDLED)
        {
            saw_unhandled = true;
            return(false);
        }
    }

    return(false);
}

bool SignalRGBQMKController::Probe(std::string& error)
{
    std::lock_guard<std::mutex> lock(dev_mutex);

    if(!OpenLocked())
    {
        error = "could not open HID interface";
        return(false);
    }

    uint8_t reply[SIGNALRGB_QMK_PACKET_SIZE];

    saw_unhandled = false;
    probe_silent  = false;

    /*-----------------------------------------------------*\
    | The protocol version query identifies the firmware.   |
    \*-----------------------------------------------------*/
    if(!TransactLocked(SIGNALRGB_QMK_CMD_GET_PROTOCOL_VERSION, reply, COMMAND_TIMEOUT_MS))
    {
        probe_silent = !saw_unhandled && dev != nullptr;
        error        = saw_unhandled ? "firmware rejected SignalRGB commands" : "no SignalRGB protocol reply";
        CloseLocked();
        return(false);
    }

    protocol_version.major = reply[1];
    protocol_version.minor = reply[2];
    protocol_version.patch = reply[3];

    if(TransactLocked(SIGNALRGB_QMK_CMD_GET_QMK_VERSION, reply, COMMAND_TIMEOUT_MS))
    {
        qmk_version.major = reply[1];
        qmk_version.minor = reply[2];
        qmk_version.patch = reply[3];
    }

    if(TransactLocked(SIGNALRGB_QMK_CMD_GET_UNIQUE_IDENTIFIER, reply, COMMAND_TIMEOUT_MS))
    {
        unique_id[0] = reply[1];
        unique_id[1] = reply[2];
        unique_id[2] = reply[3];
    }

    /*-----------------------------------------------------*\
    | Total LED count was added in protocol 1.0.1 and the   |
    | firmware type in 1.0.2.                               |
    \*-----------------------------------------------------*/
    if(TransactLocked(SIGNALRGB_QMK_CMD_GET_TOTAL_LEDS, reply, COMMAND_TIMEOUT_MS) && reply[1] > 0)
    {
        led_count       = reply[1];
        led_count_valid = true;
    }

    if(TransactLocked(SIGNALRGB_QMK_CMD_GET_FIRMWARE_TYPE, reply, COMMAND_TIMEOUT_MS))
    {
        firmware_type = reply[1];
    }

    DrainLocked();

    return(dev != nullptr);
}

bool SignalRGBQMKController::OpenWithoutReplies(unsigned int count)
{
    std::lock_guard<std::mutex> lock(dev_mutex);

    if(count == 0 || !OpenLocked())
    {
        return(false);
    }

    without_replies = true;
    led_count       = std::min(count, 255u);
    led_count_valid = true;

    return(true);
}

void SignalRGBQMKController::SetLEDCount(unsigned int count)
{
    std::lock_guard<std::mutex> lock(dev_mutex);

    led_count       = std::min(count, 255u);
    led_count_valid = true;
}

bool SignalRGBQMKController::EnsureConnectedLocked()
{
    if(dev != nullptr)
    {
        return(true);
    }

    auto now = std::chrono::steady_clock::now();

    if(now - last_reconnect_attempt < RECONNECT_INTERVAL)
    {
        return(false);
    }

    last_reconnect_attempt = now;

    /*-----------------------------------------------------*\
    | The keyboard was unplugged or rebooted. Reopen it and |
    | check it still speaks the protocol; it comes back in  |
    | its saved firmware effect so streaming is reset.      |
    \*-----------------------------------------------------*/
    if(!OpenLocked())
    {
        return(false);
    }

    /*-----------------------------------------------------*\
    | Firmware that never replies can't be re-verified;     |
    | the path still identifies the same USB interface.     |
    \*-----------------------------------------------------*/
    if(without_replies)
    {
        streaming = false;
        return(true);
    }

    uint8_t reply[SIGNALRGB_QMK_PACKET_SIZE];

    if(!TransactLocked(SIGNALRGB_QMK_CMD_GET_PROTOCOL_VERSION, reply, COMMAND_TIMEOUT_MS))
    {
        CloseLocked();
        return(false);
    }

    streaming = false;
    return(true);
}

bool SignalRGBQMKController::EnableStreamingLocked()
{
    uint8_t request[SIGNALRGB_QMK_PACKET_SIZE] = { SIGNALRGB_QMK_CMD_SET_SIGNALRGB_MODE_ENABLE };

    DrainLocked();

    if(!WriteLocked(request, sizeof(request)))
    {
        return(false);
    }

    streaming = true;
    return(true);
}

bool SignalRGBQMKController::EnableStreaming()
{
    std::lock_guard<std::mutex> lock(dev_mutex);

    if(!EnsureConnectedLocked())
    {
        return(false);
    }

    return(EnableStreamingLocked());
}

bool SignalRGBQMKController::DisableStreaming()
{
    std::lock_guard<std::mutex> lock(dev_mutex);

    if(dev == nullptr)
    {
        streaming = false;
        return(false);
    }

    uint8_t request[SIGNALRGB_QMK_PACKET_SIZE] = { SIGNALRGB_QMK_CMD_SET_SIGNALRGB_MODE_DISABLE };

    DrainLocked();

    bool ok   = WriteLocked(request, sizeof(request));
    streaming = false;

    return(ok);
}

bool SignalRGBQMKController::SendFrame(const std::vector<uint8_t>& rgb)
{
    std::lock_guard<std::mutex> lock(dev_mutex);

    if(!EnsureConnectedLocked())
    {
        return(false);
    }

    if(!streaming && !EnableStreamingLocked())
    {
        return(false);
    }

    DrainLocked();

    unsigned int count = std::min<unsigned int>(led_count, (unsigned int)(rgb.size() / 3));

    for(unsigned int start = 0; start < count; start += SIGNALRGB_QMK_LEDS_PER_PACKET)
    {
        unsigned int n = std::min<unsigned int>(SIGNALRGB_QMK_LEDS_PER_PACKET, count - start);

        uint8_t packet[SIGNALRGB_QMK_PACKET_SIZE] = { 0 };

        packet[0] = SIGNALRGB_QMK_CMD_STREAM_RGB_DATA;
        packet[1] = (uint8_t)start;
        packet[2] = (uint8_t)n;

        memcpy(&packet[3], &rgb[start * 3], n * 3);

        if(!WriteLocked(packet, sizeof(packet)))
        {
            return(false);
        }
    }

    return(true);
}
