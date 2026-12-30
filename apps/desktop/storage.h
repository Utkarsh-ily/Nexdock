#pragma once
#include <windows.h>
#include <dpapi.h>
#include <winsqlite/winsqlite3.h>
#include <filesystem>
#include <memory>
#include "server.h"

namespace local {
struct Settings {
    bool dark = true;
    std::wstring server;
};

enum class Action { Load, SaveServer, SaveTheme };

// Protect the saved address and login name for the current Windows user.
// Private keys and passwords never enter Nexdock.
inline bool protect(sqlite3_stmt *statement, const std::wstring &value) {
    DATA_BLOB input{DWORD(value.size() * sizeof(wchar_t)), (BYTE *)value.data()}, output{};
    if (!CryptProtectData(&input, L"Nexdock", nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN,
                          &output))
        return false;
    const int rc = sqlite3_bind_blob(statement, 1, output.pbData, int(output.cbData), SQLITE_TRANSIENT);
    LocalFree(output.pbData);
    return rc == SQLITE_OK;
}

inline bool unprotect(sqlite3_stmt *statement, std::wstring &value) {
    if (sqlite3_column_type(statement, 1) == SQLITE_NULL) {
        value.clear();
        return true;
    }
    const int count = sqlite3_column_bytes(statement, 1);
    if (count <= 0 || count > 4096)
        return false;
    DATA_BLOB input{DWORD(count), (BYTE *)sqlite3_column_blob(statement, 1)}, output{};
    if (!CryptUnprotectData(&input, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &output))
        return false;
    value.clear();
    if (output.cbData && output.cbData % sizeof(wchar_t) == 0)
        value.assign(reinterpret_cast<const wchar_t *>(output.pbData), output.cbData / sizeof(wchar_t));
    SecureZeroMemory(output.pbData, output.cbData);
    LocalFree(output.pbData);
    return parseServer(value).has_value();
}

inline bool update(const std::filesystem::path &file, Action action, Settings &settings) {
    if (action == Action::SaveServer && !parseServer(settings.server))
        return false;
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
    } else if (version != 1)
        return false;

    const auto sql = action == Action::Load         ? "SELECT dark, server FROM settings WHERE id=1"
                     : action == Action::SaveServer ? "UPDATE settings SET server=? WHERE id=1"
                                                    : "UPDATE settings SET dark=? WHERE id=1";
    if (sqlite3_prepare_v2(handle, sql, -1, &raw, nullptr) != SQLITE_OK)
        return false;
    std::unique_ptr<sqlite3_stmt, decltype(&sqlite3_finalize)> statement(raw, sqlite3_finalize);
    if (action == Action::Load) {
        if (sqlite3_step(raw) != SQLITE_ROW || !unprotect(raw, settings.server))
            return false;
        settings.dark = sqlite3_column_int(raw, 0) != 0;
    } else {
        if (action == Action::SaveTheme)
            sqlite3_bind_int(raw, 1, settings.dark);
        else if (!protect(raw, settings.server))
            return false;
        if (sqlite3_step(raw) != SQLITE_DONE || sqlite3_changes(handle) != 1)
            return false;
    }
    statement.reset();
    return exec("COMMIT");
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
