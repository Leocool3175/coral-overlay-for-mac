#include "coral_stats.h"
#include <windows.h>
#include <winhttp.h>
#include <string>
#include <cstdio>
#include <cstdlib>
#include "logger.h"

#pragma comment(lib, "winhttp.lib")

static const wchar_t* kApiHost = L"www.coralmc.it";
static const std::wstring kApiPath = L"/api/v1/stats/";

struct WinHttpHandle {
    HINTERNET h = nullptr;
    explicit WinHttpHandle(HINTERNET handle) : h(handle) {}
    ~WinHttpHandle() { if (h) WinHttpCloseHandle(h); }
    WinHttpHandle(const WinHttpHandle&) = delete;
    WinHttpHandle& operator=(const WinHttpHandle&) = delete;
    explicit operator bool() const { return h != nullptr; }
};

static void EnsureSystemRoot() {
    wchar_t value[MAX_PATH];
    if (GetEnvironmentVariableW(L"SystemRoot", value, MAX_PATH) > 0) return;
    const UINT len = GetSystemWindowsDirectoryW(value, MAX_PATH);
    if (len > 0 && len < MAX_PATH) {
        SetEnvironmentVariableW(L"SystemRoot", value);
        Log("[coral] SystemRoot mancante nell'ambiente: ripristinata");
    }
}

static std::string LastErrorText(const char* step) {
    return std::string(step) + " fallito (errore " + std::to_string(GetLastError()) + ")";
}

static bool IsJsonWhitespace(char c) {
    return c == ' ' || c == 9 || c == 10 || c == 13;
}

static size_t JsonObjectEnd(const std::string& text, size_t start) {
    size_t depth = 0;
    bool inString = false;
    bool escaped = false;
    for (size_t i = start; i < text.size(); ++i) {
        const char c = text[i];
        if (inString) {
            if (escaped) escaped = false;
            else if (c == '\\') escaped = true;
            else if (c == '"') inString = false;
        } else if (c == '"') {
            inString = true;
        } else if (c == '{' || c == '[') {
            ++depth;
        } else if (c == '}' || c == ']') {
            if (--depth == 0) return i + 1;
        }
    }
    return std::string::npos;
}

static size_t JsonFindValue(const std::string& object, const std::string& key) {
    size_t i = 0;
    while (i < object.size() && IsJsonWhitespace(object[i])) ++i;
    if (i >= object.size() || object[i] != '{') return std::string::npos;
    ++i;
    while (i < object.size()) {
        while (i < object.size() && (IsJsonWhitespace(object[i]) || object[i] == ',')) ++i;
        if (i >= object.size() || object[i] == '}') break;
        if (object[i] != '"') return std::string::npos;
        const size_t keyStart = ++i;
        while (i < object.size() && object[i] != '"') {
            if (object[i] == '\\' && i + 1 < object.size()) ++i;
            ++i;
        }
        if (i >= object.size()) return std::string::npos;
        const std::string foundKey = object.substr(keyStart, i - keyStart);
        ++i;
        while (i < object.size() && IsJsonWhitespace(object[i])) ++i;
        if (i >= object.size() || object[i++] != ':') return std::string::npos;
        while (i < object.size() && IsJsonWhitespace(object[i])) ++i;
        if (foundKey == key) return i;
        if (i < object.size() && object[i] == '"') {
            ++i;
            while (i < object.size()) {
                if (object[i] == '\\') i += 2;
                else if (object[i++] == '"') break;
            }
        } else if (i < object.size() && (object[i] == '{' || object[i] == '[')) {
            const size_t end = JsonObjectEnd(object, i);
            if (end == std::string::npos) return std::string::npos;
            i = end;
        } else {
            while (i < object.size() && object[i] != ',' && object[i] != '}') ++i;
        }
    }
    return std::string::npos;
}

static long long JsonNumber(const std::string& object, const std::string& key) {
    const size_t p = JsonFindValue(object, key);
    if (p == std::string::npos) return 0;
    char* end = nullptr;
    const long long value = std::strtoll(object.c_str() + p, &end, 10);
    return end == object.c_str() + p ? 0 : value;
}

static bool JsonRawString(const std::string& object, const std::string& key, std::string& out) {
    out.clear();
    size_t p = JsonFindValue(object, key);
    if (p == std::string::npos || object[p] != '"') return false;
    for (++p; p < object.size(); ++p) {
        const char c = object[p];
        if (c == '\\' && p + 1 < object.size()) { out += c; out += object[++p]; continue; }
        if (c == '"') return true;
        if (static_cast<unsigned char>(c) >= 0x20) out += c;
    }
    out.clear();
    return false;
}

static bool ApiGet(const std::string& path, std::string& outBody, int& outStatus) {
    outBody.clear();
    outStatus = 0;
    EnsureSystemRoot();

    WinHttpHandle session(WinHttpOpen(L"CoralOverlay", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
        WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0));
    if (!session) {
        session.h = WinHttpOpen(L"CoralOverlay", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
            WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    }
    if (!session) { outBody = LastErrorText("WinHttpOpen"); return false; }
    WinHttpSetTimeouts(session.h, 10000, 10000, 15000, 15000);

    WinHttpHandle connect(WinHttpConnect(session.h, kApiHost, INTERNET_DEFAULT_HTTPS_PORT, 0));
    if (!connect) { outBody = LastErrorText("WinHttpConnect"); return false; }

    const std::wstring fullPath = kApiPath + std::wstring(path.begin(), path.end());
    WinHttpHandle request(WinHttpOpenRequest(connect.h, L"GET", fullPath.c_str(), nullptr,
        WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE));
    if (!request) { outBody = LastErrorText("WinHttpOpenRequest"); return false; }

    if (!WinHttpSendRequest(request.h, L"Accept: application/json\r\n", static_cast<DWORD>(-1L),
            WINHTTP_NO_REQUEST_DATA, 0, 0, 0)) {
        outBody = LastErrorText("WinHttpSendRequest");
        return false;
    }
    if (!WinHttpReceiveResponse(request.h, nullptr)) {
        outBody = LastErrorText("WinHttpReceiveResponse");
        return false;
    }

    DWORD status = 0;
    DWORD size = sizeof(status);
    if (!WinHttpQueryHeaders(request.h, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
            WINHTTP_HEADER_NAME_BY_INDEX, &status, &size, WINHTTP_NO_HEADER_INDEX)) {
        outBody = LastErrorText("WinHttpQueryHeaders");
        return false;
    }

    std::string body;
    for (;;) {
        DWORD available = 0;
        if (!WinHttpQueryDataAvailable(request.h, &available)) {
            outBody = LastErrorText("WinHttpQueryDataAvailable");
            return false;
        }
        if (available == 0) break;
        if (body.size() + available > 1024 * 1024) { outBody = "risposta troppo grande"; return false; }
        const size_t offset = body.size();
        body.resize(offset + available);
        DWORD read = 0;
        if (!WinHttpReadData(request.h, body.data() + offset, available, &read)) {
            outBody = LastErrorText("WinHttpReadData");
            return false;
        }
        body.resize(offset + read);
    }

    outStatus = static_cast<int>(status);
    outBody = std::move(body);
    return true;
}

namespace CoralStats {
    bool IsValidName(const std::string& name) {
        if (name.size() < 3 || name.size() > 16) return false;
        for (unsigned char c : name) {
            if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_'))
                return false;
        }
        return true;
    }

    bool FetchStats(const std::string& name, Stats& out, std::string& outError) {
        out = Stats{};
        outError.clear();
        if (!IsValidName(name)) {
            outError = "Nome Minecraft non valido.";
            return false;
        }

        std::string body;
        int status = 0;
        if (!ApiGet("bedwars/" + name, body, status)) {
            char buf[320];
            snprintf(buf, sizeof(buf), "[coral] richiesta fallita per %s: %.200s", name.c_str(), body.c_str());
            Log(buf);
            outError = "Richiesta a CoralMC fallita: " + body;
            return false;
        }

        std::string message;
        if (JsonRawString(body, "message", message)) {
            if (status == 404 || message == "User not found") outError = "Giocatore non trovato.";
            else outError = "CoralMC: " + message;
            return false;
        }
        if (status == 429) { outError = "Troppe richieste a CoralMC, riprova tra poco."; return false; }
        if (status < 200 || status >= 300 || JsonFindValue(body, "id_player") == std::string::npos) {
            outError = "CoralMC ha restituito HTTP " + std::to_string(status) + ".";
            return false;
        }

        out.name = name;
        out.kills = JsonNumber(body, "kills");
        out.deaths = JsonNumber(body, "deaths");
        out.finalKills = JsonNumber(body, "final_kills");
        out.finalDeaths = JsonNumber(body, "final_deaths");
        out.wins = JsonNumber(body, "wins");
        out.losses = JsonNumber(body, "losses");
        out.played = JsonNumber(body, "played");
        out.bedsBroken = JsonNumber(body, "beds_broken");
        out.winstreak = JsonNumber(body, "winstreak");
        out.maxWinstreak = JsonNumber(body, "h_winstreak");
        out.level = JsonNumber(body, "level");
        out.rank = JsonNumber(body, "level_rank");
        out.kd = out.deaths == 0 ? static_cast<double>(out.kills) : static_cast<double>(out.kills) / out.deaths;
        out.fkdr = out.finalDeaths == 0 ? static_cast<double>(out.finalKills)
            : static_cast<double>(out.finalKills) / out.finalDeaths;
        const long long finished = out.wins + out.losses;
        out.winRate = finished > 0 ? 100.0 * out.wins / finished : 0;
        if (!JsonRawString(body, "clan_name", out.clan) || out.clan.size() > 200) out.clan.clear();
        return true;
    }
}
