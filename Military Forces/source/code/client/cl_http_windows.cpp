/*
===========================================================================
Copyright (C) 2025 Tim Angus (tim@ngus.net)

This file is part of Quake III Arena source code.

Quake III Arena source code is free software; you can redistribute it
and/or modify it under the terms of the GNU General Public License as
published by the Free Software Foundation; either version 2 of the License,
or (at your option) any later version.

Quake III Arena source code is distributed in the hope that it will be
useful, but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with Quake III Arena source code; if not, write to the Free Software
Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA  02110-1301  USA
===========================================================================
*/

#ifdef USE_HTTP

#include "client.h"
#include "mf_version.h"

#include <windows.h>
#include <wininet.h>

#include <atomic>
#include <vector>

static HINTERNET hInternet = NULL;
static HINTERNET hUrl = NULL;

static Q_PRINTF_FUNC(2, 3) void DropIf(bool condition, const char *fmt, ...)
{
    char buffer[1024];

    if (!condition)
        return;

    va_list argptr;
    va_start(argptr, fmt);
    Q_vsnprintf(buffer, sizeof(buffer), fmt, argptr);
    va_end(argptr);

    Common::error(ERR_DROP, "Download Error: %s URL: %s", buffer, clc.downloadURL);
}

/*
=================
HttpDownload::init
=================
*/
bool HttpDownload::init()
{
    OSVERSIONINFO osvi = {sizeof(OSVERSIONINFO)};
    const char *windowsVersion = GetVersionEx(&osvi) ? va("Windows %lu.%lu (build %lu)",
                                                          osvi.dwMajorVersion,
                                                          osvi.dwMinorVersion,
                                                          osvi.dwBuildNumber)
                                                     : "Windows";

    hInternet = InternetOpenA(
        va("%s %s", Q3_VERSION, windowsVersion),
        INTERNET_OPEN_TYPE_PRECONFIG, NULL, NULL, 0);

    return hInternet != NULL;
}

/*
=================
HttpDownload::available
=================
*/
bool HttpDownload::available()
{
    return hInternet != NULL;
}

/*
=================
HttpDownload::shutdown
=================
*/
void HttpDownload::shutdown(void)
{
    if (hInternet)
    {
        InternetCloseHandle(hInternet);
        hInternet = NULL;
    }
}

/*
=================
HttpDownload::beginDownload
=================
*/
void HttpDownload::beginDownload(const char *remoteURL)
{
    DWORD httpCode = 0;
    DWORD contentLength = 0;
    DWORD len = sizeof(httpCode);
    DWORD zero = 0;
    BOOL success;

    hUrl = InternetOpenUrlA(hInternet, remoteURL,
                            va("Referer: ioQ3://%s\r\n", Network::adrToString(clc.serverAddress)), (DWORD)-1,
                            INTERNET_FLAG_HYPERLINK |
                                INTERNET_FLAG_NO_CACHE_WRITE |
                                INTERNET_FLAG_NO_COOKIES |
                                INTERNET_FLAG_NO_UI |
                                INTERNET_FLAG_RESYNCHRONIZE |
                                INTERNET_FLAG_RELOAD,
                            0);

    DropIf(hUrl == NULL, "InternetOpenUrlA failed %lu", GetLastError());

    success = HttpQueryInfo(hUrl, HTTP_QUERY_STATUS_CODE | HTTP_QUERY_FLAG_NUMBER, &httpCode, &len, &zero);
    DropIf(!success, "Get HTTP_QUERY_STATUS_CODE failed %lu", GetLastError());

    DropIf(httpCode >= 400, "HTTP code %lu", httpCode);
    DropIf(httpCode != 200, "Unhandled HTTP code %lu", httpCode);

    success = HttpQueryInfo(hUrl, HTTP_QUERY_CONTENT_LENGTH | HTTP_QUERY_FLAG_NUMBER, &contentLength, &len, &zero);
    DropIf(!success, "Get HTTP_QUERY_CONTENT_LENGTH failed %lu", GetLastError());

    clc.downloadSize = (int)contentLength;
    CvarSystem::setValue("cl_downloadSize", clc.downloadSize);
}

/*
=================
HttpDownload::performDownload
=================
*/
bool HttpDownload::performDownload(void)
{
    static BYTE readBuffer[256 * 1024];
    DWORD bytesRead = 0;
    BOOL success;

    DropIf(hUrl == NULL, "hUrl is NULL");

    success = InternetReadFile(hUrl, readBuffer, sizeof(readBuffer), &bytesRead);
    DropIf(!success, "InternetReadFile failed %lu", GetLastError());

    if (bytesRead > 0)
    {
        clc.downloadCount += bytesRead;
        CvarSystem::setValue("cl_downloadCount", clc.downloadCount);

        DWORD bytesWritten = (DWORD)FileSystem::write(readBuffer, bytesRead, clc.download);
        DropIf(bytesWritten != bytesRead, "bytesWritten != bytesRead");

        return false;
    }

    InternetCloseHandle(hUrl);
    return true;
}

static std::atomic<HINTERNET> fetching = NULL;

bool HttpDownload::fetch(const std::string &url, int64_t from, std::string &error, const Sink &sink)
{
    constexpr DWORD STALL_MSEC = 30000;
    constexpr DWORD FLAGS = INTERNET_FLAG_NO_CACHE_WRITE | INTERNET_FLAG_NO_COOKIES | INTERNET_FLAG_NO_UI |
                            INTERNET_FLAG_RELOAD | INTERNET_FLAG_KEEP_CONNECTION;
    constexpr size_t BLOCK = 256 * 1024;

    struct Close
    {
        ~Close() { HttpDownload::abortFetch(); }
    } close;

    DWORD timeout = STALL_MSEC;
    InternetSetOptionA(hInternet, INTERNET_OPTION_CONNECT_TIMEOUT, &timeout, sizeof(timeout));
    InternetSetOptionA(hInternet, INTERNET_OPTION_RECEIVE_TIMEOUT, &timeout, sizeof(timeout));

    const std::string range = from > 0 ? "Range: bytes=" + std::to_string(from) + "-\r\n" : "";
    HINTERNET file = InternetOpenUrlA(hInternet, url.c_str(), range.empty() ? NULL : range.c_str(), (DWORD)range.size(), FLAGS, 0);
    if (!file)
    {
        error = "No connection to the download server (" + std::to_string(GetLastError()) + ")";
        return false;
    }
    fetching = file;

    DWORD code = 0, length = sizeof(code), index = 0;
    HttpQueryInfoA(file, HTTP_QUERY_STATUS_CODE | HTTP_QUERY_FLAG_NUMBER, &code, &length, &index);
    if (code != (from > 0 ? HTTP_STATUS_PARTIAL_CONTENT : HTTP_STATUS_OK))
    {
        error = "The download server answers with " + std::to_string(code);
        return false;
    }

    std::vector<char> buffer(BLOCK);
    for (;;)
    {
        DWORD got = 0;
        if (!InternetReadFile(file, buffer.data(), (DWORD)buffer.size(), &got))
        {
            error = "The connection was lost (" + std::to_string(GetLastError()) + ")";
            return false;
        }
        if (!got)
            return true;
        if (!sink(buffer.data(), got))
            return false;
    }
}

void HttpDownload::abortFetch()
{
    if (HINTERNET file = fetching.exchange(NULL))
        InternetCloseHandle(file);
}

#endif /* USE_HTTP */
