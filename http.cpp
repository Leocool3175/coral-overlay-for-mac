#include <windows.h>
#include <winhttp.h>
#include <bcrypt.h>
#include <memory>
#include "http.h"
#include "logger.h"

#pragma comment(lib, "winhttp.lib")
#pragma comment(lib, "bcrypt.lib")

namespace Http {
    namespace {
        struct Handle {
            HINTERNET h = nullptr;
            explicit Handle(HINTERNET handle) : h(handle) {}
            ~Handle() { if (h) WinHttpCloseHandle(h); }
            Handle(const Handle&) = delete;
            Handle& operator=(const Handle&) = delete;
            explicit operator bool() const { return h != nullptr; }
        };

        std::wstring Wide(const std::string& s) {
            std::wstring out(s.size(), L'\0');
            const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.data(), static_cast<int>(out.size()));
            out.resize(n > 0 ? n : 0);
            return out;
        }
    }

    bool Get(const std::string& url, std::string& body, size_t maxBytes) {
        body.clear();
        wchar_t root[MAX_PATH];
        if (GetEnvironmentVariableW(L"SystemRoot", root, MAX_PATH) == 0) {
            const UINT len = GetSystemWindowsDirectoryW(root, MAX_PATH);
            if (len > 0 && len < MAX_PATH) SetEnvironmentVariableW(L"SystemRoot", root);
        }
        const std::wstring wide = Wide(url);
        URL_COMPONENTS parts{};
        parts.dwStructSize = sizeof(parts);
        wchar_t host[256] = {}, path[2048] = {};
        parts.lpszHostName = host;
        parts.dwHostNameLength = static_cast<DWORD>(std::size(host));
        parts.lpszUrlPath = path;
        parts.dwUrlPathLength = static_cast<DWORD>(std::size(path));
        if (!WinHttpCrackUrl(wide.c_str(), 0, 0, &parts) || parts.nScheme != INTERNET_SCHEME_HTTPS) return false;

        Handle session(WinHttpOpen(L"CoralOverlay/1.0", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
            WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0));
        if (!session) return false;
        WinHttpSetTimeouts(session.h, 10000, 10000, 15000, 30000);
        Handle connection(WinHttpConnect(session.h, host, parts.nPort, 0));
        if (!connection) return false;
        Handle request(WinHttpOpenRequest(connection.h, L"GET", path, nullptr, WINHTTP_NO_REFERER,
            WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE));
        if (!request) return false;
        if (!WinHttpSendRequest(request.h, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
            !WinHttpReceiveResponse(request.h, nullptr)) return false;

        DWORD status = 0, size = sizeof(status);
        WinHttpQueryHeaders(request.h, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX,
            &status, &size, WINHTTP_NO_HEADER_INDEX);
        if (status != 200) return false;

        std::unique_ptr<char[]> chunk(new char[64 * 1024]);
        for (;;) {
            DWORD read = 0;
            if (!WinHttpReadData(request.h, chunk.get(), 64 * 1024, &read)) return false;
            if (read == 0) return true;
            if (body.size() + read > maxBytes) return false;
            body.append(chunk.get(), read);
        }
    }

    std::string Sha1Hex(const std::string& data) {
        unsigned char digest[20] = {};
        if (BCryptHash(BCRYPT_SHA1_ALG_HANDLE, nullptr, 0, reinterpret_cast<PUCHAR>(const_cast<char*>(data.data())),
                static_cast<ULONG>(data.size()), digest, sizeof(digest)) != 0) return {};
        static const char hex[] = "0123456789abcdef";
        std::string out;
        for (unsigned char b : digest) { out += hex[b >> 4]; out += hex[b & 15]; }
        return out;
    }
}
