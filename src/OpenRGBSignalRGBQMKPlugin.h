/*---------------------------------------------------------*\
| OpenRGBSignalRGBQMKPlugin.h                               |
|                                                           |
|   OpenRGB plugin that detects keyboards flashed with      |
|   SignalRGB QMK firmware and adds them as OpenRGB devices.|
|                                                           |
|   SPDX-License-Identifier: GPL-2.0-or-later               |
\*---------------------------------------------------------*/

#pragma once

#include <QObject>
#include <QLabel>
#include <QPushButton>
#include <QWidget>

#include <atomic>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include "OpenRGBPluginInterface.h"
#include "SignalRGBQMKDevice.h"
#include "SignalRGBQMKLayouts.h"

class OpenRGBSignalRGBQMKPlugin : public QObject, public OpenRGBPluginInterface
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID OpenRGBPluginInterface_IID FILE "OpenRGBSignalRGBQMKPlugin.json")
    Q_INTERFACES(OpenRGBPluginInterface)

public:
    OpenRGBSignalRGBQMKPlugin();
    ~OpenRGBSignalRGBQMKPlugin() override;

    OpenRGBPluginInfo       GetPluginInfo() override;
    unsigned int            GetPluginAPIVersion() override;

    void                    Load(OpenRGBPluginAPIInterface* plugin_api_ptr) override;
    QWidget*                GetWidget() override;
    QMenu*                  GetTrayMenu() override;
    void                    Unload() override;

    void                    OnProfileAboutToLoad() override {}
    void                    OnProfileLoad(nlohmann::json /*profile_data*/) override {}
    nlohmann::json          OnProfileSave() override { return nlohmann::json(); }
    unsigned char*          OnSDKCommand(unsigned int /*pkt_id*/, unsigned char* /*pkt_data*/, unsigned int* /*pkt_size*/) override { return nullptr; }

    void                    ProfileManagerUpdated(unsigned int /*update_reason*/) override {}
    void                    ResourceManagerUpdated(unsigned int /*update_reason*/) override {}
    void                    SettingsManagerUpdated(unsigned int /*update_reason*/) override {}

private:
    void                    StartDetection();
    void                    DetectionThreadFunction(std::set<std::string> known_paths);
    void                    DetectionFinished();
    void                    UpdateStatus();
    filesystem::path        GetLayoutDirectory();
    nlohmann::json          GetPluginSettings();
    static void             JoinPumpingEvents(std::thread& thread);

    OpenRGBPluginAPIInterface*                          plugin_api      = nullptr;

    /*-----------------------------------------------------*\
    | Detection and registration run on a worker thread so  |
    | the device list update reaches other plugins. Waits   |
    | on the GUI thread keep processing events.             |
    \*-----------------------------------------------------*/
    std::thread                                         detection_thread;
    std::atomic<bool>                                   detecting       { false };
    std::atomic<bool>                                   stopping        { false };

    std::mutex                                          devices_mutex;
    std::vector<std::unique_ptr<SignalRGBQMKDevice>>    devices;
    std::vector<std::string>                            pending_messages;
    std::vector<std::string>                            last_messages;  /* GUI thread only */

    /*-----------------------------------------------------*    | VID/PIDs with no script in the layout repository.     |
    | Detection thread only (one runs at a time).           |
    \*-----------------------------------------------------*/
    std::set<uint32_t>                                  not_in_repo;

    QWidget*                                            widget          = nullptr;
    QLabel*                                             status_label    = nullptr;
    QPushButton*                                        rescan_button   = nullptr;
};
