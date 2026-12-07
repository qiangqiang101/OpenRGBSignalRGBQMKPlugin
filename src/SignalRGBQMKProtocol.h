/*---------------------------------------------------------*\
| SignalRGBQMKProtocol.h                                    |
|                                                           |
|   Raw HID driver for keyboards running QMK firmware with  |
|   the SignalRGB protocol (SRGBmods QMK_Community_Module). |
|                                                           |
|   Protocol reference:                                     |
|   github.com/SRGBmods/QMK_Community_Module signalrgb.c/.h |
|                                                           |
|   SPDX-License-Identifier: GPL-2.0-or-later               |
\*---------------------------------------------------------*/

#pragma once

#include <chrono>
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

#include <hidapi.h>

/*---------------------------------------------------------*\
| QMK raw HID interface                                     |
\*---------------------------------------------------------*/
#define SIGNALRGB_QMK_USAGE_PAGE            0xFF60
#define SIGNALRGB_QMK_USAGE                 0x61
#define SIGNALRGB_QMK_PACKET_SIZE           32

/*---------------------------------------------------------*\
| The firmware rejects packets with 10 or more LEDs, and    |
| 3 header bytes + 9 * 3 color bytes fit in 32 bytes.       |
\*---------------------------------------------------------*/
#define SIGNALRGB_QMK_LEDS_PER_PACKET       9

enum
{
    SIGNALRGB_QMK_CMD_GET_QMK_VERSION           = 0x21,
    SIGNALRGB_QMK_CMD_GET_PROTOCOL_VERSION      = 0x22,
    SIGNALRGB_QMK_CMD_GET_UNIQUE_IDENTIFIER     = 0x23,
    SIGNALRGB_QMK_CMD_STREAM_RGB_DATA           = 0x24,
    SIGNALRGB_QMK_CMD_SET_SIGNALRGB_MODE_ENABLE = 0x25,
    SIGNALRGB_QMK_CMD_SET_SIGNALRGB_MODE_DISABLE= 0x26,
    SIGNALRGB_QMK_CMD_GET_TOTAL_LEDS            = 0x27,
    SIGNALRGB_QMK_CMD_GET_FIRMWARE_TYPE         = 0x28,
};

enum
{
    SIGNALRGB_QMK_VIA_UNHANDLED                 = 0xFF, /* VIA reply for unknown commands   */
    SIGNALRGB_QMK_ERROR_LED_BOUNDS              = 253,
    SIGNALRGB_QMK_ERROR_LED_COUNT               = 254,
};

struct SignalRGBQMKVersion
{
    uint8_t major = 0;
    uint8_t minor = 0;
    uint8_t patch = 0;

    std::string ToString() const;
    bool        AtLeast(uint8_t maj, uint8_t min, uint8_t pat) const;
};

/*---------------------------------------------------------*\
| Information collected from a raw HID interface while      |
| enumerating, before it is opened.                         |
\*---------------------------------------------------------*/
struct SignalRGBQMKHIDInfo
{
    std::string     path;
    uint16_t        vid             = 0;
    uint16_t        pid             = 0;
    std::string     manufacturer;
    std::string     product;
    std::string     serial;
};

class SignalRGBQMKController
{
public:
    /*-----------------------------------------------------*\
    | Enumerate all QMK raw HID interfaces (any VID/PID)    |
    \*-----------------------------------------------------*/
    static std::vector<SignalRGBQMKHIDInfo> Enumerate();

    explicit SignalRGBQMKController(const SignalRGBQMKHIDInfo& info);
    ~SignalRGBQMKController();

    /*-----------------------------------------------------*\
    | Open the device and query it. Returns false if the    |
    | device does not speak the SignalRGB protocol.         |
    \*-----------------------------------------------------*/
    bool                        Probe(std::string& error);

    /*-----------------------------------------------------*\
    | True if the last Probe() got no reply at all, as      |
    | opposed to a VIA "unhandled command" (0xFF) reply.    |
    | Some SignalRGB firmware builds never send replies     |
    | (32-byte replies on a 64-byte raw HID endpoint are    |
    | dropped by QMK) but still accept streamed colors.     |
    \*-----------------------------------------------------*/
    bool                        ProbeWasSilent() const          { return probe_silent; }

    /*-----------------------------------------------------*\
    | Use the device without replies: LED count comes from  |
    | a layout, colors are streamed blind (as SignalRGB     |
    | itself does with such firmware).                      |
    \*-----------------------------------------------------*/
    bool                        OpenWithoutReplies(unsigned int count);
    bool                        IsWithoutReplies() const        { return without_replies; }

    const SignalRGBQMKHIDInfo&  GetHIDInfo() const              { return info; }
    SignalRGBQMKVersion         GetQMKVersion() const           { return qmk_version; }
    SignalRGBQMKVersion         GetProtocolVersion() const      { return protocol_version; }
    const uint8_t*              GetUniqueIdentifier() const     { return unique_id; }
    uint8_t                     GetFirmwareType() const         { return firmware_type; }
    unsigned int                GetLEDCount() const             { return led_count; }
    bool                        HasLEDCount() const             { return led_count_valid; }

    /*-----------------------------------------------------*\
    | Override the LED count (used when the firmware is too |
    | old to report it and a layout provides it instead).   |
    \*-----------------------------------------------------*/
    void                        SetLEDCount(unsigned int count);

    /*-----------------------------------------------------*\
    | Switch RGB Matrix into the SignalRGB effect (streamed |
    | colors) or reload the saved firmware effect.          |
    \*-----------------------------------------------------*/
    bool                        EnableStreaming();
    bool                        DisableStreaming();
    bool                        IsStreaming() const             { return streaming; }
    bool                        IsConnected() const             { return dev != nullptr; }

    /*-----------------------------------------------------*\
    | Number of LED bounds/count errors the firmware has    |
    | reported for streamed packets                         |
    \*-----------------------------------------------------*/
    unsigned int                GetErrorReplyCount() const      { return error_replies; }

    /*-----------------------------------------------------*\
    | Send a full frame. rgb holds LED count * 3 bytes,     |
    | indexed by firmware LED index. Enables streaming mode |
    | first if needed and reconnects after unplug/replug.   |
    \*-----------------------------------------------------*/
    bool                        SendFrame(const std::vector<uint8_t>& rgb);

private:
    bool                        OpenLocked();
    void                        CloseLocked();
    bool                        WriteLocked(const uint8_t* payload, std::size_t length);
    bool                        TransactLocked(uint8_t command, uint8_t* reply, int timeout_ms);
    void                        DrainLocked();
    bool                        EnsureConnectedLocked();
    bool                        EnableStreamingLocked();

    SignalRGBQMKHIDInfo         info;
    hid_device*                 dev                 = nullptr;
    std::mutex                  dev_mutex;

    SignalRGBQMKVersion         qmk_version;
    SignalRGBQMKVersion         protocol_version;
    uint8_t                     unique_id[3]        = { 0, 0, 0 };
    uint8_t                     firmware_type       = 0;
    unsigned int                led_count           = 0;
    bool                        led_count_valid     = false;

    bool                        streaming           = false;
    unsigned int                error_replies       = 0;

    bool                        saw_unhandled       = false;
    bool                        probe_silent        = false;
    bool                        without_replies     = false;

    std::chrono::steady_clock::time_point last_reconnect_attempt;
};
