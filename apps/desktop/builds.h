#pragma once
#include "server.h"

namespace builds {
constexpr auto repo = L"github.com/Utkarsh-ily/Nexdock";
constexpr auto runPrefix = L"https://github.com/Utkarsh-ily/Nexdock/actions/runs/";
enum class Action { Start, Refresh, Latest };
enum class State { Empty, Saved, Unsaved, Invalid, Missing, Unknown, NoRuns, Queued, Running, Succeeded, Failed, Cancelled };

struct Run {
    State state = State::Empty;
    std::wstring id, source, revision;
};

inline bool validSource(const std::wstring &source) {
    constexpr auto alpha = L"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789";
    if (source.empty() || source.size() > 160)
        return false;
    size_t count = 0;
    for (size_t pos = 0; pos <= source.size();) {
        auto end = source.find(L'/', pos);
        auto part = source.substr(pos, end - pos);
        if (part.empty() || ++count > 8 || part.size() > (count == 1 ? 39u : 100u))
            return false;
        auto start = std::wstring(alpha) + (count == 1 ? L"" : L"_");
        if (start.find(part.front()) == std::wstring::npos ||
            part.find_first_not_of(start + (count == 1 ? L"-" : L".-")) != std::wstring::npos)
            return false;
        if (count == 2 && part.size() >= 4 && !_wcsicmp(part.c_str() + part.size() - 4, L".git"))
            return false;
        if (end == std::wstring::npos)
            break;
        pos = end + 1;
    }
    return count >= 2;
}

inline bool validRevision(const std::wstring &value) {
    return value.size() == 40 && value.find_first_not_of(L"0123456789abcdef") == std::wstring::npos;
}

inline bool validId(const std::wstring &id) {
    return !id.empty() && id.size() <= 20 && id.front() != L'0' &&
           id.find_first_not_of(L"0123456789") == std::wstring::npos;
}

inline bool parse(Run &run, Action action, const std::wstring &line) {
    if (action == Action::Start) {
        if (line.find(runPrefix) != 0)
            return false;
        auto id = line.substr(wcslen(runPrefix));
        if (!validId(id))
            return false;
        run.id = id;
        run.state = State::Queued;
        return true;
    }
    if (line.empty() && action == Action::Latest) {
        run = {};
        run.state = State::NoRuns;
        return true;
    }
    auto tab = line.find(L'\t');
    if (tab == std::wstring::npos)
        return false;
    auto second = line.find(L'\t', tab + 1);
    if (second == std::wstring::npos)
        return false;
    auto third = line.find(L'\t', second + 1);
    if (third == std::wstring::npos)
        return false;
    auto at = line.find(L'@', third + 1);
    if (at == std::wstring::npos)
        return false;
    auto id = line.substr(0, tab);
    auto status = line.substr(tab + 1, second - tab - 1);
    auto outcome = line.substr(second + 1, third - second - 1);
    auto source = line.substr(third + 1, at - third - 1);
    auto revision = line.substr(at + 1);
    if (!validId(id) || !validSource(source) || !validRevision(revision) ||
        (action == Action::Refresh && (run.id != id ||
         (!run.source.empty() && (run.source != source || run.revision != revision)))))
        return false;
    State state;
    if (status == L"completed")
        state = outcome == L"success" ? State::Succeeded
                : outcome == L"cancelled" ? State::Cancelled : State::Failed;
    else if (status == L"in_progress")
        state = State::Running;
    else if (status == L"queued" || status == L"waiting" || status == L"pending" || status == L"requested")
        state = State::Queued;
    else
        return false;
    run = {state, id, source, revision};
    return true;
}

inline State capture(const std::wstring &exe, const std::vector<std::wstring> &args, std::wstring &result) {
    std::wstring line;
    for (const auto &arg : args) {
        if (!line.empty())
            line += L' ';
        line += arg;
    }
    Output output;
    STARTUPINFOEX start{};
    PROCESS_INFORMATION process{};
    wchar_t directory[MAX_PATH];
    auto size = GetSystemDirectory(directory, MAX_PATH);
    if (!size || size >= MAX_PATH || !output.prepare(start))
        return State::Unknown;
    if (!CreateProcess(exe.c_str(), line.data(), nullptr, nullptr, TRUE,
                       CREATE_NO_WINDOW | EXTENDED_STARTUPINFO_PRESENT, nullptr, directory,
                       &start.StartupInfo, &process)) {
        return State::Missing;
    }
    CloseHandle(process.hThread);
    DWORD code = 1;
    if (WaitForSingleObject(process.hProcess, 15000) == WAIT_OBJECT_0)
        GetExitCodeProcess(process.hProcess, &code);
    else
        TerminateProcess(process.hProcess, 1);
    CloseHandle(process.hProcess);
    char bytes[512];
    DWORD count = 0, available = 0;
    if (code || !PeekNamedPipe(output.read, bytes, sizeof bytes, &count, &available, nullptr) ||
        count != available)
        return State::Unknown;
    result.assign(bytes, bytes + count);
    while (!result.empty() && (result.back() == L'\n' || result.back() == L'\r'))
        result.pop_back();
    return State::Succeeded;
}

// The executable path is fixed and every dynamic argument is validated as one token.
// CLI diagnostics and arbitrary text never reach the window or a log.
inline void execute(Run &run, Action action, const std::wstring &exe) {
    using Args = std::vector<std::wstring>;
    Args args;
    if (action == Action::Start) {
        if (!validSource(run.source) || !validRevision(run.revision)) {
            run.state = State::Invalid;
            return;
        }
        args = {L"gh.exe", L"workflow", L"run", L"image.yml", L"--repo", repo, L"--ref", L"main",
                L"-f", L"source=" + run.source, L"-f", L"revision=" + run.revision};
    } else {
        bool latest = action == Action::Latest;
        if (!latest && !validId(run.id)) {
            run.state = State::Invalid;
            return;
        }
        args = latest ? Args{L"gh.exe", L"run", L"list", L"--workflow", L"image.yml", L"--branch", L"main",
                             L"--event", L"workflow_dispatch", L"--limit", L"1"}
                      : Args{L"gh.exe", L"run", L"view", run.id};
        args.insert(args.end(), {L"--repo", repo, L"--json", L"databaseId,status,conclusion,displayTitle",
                                L"--jq", std::wstring(latest ? L".[]|" : L"") +
                                L"[.databaseId,.status,.conclusion,.displayTitle]|@tsv"});
    }
    std::wstring result;
    auto status = capture(exe, args, result);
    run.state = status == State::Missing ? status : State::Unknown;
    if (status == State::Succeeded)
        parse(run, action, result);
}

inline std::wstring cliPath() {
    wchar_t path[MAX_PATH];
#ifdef NEXDOCK_LOOPBACK_TEST
    auto size = GetModuleFileName(nullptr, path, MAX_PATH);
    if (!size || size >= MAX_PATH)
        return {};
    std::wstring test(path);
    return test.substr(0, test.rfind(L'\\') + 1) + L"LocalTests.exe";
#else
    auto size = GetEnvironmentVariable(L"ProgramFiles", path, MAX_PATH);
    return size && size < MAX_PATH ? std::wstring(path) + L"\\GitHub CLI\\gh.exe" : L"";
#endif
}

inline void request(Run &run, Action action) {
    execute(run, action, cliPath());
}
} // namespace builds
