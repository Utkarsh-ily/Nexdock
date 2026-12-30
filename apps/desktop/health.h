#pragma once
#include <winhttp.h>
#include <memory>
#include <string_view>
#include <wire.h>

enum class State { Checking, Ready, Unavailable, Offline, Invalid };

inline State probe() {
    using Handle = std::unique_ptr<void, decltype(&WinHttpCloseHandle)>;
    Handle session(WinHttpOpen(L"Nexdock", WINHTTP_ACCESS_TYPE_NO_PROXY, nullptr, nullptr, 0),
                   WinHttpCloseHandle);
    if (!session || !WinHttpSetTimeouts(session.get(), 1000, 1000, 1500, 3500))
        return State::Offline;

    Handle connection(WinHttpConnect(session.get(), L"127.0.0.1", port, 0), WinHttpCloseHandle);
    if (!connection)
        return State::Offline;
    Handle request(WinHttpOpenRequest(connection.get(), L"GET", readinessPath, nullptr, nullptr, nullptr,
                                      WINHTTP_FLAG_REFRESH),
                   WinHttpCloseHandle);
    DWORD disabled = WINHTTP_DISABLE_REDIRECTS | WINHTTP_DISABLE_COOKIES | WINHTTP_DISABLE_AUTHENTICATION;
    if (!request ||
        !WinHttpSetOption(request.get(), WINHTTP_OPTION_DISABLE_FEATURE, &disabled, sizeof disabled) ||
        !WinHttpSendRequest(request.get(), nullptr, 0, nullptr, 0, 0, 0) ||
        !WinHttpReceiveResponse(request.get(), nullptr))
        return State::Offline;

    DWORD status = 0, size = sizeof status;
    if (!WinHttpQueryHeaders(request.get(), WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr,
                             &status, &size, nullptr))
        return State::Invalid;

    char bytes[512];
    DWORD used = 0, read = 0;
    const auto started = GetTickCount64();
    while (used < sizeof bytes) {
        if (GetTickCount64() - started > 3500)
            return State::Invalid;
        if (!WinHttpReadData(request.get(), bytes + used, DWORD(sizeof bytes) - used, &read))
            return State::Invalid;
        if (!read)
            break;
        used += read;
    }
    std::string_view body(bytes, used);
    if (status == 200 && body == onlineBody)
        return State::Ready;
    if (status == 503 && body == offlineBody)
        return State::Unavailable;
    return State::Invalid;
}
