/*---------------------------------------------------------*\
| SignalRGBQMKDevice.h                                      |
|                                                           |
|   Exposes one SignalRGB QMK keyboard to OpenRGB as a      |
|   virtual RGBController.                                  |
|                                                           |
|   SPDX-License-Identifier: GPL-2.0-or-later               |
\*---------------------------------------------------------*/

#pragma once

#include <memory>
#include <string>
#include <vector>

#include "OpenRGBPluginInterface.h"
#include "SignalRGBQMKLayouts.h"
#include "SignalRGBQMKProtocol.h"

enum
{
    SIGNALRGB_QMK_MODE_DIRECT   = 0,    /* Colors streamed from OpenRGB     */
    SIGNALRGB_QMK_MODE_FIRMWARE = 1,    /* Firmware's saved RGB Matrix effect */
};

class SignalRGBQMKDevice
{
public:
    /*-----------------------------------------------------*\
    | Takes ownership of a probed controller. layout may be |
    | null, in which case the LEDs form a single strip.     |
    \*-----------------------------------------------------*/
    SignalRGBQMKDevice(OpenRGBPluginAPIInterface* api, std::unique_ptr<SignalRGBQMKController> controller, const SignalRGBQMKLayout* layout);
    ~SignalRGBQMKDevice();

    /*-----------------------------------------------------*\
    | Must be called on the GUI thread                      |
    \*-----------------------------------------------------*/
    void                        Register();
    void                        Unregister(bool restore_firmware_effect);

    const std::string&          GetPath() const         { return controller->GetHIDInfo().path; }
    const std::string&          GetName() const         { return name; }
    const std::string&          GetLayoutId() const     { return layout_id; }
    std::string                 GetSummary() const;

private:
    static void                 CallbackUpdateLEDs(void* this_ptr);
    static void                 CallbackUpdateZoneLEDs(void* this_ptr, int zone);
    static void                 CallbackUpdateSingleLED(void* this_ptr, int led);
    static void                 CallbackUpdateMode(void* this_ptr);

    void                        UpdateLEDs();
    void                        UpdateMode();

    void                        BuildSetup(const SignalRGBQMKLayout* layout, RGBController_Setup& setup);

    OpenRGBPluginAPIInterface*                  api;
    std::unique_ptr<SignalRGBQMKController>     controller;
    RGBControllerInterface*                     rgb_controller  = nullptr;
    bool                                        registered      = false;

    std::string                                 name;
    std::string                                 layout_id;

    /*-----------------------------------------------------*\
    | OpenRGB LED index -> firmware LED index               |
    \*-----------------------------------------------------*/
    std::vector<unsigned int>                   led_map;
    std::vector<uint8_t>                        frame;
    unsigned int                                last_error_count = 0;
};
