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
    assert(std::find(args.begin(), args.end(), L"-oIdentityFile=none") != args.end());
    assert(std::find(args.begin(), args.end(), L"-oIdentityAgent=none") == args.end());
    assert(runCheck(*server, self) == Status::Verified);
    assert(runCheck(*parseServer(L"other@example.invalid"), self) == Status::Failed);
    assert(checkServer(L"invalid") == Status::Invalid);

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
    assert(update(file, Action::Load, saved) && saved.dark && saved.profiles.empty());
    saved.dark = false;
    assert(update(file, Action::SaveTheme, saved));
    saved.profiles = {L"alice@example.invalid:2222"};
    assert(update(file, Action::SaveProfiles, saved));
    Settings loaded;
    assert(update(file, Action::Load, loaded) && !loaded.dark && loaded.profiles == saved.profiles);
    loaded.profiles = {L"invalid"};
    assert(!update(file, Action::SaveProfiles, loaded));
    assert(update(file, Action::Load, loaded) && loaded.profiles == saved.profiles);

    sqlite3 *db = nullptr;
    assert(sqlite3_open16(file.c_str(), &db) == SQLITE_OK);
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
    std::cout << "Profile validation, migration, theme, protected storage and failure checks passed.\n";
}
