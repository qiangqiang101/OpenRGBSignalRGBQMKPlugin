/*---------------------------------------------------------*\
| SignalRGBQMKLayoutFetcher.cpp                             |
|                                                           |
|   Finds the SignalRGB QMK plugin script for a keyboard in |
|   the SRGBmods/qmk-plugins repository and saves its       |
|   layouts as JSON in the layouts folder.                  |
|                                                           |
|   SPDX-License-Identifier: GPL-2.0-or-later               |
\*---------------------------------------------------------*/

#include "SignalRGBQMKLayoutFetcher.h"
#include "SignalRGBQMKLayouts.h"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <map>
#include <mutex>
#include <sstream>
#include <thread>

#include <nlohmann/json.hpp>

#ifdef _WIN32
#include <windows.h>
#include <winhttp.h>
#else
#include <dlfcn.h>
#include <QProcess>
#include <QStringList>
#endif

using json = nlohmann::json;

#define REPO_BRANCH         "main"
#define REPO_TREE_URL       "https://api.github.com/repos/" SIGNALRGB_QMK_LAYOUT_REPO "/git/trees/" REPO_BRANCH "?recursive=1"
#define REPO_RAW_URL        "https://raw.githubusercontent.com/" SIGNALRGB_QMK_LAYOUT_REPO "/" REPO_BRANCH "/"
#define REPO_BLOB_URL       "https://github.com/" SIGNALRGB_QMK_LAYOUT_REPO "/blob/" REPO_BRANCH "/"
#define USER_AGENT          "OpenRGB-SignalRGBQMK-Plugin"
#define DOWNLOAD_THREADS    8

/*---------------------------------------------------------*\
| HTTP                                                      |
\*---------------------------------------------------------*/
#ifdef _WIN32
static std::wstring Widen(const std::string& text)
{
    if(text.empty())
    {
        return(std::wstring());
    }

    int          length = MultiByteToWideChar(CP_UTF8, 0, text.data(), (int)text.size(), nullptr, 0);
    std::wstring out(length, L'\0');

    MultiByteToWideChar(CP_UTF8, 0, text.data(), (int)text.size(), &out[0], length);

    return(out);
}

bool SignalRGBQMKHttpGet(const std::string& url, std::string& body, std::string& error)
{
    std::wstring    wide_url    = Widen(url);
    URL_COMPONENTS  parts       = {};

    parts.dwStructSize      = sizeof(parts);
    parts.dwHostNameLength  = (DWORD)-1;
    parts.dwUrlPathLength   = (DWORD)-1;
    parts.dwExtraInfoLength = (DWORD)-1;

    if(!WinHttpCrackUrl(wide_url.c_str(), 0, 0, &parts))
    {
        error = "invalid URL";
        return(false);
    }

    std::wstring host(parts.lpszHostName, parts.dwHostNameLength);
    std::wstring path(parts.lpszUrlPath, parts.dwUrlPathLength + parts.dwExtraInfoLength);

    HINTERNET session = WinHttpOpen(L"" USER_AGENT, WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);

    if(session == nullptr)
    {
        session = WinHttpOpen(L"" USER_AGENT, WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    }

    if(session == nullptr)
    {
        error = "could not start WinHTTP";
        return(false);
    }

    WinHttpSetTimeouts(session, 10000, 10000, 15000, 30000);

    bool        ok          = false;
    HINTERNET   connection  = WinHttpConnect(session, host.c_str(), parts.nPort, 0);
    HINTERNET   request     = nullptr;

    if(connection != nullptr)
    {
        request = WinHttpOpenRequest(connection, L"GET", path.c_str(), nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, parts.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0);
    }

    if(request != nullptr
    && WinHttpSendRequest(request, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0)
    && WinHttpReceiveResponse(request, nullptr))
    {
        DWORD status        = 0;
        DWORD status_size   = sizeof(status);

        WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &status, &status_size, WINHTTP_NO_HEADER_INDEX);

        body.clear();
        ok = true;

        for(;;)
        {
            DWORD available = 0;

            if(!WinHttpQueryDataAvailable(request, &available))
            {
                ok = false;
                break;
            }

            if(available == 0)
            {
                break;
            }

            std::size_t offset  = body.size();
            DWORD       read    = 0;

            body.resize(offset + available);

            if(!WinHttpReadData(request, &body[offset], available, &read))
            {
                ok = false;
                break;
            }

            body.resize(offset + read);
        }

        if(!ok)
        {
            error = "connection lost while downloading";
        }
        else if(status != 200)
        {
            error = "HTTP " + std::to_string(status);
            ok    = false;
        }
    }
    else
    {
        error = "could not connect (error " + std::to_string(GetLastError()) + ")";
    }

    if(request != nullptr)      WinHttpCloseHandle(request);
    if(connection != nullptr)   WinHttpCloseHandle(connection);
    WinHttpCloseHandle(session);

    return(ok);
}
#else
/*---------------------------------------------------------*\
| libcurl, loaded at run time so the plugin has no build or |
| package dependency on it. Linux distributions, the        |
| Flatpak runtime and macOS all ship it. The option values  |
| are part of libcurl's stable ABI.                         |
\*---------------------------------------------------------*/
typedef void CURL;
typedef int  CURLcode;

#define SRGB_CURL_GLOBAL_DEFAULT        3L
#define SRGB_CURLOPT_WRITEDATA          10001
#define SRGB_CURLOPT_URL                10002
#define SRGB_CURLOPT_USERAGENT          10018
#define SRGB_CURLOPT_TIMEOUT            13
#define SRGB_CURLOPT_FOLLOWLOCATION     52
#define SRGB_CURLOPT_CONNECTTIMEOUT     78
#define SRGB_CURLOPT_NOSIGNAL           99
#define SRGB_CURLOPT_WRITEFUNCTION      20011
#define SRGB_CURLINFO_RESPONSE_CODE     0x200002

struct CurlLibrary
{
    CURLcode    (*global_init)(long)                    = nullptr;
    CURL*       (*easy_init)()                          = nullptr;
    CURLcode    (*easy_setopt)(CURL*, int, ...)         = nullptr;
    CURLcode    (*easy_perform)(CURL*)                  = nullptr;
    CURLcode    (*easy_getinfo)(CURL*, int, ...)        = nullptr;
    void        (*easy_cleanup)(CURL*)                  = nullptr;
    const char* (*easy_strerror)(CURLcode)              = nullptr;
    bool        loaded                                  = false;
};

static const CurlLibrary& GetCurl()
{
    static CurlLibrary      curl;
    static std::once_flag   once;

    std::call_once(once, []()
    {
        static const char* names[] =
        {
#ifdef __APPLE__
            "libcurl.4.dylib", "/usr/lib/libcurl.4.dylib", "libcurl.dylib",
#else
            "libcurl.so.4", "libcurl-gnutls.so.4", "libcurl-nss.so.4", "libcurl.so",
#endif
        };

        void* handle = nullptr;

        for(const char* name : names)
        {
            handle = dlopen(name, RTLD_NOW | RTLD_LOCAL);

            if(handle != nullptr)
            {
                break;
            }
        }

        if(handle == nullptr)
        {
            return;
        }

        curl.global_init    = (CURLcode (*)(long))dlsym(handle, "curl_global_init");
        curl.easy_init      = (CURL* (*)())dlsym(handle, "curl_easy_init");
        curl.easy_setopt    = (CURLcode (*)(CURL*, int, ...))dlsym(handle, "curl_easy_setopt");
        curl.easy_perform   = (CURLcode (*)(CURL*))dlsym(handle, "curl_easy_perform");
        curl.easy_getinfo   = (CURLcode (*)(CURL*, int, ...))dlsym(handle, "curl_easy_getinfo");
        curl.easy_cleanup   = (void (*)(CURL*))dlsym(handle, "curl_easy_cleanup");
        curl.easy_strerror  = (const char* (*)(CURLcode))dlsym(handle, "curl_easy_strerror");

        curl.loaded = curl.global_init && curl.easy_init && curl.easy_setopt && curl.easy_perform
                   && curl.easy_getinfo && curl.easy_cleanup && curl.easy_strerror;

        /*-------------------------------------------------*\
        | Global init is not thread safe; do it once here   |
        | before any download threads use libcurl           |
        \*-------------------------------------------------*/
        if(curl.loaded && curl.global_init(SRGB_CURL_GLOBAL_DEFAULT) != 0)
        {
            curl.loaded = false;
        }
    });

    return(curl);
}

static size_t CurlWrite(char* data, size_t size, size_t count, void* user)
{
    static_cast<std::string*>(user)->append(data, size * count);
    return(size * count);
}

static bool CurlCommandGet(const std::string& url, std::string& body, std::string& error)
{
    QProcess curl;

    curl.start("curl", QStringList() << "-fsSL" << "--max-time" << "30" << "-A" << USER_AGENT << QString::fromStdString(url));

    if(!curl.waitForStarted(5000))
    {
        error = "libcurl not found and could not run curl";
        return(false);
    }

    if(!curl.waitForFinished(35000) || curl.exitStatus() != QProcess::NormalExit || curl.exitCode() != 0)
    {
        curl.kill();
        error = "curl failed: " + curl.readAllStandardError().trimmed().toStdString();
        return(false);
    }

    QByteArray output = curl.readAllStandardOutput();

    body.assign(output.constData(), (std::size_t)output.size());
    return(true);
}

bool SignalRGBQMKHttpGet(const std::string& url, std::string& body, std::string& error)
{
    const CurlLibrary& curl = GetCurl();

    if(!curl.loaded)
    {
        return(CurlCommandGet(url, body, error));
    }

    CURL* handle = curl.easy_init();

    if(handle == nullptr)
    {
        error = "could not start libcurl";
        return(false);
    }

    body.clear();

    curl.easy_setopt(handle, SRGB_CURLOPT_URL,            url.c_str());
    curl.easy_setopt(handle, SRGB_CURLOPT_USERAGENT,      USER_AGENT);
    curl.easy_setopt(handle, SRGB_CURLOPT_FOLLOWLOCATION, 1L);
    curl.easy_setopt(handle, SRGB_CURLOPT_NOSIGNAL,       1L);
    curl.easy_setopt(handle, SRGB_CURLOPT_CONNECTTIMEOUT, 10L);
    curl.easy_setopt(handle, SRGB_CURLOPT_TIMEOUT,        30L);
    curl.easy_setopt(handle, SRGB_CURLOPT_WRITEFUNCTION,  &CurlWrite);
    curl.easy_setopt(handle, SRGB_CURLOPT_WRITEDATA,      &body);

    CURLcode    result  = curl.easy_perform(handle);
    long        status  = 0;

    curl.easy_getinfo(handle, SRGB_CURLINFO_RESPONSE_CODE, &status);
    curl.easy_cleanup(handle);

    if(result != 0)
    {
        error = curl.easy_strerror(result);
        return(false);
    }

    if(status != 200)
    {
        error = "HTTP " + std::to_string(status);
        return(false);
    }

    return(true);
}
#endif

/*---------------------------------------------------------*\
| Helpers                                                   |
\*---------------------------------------------------------*/
static std::string EncodePath(const std::string& path)
{
    static const char* hex = "0123456789ABCDEF";
    std::string        out;

    for(unsigned char c : path)
    {
        if(isalnum(c) || c == '/' || c == '-' || c == '_' || c == '.' || c == '~')
        {
            out += (char)c;
        }
        else
        {
            out += '%';
            out += hex[c >> 4];
            out += hex[c & 0x0F];
        }
    }

    return(out);
}

static std::string FileStem(const std::string& path)
{
    std::size_t slash   = path.find_last_of('/');
    std::string name    = (slash == std::string::npos) ? path : path.substr(slash + 1);
    std::size_t dot     = name.find_last_of('.');

    return((dot == std::string::npos) ? name : name.substr(0, dot));
}

static json ReadJSONFile(const filesystem::path& path)
{
    std::ifstream file(path, std::ios::binary);

    if(!file)
    {
        return(json());
    }

    std::stringstream buffer;
    buffer << file.rdbuf();

    return(json::parse(buffer.str(), nullptr, false));
}

static bool WriteTextFile(const filesystem::path& path, const std::string& text)
{
    /*-----------------------------------------------------*\
    | Write a temporary file first so a cancelled or failed |
    | write never leaves a truncated layout behind          |
    \*-----------------------------------------------------*/
    filesystem::path temp = path;
    temp += ".tmp";

    {
        std::ofstream file(temp, std::ios::binary | std::ios::trunc);

        if(!file)
        {
            return(false);
        }

        file << text;

        if(!file.good())
        {
            return(false);
        }
    }

    std::error_code ec;
    filesystem::rename(temp, path, ec);

    if(ec)
    {
        filesystem::remove(temp, ec);
        return(false);
    }

    return(true);
}

static bool IndexEntryMatches(const json& entry, uint16_t vid, uint16_t pid)
{
    auto contains = [](const json& list, uint16_t value)
    {
        if(!list.is_array())
        {
            return(false);
        }

        for(const json& item : list)
        {
            if(item.is_number_unsigned() && item.get<unsigned int>() == value)
            {
                return(true);
            }
        }

        return(false);
    };

    return(contains(entry.value("vid", json()), vid) && contains(entry.value("pid", json()), pid));
}

/*---------------------------------------------------------*\
| SignalRGBQMKLayoutFetcher                                 |
\*---------------------------------------------------------*/
SignalRGBQMKLayoutFetcher::SignalRGBQMKLayoutFetcher(const filesystem::path& layouts, const filesystem::path& index)
    : layouts_dir(layouts), index_file(index)
{
}

SignalRGBQMKFetchResult SignalRGBQMKLayoutFetcher::Fetch(uint16_t vid, uint16_t pid, const std::atomic<bool>& cancel, std::vector<std::string>& saved_files, std::string& error)
{
    /*-----------------------------------------------------*\
    | Index: { "files": { "<path>": { "sha", "vid": [...],  |
    | "pid": [...] } } }                                    |
    \*-----------------------------------------------------*/
    json index = ReadJSONFile(index_file);

    if(!index.is_object() || !index.contains("files") || !index["files"].is_object())
    {
        index = json{ { "files", json::object() } };
    }

    json& files = index["files"];

    /*-----------------------------------------------------*\
    | List the scripts in the repository. Without the list  |
    | (offline, rate limited) fall back to the cached index.|
    \*-----------------------------------------------------*/
    std::string                                         tree_text;
    std::string                                         tree_error;
    std::vector<std::pair<std::string, std::string>>    to_scan;    /* path, sha */
    bool                                                have_tree = false;

    if(SignalRGBQMKHttpGet(REPO_TREE_URL, tree_text, tree_error))
    {
        json tree = json::parse(tree_text, nullptr, false);

        if(tree.is_object() && tree.contains("tree") && tree["tree"].is_array())
        {
            json current = json::object();

            for(const json& item : tree["tree"])
            {
                if(!item.is_object() || item.value("type", "") != "blob")
                {
                    continue;
                }

                std::string path = item.value("path", "");
                std::string sha  = item.value("sha", "");

                if(path.size() < 3 || path.compare(path.size() - 3, 3, ".js") != 0)
                {
                    continue;
                }

                if(files.contains(path) && files[path].value("sha", "") == sha)
                {
                    current[path] = files[path];
                }
                else
                {
                    to_scan.emplace_back(path, sha);
                }
            }

            files       = current;
            have_tree   = true;
        }
        else
        {
            tree_error = "unexpected reply from GitHub";
        }
    }

    if(!have_tree && files.empty())
    {
        error = "could not list " SIGNALRGB_QMK_LAYOUT_REPO ": " + tree_error;
        return(SIGNALRGB_QMK_FETCH_FAILED);
    }

    /*-----------------------------------------------------*\
    | Download new and changed scripts in parallel to learn |
    | their VID/PIDs. Keep the text of matching ones.       |
    \*-----------------------------------------------------*/
    std::map<std::string, std::string>  matched_text;
    std::mutex                          results_mutex;
    std::atomic<std::size_t>            next        { 0 };
    std::atomic<unsigned int>           failures    { 0 };
    std::vector<std::thread>            workers;

    for(unsigned int worker_idx = 0; worker_idx < DOWNLOAD_THREADS && worker_idx < to_scan.size(); worker_idx++)
    {
        workers.emplace_back([&]()
        {
            for(std::size_t idx = next++; idx < to_scan.size() && !cancel; idx = next++)
            {
                const std::string&      path = to_scan[idx].first;
                std::string             text;
                std::string             download_error;
                std::vector<uint16_t>   vids;
                std::vector<uint16_t>   pids;

                if(!SignalRGBQMKHttpGet(REPO_RAW_URL + EncodePath(path), text, download_error))
                {
                    failures++;
                    continue;
                }

                SignalRGBQMKLayoutDatabase::ParseSignalRGBScriptUSBIds(text, vids, pids);

                json entry = { { "sha", to_scan[idx].second }, { "vid", vids }, { "pid", pids } };

                std::lock_guard<std::mutex> lock(results_mutex);

                files[path] = entry;

                if(IndexEntryMatches(entry, vid, pid))
                {
                    matched_text[path] = text;
                }
            }
        });
    }

    for(std::thread& worker : workers)
    {
        worker.join();
    }

    if(cancel)
    {
        error = "cancelled";
        return(SIGNALRGB_QMK_FETCH_FAILED);
    }

    /*-----------------------------------------------------*\
    | Scripts that failed to download are left out of the  |
    | index, so the next search retries them                |
    \*-----------------------------------------------------*/
    std::error_code ec;
    filesystem::create_directories(index_file.parent_path(), ec);
    WriteTextFile(index_file, index.dump(1, '\t'));

    /*-----------------------------------------------------*\
    | Convert every matching script                         |
    \*-----------------------------------------------------*/
    std::vector<std::string> conversion_errors;

    for(json::iterator it = files.begin(); it != files.end() && !cancel; ++it)
    {
        if(!IndexEntryMatches(it.value(), vid, pid))
        {
            continue;
        }

        const std::string& path = it.key();
        std::string        text;
        std::string        script_error;

        if(matched_text.count(path) > 0)
        {
            text = matched_text[path];
        }
        else if(!SignalRGBQMKHttpGet(REPO_RAW_URL + EncodePath(path), text, script_error))
        {
            conversion_errors.push_back(path + ": " + script_error);
            continue;
        }

        std::string                     stem = FileStem(path);
        std::vector<SignalRGBQMKLayout> layouts;

        if(!SignalRGBQMKLayoutDatabase::ParseSignalRGBScript(text, stem, layouts, script_error))
        {
            conversion_errors.push_back(path + ": " + script_error);
            continue;
        }

        json out = SignalRGBQMKLayoutDatabase::LayoutsToJSON(layouts);

        out["source"]       = REPO_BLOB_URL + path;
        out["source_sha"]   = it.value().value("sha", "");

        std::string file_name = stem + ".json";

        if(!WriteTextFile(layouts_dir / filesystem::u8path(file_name), out.dump(1, '\t')))
        {
            conversion_errors.push_back(file_name + ": could not write file");
            continue;
        }

        saved_files.push_back(file_name);
    }

    if(!saved_files.empty())
    {
        return(SIGNALRGB_QMK_FETCH_SAVED);
    }

    if(!conversion_errors.empty())
    {
        error = conversion_errors[0];
        return(SIGNALRGB_QMK_FETCH_FAILED);
    }

    /*-----------------------------------------------------*\
    | Not found, but the search was incomplete              |
    \*-----------------------------------------------------*/
    if(!have_tree || failures > 0)
    {
        error = !have_tree ? ("could not list " SIGNALRGB_QMK_LAYOUT_REPO ": " + tree_error)
                           : (std::to_string(failures.load()) + " script(s) could not be downloaded");
        return(SIGNALRGB_QMK_FETCH_FAILED);
    }

    return(SIGNALRGB_QMK_FETCH_NOT_FOUND);
}
