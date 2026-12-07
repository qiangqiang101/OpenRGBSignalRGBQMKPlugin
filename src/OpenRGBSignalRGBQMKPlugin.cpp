/*---------------------------------------------------------*\
| OpenRGBSignalRGBQMKPlugin.cpp                             |
|                                                           |
|   OpenRGB plugin that detects keyboards flashed with      |
|   SignalRGB QMK firmware and adds them as OpenRGB devices.|
|                                                           |
|   SPDX-License-Identifier: GPL-2.0-or-later               |
\*---------------------------------------------------------*/

#include "OpenRGBSignalRGBQMKPlugin.h"
#include "SignalRGBQMKLog.h"
#include "SignalRGBQMKLayoutFetcher.h"

#include <QCoreApplication>
#include <QDesktopServices>
#include <QHBoxLayout>
#include <QThread>
#include <QUrl>
#include <QVBoxLayout>

#include <cstdio>
#include <set>

#define SIGNALRGB_QMK_SETTINGS_KEY  "SignalRGBQMKPlugin"

OpenRGBSignalRGBQMKPlugin::OpenRGBSignalRGBQMKPlugin()
{
}

OpenRGBSignalRGBQMKPlugin::~OpenRGBSignalRGBQMKPlugin()
{
    Unload();
}

OpenRGBPluginInfo OpenRGBSignalRGBQMKPlugin::GetPluginInfo()
{
    OpenRGBPluginInfo info;

    info.Name           = "SignalRGB QMK Keyboards";
    info.Description    = "Detects keyboards running SignalRGB QMK firmware and adds them as OpenRGB devices.";
    info.Version        = "1.0.0";
    info.Commit         = "";
    info.URL            = "https://github.com/qiangqiang101/OpenRGB-SRGB-QMK-Plugin";
    info.Location       = OPENRGB_PLUGIN_LOCATION_SETTINGS;
    info.Label          = "SignalRGB QMK";
    info.ProtocolVersion= OPENRGB_PLUGIN_API_VERSION;

    return(info);
}

unsigned int OpenRGBSignalRGBQMKPlugin::GetPluginAPIVersion()
{
    return(OPENRGB_PLUGIN_API_VERSION);
}

void OpenRGBSignalRGBQMKPlugin::Load(OpenRGBPluginAPIInterface* plugin_api_ptr)
{
    plugin_api = plugin_api_ptr;

    StartDetection();
}

QWidget* OpenRGBSignalRGBQMKPlugin::GetWidget()
{
    if(widget == nullptr)
    {
        widget                      = new QWidget();
        QVBoxLayout* layout         = new QVBoxLayout(widget);
        QHBoxLayout* buttons        = new QHBoxLayout();
        QPushButton* folder_button  = new QPushButton("Open Layouts Folder", widget);

        status_label                = new QLabel(widget);
        rescan_button               = new QPushButton("Rescan Keyboards", widget);

        status_label->setWordWrap(true);
        status_label->setTextInteractionFlags(Qt::TextSelectableByMouse);
        status_label->setAlignment(Qt::AlignTop | Qt::AlignLeft);

        buttons->addWidget(rescan_button);
        buttons->addWidget(folder_button);
        buttons->addStretch();

        layout->addLayout(buttons);
        layout->addWidget(status_label);
        layout->addStretch();

        connect(rescan_button, &QPushButton::clicked, this, [this]() { StartDetection(); });

        connect(folder_button, &QPushButton::clicked, this, [this]()
        {
            filesystem::path dir = GetLayoutDirectory();
            QDesktopServices::openUrl(QUrl::fromLocalFile(QString::fromStdString(dir.u8string())));
        });

        /*-------------------------------------------------*\
        | OpenRGB owns the widget once it is placed in a    |
        | tab; forget our pointers if it gets destroyed     |
        \*-------------------------------------------------*/
        connect(widget, &QObject::destroyed, this, [this]()
        {
            widget          = nullptr;
            status_label    = nullptr;
            rescan_button   = nullptr;
        });
    }

    UpdateStatus();

    return(widget);
}

QMenu* OpenRGBSignalRGBQMKPlugin::GetTrayMenu()
{
    return(nullptr);
}

void OpenRGBSignalRGBQMKPlugin::Unload()
{
    /*-----------------------------------------------------*\
    | Stop detection first. The detection thread may be     |
    | inside a blocking call to the GUI thread (device list |
    | update), so keep processing events while waiting.     |
    \*-----------------------------------------------------*/
    stopping = true;

    JoinPumpingEvents(detection_thread);

    /*-----------------------------------------------------*\
    | Drop a queued DetectionFinished() call: its code      |
    | lives in this DLL, which is about to unload           |
    \*-----------------------------------------------------*/
    if(QCoreApplication::instance() != nullptr)
    {
        QCoreApplication::removePostedEvents(this);
    }

    detecting = false;

    std::vector<std::unique_ptr<SignalRGBQMKDevice>> to_remove;

    {
        std::lock_guard<std::mutex> lock(devices_mutex);
        to_remove.swap(devices);
    }

    if(to_remove.empty())
    {
        return;
    }

    bool restore = GetPluginSettings().value("restore_firmware_effect_on_exit", true);

    /*-----------------------------------------------------*\
    | The controllers call function pointers in this DLL,   |
    | so they must be unregistered and deleted before it    |
    | unloads. Unregister off the GUI thread so plugins     |
    | that handle device list updates with a blocking       |
    | queued call (e.g. Effects) see the removal instead of |
    | hitting Qt's same-thread deadlock check.              |
    \*-----------------------------------------------------*/
    std::thread unregister_thread([&to_remove, restore]()
    {
        for(std::unique_ptr<SignalRGBQMKDevice>& device : to_remove)
        {
            device->Unregister(restore);
        }
    });

    JoinPumpingEvents(unregister_thread);

    to_remove.clear();
}

void OpenRGBSignalRGBQMKPlugin::JoinPumpingEvents(std::thread& thread)
{
    if(!thread.joinable())
    {
        return;
    }

    /*-----------------------------------------------------*\
    | On the GUI thread, process events until the thread    |
    | finishes so its BlockingQueuedConnection calls into   |
    | the GUI thread can complete instead of deadlocking.   |
    \*-----------------------------------------------------*/
    bool on_gui_thread = QCoreApplication::instance() != nullptr && QThread::currentThread() == QCoreApplication::instance()->thread();

    if(on_gui_thread)
    {
        std::atomic<bool> finished { false };
        std::thread       waiter([&thread, &finished]() { thread.join(); finished = true; });

        while(!finished)
        {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }

        waiter.join();
    }
    else
    {
        thread.join();
    }
}

filesystem::path OpenRGBSignalRGBQMKPlugin::GetLayoutDirectory()
{
    if(plugin_api == nullptr)
    {
        return(filesystem::path());
    }

    filesystem::path dir = plugin_api->GetConfigurationDirectory() / "plugins" / "settings" / "SignalRGBQMK" / "layouts";
    std::error_code  ec;

    filesystem::create_directories(dir, ec);

    return(dir);
}

nlohmann::json OpenRGBSignalRGBQMKPlugin::GetPluginSettings()
{
    nlohmann::json settings;

    if(plugin_api != nullptr)
    {
        settings = plugin_api->GetSettings(SIGNALRGB_QMK_SETTINGS_KEY);
    }

    if(!settings.is_object())
    {
        settings = nlohmann::json::object();
    }

    return(settings);
}

void OpenRGBSignalRGBQMKPlugin::StartDetection()
{
    if(plugin_api == nullptr || detecting)
    {
        return;
    }

    if(detection_thread.joinable())
    {
        detection_thread.join();
    }

    stopping    = false;
    detecting   = true;

    if(rescan_button != nullptr)
    {
        rescan_button->setEnabled(false);
    }

    UpdateStatus();

    /*-----------------------------------------------------*\
    | Skip interfaces that are already registered           |
    \*-----------------------------------------------------*/
    std::set<std::string> known_paths;

    {
        std::lock_guard<std::mutex> lock(devices_mutex);

        for(const std::unique_ptr<SignalRGBQMKDevice>& device : devices)
        {
            known_paths.insert(device->GetPath());
        }
    }

    detection_thread = std::thread(&OpenRGBSignalRGBQMKPlugin::DetectionThreadFunction, this, known_paths);
}

void OpenRGBSignalRGBQMKPlugin::DetectionThreadFunction(std::set<std::string> known_paths)
{
    std::vector<std::unique_ptr<SignalRGBQMKDevice>>    found;
    std::vector<std::string>                            messages;
    SignalRGBQMKLayoutDatabase                          layouts;

    /*-----------------------------------------------------*\
    | Let OpenRGB's own detection finish first so the two   |
    | don't talk to the same raw HID interface at once      |
    \*-----------------------------------------------------*/
    plugin_api->WaitForDetection();

    nlohmann::json settings  = GetPluginSettings();
    nlohmann::json overrides = settings.value("layout_overrides", nlohmann::json::object());
    bool           skip_owned= settings.value("skip_devices_handled_by_openrgb", true);
    bool           download  = settings.value("download_missing_layouts", true);

    /*-----------------------------------------------------*\
    | Hybrid firmware speaks both the OpenRGB and SignalRGB |
    | protocols. If OpenRGB's own QMK controller already    |
    | drives an interface (same "HID: <path>" location),    |
    | leave it alone: two controllers would fight over it,  |
    | and the native one gets the key layout from firmware. |
    \*-----------------------------------------------------*/
    std::set<std::string> owned_locations;

    if(skip_owned)
    {
        for(RGBControllerInterface* rgb_controller : plugin_api->GetRGBControllers())
        {
            owned_locations.insert(rgb_controller->GetLocation());
        }
    }

    layouts.LoadDirectory(GetLayoutDirectory(), messages);

    for(const std::string& message : messages)
    {
        SRGBQMK_LOG(plugin_api, SRGBQMK_LL_WARNING, "Layout: %s", message.c_str());
    }

    SRGBQMK_LOG(plugin_api, SRGBQMK_LL_INFO, "Loaded %u layout(s)", (unsigned int)layouts.GetLayouts().size());

    /*-----------------------------------------------------*    | No local layout for a keyboard: look for its script   |
    | in SRGBmods/qmk-plugins, save it as JSON in the       |
    | layouts folder and reload. Later runs load the JSON;  |
    | if it is deleted, the next detection downloads it     |
    | again. Returns true if new layout files were saved.   |
    \*-----------------------------------------------------*/
    filesystem::path            layout_dir = GetLayoutDirectory();
    SignalRGBQMKLayoutFetcher   fetcher(layout_dir, layout_dir.parent_path() / "repo_index.json");

    auto download_layouts = [&](uint16_t vid, uint16_t pid, const std::string& device_name) -> bool
    {
        uint32_t usb_key = ((uint32_t)vid << 16) | pid;

        if(!download || stopping || not_in_repo.count(usb_key) > 0)
        {
            return(false);
        }

        std::vector<std::string>    saved;
        std::string                 fetch_error;

        SRGBQMK_LOG(plugin_api, SRGBQMK_LL_INFO, "%s: no local layout, searching %s", device_name.c_str(), SIGNALRGB_QMK_LAYOUT_REPO);

        switch(fetcher.Fetch(vid, pid, stopping, saved, fetch_error))
        {
            case SIGNALRGB_QMK_FETCH_SAVED:
                {
                    std::string files;

                    for(const std::string& file : saved)
                    {
                        files += (files.empty() ? "" : ", ") + file;
                    }

                    messages.push_back(device_name + ": downloaded layout from " SIGNALRGB_QMK_LAYOUT_REPO " (saved as " + files + ")");
                    SRGBQMK_LOG(plugin_api, SRGBQMK_LL_INFO, "%s: saved %s", device_name.c_str(), files.c_str());

                    std::vector<std::string> reload_messages;

                    layouts.Clear();
                    layouts.LoadDirectory(layout_dir, reload_messages);
                }
                return(true);

            case SIGNALRGB_QMK_FETCH_NOT_FOUND:
                /*-----------------------------------------*                | Don't search again until OpenRGB restarts |
                \*-----------------------------------------*/
                not_in_repo.insert(usb_key);
                SRGBQMK_LOG(plugin_api, SRGBQMK_LL_INFO, "%s: no script in %s", device_name.c_str(), SIGNALRGB_QMK_LAYOUT_REPO);
                return(false);

            default:
                if(!stopping)
                {
                    messages.push_back(device_name + ": could not search " SIGNALRGB_QMK_LAYOUT_REPO " for a layout (" + fetch_error + ")");
                    SRGBQMK_LOG(plugin_api, SRGBQMK_LL_WARNING, "%s: layout search failed: %s", device_name.c_str(), fetch_error.c_str());
                }
                return(false);
        }
    };

    for(const SignalRGBQMKHIDInfo& info : SignalRGBQMKController::Enumerate())
    {
        if(stopping)
        {
            break;
        }

        if(known_paths.count(info.path) > 0)
        {
            continue;
        }

        char usb_id[16];
        snprintf(usb_id, sizeof(usb_id), "%04X:%04X", info.vid, info.pid);

        if(owned_locations.count("HID: " + info.path) > 0)
        {
            messages.push_back(std::string(usb_id) + " " + info.product + ": already handled by OpenRGB's built-in QMK support, skipped");
            SRGBQMK_LOG(plugin_api, SRGBQMK_LL_INFO, "%s %s: already handled by another OpenRGB controller, skipped", usb_id, info.product.c_str());
            continue;
        }

        std::unique_ptr<SignalRGBQMKController> controller(new SignalRGBQMKController(info));
        std::string                             error;
        std::string                             override_id;
        const SignalRGBQMKLayout*               layout = nullptr;

        if(overrides.is_object() && overrides.contains(usb_id) && overrides[usb_id].is_string())
        {
            override_id = overrides[usb_id].get<std::string>();
        }

        std::string device_name = std::string(usb_id) + " " + info.product;

        if(controller->Probe(error))
        {
            layout = layouts.FindLayout(info.vid, info.pid, controller->GetUniqueIdentifier(), controller->GetLEDCount(), override_id);

            if(layout == nullptr && download_layouts(info.vid, info.pid, device_name))
            {
                layout = layouts.FindLayout(info.vid, info.pid, controller->GetUniqueIdentifier(), controller->GetLEDCount(), override_id);
            }
        }
        else
        {
            /*---------------------------------------------*\
            | Firmware that stays completely silent may     |
            | still accept streamed colors: some builds     |
            | drop their 32-byte replies on a 64-byte raw   |
            | HID endpoint. If the user supplied a layout   |
            | for this VID/PID, stream without replies the  |
            | way SignalRGB's own plugin does. VIA keyboards|
            | without SignalRGB answer 0xFF and are skipped.|
            \*---------------------------------------------*/
            const uint8_t no_uid[3] = { 0, 0, 0 };

            if(controller->ProbeWasSilent() && settings.value("stream_without_replies", true))
            {
                layout = layouts.FindLayout(info.vid, info.pid, no_uid, 0, override_id);

                if(layout == nullptr && download_layouts(info.vid, info.pid, device_name))
                {
                    layout = layouts.FindLayout(info.vid, info.pid, no_uid, 0, override_id);
                }
            }

            if(layout == nullptr || !controller->OpenWithoutReplies(layout->RequiredLEDCount()))
            {
                /*-----------------------------------------*\
                | Every VIA keyboard exposes this interface,|
                | so this is expected                       |
                \*-----------------------------------------*/
                SRGBQMK_LOG(plugin_api, SRGBQMK_LL_VERBOSE, "%s %s: not SignalRGB firmware (%s)", usb_id, info.product.c_str(), error.c_str());

                std::string note = std::string(usb_id) + " " + info.product + ": checked, not running SignalRGB firmware (" + error + ")";

                if(controller->ProbeWasSilent())
                {
                    note += ". If it does run SignalRGB firmware, no layout was found for it locally or in " SIGNALRGB_QMK_LAYOUT_REPO "; add its layout file and rescan.";
                }

                messages.push_back(note);
                continue;
            }

            messages.push_back(std::string(usb_id) + " " + info.product + ": firmware does not answer SignalRGB queries; streaming without replies using layout " + layout->id + " (" + std::to_string(layout->RequiredLEDCount()) + " LEDs)");
            SRGBQMK_LOG(plugin_api, SRGBQMK_LL_WARNING, "%s %s: no replies from firmware, streaming without replies using layout %s", usb_id, info.product.c_str(), layout->id.c_str());
        }

        if(!override_id.empty() && (layout == nullptr || layout->id != override_id))
        {
            messages.push_back(std::string(usb_id) + ": layout override \"" + override_id + "\" not found");
        }

        /*-------------------------------------------------*\
        | Firmware before protocol 1.0.1 cannot report its  |
        | LED count; take it from the layout                |
        \*-------------------------------------------------*/
        if(!controller->HasLEDCount())
        {
            if(layout == nullptr)
            {
                messages.push_back(std::string(usb_id) + " " + info.product + ": firmware does not report its LED count and no layout matches, skipped");
                SRGBQMK_LOG(plugin_api, SRGBQMK_LL_WARNING, "%s %s: no LED count and no layout, skipped", usb_id, info.product.c_str());
                continue;
            }

            controller->SetLEDCount(layout->RequiredLEDCount());
        }

        if(layout != nullptr && !layout->FitsLEDCount(controller->GetLEDCount()))
        {
            messages.push_back(std::string(usb_id) + ": layout " + layout->id + " uses LED indices beyond the firmware's " + std::to_string(controller->GetLEDCount()) + " LEDs; those keys are ignored");
        }

        if(layout == nullptr)
        {
            messages.push_back(std::string(usb_id) + " " + info.product + ": no layout found, LEDs shown as a strip. Add a layout file to get a key map.");
        }

        std::unique_ptr<SignalRGBQMKDevice> device(new SignalRGBQMKDevice(plugin_api, std::move(controller), layout));

        SRGBQMK_LOG(plugin_api, SRGBQMK_LL_INFO, "Detected %s", device->GetSummary().c_str());

        if(stopping)
        {
            break;
        }

        /*-------------------------------------------------*\
        | Register from this worker thread, like OpenRGB's  |
        | own detection. The device list update it fires    |
        | reaches the GUI and other plugins (Effects,       |
        | Visual Map) through blocking queued calls, which  |
        | only work when made from a non-GUI thread.        |
        \*-------------------------------------------------*/
        device->Register();

        std::lock_guard<std::mutex> lock(devices_mutex);
        devices.push_back(std::move(device));
    }

    {
        std::lock_guard<std::mutex> lock(devices_mutex);
        pending_messages = messages;
    }

    detecting = false;

    if(!stopping)
    {
        QMetaObject::invokeMethod(this, [this]() { DetectionFinished(); }, Qt::QueuedConnection);
    }
}

void OpenRGBSignalRGBQMKPlugin::DetectionFinished()
{
    {
        std::lock_guard<std::mutex> lock(devices_mutex);
        last_messages = pending_messages;
    }

    if(rescan_button != nullptr)
    {
        rescan_button->setEnabled(true);
    }

    UpdateStatus();
}

static QString HtmlEscape(const std::string& text)
{
    return(QString::fromStdString(text).toHtmlEscaped());
}

void OpenRGBSignalRGBQMKPlugin::UpdateStatus()
{
    if(status_label == nullptr)
    {
        return;
    }

    QString text;

    if(detecting)
    {
        text += "<p><i>Scanning for SignalRGB QMK keyboards...</i></p>";
    }

    text += "<p><b>Detected keyboards</b></p>";

    std::lock_guard<std::mutex> lock(devices_mutex);

    if(devices.empty())
    {
        text += "<p>None</p>";
    }
    else
    {
        text += "<ul>";

        for(const std::unique_ptr<SignalRGBQMKDevice>& device : devices)
        {
            text += "<li>" + HtmlEscape(device->GetSummary()) + "</li>";
        }

        text += "</ul>";
    }

    if(!last_messages.empty())
    {
        text += "<p><b>Notes</b></p><ul>";

        for(const std::string& message : last_messages)
        {
            text += "<li>" + HtmlEscape(message) + "</li>";
        }

        text += "</ul>";
    }

    text += "<p><b>Layouts folder</b><br>" + HtmlEscape(GetLayoutDirectory().u8string()) + "</p>";
    text += "<p>Layouts for detected keyboards are downloaded from " SIGNALRGB_QMK_LAYOUT_REPO " and saved there as JSON. "
            "To use your own, put a SignalRGB QMK plugin file (<code>.js</code>) or JSON layout there, then rescan.</p>";

    status_label->setText(text);
}
