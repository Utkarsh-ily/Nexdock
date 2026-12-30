#pragma once
#include <algorithm>
#include <optional>
#include <string>
#include <vector>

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
    Verified,
    Failed,
    Missing,
    StorageError
};

inline std::vector<std::wstring> sshArguments(const Server &s) {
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
            L"true"};
}

inline Status runCheck(const Server &server, const std::wstring &exe) {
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

    // CreateProcess accepts one command line. Every argument is a fixed or validated single token.
    std::wstring line;
    for (const auto &arg : sshArguments(server)) {
        if (!line.empty())
            line += L' ';
        line += arg;
    }
    STARTUPINFO si{sizeof(si)};
    PROCESS_INFORMATION process{};
    if (!CreateProcess(exe.c_str(), line.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr,
                       directory, &si, &process))
        return Status::Missing;
    CloseHandle(process.hThread);
    DWORD code = 1;
    if (WaitForSingleObject(process.hProcess, 10000) == WAIT_OBJECT_0)
        GetExitCodeProcess(process.hProcess, &code);
    else
        TerminateProcess(process.hProcess, 1);
    CloseHandle(process.hProcess);
    return code == 0 ? Status::Verified : Status::Failed;
}

inline Status checkServer(const std::wstring &text) {
    const auto server = parseServer(text);
    if (!server)
        return Status::Invalid;
    wchar_t system[MAX_PATH];
    const auto length = GetSystemDirectory(system, MAX_PATH);
    if (!length || length >= MAX_PATH)
        return Status::Missing;
    return runCheck(*server, std::wstring(system) + L"\\OpenSSH\\ssh.exe");
}
