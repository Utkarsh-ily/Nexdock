#pragma once
#include <algorithm>
#include <optional>
#include <string>
#include <vector>
#include "metrics.h"

struct Server {
    std::wstring user, host, port;
};

inline std::optional<Server> parseServer(const std::wstring &text) {
    const auto at = text.find(L'@');
    if (at == std::wstring::npos || at == 0 || at > 64 || text.size() > 324)
        return {};
    const auto colon = text.find(L':', at);
    Server server{text.substr(0, at), text.substr(at + 1, colon - at - 1),
                  colon == std::wstring::npos ? L"22" : text.substr(colon + 1)};
    const auto &host = server.host;
    const auto &port = server.port;
    constexpr auto names = L"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.-_";
    if (server.user.front() == '-' || server.user.find_first_not_of(names) != std::wstring::npos ||
        host.empty() || host.size() > 253 || host.find_first_not_of(names) != std::wstring::npos ||
        host.find('_') != std::wstring::npos || host.back() == '.' || port.empty() || port.size() > 5 ||
        port.find_first_not_of(L"0123456789") != std::wstring::npos)
        return {};
    for (size_t start = 0; start < host.size();) {
        auto end = host.find(L'.', start);
        if (end == std::wstring::npos)
            end = host.size();
        if (end == start || end - start > 63 || host[start] == '-' || host[end - 1] == '-')
            return {};
        start = end + 1;
    }
    auto number = std::stoul(port);
    if (!number || number > 65535)
        return {};
    server.port = std::to_wstring(number);
    return server;
}

enum class Status {
    Loading,
    Empty,
    Saved,
    Editing,
    Invalid,
    NewProfile,
    Duplicate,
    ConfirmRemove,
    Saving,
    Checking,
    Refreshing,
    Measured,
    BadMetrics,
    TimedOut,
    Verified,
    Failed,
    Missing,
    StorageError
};

enum class Remote { None, Check, Metrics };

inline std::vector<std::wstring> sshArguments(const Server &s, Remote action = Remote::Check) {
    return {L"ssh.exe",
            L"-F",
            L"none",
            L"-n",
            L"-T",
            L"-a",
            L"-oBatchMode=yes",
            L"-oConnectTimeout=6",
            L"-oStrictHostKeyChecking=yes",
            L"-oClearAllForwardings=yes",
            L"-oUpdateHostKeys=no",
            L"-oPreferredAuthentications=publickey",
#ifdef NEXDOCK_LOOPBACK_TEST
            L"-oIdentityAgent=none",
            L"-oIdentitiesOnly=yes",
            L"-oIdentityFile=client",
            L"-oUserKnownHostsFile=known_hosts",
            L"-oGlobalKnownHostsFile=none",
#else
            L"-oIdentityFile=none",
#endif
            L"-p",
            s.port,
            L"-l",
            s.user,
            s.host,
            action == Remote::Metrics ? metrics::command : L"true"};
}

// Explicit handle list. Only the deployment client supplies an input pipe.
struct Output {
    HANDLE read = nullptr, write = nullptr, sink = INVALID_HANDLE_VALUE;
    HANDLE inherited[3]{};
    LPPROC_THREAD_ATTRIBUTE_LIST attributes = nullptr;
    std::vector<BYTE> storage;

    bool prepare(STARTUPINFOEX &start, HANDLE input = nullptr) {
        SECURITY_ATTRIBUTES security{sizeof(security), nullptr, TRUE};
        if (!CreatePipe(&read, &write, &security, 4096) ||
            !SetHandleInformation(read, HANDLE_FLAG_INHERIT, 0))
            return false;
        sink = CreateFile(L"NUL", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                          &security, OPEN_EXISTING, 0, nullptr);
        if (sink == INVALID_HANDLE_VALUE)
            return false;
        SIZE_T size = 0;
        InitializeProcThreadAttributeList(nullptr, 1, 0, &size);
        storage.resize(size);
        auto list = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(storage.data());
        if (!size || !InitializeProcThreadAttributeList(list, 1, 0, &size))
            return false;
        start.lpAttributeList = attributes = list;
        auto &si = start.StartupInfo;
        si.cb = sizeof(start);
        si.dwFlags = STARTF_USESTDHANDLES;
        si.hStdOutput = write;
        si.hStdInput = input ? input : sink;
        si.hStdError = sink;
        inherited[0] = write;
        inherited[1] = sink;
        inherited[2] = input;
        return UpdateProcThreadAttribute(list, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, inherited,
                                         sizeof(HANDLE) * (input ? 3 : 2), nullptr, nullptr) != FALSE;
    }
    ~Output() {
        if (attributes)
            DeleteProcThreadAttributeList(attributes);
        if (read)
            CloseHandle(read);
        if (write)
            CloseHandle(write);
        if (sink != INVALID_HANDLE_VALUE)
            CloseHandle(sink);
    }
};

inline Status runCheck(const Server &server, const std::wstring &exe,
                       std::optional<metrics::Sample> *sample = nullptr, DWORD timeout = 10000) {
    if (sample)
        sample->reset();
    wchar_t system[MAX_PATH];
    const auto length = GetSystemDirectory(system, MAX_PATH);
    if (!length || length >= MAX_PATH)
        return Status::Missing;

    const wchar_t *directory = system;
#ifdef NEXDOCK_LOOPBACK_TEST
    if (server.host != L"127.0.0.1" || server.user != L"tester")
        return Status::Invalid;
    directory = nullptr; // Inherit the isolated fixture directory.
#endif

    // The only multi-word argument is a constant without double quotes or backslashes.
    std::wstring line;
    for (const auto &arg : sshArguments(server, sample ? Remote::Metrics : Remote::Check)) {
        if (!line.empty())
            line += L' ';
        line += arg.find(L' ') == std::wstring::npos ? arg : L"\"" + arg + L"\"";
    }
    Output output;
    STARTUPINFOEX start{};
    start.StartupInfo.cb = sizeof(STARTUPINFO);
    if (sample && !output.prepare(start))
        return Status::BadMetrics;
    PROCESS_INFORMATION process{};
    DWORD flags = CREATE_NO_WINDOW | (sample ? EXTENDED_STARTUPINFO_PRESENT : 0);
    if (!CreateProcess(exe.c_str(), line.data(), nullptr, nullptr, sample != nullptr, flags, nullptr,
                       directory, &start.StartupInfo, &process))
        return Status::Missing;
    CloseHandle(process.hThread);
    DWORD code = 1;
    auto result = WaitForSingleObject(process.hProcess, timeout);
    if (result == WAIT_OBJECT_0)
        GetExitCodeProcess(process.hProcess, &code);
    else
        TerminateProcess(process.hProcess, 1);
    CloseHandle(process.hProcess);
    if (result == WAIT_TIMEOUT)
        return Status::TimedOut;
    if (code != 0)
        return sample && code != 255 ? Status::BadMetrics : Status::Failed;
    if (!sample)
        return Status::Verified;

    // A normal reply fits well inside the pipe. A blocked writer hits the same process deadline.
    char buffer[metrics::maxBytes];
    DWORD count = 0, available = 0;
    if (!PeekNamedPipe(output.read, buffer, sizeof buffer, &count, &available, nullptr) ||
        count != available)
        return Status::BadMetrics;
    *sample = metrics::parse({buffer, count});
    if (!*sample)
        return Status::BadMetrics;
    GetSystemTime(&(*sample)->utc);
    (*sample)->received = GetTickCount64();
    return Status::Measured;
}

inline Status checkServer(const std::wstring &text, std::optional<metrics::Sample> *sample = nullptr) {
    const auto server = parseServer(text);
    if (!server)
        return Status::Invalid;
    wchar_t system[MAX_PATH];
    const auto length = GetSystemDirectory(system, MAX_PATH);
    if (!length || length >= MAX_PATH)
        return Status::Missing;
    return runCheck(*server, std::wstring(system) + L"\\OpenSSH\\ssh.exe", sample);
}
