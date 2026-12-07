/*---------------------------------------------------------*\
| ProbeTool.cpp                                             |
|                                                           |
|   Lists QMK raw HID interfaces and reports which ones run |
|   SignalRGB firmware. Read-only: sends only the query     |
|   commands, never mode changes or colors.                 |
|                                                           |
|   SPDX-License-Identifier: GPL-2.0-or-later               |
\*---------------------------------------------------------*/

#include "SignalRGBQMKProtocol.h"

#include <cstdio>

int main()
{
    std::vector<SignalRGBQMKHIDInfo> interfaces = SignalRGBQMKController::Enumerate();

    printf("%zu QMK raw HID interface(s) (usage page 0xFF60, usage 0x61)\n", interfaces.size());

    for(const SignalRGBQMKHIDInfo& info : interfaces)
    {
        SignalRGBQMKController  controller(info);
        std::string             error;

        printf("\n%04X:%04X  %s / %s\n", info.vid, info.pid, info.manufacturer.c_str(), info.product.c_str());

        if(!controller.Probe(error))
        {
            printf("  not SignalRGB firmware: %s\n", error.c_str());
            continue;
        }

        const uint8_t* uid = controller.GetUniqueIdentifier();

        printf("  SignalRGB protocol %s, QMK %s\n", controller.GetProtocolVersion().ToString().c_str(), controller.GetQMKVersion().ToString().c_str());
        printf("  unique id %u.%u.%u, firmware type %u\n", uid[0], uid[1], uid[2], controller.GetFirmwareType());

        if(controller.HasLEDCount())
        {
            printf("  %u LEDs\n", controller.GetLEDCount());
        }
        else
        {
            printf("  LED count not reported (protocol older than 1.0.1)\n");
        }
    }

    return(0);
}
