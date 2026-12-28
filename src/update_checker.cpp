#include "update_checker.h"
#include "json.h"

#include <atomic>
#include <cctype>
#include <cstdio>
#include <mutex>
#include <thread>

#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#include <winhttp.h>
#endif

namespace lqol {
namespace {

std::string trimAscii(const std::string& s) {
    size_t a = 0;
    while (a < s.size() && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    size_t b = s.size();
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return s.substr(a, b - a);
}

bool parseNonNegInt(const std::string& s, size_t* ioPos, int* outVal) {
    if (*ioPos >= s.size() || !std::isdigit(static_cast<unsigned char>(s[*ioPos]))) return false;
    int val = 0;
    size_t digits = 0;
    while (*ioPos < s.size() && std::isdigit(static_cast<unsigned char>(s[*ioPos]))) {
        const int d = s[*ioPos] - '0';
        if (val > 1000000) return false;
        val = val * 10 + d;
        ++(*ioPos);
        ++digits;
    }
    if (digits == 0) return false;
    *outVal = val;
    return true;
}

}  // namespace

bool parseSemVer(const std::string& raw, SemVer* out) {
    const std::string s = trimAscii(raw);
    if (s.empty()) return false;
    size_t pos = 0;
    if (s[pos] == 'v' || s[pos] == 'V') ++pos;

    SemVer v{};
    if (!parseNonNegInt(s, &pos, &v.major)) return false;
    if (pos >= s.size() || s[pos] != '.') return false;
    ++pos;
    if (!parseNonNegInt(s, &pos, &v.minor)) return false;
    if (pos < s.size() && s[pos] == '.') {
        ++pos;
        if (!parseNonNegInt(s, &pos, &v.patch)) return false;
    }
    // Reject trailing garbage except standard semver pre-release/build suffixes ('-' or '+').
    if (pos < s.size() && s[pos] != '-' && s[pos] != '+') return false;
    if (out) *out = v;
    return true;
}

bool isNewerVersion(const std::string& current, const std::string& latest) {
    SemVer cur{}, rem{};
    if (!parseSemVer(current, &cur) || !parseSemVer(latest, &rem)) return false;
    if (rem.major != cur.major) return rem.major > cur.major;
    if (rem.minor != cur.minor) return rem.minor > cur.minor;
    return rem.patch > cur.patch;
}

std::string normalizeVersionTag(const std::string& raw) {
    SemVer v{};
    if (!parseSemVer(raw, &v)) return trimAscii(raw);
    char buf[48];
    std::snprintf(buf, sizeof buf, "v%d.%d.%d", v.major, v.minor, v.patch);
    return buf;
}

bool extractLatestReleaseTag(const std::string& githubJson, std::string* outTag) {
    JsonValue root;
    if (!JsonValue::parse(githubJson, &root) || !root.isObject()) return false;
    if (root.getBool("draft", false) || root.getBool("prerelease", false)) return false;
    const std::string tag = trimAscii(root.getString("tag_name", ""));
    SemVer v{};
    if (!parseSemVer(tag, &v)) return false;
    if (outTag) *outTag = normalizeVersionTag(tag);
    return true;
}

#ifdef _WIN32
namespace {

using WinHttpOpenFn = HINTERNET(WINAPI*)(LPCWSTR, DWORD, LPCWSTR, LPCWSTR, DWORD);
using WinHttpSetTimeoutsFn = BOOL(WINAPI*)(HINTERNET, int, int, int, int);
using WinHttpConnectFn = HINTERNET(WINAPI*)(HINTERNET, LPCWSTR, INTERNET_PORT, DWORD);
using WinHttpOpenRequestFn = HINTERNET(WINAPI*)(HINTERNET, LPCWSTR, LPCWSTR, LPCWSTR, LPCWSTR, LPCWSTR*, DWORD);
using WinHttpSendRequestFn = BOOL(WINAPI*)(HINTERNET, LPCWSTR, DWORD, LPVOID, DWORD, DWORD, DWORD_PTR);
using WinHttpReceiveResponseFn = BOOL(WINAPI*)(HINTERNET, LPVOID);
using WinHttpQueryHeadersFn = BOOL(WINAPI*)(HINTERNET, DWORD, LPCWSTR, LPVOID, LPDWORD, LPDWORD);
using WinHttpQueryDataAvailableFn = BOOL(WINAPI*)(HINTERNET, LPDWORD);
using WinHttpReadDataFn = BOOL(WINAPI*)(HINTERNET, LPVOID, DWORD, LPDWORD);
using WinHttpCloseHandleFn = BOOL(WINAPI*)(HINTERNET);

std::mutex g_updMutex;
std::string g_latestTag;
std::atomic<bool> g_updStarted{false};
std::atomic<bool> g_updStop{false};
std::atomic<bool> g_updAvailable{false};
std::atomic<bool> g_updConsumed{false};

bool fetchGithubLatestJson(const std::string& currentVersion, std::string* outBody, int* outHttpStatus) {
    if (outBody) outBody->clear();
    if (outHttpStatus) *outHttpStatus = 0;

    HMODULE hWinHttp = LoadLibraryW(L"winhttp.dll");
    if (!hWinHttp) return false;

    auto pOpen = reinterpret_cast<WinHttpOpenFn>(GetProcAddress(hWinHttp, "WinHttpOpen"));
    auto pTimeouts = reinterpret_cast<WinHttpSetTimeoutsFn>(GetProcAddress(hWinHttp, "WinHttpSetTimeouts"));
    auto pConnect = reinterpret_cast<WinHttpConnectFn>(GetProcAddress(hWinHttp, "WinHttpConnect"));
    auto pOpenReq = reinterpret_cast<WinHttpOpenRequestFn>(GetProcAddress(hWinHttp, "WinHttpOpenRequest"));
    auto pSendReq = reinterpret_cast<WinHttpSendRequestFn>(GetProcAddress(hWinHttp, "WinHttpSendRequest"));
    auto pRecvResp = reinterpret_cast<WinHttpReceiveResponseFn>(GetProcAddress(hWinHttp, "WinHttpReceiveResponse"));
    auto pQueryHdr = reinterpret_cast<WinHttpQueryHeadersFn>(GetProcAddress(hWinHttp, "WinHttpQueryHeaders"));
    auto pQueryAvail = reinterpret_cast<WinHttpQueryDataAvailableFn>(GetProcAddress(hWinHttp, "WinHttpQueryDataAvailable"));
    auto pRead = reinterpret_cast<WinHttpReadDataFn>(GetProcAddress(hWinHttp, "WinHttpReadData"));
    auto pClose = reinterpret_cast<WinHttpCloseHandleFn>(GetProcAddress(hWinHttp, "WinHttpCloseHandle"));

    bool ok = false;
    if (pOpen && pConnect && pOpenReq && pSendReq && pRecvResp && pQueryHdr && pQueryAvail && pRead && pClose) {
        std::wstring ua = L"leaverets-qol/";
        for (char c : currentVersion) ua.push_back(wchar_t(static_cast<unsigned char>(c)));

        HINTERNET hSession = pOpen(ua.c_str(), WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                   WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
        if (hSession) {
            if (pTimeouts) pTimeouts(hSession, 5000, 5000, 5000, 5000);
            HINTERNET hConnect = pConnect(hSession, L"api.github.com", INTERNET_DEFAULT_HTTPS_PORT, 0);
            if (hConnect) {
                HINTERNET hRequest = pOpenReq(
                    hConnect, L"GET", L"/repos/leaveret/leaverets-qol/releases/latest",
                    nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
                if (hRequest) {
                    const wchar_t* hdrs = L"Accept: application/vnd.github+json\r\n";
                    if (pSendReq(hRequest, hdrs, DWORD(-1), WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
                        pRecvResp(hRequest, nullptr)) {
                        DWORD status = 0;
                        DWORD statusSz = sizeof(status);
                        pQueryHdr(hRequest, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                                  WINHTTP_HEADER_NAME_BY_INDEX, &status, &statusSz, WINHTTP_NO_HEADER_INDEX);
                        if (outHttpStatus) *outHttpStatus = int(status);
                        if (status == 200) {
                            std::string body;
                            constexpr size_t kMaxBody = 128u * 1024u;
                            while (!g_updStop.load(std::memory_order_acquire) && body.size() < kMaxBody) {
                                DWORD avail = 0;
                                if (!pQueryAvail(hRequest, &avail) || avail == 0) break;
                                const DWORD want = DWORD(std::min<size_t>(avail, kMaxBody - body.size()));
                                const size_t prev = body.size();
                                body.resize(prev + want);
                                DWORD got = 0;
                                if (!pRead(hRequest, body.data() + prev, want, &got) || got == 0) {
                                    body.resize(prev);
                                    break;
                                }
                                body.resize(prev + got);
                            }
                            if (!body.empty()) {
                                if (outBody) *outBody = std::move(body);
                                ok = true;
                            }
                        }
                    }
                    pClose(hRequest);
                }
                pClose(hConnect);
            }
            pClose(hSession);
        }
    }

    FreeLibrary(hWinHttp);
    return ok;
}

}  // namespace

void UpdateChecker::startAsync(const std::string& currentVersion, LogFn logFn) {
    if (g_updStarted.exchange(true, std::memory_order_acq_rel)) return;
    g_updStop.store(false, std::memory_order_release);
    g_updAvailable.store(false, std::memory_order_release);
    g_updConsumed.store(false, std::memory_order_release);

    try {
        std::thread([currentVersion, logFn]() {
            std::string body;
            int httpStatus = 0;
            const bool fetched = fetchGithubLatestJson(currentVersion, &body, &httpStatus);
            if (g_updStop.load(std::memory_order_acquire)) return;

            std::string latestTag;
            if (fetched && extractLatestReleaseTag(body, &latestTag)) {
                if (isNewerVersion(currentVersion, latestTag)) {
                    {
                        std::lock_guard<std::mutex> lock(g_updMutex);
                        g_latestTag = latestTag;
                    }
                    g_updAvailable.store(true, std::memory_order_release);
                    if (logFn) {
                        logFn("Update check: " + latestTag +
                              " available (current v" + currentVersion +
                              ") -> https://github.com/leaveret/leaverets-qol/releases/latest");
                    }
                } else if (logFn) {
                    logFn("Update check: up to date (v" + currentVersion + ", latest " + latestTag + ")");
                }
            } else if (logFn) {
                char buf[96];
                std::snprintf(buf, sizeof buf, "Update check skipped/unavailable (http=%d)", httpStatus);
                logFn(buf);
            }
        }).detach();
    } catch (...) {
        g_updStarted.store(false, std::memory_order_release);
    }
}

void UpdateChecker::shutdown() {
    g_updStop.store(true, std::memory_order_release);
}

bool UpdateChecker::hasUpdateAvailable(std::string* outTag) const {
    if (!g_updAvailable.load(std::memory_order_acquire)) return false;
    if (outTag) {
        std::lock_guard<std::mutex> lock(g_updMutex);
        *outTag = g_latestTag;
    }
    return true;
}

bool UpdateChecker::consumeUpdateAvailable(std::string* outTag) {
    if (!g_updAvailable.load(std::memory_order_acquire)) return false;
    if (g_updConsumed.exchange(true, std::memory_order_acq_rel)) return false;
    if (outTag) {
        std::lock_guard<std::mutex> lock(g_updMutex);
        *outTag = g_latestTag;
    }
    return true;
}
#endif

}  // namespace lqol
