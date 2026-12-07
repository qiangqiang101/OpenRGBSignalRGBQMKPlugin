/*---------------------------------------------------------*\
| SignalRGBQMKDevice.cpp                                    |
|                                                           |
|   Exposes one SignalRGB QMK keyboard to OpenRGB as a      |
|   virtual RGBController.                                  |
|                                                           |
|   SPDX-License-Identifier: GPL-2.0-or-later               |
\*---------------------------------------------------------*/

#include "SignalRGBQMKDevice.h"
#include "SignalRGBQMKLog.h"
#include "SignalRGBQMKKeyNames.h"

#include <algorithm>
#include <cstdio>

static const unsigned int MATRIX_NA = 0xFFFFFFFF;

SignalRGBQMKDevice::SignalRGBQMKDevice(OpenRGBPluginAPIInterface* plugin_api, std::unique_ptr<SignalRGBQMKController> probed_controller, const SignalRGBQMKLayout* layout)
    : api(plugin_api), controller(std::move(probed_controller))
{
    RGBController_Setup setup{};

    BuildSetup(layout, setup);

    rgb_controller = api->CreateVirtualRGBController(&setup);
}

SignalRGBQMKDevice::~SignalRGBQMKDevice()
{
    if(rgb_controller != nullptr)
    {
        Unregister(false);
    }
}

void SignalRGBQMKDevice::BuildSetup(const SignalRGBQMKLayout* layout, RGBController_Setup& setup)
{
    const SignalRGBQMKHIDInfo&  hid         = controller->GetHIDInfo();
    unsigned int                led_count   = controller->GetLEDCount();
    char                        usb_id[16];

    snprintf(usb_id, sizeof(usb_id), "%04X:%04X", hid.vid, hid.pid);

    /*-----------------------------------------------------*\
    | Identity                                              |
    \*-----------------------------------------------------*/
    if(layout != nullptr)
    {
        name        = layout->name;
        layout_id   = layout->id;
    }
    else if(!hid.product.empty())
    {
        name        = hid.product;
    }
    else
    {
        name        = std::string("SignalRGB QMK Keyboard ") + usb_id;
    }

    setup.name          = name;
    setup.vendor        = !hid.manufacturer.empty() ? hid.manufacturer : (layout ? layout->vendor : "");
    setup.description   = std::string("SignalRGB QMK Keyboard (") + usb_id + ")";
    setup.version       = controller->IsWithoutReplies()
                        ? std::string("SignalRGB protocol (firmware sends no replies)")
                        : "QMK " + controller->GetQMKVersion().ToString() + ", SignalRGB protocol " + controller->GetProtocolVersion().ToString();
    setup.serial        = hid.serial;
    setup.location      = "HID: " + hid.path;
    setup.type          = DEVICE_TYPE_KEYBOARD;
    setup.flags         = CONTROLLER_FLAG_VIRTUAL;

    /*-----------------------------------------------------*\
    | Modes                                                 |
    \*-----------------------------------------------------*/
    mode direct;
    direct.name         = "Direct";
    direct.value        = SIGNALRGB_QMK_MODE_DIRECT;
    direct.flags        = MODE_FLAG_HAS_PER_LED_COLOR;
    direct.color_mode   = MODE_COLORS_PER_LED;
    setup.modes.push_back(direct);

    mode firmware;
    firmware.name       = "Firmware Effect";
    firmware.value      = SIGNALRGB_QMK_MODE_FIRMWARE;
    firmware.flags      = 0;
    firmware.color_mode = MODE_COLORS_NONE;
    setup.modes.push_back(firmware);

    setup.active_mode   = SIGNALRGB_QMK_MODE_DIRECT;

    /*-----------------------------------------------------*\
    | Zones and LEDs. Layout keys become a matrix zone;     |
    | firmware LEDs the layout does not mention go into a   |
    | second linear zone so every LED stays controllable.   |
    \*-----------------------------------------------------*/
    std::vector<bool>                   mapped(led_count, false);
    std::vector<SignalRGBQMKLayoutKey>  keys;

    if(layout != nullptr)
    {
        for(const SignalRGBQMKLayoutKey& key : layout->keys)
        {
            if(key.led_index < led_count && !mapped[key.led_index])
            {
                mapped[key.led_index] = true;
                keys.push_back(key);
            }
        }
    }

    if(!keys.empty())
    {
        unsigned int width  = 0;
        unsigned int height = 0;

        for(const SignalRGBQMKLayoutKey& key : keys)
        {
            width  = std::max(width,  (unsigned int)key.x + 1);
            height = std::max(height, (unsigned int)key.y + 1);
        }

        std::vector<unsigned int> map(width * height, MATRIX_NA);

        for(std::size_t key_idx = 0; key_idx < keys.size(); key_idx++)
        {
            const SignalRGBQMKLayoutKey& key = keys[key_idx];
            unsigned int&                cell = map[key.y * width + key.x];

            /*---------------------------------------------*\
            | Some layouts stack LEDs on one cell (e.g.     |
            | underglow); the first one gets the cell       |
            \*---------------------------------------------*/
            if(cell == MATRIX_NA)
            {
                cell = (unsigned int)key_idx;
            }

            led new_led;
            new_led.name    = SignalRGBQMKToOpenRGBKeyName(key.name);
            new_led.value   = key.led_index;
            setup.leds.push_back(new_led);
            led_map.push_back(key.led_index);
        }

        zone keyboard_zone;
        keyboard_zone.name          = "Keyboard";
        keyboard_zone.type          = ZONE_TYPE_MATRIX;
        keyboard_zone.leds_count    = (unsigned int)keys.size();
        keyboard_zone.leds_min      = keyboard_zone.leds_count;
        keyboard_zone.leds_max      = keyboard_zone.leds_count;
        keyboard_zone.matrix_map.Set(height, width, map.data());
        setup.zones.push_back(keyboard_zone);
    }

    unsigned int unmapped_count = 0;

    for(unsigned int led_idx = 0; led_idx < led_count; led_idx++)
    {
        if(!mapped[led_idx])
        {
            led new_led;
            new_led.name    = "LED " + std::to_string(led_idx);
            new_led.value   = led_idx;
            setup.leds.push_back(new_led);
            led_map.push_back(led_idx);
            unmapped_count++;
        }
    }

    if(unmapped_count > 0)
    {
        zone extra_zone;
        extra_zone.name         = keys.empty() ? "Keyboard" : "Other LEDs";
        extra_zone.type         = ZONE_TYPE_LINEAR;
        extra_zone.leds_count   = unmapped_count;
        extra_zone.leds_min     = unmapped_count;
        extra_zone.leds_max     = unmapped_count;
        setup.zones.push_back(extra_zone);
    }

    frame.assign(led_count * 3, 0);

    /*-----------------------------------------------------*\
    | Callbacks                                             |
    \*-----------------------------------------------------*/
    setup.object_ptr            = this;
    setup.DeviceUpdateLEDs      = CallbackUpdateLEDs;
    setup.DeviceUpdateZoneLEDs  = CallbackUpdateZoneLEDs;
    setup.DeviceUpdateSingleLED = CallbackUpdateSingleLED;
    setup.DeviceUpdateMode      = CallbackUpdateMode;
}

void SignalRGBQMKDevice::Register()
{
    if(rgb_controller != nullptr && !registered)
    {
        api->RegisterVirtualRGBController(rgb_controller);
        registered = true;
    }
}

void SignalRGBQMKDevice::Unregister(bool restore_firmware_effect)
{
    if(rgb_controller == nullptr)
    {
        return;
    }

    if(registered)
    {
        api->UnregisterVirtualRGBController(rgb_controller);
        registered = false;
    }

    /*-----------------------------------------------------*\
    | Deleting the controller joins its device thread, so   |
    | no callback can run after this                        |
    \*-----------------------------------------------------*/
    api->DeleteVirtualRGBController(rgb_controller);
    rgb_controller = nullptr;

    if(restore_firmware_effect && controller->IsStreaming())
    {
        controller->DisableStreaming();
    }
}

std::string SignalRGBQMKDevice::GetSummary() const
{
    const SignalRGBQMKHIDInfo& hid = controller->GetHIDInfo();
    char usb_id[16];

    snprintf(usb_id, sizeof(usb_id), "%04X:%04X", hid.vid, hid.pid);

    const uint8_t* uid = controller->GetUniqueIdentifier();

    std::string protocol = controller->IsWithoutReplies()
                         ? std::string("no replies, LED count from layout")
                         : "protocol " + controller->GetProtocolVersion().ToString() + ", id " + std::to_string(uid[0]) + "." + std::to_string(uid[1]) + "." + std::to_string(uid[2]);

    return(name + "  [" + usb_id + ", " + std::to_string(controller->GetLEDCount()) + " LEDs, " + protocol
         + ", layout: " + (layout_id.empty() ? "none" : layout_id) + "]");
}

/*---------------------------------------------------------*\
| RGBController callbacks. These run on the controller's    |
| device thread with its AccessMutex released, so reading   |
| colors through the interface is safe here.                |
\*---------------------------------------------------------*/
void SignalRGBQMKDevice::CallbackUpdateLEDs(void* this_ptr)
{
    static_cast<SignalRGBQMKDevice*>(this_ptr)->UpdateLEDs();
}

void SignalRGBQMKDevice::CallbackUpdateZoneLEDs(void* this_ptr, int /*zone*/)
{
    static_cast<SignalRGBQMKDevice*>(this_ptr)->UpdateLEDs();
}

void SignalRGBQMKDevice::CallbackUpdateSingleLED(void* this_ptr, int /*led*/)
{
    static_cast<SignalRGBQMKDevice*>(this_ptr)->UpdateLEDs();
}

void SignalRGBQMKDevice::CallbackUpdateMode(void* this_ptr)
{
    static_cast<SignalRGBQMKDevice*>(this_ptr)->UpdateMode();
}

void SignalRGBQMKDevice::UpdateLEDs()
{
    if(rgb_controller == nullptr || rgb_controller->GetActiveMode() != SIGNALRGB_QMK_MODE_DIRECT)
    {
        return;
    }

    for(std::size_t led_idx = 0; led_idx < led_map.size(); led_idx++)
    {
        RGBColor     color  = rgb_controller->GetColor((unsigned int)led_idx);
        unsigned int offset = led_map[led_idx] * 3;

        frame[offset + 0] = (uint8_t)RGBGetRValue(color);
        frame[offset + 1] = (uint8_t)RGBGetGValue(color);
        frame[offset + 2] = (uint8_t)RGBGetBValue(color);
    }

    bool was_connected = controller->IsConnected();

    if(!controller->SendFrame(frame) && was_connected)
    {
        SRGBQMK_LOG(api, SRGBQMK_LL_WARNING, "%s: write failed, will retry (keyboard unplugged?)", name.c_str());
    }

    unsigned int errors = controller->GetErrorReplyCount();

    if(errors != last_error_count)
    {
        SRGBQMK_LOG(api, SRGBQMK_LL_WARNING, "%s: firmware rejected %u LED packet(s), LED count may be wrong", name.c_str(), errors - last_error_count);
        last_error_count = errors;
    }
}

void SignalRGBQMKDevice::UpdateMode()
{
    if(rgb_controller == nullptr)
    {
        return;
    }

    if(rgb_controller->GetActiveMode() == SIGNALRGB_QMK_MODE_FIRMWARE)
    {
        controller->DisableStreaming();
    }
    else
    {
        controller->EnableStreaming();
        UpdateLEDs();
    }
}
