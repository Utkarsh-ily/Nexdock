#pragma once
#include "builds.h"
#include <string_view>

namespace deploy {
enum class Code {
    Ready, NoTarget, NoBuild, Checking, Deploying, Invalid, Storage, Artifact, Ssh, Timeout, Docker, Image, Transfer, Network,
    Start, Inject, Http, Conflict, Exists, Absent, Live
};
struct Result {
    Code code;
    std::wstring address{};
};

// Bounded, non-copyable staging area. No values in command lines, SQLite or messages.
struct Variables {
    char bytes[642]{};
    unsigned length = 0, count = 0;
    std::wstring first;
    Variables() = default;
    Variables(const Variables &) = delete;
    Variables &operator=(const Variables &) = delete;
    ~Variables() { clear(); }
    void clear() {
        SecureZeroMemory(bytes, sizeof bytes);
        count = length = 0;
        first.clear();
    }
    bool add(const std::wstring &name, std::wstring_view value) {
        if (name.empty() && value.empty())
            return true;
        if (count >= 2 || name == first || name.size() < 5 || name.size() > 63 ||
            name.find(L"APP_") != 0 || name.find_first_not_of(L"ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_")
            != std::wstring::npos || value.empty() || value.size() > 256 ||
            std::any_of(value.begin(), value.end(), [](wchar_t c) { return c < 32 || c > 126; }))
            return false;
        if (!count++)
            first = name;
        for (auto c : name)
            bytes[length++] = char(c);
        bytes[length++] = '=';
        for (auto c : value)
            bytes[length++] = char(c);
        bytes[length++] = '\n';
        return true;
    }
};

struct Artifact {
    std::wstring attempt, id, size, digest;
};
constexpr auto api = L"repos/Utkarsh-ily/Nexdock/actions/";

inline bool identify(const builds::Run &run, const std::wstring &job, const std::wstring &item,
                     Artifact &artifact) {
    auto tab = job.find(L'\t');
    if (tab == std::wstring::npos || !builds::validId(job.substr(0, tab)))
        return false;
    auto attempt = job.substr(0, tab);
    if (job.substr(tab) != L"\t.github/workflows/image.yml\tmain\tworkflow_dispatch\tsuccess\t" +
                           run.source + L"@" + run.revision)
        return false;
    auto name = L"image-" + run.id + L"-" + attempt + L"\tfalse\tsha256:";
    auto split = item.find(L'\t'), next = item.find(L'\t', split + 1);
    if (split == std::wstring::npos || next == std::wstring::npos ||
        item.compare(next + 1, name.size(), name) != 0)
        return false;
    auto id = item.substr(0, split), size = item.substr(split + 1, next - split - 1);
    auto digest = item.substr(next + 1 + name.size());
    if (!builds::validId(id) || !builds::validId(size) || size.size() > 9 ||
        std::stoul(size) > 513 * 1024 * 1024 || digest.size() != 64 ||
        digest.find_first_not_of(L"0123456789abcdef") != std::wstring::npos)
        return false;
    artifact = {attempt, id, size, digest};
    return true;
}

inline bool lookup(const builds::Run &run, const std::wstring &cli, Artifact &artifact) {
    std::wstring job, item;
    auto path = api + std::wstring(L"runs/") + run.id;
    auto query = [&](std::wstring endpoint, const wchar_t *filter, std::wstring &out) {
        return builds::capture(cli, {L"gh.exe", L"api", L"--hostname", L"github.com", endpoint,
                                     L"--jq", filter}, out) == builds::State::Succeeded;
    };
    return query(path, L"[.run_attempt,.path,.head_branch,.event,.conclusion,.display_title]|@tsv", job)
        && query(path + L"/artifacts",
                 L".artifacts|max_by(.id)|[.id,.size_in_bytes,.name,.expired,.digest]|@tsv", item)
        && identify(run, job, item, artifact);
}

inline Result parse(std::wstring reply) {
    if (reply == L"ABSENT") return {Code::Absent};
    if (reply == L"EXISTS") return {Code::Exists};
    if (reply == L"CONFLICT") return {Code::Conflict};
    if (reply == L"IMAGE" || reply == L"LOAD") return {Code::Image};
    if (reply == L"TRANSFER") return {Code::Transfer};
    if (reply == L"NETWORK") return {Code::Network};
    if (reply == L"START") return {Code::Start};
    if (reply == L"INJECT") return {Code::Inject};
    if (reply == L"HTTP") return {Code::Http};
    if (reply == L"DOCKER" || reply == L"INSPECT") return {Code::Docker};
    if (reply == L"INVALID") return {Code::Invalid};
    if (reply.find(L"LIVE ") != 0)
        return {Code::Ssh};
    auto host = reply.substr(5);
    unsigned octets[4]{};
    size_t pos = 0;
    for (auto &n : octets) {
        auto end = host.find(L'.', pos);
        auto part = host.substr(pos, end - pos);
        if (part.size() > 3 || part.empty() || (part.front() == L'0' && part.size() > 1) ||
            part.find_first_not_of(L"0123456789") != std::wstring::npos ||
            (n = std::stoul(part)) > 255 || (end == std::wstring::npos) != (&n == &octets[3]))
            return {Code::Ssh};
        pos = end + 1;
    }
    if (octets[0] == 10 || (octets[0] == 192 && octets[1] == 168) ||
        (octets[0] == 172 && octets[1] >= 16 && octets[1] < 32))
        return {Code::Live, host + L":8080"};
    return {Code::Ssh};
}

inline std::wstring command(const Server &server) {
    auto args = sshArguments(server);
    std::wstring line;
    args.pop_back();
    for (const auto &arg : args)
        if (arg != L"-n")
            line += arg + L" ";
    // This sole multiword argument is built entirely from compile-time constants.
    return line + L"\"/usr/bin/python3 -I -B -c 'import base64;exec(base64.b64decode(\\\""
#include "../../dist/deploy.inc"
        L"\\\"))'\"";
}

inline Result execute(const builds::Run &run, const std::wstring &target, Variables *vars,
                      const std::wstring &cli, const std::wstring &ssh) {
    auto server = parseServer(target);
    if (!server || !builds::validSource(run.source) || !builds::validRevision(run.revision) ||
        !builds::validId(run.id) || run.state != builds::State::Succeeded)
        return {Code::Invalid};
    wchar_t system[MAX_PATH];
    auto size = GetSystemDirectory(system, MAX_PATH);
    if (!size || size >= MAX_PATH)
        return {Code::Ssh};
    const wchar_t *directory = system;
#ifdef NEXDOCK_LOOPBACK_TEST
    if (server->host != L"127.0.0.1" || server->user != L"tester")
        return {Code::Invalid};
    directory = nullptr;
#endif
    Artifact artifact;
    std::wstring header = (vars ? L"DEPLOY1 " : L"CHECK1 ") + run.source + L" " + run.revision + L" " + run.id;
    if (vars) {
        if (!lookup(run, cli, artifact))
            return {Code::Artifact};
        header += L" " + artifact.attempt + L" " + artifact.size + L" " + artifact.digest + L" " +
                  std::to_wstring(vars->count);
    }
    header += L"\n";
    std::string ascii;
    for (auto c : header)
        ascii += char(c); // All request tokens are validated ASCII.
    Output stream, reply;
    STARTUPINFOEX download{}, remote{};
    // Only SSH inherits the read handle. gh can append the zip but cannot read the prefix.
    if (!stream.prepare(download) ||
        !SetHandleInformation(stream.read, HANDLE_FLAG_INHERIT, HANDLE_FLAG_INHERIT) ||
        !reply.prepare(remote, stream.read))
        return {Code::Ssh};
    auto send = [&](const char *data, DWORD length) {
        DWORD written = 0;
        return WriteFile(stream.write, data, length, &written, nullptr) && written == length;
    };
    if (!send(ascii.data(), DWORD(ascii.size())) || (vars && !send(vars->bytes, vars->length)))
        return {Code::Transfer};
    if (vars)
        vars->clear();
    auto launch = [&](const std::wstring &path, std::wstring line, STARTUPINFOEX &start) -> HANDLE {
        PROCESS_INFORMATION child{};
        if (!CreateProcess(path.c_str(), line.data(), nullptr, nullptr, TRUE,
                           CREATE_NO_WINDOW | EXTENDED_STARTUPINFO_PRESENT, nullptr, directory,
                           &start.StartupInfo, &child))
            return nullptr;
        CloseHandle(child.hThread);
        return child.hProcess;
    };
    HANDLE jobs[2] = {launch(ssh, command(*server), remote), nullptr};
    if (!jobs[0])
        return {Code::Ssh};
    CloseHandle(stream.read);
    stream.read = nullptr;
    if (vars)
        jobs[1] = launch(cli, std::wstring(L"gh.exe api --hostname github.com ") + api +
                         L"artifacts/" + artifact.id + L"/zip", download);
    CloseHandle(stream.write);
    stream.write = nullptr;
    auto count = jobs[1] ? 2u : 1u;
    auto wait = WaitForMultipleObjects(count, jobs, TRUE, vars ? 225000 : 30000);
    DWORD codes[2]{1, 1};
    for (DWORD i = 0; i < count; ++i) {
        if (wait != WAIT_OBJECT_0)
            TerminateProcess(jobs[i], 1);
        else
            GetExitCodeProcess(jobs[i], &codes[i]);
        CloseHandle(jobs[i]);
    }
    if (wait != WAIT_OBJECT_0)
        return {Code::Timeout};
    char data[64];
    DWORD bytes = 0, available = 0;
    if (codes[0] || !PeekNamedPipe(reply.read, data, sizeof data, &bytes, &available, nullptr) ||
        !bytes || bytes != available || data[bytes - 1] != '\n')
        return {Code::Ssh};
    auto result = parse(std::wstring(data, data + bytes - 1));
    if (vars && codes[1] && (result.code == Code::Live || result.code == Code::Transfer))
        return {Code::Transfer};
    return result;
}

inline Result request(const builds::Run &run, const std::wstring &server, Variables *vars) {
    wchar_t system[MAX_PATH];
    auto length = GetSystemDirectory(system, MAX_PATH);
    if (!length || length >= MAX_PATH)
        return {Code::Ssh};
    return execute(run, server, vars, builds::cliPath(), std::wstring(system) + L"\\OpenSSH\\ssh.exe");
}
} // namespace deploy
