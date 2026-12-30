#pragma once
#include <windows.h>
#include <dpapi.h>
#include <winsqlite/winsqlite3.h>
#include <filesystem>
#include <memory>
#include <set>
#include "builds.h"

namespace local {
constexpr size_t maxProfiles = 64;
using Profiles = std::vector<std::wstring>;

struct Settings {
    bool dark = true;
    Profiles profiles;
    sqlite3_int64 revision = 0;
    std::wstring lastBuild;
};

enum class Action { Load, SaveProfiles, SaveTheme, SaveBuild };

inline bool validProfiles(const Profiles &profiles) {
    if (profiles.size() > maxProfiles)
        return false;
    std::set<std::wstring> unique;
    for (const auto &address : profiles) {
        auto server = parseServer(address);
        if (!server)
            return false;
        for (auto &c : server->host)
            if (c >= L'A' && c <= L'Z')
                c += L'a' - L'A';
        if (!unique.insert(server->user + L"@" + server->host + L":" + server->port).second)
            return false;
    }
    return true;
}

// Protect the saved addresses and login names for the current Windows user.
// Private keys and passwords never enter Nexdock.
// Neither usernames nor hostnames can contain a newline. A v1 address is a one-item list.
inline bool protect(sqlite3_stmt *statement, const Profiles &profiles) {
    if (profiles.empty())
        return sqlite3_bind_null(statement, 1) == SQLITE_OK;
    if (!validProfiles(profiles))
        return false;
    std::wstring value;
    for (const auto &address : profiles) {
        if (!value.empty())
            value += L'\n';
        value += address;
    }
    DATA_BLOB input{DWORD(value.size() * sizeof(wchar_t)), (BYTE *)value.data()}, output{};
    if (!CryptProtectData(&input, L"Nexdock", nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN,
                          &output))
        return false;
    const int rc = sqlite3_bind_blob(statement, 1, output.pbData, int(output.cbData), SQLITE_TRANSIENT);
    LocalFree(output.pbData);
    return rc == SQLITE_OK;
}

inline bool unprotect(sqlite3_stmt *statement, Profiles &profiles) {
    profiles.clear();
    if (sqlite3_column_type(statement, 1) == SQLITE_NULL)
        return true;
    if (sqlite3_column_type(statement, 1) != SQLITE_BLOB)
        return false;
    const int count = sqlite3_column_bytes(statement, 1);
    if (count <= 0 || count > 49152)
        return false;
    DATA_BLOB input{DWORD(count), (BYTE *)sqlite3_column_blob(statement, 1)}, output{};
    if (!CryptUnprotectData(&input, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &output))
        return false;
    std::wstring value;
    if (output.cbData && output.cbData % sizeof(wchar_t) == 0)
        value.assign(reinterpret_cast<const wchar_t *>(output.pbData), output.cbData / sizeof(wchar_t));
    SecureZeroMemory(output.pbData, output.cbData);
    LocalFree(output.pbData);
    size_t start = 0;
    for (;;) {
        auto end = value.find(L'\n', start);
        auto address = value.substr(start, end - start);
        if (profiles.size() == maxProfiles)
            return false;
        profiles.push_back(address);
        if (end == std::wstring::npos)
            return validProfiles(profiles);
        start = end + 1;
    }
}

inline bool update(const std::filesystem::path &file, Action action, Settings &settings) {
    sqlite3 *handle = nullptr;
    const int rc = sqlite3_open16(file.c_str(), &handle);
    std::unique_ptr<sqlite3, decltype(&sqlite3_close)> db(handle, sqlite3_close);
    if (rc != SQLITE_OK)
        return false;
    sqlite3_busy_timeout(handle, 750);
    sqlite3_limit(handle, SQLITE_LIMIT_LENGTH, 65536);
    auto exec = [&](const char *sql) {
        return sqlite3_exec(handle, sql, nullptr, nullptr, nullptr) == SQLITE_OK;
    };
    if (!exec("PRAGMA trusted_schema=OFF; BEGIN IMMEDIATE;"))
        return false;

    sqlite3_stmt *raw = nullptr;
    if (sqlite3_prepare_v2(handle, "PRAGMA user_version", -1, &raw, nullptr) != SQLITE_OK)
        return false;
    const int version = sqlite3_step(raw) == SQLITE_ROW ? sqlite3_column_int(raw, 0) : -1;
    sqlite3_finalize(raw);
    if (version == 0) {
        if (!exec("CREATE TABLE settings(id INTEGER PRIMARY KEY CHECK(id=1),"
                  "dark INTEGER NOT NULL CHECK(dark IN(0,1)), server BLOB);"
                  "INSERT INTO settings VALUES(1,1,NULL); PRAGMA user_version=1;"))
            return false;
    }
    if (version < 0 || version > 3)
        return false;
    if (version < 2 && !exec("ALTER TABLE settings ADD COLUMN revision INTEGER NOT NULL DEFAULT 0;"
                             "PRAGMA user_version=2;"))
        return false;

    if (version < 3 && !exec("ALTER TABLE settings ADD COLUMN build_id TEXT "
                             "CHECK(length(build_id) BETWEEN 1 AND 20 AND build_id NOT GLOB '*[^0-9]*' "
                             "AND substr(build_id,1,1)!='0'); PRAGMA user_version=3;"))
        return false;

    const auto sql = action == Action::Load ? "SELECT dark,server,revision,build_id FROM settings WHERE id=1"
                     : action == Action::SaveBuild ? "UPDATE settings SET build_id=? WHERE id=1"
                     : action == Action::SaveProfiles
                         ? "UPDATE settings SET server=?,revision=revision+1 WHERE id=1 AND revision=?"
                         : "UPDATE settings SET dark=? WHERE id=1";
    if (sqlite3_prepare_v2(handle, sql, -1, &raw, nullptr) != SQLITE_OK)
        return false;
    std::unique_ptr<sqlite3_stmt, decltype(&sqlite3_finalize)> statement(raw, sqlite3_finalize);
    if (action == Action::Load) {
        if (sqlite3_step(raw) != SQLITE_ROW || !unprotect(raw, settings.profiles))
            return false;
        settings.dark = sqlite3_column_int(raw, 0) != 0;
        settings.revision = sqlite3_column_int64(raw, 2);
        if (settings.revision < 0 || settings.revision == INT64_MAX)
            return false;
        settings.lastBuild.clear();
        if (sqlite3_column_type(raw, 3) != SQLITE_NULL) {
            const auto id = static_cast<const wchar_t *>(sqlite3_column_text16(raw, 3));
            if (!id)
                return false;
            settings.lastBuild.assign(id, sqlite3_column_bytes16(raw, 3) / sizeof(wchar_t));
            if (!builds::validId(settings.lastBuild))
                return false;
        }
    } else {
        if (action == Action::SaveBuild) {
            if (!builds::validId(settings.lastBuild) ||
                sqlite3_bind_text16(raw, 1, settings.lastBuild.c_str(), -1, SQLITE_TRANSIENT) != SQLITE_OK)
                return false;
        } else if (action == Action::SaveTheme)
            sqlite3_bind_int(raw, 1, settings.dark);
        else if (!protect(raw, settings.profiles) ||
                 sqlite3_bind_int64(raw, 2, settings.revision) != SQLITE_OK)
            return false;
        if (sqlite3_step(raw) != SQLITE_DONE || sqlite3_changes(handle) != 1)
            return false;
    }
    statement.reset();
    if (!exec("COMMIT"))
        return false;
    if (action == Action::SaveProfiles)
        ++settings.revision;
    return true;
}

inline bool sync(Action action, Settings &settings) {
    wchar_t root[32768];
    const auto size = GetEnvironmentVariable(L"LOCALAPPDATA", root, 32768);
    if (!size || size >= 32768 || !std::filesystem::path(root).is_absolute())
        return false;
    const auto dir = std::filesystem::path(root) / L"Nexdock";
    std::error_code error;
    std::filesystem::create_directories(dir, error);
    return !error && update(dir / L"workspace.sqlite3", action, settings);
}
} // namespace local
