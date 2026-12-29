#pragma once
#include <winhttp.h>
#include "shared/sync/webdav.h"

inline std::wstring utf16(const std::string &s) {
    int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s.data(), (int)s.size(), nullptr, 0);
    std::wstring out(n, 0);
    if (n) MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s.data(), (int)s.size(), out.data(), n);
    return out;
}
inline std::string utf8(const std::wstring &s) {
    int n = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, s.data(), (int)s.size(), nullptr, 0, nullptr, nullptr);
    std::string out(n, 0);
    if (n) WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, s.data(), (int)s.size(), out.data(), n, nullptr, nullptr);
    return out;
}

struct HttpHandle {
    HINTERNET h;
    ~HttpHandle() { if (h) WinHttpCloseHandle(h); }
};

struct WindowsDav {
    std::wstring url, user, password;
    DavReply operator()(const std::string *body, const std::string &tag) const {
        URL_COMPONENTS parts{};
        parts.dwStructSize = sizeof(parts);
        parts.dwHostNameLength = parts.dwUrlPathLength = (DWORD)-1;
        if (!WinHttpCrackUrl(url.c_str(), 0, 0, &parts) || parts.nScheme != INTERNET_SCHEME_HTTPS) return {};
        std::wstring host(parts.lpszHostName, parts.dwHostNameLength);
        std::wstring path(parts.lpszUrlPath, parts.dwUrlPathLength);
        HttpHandle session{WinHttpOpen(L"TinyCPP", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, nullptr, nullptr, 0)};
        if (!session.h || !WinHttpSetTimeouts(session.h, 8000, 8000, 15000, 15000)) return {};
        HttpHandle server{WinHttpConnect(session.h, host.c_str(), parts.nPort, 0)};
        if (!server.h) return {};
        HttpHandle req{WinHttpOpenRequest(server.h, body ? L"PUT" : L"GET", path.c_str(),
                          nullptr, nullptr, nullptr, WINHTTP_FLAG_SECURE | WINHTTP_FLAG_REFRESH)};
        DWORD policy = WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
        if (!req.h || !WinHttpSetOption(req.h, WINHTTP_OPTION_REDIRECT_POLICY, &policy, sizeof(policy))) return {};
        if (!user.empty() && !WinHttpSetCredentials(req.h, WINHTTP_AUTH_TARGET_SERVER, WINHTTP_AUTH_SCHEME_BASIC,
                                                user.c_str(), password.c_str(), nullptr)) return {};
        std::wstring headers;
        if (body) {
            headers = L"Content-Type: application/json\r\n";
            headers += tag == "*" ? L"If-None-Match: *\r\n" : L"If-Match: " + utf16(tag) + L"\r\n";
        }
        DWORD length = body ? (DWORD)body->size() : 0;
        if (!WinHttpSendRequest(req.h, headers.c_str(), (DWORD)headers.size(),
                body ? (void *)body->data() : nullptr, length, length, 0) ||
            !WinHttpReceiveResponse(req.h, nullptr)) return {};
        DWORD status = 0, n = sizeof(status);
        if (!WinHttpQueryHeaders(req.h, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                                 nullptr, &status, &n, nullptr)) return {};
        DavReply reply;
        reply.status = (int)status;
        wchar_t etag[257]{};
        n = sizeof(etag);
        if (WinHttpQueryHeaders(req.h, WINHTTP_QUERY_CUSTOM, L"ETag", etag, &n, nullptr))
            reply.tag = utf8(etag);
        for (;;) {
            char bytes[1024];
            if (!WinHttpReadData(req.h, bytes, sizeof(bytes), &n) || reply.body.size() + n > 4096) return {};
            if (!n) return reply;
            reply.body.append(bytes, n);
        }
    }
};
