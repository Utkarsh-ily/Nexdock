#include "../apps/desktop/storage.h"
#include "../apps/desktop/builds.h"
#include "../apps/desktop/deploy.h"
#include <cassert>
#include <iostream>

const std::string counters = "cpu  10 0 10 100 0 0 0 0 0 0\ncpu  30 0 15 170 5 0 0 0 20 0\n";
const std::string memory = "MemTotal:     8000 kB\nMemAvailable: 2000 kB\n";
const std::string disk = " 1K-blocks    Used\n10000 4000\n";
const std::string reply = counters + memory + disk;

void testMetrics() {
    auto sample = metrics::parse(reply);
    assert(sample && sample->cpu == 25 && sample->ram == 75 && sample->disk == 40);
    sample->received = 123;
    assert(sample->remaining(60122) == 1 && !sample->remaining(60123));
    sample->failed = true;
    assert(!sample->remaining(124));
    auto idle = metrics::parse("cpu 0 0 0 0 0 0 0 0 0 0\ncpu 0 0 0 1 0 0 0 0 0 0\n"
                               "MemTotal: 1 kB\nMemAvailable: 1 kB\n1K-blocks Used\n1 0\n");
    assert(idle && !idle->cpu && !idle->ram && !idle->disk);
    assert(!metrics::parse(counters + memory));
    assert(!metrics::parse(counters + "MemTotal: 1 kB\nMemAvailable: 2 kB\n" + disk));
    assert(!metrics::parse(reply + "extra"));
    assert(!metrics::parse(std::string(513, ' ') + reply));
    assert(!metrics::parse("cpu 0 0 0 0 0 0 0 0 0 0\ncpu 0 0 0 0 0 0 0 0 0 0\n" + memory + disk));
    assert(!metrics::parse("cpu 1 0 0 0 0 0 0 0 0 0\ncpu 0 0 0 2 0 0 0 0 0 0\n" + memory + disk));
    for (auto bad : {"0 0", "1 2", "5 -1", "5 2x", "18446744073709551616 0", "9", "1 0 0"})
        assert(!metrics::parse(counters + memory + "1K-blocks Used\n" + bad + "\n"));
}

void testBuilds(const wchar_t *self) {
    using namespace builds;
    const std::wstring sha(40, L'a');
    assert(validSource(L"example/repo") && validSource(L"example/repo/sub_folder/web"));
    for (auto bad : {L"", L"org", L"-a/b", L"a/b.Git", L"org/repo/", L"a/b//c", L"a/b/../x", L"a/b\n",
                     L"a/b?c", L"127.0.0.1/a", L"https://example.invalid", L"a/b -f", L"a/b;id"})
        assert(!validSource(bad));
    assert(!validRevision(L"main") && !validRevision(sha + L"0") && !validRevision(std::wstring(40,L'X')));
    Run run{State::Empty, {}, L"example/repo", sha};
    assert(!parse(run, Action::Start, L"https://example.invalid/actions/runs/42"));
    assert(!parse(run, Action::Start, std::wstring(runPrefix) + L"42/other"));
    execute(run, Action::Start, self);
    assert(run.state == State::Queued && run.id == L"42");
    assert(!parse(run, Action::Refresh, L"43\tcompleted\tsuccess\texample/repo@" + sha));
    assert(!parse(run, Action::Refresh, L"42\tcompleted\tsuccess\tother/repo@" + sha));
    assert(parse(run, Action::Refresh, L"42\tin_progress\t\texample/repo@" + sha));
    assert(run.state == State::Running);
    assert(parse(run, Action::Refresh, L"42\tcompleted\tfailure\texample/repo@" + sha));
    assert(run.state == State::Failed);
    assert(parse(run, Action::Latest, L"43\tcompleted\tsuccess\texample/repo@" + sha));
    assert(run.state == State::Succeeded && run.id == L"43");
    assert(parse(run, Action::Latest, L"") && run.state == State::NoRuns && run.id.empty());
    execute(run, Action::Start, self);
    assert(run.state == State::Invalid);
}

const std::string deploymentJob = "1\t.github/workflows/image.yml\tmain\tworkflow_dispatch\tsuccess\t"
                                  "example/repo@" + std::string(40, 'a');
const std::string deploymentItem = "456\t16384\timage-42-1\tfalse\tsha256:" + std::string(64, 'c');

int deploymentChild(const std::vector<std::wstring> &args) {
    for (const auto &arg : args)
        if (arg.find(L"synthetic") != std::wstring::npos)
            return 1;
    std::string payload(16384, '\0');
    payload[8000] = '\n';
    if (args[0] == L"gh.exe") {
        if (args.size() < 5 || args[3] != L"github.com")
            return 1;
        if (args[4] == std::wstring(deploy::api) + L"artifacts/456/zip") {
            DWORD written;
            return WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), payload.data(), DWORD(payload.size()),
                             &written, nullptr) && written == payload.size() ? 0 : 1;
        }
        std::cout << (args[4] == std::wstring(deploy::api) + L"runs/42" ? deploymentJob : deploymentItem)
                  << "\n";
        return 0;
    }
    auto expected = sshArguments({L"alice", L"example.invalid", L"2222"});
    expected.erase(expected.begin() + 3);
    expected.back() = L"/usr/bin/python3 -I -B -c 'import base64;exec(base64.b64decode(\""
#include "../dist/deploy.inc"
                      L"\"))'";
    if (args != expected)
        return 1;
    std::string body;
    char block[1024];
    DWORD n;
    while (ReadFile(GetStdHandle(STD_INPUT_HANDLE), block, sizeof block, &n, nullptr) && n)
        body.append(block, n);
    auto tail = "example/repo " + std::string(40, 'a') + " 42";
    if (body != "CHECK1 " + tail + "\n" &&
        body != "DEPLOY1 " + tail + " 1 16384 " + std::string(64, 'c') +
                " 1\nAPP_TEST=synthetic $x ; & =\n" + payload)
        return 1;
    constexpr char live[] = "LIVE 172.18.0.2\n";
    return WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), live, sizeof(live) - 1, &n, nullptr) ? 0 : 1;
}

void testDeployment(const wchar_t *self) {
    using namespace deploy;
    Variables values;
    assert(!values.add(L"PATH", L"bad") && !values.add(L"APP_FOO", L"bad\nline"));
    assert(!values.add(L"APP_BAD", std::wstring(257, L'x')));
    assert(values.add(L"APP_TEST", L"synthetic $x ; & =") && !values.add(L"APP_TEST", L"duplicate"));
    builds::Run run{builds::State::Succeeded, L"42", L"example/repo", std::wstring(40, L'a')};
    auto target = L"alice@example.invalid:2222";
    auto result = execute(run, target, &values, self, self);
    assert(result.code == Code::Live && result.address == L"172.18.0.2:8080");
    assert(!values.length && !values.bytes[10]);
    assert(execute(run, target, nullptr, self, self).code == Code::Live);
    run.id = L"43";
    assert(execute(run, target, &values, self, self).code == Code::Artifact);
    run.state = builds::State::Failed;
    assert(execute(run, target, &values, self, self).code == Code::Invalid);
    for (auto invalid : {L"LIVE 8.8.8.8", L"LIVE 10.0.0.256", L"LIVE 10.0.0.1.", L"LIVE 192.168.1",
                         L"LIVE 10.0.0.1\nextra", L"unexpected"})
        assert(parse(invalid).code == Code::Ssh);
    assert(parse(L"EXISTS").code == Code::Exists && parse(L"CONFLICT").code == Code::Conflict);
}

int wmain(int argc, wchar_t **argv) {
    // This test executable doubles as a stand-in for the child process.
    if (argc > 1) {
        std::vector<std::wstring> command(argv, argv + argc);
        if (command[1] == L"api" || command.back().find(L"/usr/bin/python3 ") == 0)
            return deploymentChild(command);
        if (command[0] == L"gh.exe" && command[1] == L"run" && argc >= 4 &&
            (command[2] == L"list" || (command[2] == L"view" && command[3] == L"42"))) {
            std::cout << "42\tcompleted\tsuccess\texample/repo@" << std::string(40, 'a') << "\n";
            return 0;
        }
        if (command == std::vector<std::wstring>{L"gh.exe", L"workflow", L"run", L"image.yml", L"--repo",
                       builds::repo, L"--ref", L"main", L"-f", L"source=example/repo", L"-f",
                       L"revision=" + std::wstring(40, L'a')}) {
            std::cout << "https://github.com/Utkarsh-ily/Nexdock/actions/runs/42\n";
            return 0;
        }
        if (command == sshArguments({L"alice", L"example.invalid", L"2222"}, Remote::Metrics)) {
            DWORD written;
            return WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), reply.data(), DWORD(reply.size()), &written,
                             nullptr) ? 0 : 1;
        }
        if (command == sshArguments({L"slow", L"example.invalid", L"22"}, Remote::Metrics))
            Sleep(3000);
        return command == sshArguments({L"alice", L"example.invalid", L"2222"}) ? 0 : 1;
    }
    for (auto value : {L"", L"a@", L"@host", L"-a@host", L"a@-host", L"a@h:0", L"a@h:65536", L"a@h:22 -x",
                       L"a@h:1:2", L"a@b@h", L"bob@example..org", L"a@h bad", L"alice:pass@host"})
        assert(!parseServer(value));
    auto server = parseServer(L"alice@example.invalid:2222");
    assert(server && server->port == L"2222" && server->host == L"example.invalid");
    assert(parseServer(L"user@192.0.2.3")->port == L"22");
    auto args = sshArguments(*server);
    assert(args.back() == L"true" &&
           std::find(args.begin(), args.end(), L"-oStrictHostKeyChecking=yes") != args.end());

    wchar_t self[MAX_PATH]{};
    assert(GetModuleFileName(nullptr, self, MAX_PATH));
    testBuilds(self);
    testDeployment(self);
    assert(std::find(args.begin(), args.end(), L"-oIdentityFile=none") != args.end());
    assert(std::find(args.begin(), args.end(), L"-oIdentityAgent=none") == args.end());
    assert(runCheck(*server, self) == Status::Verified);
    assert(runCheck(*parseServer(L"other@example.invalid"), self) == Status::Failed);
    assert(checkServer(L"invalid") == Status::Invalid);
    testMetrics();
    std::optional<metrics::Sample> sample;
    assert(runCheck(*server, self, &sample) == Status::Measured && sample && sample->cpu == 25);
    assert(runCheck(*parseServer(L"slow@example.invalid"), self, &sample, 250) == Status::TimedOut);
    assert(!sample);

    using namespace local;
    assert(!validProfiles({L"bob@server", L"bob@SERVER:0022"}));
    assert(validProfiles({L"bob@server", L"Bob@server", L"bob@server:23"}));
    assert(!validProfiles({L"bob@server\nalice@server"}));
    Profiles full;
    for (size_t index = 0; index < maxProfiles; ++index)
        full.push_back(L"alice@server" + std::to_wstring(index));
    assert(validProfiles(full));
    full.push_back(L"alice@another");
    assert(!validProfiles(full));
    auto file = std::filesystem::temp_directory_path() /
                (L"Nexdock-test-" + std::to_wstring(GetCurrentProcessId()) + L"-" +
                 std::to_wstring(GetTickCount64()) + L".db");
    assert(!std::filesystem::exists(file));
    Settings saved;
    assert(update(file, Action::Load, saved) && saved.dark && saved.profiles.empty() && saved.lastBuild.empty());
    saved.lastBuild = L"12345";
    assert(update(file, Action::SaveBuild, saved));
    saved.lastBuild = L"../unsafe";
    assert(!update(file, Action::SaveBuild, saved));
    saved.dark = false;
    assert(update(file, Action::SaveTheme, saved));
    saved.profiles = {L"alice@example.invalid:2222"};
    assert(update(file, Action::SaveProfiles, saved));
    Settings loaded;
    assert(update(file, Action::Load, loaded) && !loaded.dark && loaded.profiles == saved.profiles);
    assert(loaded.lastBuild == L"12345");
    loaded.profiles = {L"invalid"};
    assert(!update(file, Action::SaveProfiles, loaded));
    assert(update(file, Action::Load, loaded) && loaded.profiles == saved.profiles);

    sqlite3 *db = nullptr;
    assert(sqlite3_open16(file.c_str(), &db) == SQLITE_OK);
    assert(sqlite3_exec(db, "UPDATE settings SET build_id='1x';", nullptr, nullptr, nullptr) != SQLITE_OK);
    auto previous = file.wstring() + L".v2";
    sqlite3 *v2 = nullptr;
    assert(sqlite3_open16(previous.c_str(), &v2) == SQLITE_OK);
    assert(sqlite3_exec(v2, "CREATE TABLE settings(id INTEGER PRIMARY KEY,dark INTEGER,server BLOB,"
                            "revision INTEGER NOT NULL DEFAULT 0);"
                            "INSERT INTO settings VALUES(1,0,NULL,7); PRAGMA user_version=2;",
                        nullptr, nullptr, nullptr) == SQLITE_OK);
    sqlite3_close(v2);
    Settings upgraded;
    assert(update(previous, Action::Load, upgraded) && upgraded.lastBuild.empty() &&
           !upgraded.dark && upgraded.revision == 7);
    upgraded.lastBuild = L"42";
    assert(update(previous, Action::SaveBuild, upgraded));
    assert(update(previous, Action::Load, upgraded) && upgraded.lastBuild == L"42" && upgraded.revision == 7);
    // Recreate a version 1 database using the original single-address blob.
    auto legacy = file.wstring() + L".v1";
    sqlite3 *v1 = nullptr;
    assert(sqlite3_open16(legacy.c_str(), &v1) == SQLITE_OK);
    assert(sqlite3_exec(v1,
                        "CREATE TABLE settings(id INTEGER PRIMARY KEY CHECK(id=1),"
                        "dark INTEGER NOT NULL CHECK(dark IN(0,1)), server BLOB);"
                        "INSERT INTO settings VALUES(1,0,NULL); PRAGMA user_version=1;",
                        nullptr, nullptr, nullptr) == SQLITE_OK);
    sqlite3_stmt *write = nullptr;
    assert(sqlite3_prepare_v2(v1, "UPDATE settings SET server=?", -1, &write, nullptr) == SQLITE_OK);
    assert(protect(write, saved.profiles) && sqlite3_step(write) == SQLITE_DONE);
    sqlite3_finalize(write);
    sqlite3_close(v1);
    Settings migrated;
    assert(update(legacy, Action::Load, migrated) && !migrated.dark && migrated.profiles == saved.profiles);
    migrated.profiles.push_back(L"bob@second.invalid");
    assert(update(legacy, Action::SaveProfiles, migrated));
    Settings reopened;
    assert(update(legacy, Action::Load, reopened) && reopened.profiles == migrated.profiles);
    reopened.profiles.erase(reopened.profiles.begin());
    assert(update(legacy, Action::SaveProfiles, reopened));
    assert(
        !update(legacy, Action::SaveProfiles, migrated)); // A stale window must not overwrite newer data.
    assert(update(legacy, Action::Load, migrated) && migrated.profiles == Profiles{L"bob@second.invalid"});
    migrated.profiles.clear();
    assert(update(legacy, Action::SaveProfiles, migrated));
    assert(update(legacy, Action::Load, reopened) && reopened.profiles.empty());

    assert(sqlite3_exec(db, "UPDATE settings SET server=x'12';", nullptr, nullptr, nullptr) == SQLITE_OK);
    assert(!update(file, Action::Load, loaded));
    assert(sqlite3_exec(db, "PRAGMA user_version=99", nullptr, nullptr, nullptr) == SQLITE_OK);
    assert(!update(file, Action::SaveTheme, loaded));
    sqlite3_close(db);
    std::cout << "Build, deployment, metrics, SSH, profile, migration, theme and storage checks passed.\n";
}
