#include "../apps/desktop/storage.h"
#include <cassert>
#include <iostream>

int wmain(int argc, wchar_t **argv) {
    // This test executable doubles as a stand-in for the child process.
    if (argc > 1) {
        std::vector<std::wstring> command(argv, argv + argc);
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
    assert(runCheck(*server, self) == Status::Verified);
    assert(runCheck(*parseServer(L"other@example.invalid"), self) == Status::Failed);
    assert(checkServer(L"invalid") == Status::Invalid);

    using namespace local;
    auto file = std::filesystem::temp_directory_path() /
                (L"Nexdock-test-" + std::to_wstring(GetCurrentProcessId()) + L"-" +
                 std::to_wstring(GetTickCount64()) + L".db");
    assert(!std::filesystem::exists(file));
    Settings saved;
    assert(update(file, Action::Load, saved) && saved.dark && saved.server.empty());
    saved.dark = false;
    assert(update(file, Action::SaveTheme, saved));
    saved.server = L"alice@example.invalid:2222";
    assert(update(file, Action::SaveServer, saved));
    Settings loaded;
    assert(update(file, Action::Load, loaded) && !loaded.dark && loaded.server == saved.server);
    loaded.server = L"invalid";
    assert(!update(file, Action::SaveServer, loaded));
    assert(update(file, Action::Load, loaded) && loaded.server == saved.server);

    sqlite3 *db = nullptr;
    assert(sqlite3_open16(file.c_str(), &db) == SQLITE_OK);
    assert(sqlite3_exec(db, "UPDATE settings SET server=x'12';", nullptr, nullptr, nullptr) == SQLITE_OK);
    assert(!update(file, Action::Load, loaded));
    assert(sqlite3_exec(db, "PRAGMA user_version=99", nullptr, nullptr, nullptr) == SQLITE_OK);
    assert(!update(file, Action::SaveTheme, loaded));
    sqlite3_close(db);
    std::cout << "Profile validation, migration, theme, protected storage and failure checks passed.\n";
}
