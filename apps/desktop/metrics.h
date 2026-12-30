#pragma once
#include <charconv>
#include <cstdint>
#include <optional>
#include <string_view>

namespace metrics {
constexpr wchar_t command[] =
    L"export LC_ALL=C && head -n1 /proc/stat && sleep 1 && head -n1 /proc/stat && "
    L"grep -E '^(MemTotal|MemAvailable):' /proc/meminfo && df -k --output=size,used /";
constexpr size_t maxBytes = 512;
constexpr uint64_t lifetime = 60000;

struct Sample {
    unsigned cpu, ram, disk;
    SYSTEMTIME utc{};
    uint64_t received = 0;
    bool failed = false;

    uint64_t remaining(uint64_t now) const {
        auto age = now - received;
        return failed || age >= lifetime ? 0 : lifetime - age;
    }
};

// Accept only the expected fields, units and complete lines from the fixed command.
struct Reader {
    std::string_view data;
    std::string_view token() {
        while (!data.empty() && (data.front() == ' ' || data.front() == '\t'))
            data.remove_prefix(1);
        auto n = data.find_first_of(" \t\r\n");
        auto word = data.substr(0, n);
        data.remove_prefix(word.size());
        return word;
    }
    bool number(uint64_t &value) {
        auto word = token();
        if (word.empty())
            return false;
        auto end = word.data() + word.size();
        auto result = std::from_chars(word.data(), end, value);
        return result.ec == std::errc{} && result.ptr == end;
    }
    bool newline() {
        if (data.empty() || data.front() != '\n')
            return false;
        data.remove_prefix(1);
        return true;
    }
};

inline std::optional<Sample> parse(std::string_view data) {
    if (data.size() > maxBytes)
        return {};
    Reader input{data};
    uint64_t cpu[2][10]{};
    for (auto &row : cpu) {
        if (input.token() != "cpu")
            return {};
        for (auto &counter : row)
            if (!input.number(counter))
                return {};
        if (!input.newline())
            return {};
    }
    // Guest time is already counted in user and nice. Treat idle and I/O wait as inactive.
    uint64_t total = 0, busy = 0;
    for (int i = 0; i < 8; ++i) {
        auto delta = cpu[1][i] - cpu[0][i];
        if (cpu[1][i] < cpu[0][i] || delta > UINT64_MAX - total)
            return {};
        total += delta;
        if (i != 3 && i != 4)
            busy += delta;
    }
    uint64_t ram, available, disk, used;
    if (!total || input.token() != "MemTotal:" || !input.number(ram) || input.token() != "kB" ||
        !input.newline() || input.token() != "MemAvailable:" || !input.number(available) ||
        input.token() != "kB" || !input.newline() || input.token() != "1K-blocks" ||
        input.token() != "Used" || !input.newline() || !input.number(disk) || !input.number(used) ||
        !input.newline() || !input.data.empty() || !ram || available > ram || !disk || used > disk)
        return {};

    auto percent = [](uint64_t part, uint64_t full) {
        return unsigned(100.0 * double(part) / double(full) + 0.5);
    };
    return Sample{percent(busy, total), percent(ram - available, ram), percent(used, disk)};
}
} // namespace metrics
