#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <objidl.h>
#include <dwmapi.h>
#include <algorithm>
#include <thread>
#include "storage.h"
#include "view.h"

namespace {
constexpr UINT resultMessage = WM_APP + 1;
HWND save, theme, summary, address, test, picker, add, removeProfile, refresh;
constexpr UINT_PTR staleTimer = 1;
std::optional<metrics::Sample> sample;
ui::Readings readings;
size_t selected = 0;
HFONT inputFont;
HBRUSH inputBrush;
BOOL darkMode = TRUE;
Status state = Status::Loading;
local::Settings saved;
bool closing = false;
std::thread worker;

float scale(HWND window) { return GetDpiForWindow(window) / 96.f; }

std::wstring input() {
    wchar_t text[326]{};
    GetWindowText(address, text, 326);
    return text;
}

void applyTheme(HWND window, bool dark) {
    darkMode = dark;
    ui::colors = darkMode ? ui::dark : ui::light;
    SetWindowText(theme, darkMode ? L"Light mode" : L"Dark mode");
    DwmSetWindowAttribute(window, DWMWA_USE_IMMERSIVE_DARK_MODE, &darkMode, sizeof darkMode);
    DeleteObject(inputBrush);
    inputBrush = CreateSolidBrush(ui::colors.background.ToCOLORREF());
    RedrawWindow(window, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN | RDW_UPDATENOW);
}

bool hasSelection() { return selected < saved.profiles.size(); }

Status selectionStatus() {
    if (hasSelection())
        return Status::Saved;
    return saved.profiles.empty() ? Status::Empty : Status::NewProfile;
}

void layout(HWND window, int width, int height);

void selectProfile(size_t index) {
    sample.reset();
    selected = index;
    SendMessage(picker, CB_SETCURSEL, index, 0);
    SetWindowText(address, hasSelection() ? saved.profiles[index].c_str() : L"");
    auto window = GetParent(address);
    RECT area;
    GetClientRect(window, &area);
    if (!IsIconic(window))
        layout(window, area.right, area.bottom);
}

void updateReadings(HWND window) {
    KillTimer(window, staleTimer);
    readings = {};
    if (sample) {
        const auto &s = *sample;
        readings = {{s.cpu, s.ram, s.disk}, true};
        const auto delay = s.remaining(GetTickCount64());
        readings.stale = !delay || (!IsIconic(window) && !SetTimer(window, staleTimer, UINT(delay), nullptr));
        readings.caption = readings.stale ? L"Stale" : L"Updated";
        wchar_t date[16], time[16];
        if (GetDateFormatEx(LOCALE_NAME_INVARIANT, 0, &s.utc, L"yyyy-MM-dd", date, 16, nullptr) &&
            GetTimeFormatEx(LOCALE_NAME_INVARIANT, 0, &s.utc, L"HH:mm:ss", time, 16))
            readings.caption += std::wstring(L"  ·  ") + date + L"  " + time + L" UTC";
    }
    const auto info = ui::describe(state);
    auto text = std::wstring(info.title) + L". " + info.hint;
    if (hasSelection())
        text += L" " + readings.summary();
    SetWindowText(summary, text.c_str());
    NotifyWinEvent(EVENT_OBJECT_NAMECHANGE, summary, OBJID_CLIENT, CHILDID_SELF);
    InvalidateRect(window, nullptr, FALSE);
}

void show(HWND window, Status next) {
    state = next;
    bool busy = worker.joinable();
    bool retry = state == Status::StorageError;
    const bool confirm = state == Status::ConfirmRemove;
    const bool editing = state == Status::Editing || state == Status::Invalid || state == Status::Duplicate;
    const bool cancel = editing || state == Status::NewProfile;
    const bool ready = !busy && !retry;
    ShowWindow(picker, hasSelection() && saved.profiles.size() > 1 ? SW_SHOWNA : SW_HIDE);
    auto caption = [](HWND button, const wchar_t *value) {
        wchar_t text[32]{};
        GetWindowText(button, text, 32);
        if (wcscmp(text, value))
            SetWindowText(button, value);
    };
    caption(save, retry ? L"Reload" : L"Save");
    caption(test, state == Status::Checking ? L"Checking..." : L"Test connection");
    caption(refresh, state == Status::Refreshing ? L"Refreshing..." : L"Refresh metrics");
    caption(add, confirm ? L"Confirm" : cancel ? L"Cancel" : L"New");
    caption(removeProfile, confirm ? L"Cancel" : L"Remove");
    EnableWindow(save, !busy && (retry || editing));
    EnableWindow(address, ready && !confirm);
    EnableWindow(theme, ready && !confirm);
    EnableWindow(picker, ready && !confirm && !cancel && saved.profiles.size() > 1);
    EnableWindow(add, ready && (confirm || cancel ||
                                (hasSelection() && saved.profiles.size() < local::maxProfiles)));
    EnableWindow(removeProfile, ready && hasSelection() && !editing);
    EnableWindow(test, ready && hasSelection() && !editing && !confirm);
    ShowWindow(refresh, hasSelection() ? SW_SHOWNA : SW_HIDE);
    EnableWindow(refresh, ready && hasSelection() && !editing && !confirm);
    updateReadings(window);
}

// The worker owns pending until the UI thread joins it on completion.
struct Task {
    local::Action action;
    local::Settings settings;
    Status result;
    Remote remote;
    std::optional<metrics::Sample> reading;
} pending;

void run(HWND window, local::Action action, Remote remote = Remote::None) {
    if (worker.joinable())
        return;
    pending = {action, saved, state, remote, {}};
    if (action == local::Action::SaveProfiles) {
        auto &profiles = pending.settings.profiles;
        if (state == Status::ConfirmRemove)
            profiles.erase(profiles.begin() + selected);
        else {
            auto value = input();
            if (!parseServer(value)) {
                show(window, Status::Invalid);
                return;
            }
            if (hasSelection())
                profiles[selected] = value;
            else
                profiles.push_back(value);
            if (!local::validProfiles(profiles)) {
                show(window, Status::Duplicate);
                return;
            }
        }
    }
    if (action == local::Action::SaveTheme)
        pending.settings.dark = !saved.dark;
    worker = std::thread([window, remote, index = selected] {
        auto &s = pending.settings;
        if (remote != Remote::None) {
            auto output = remote == Remote::Metrics ? &pending.reading : nullptr;
            pending.result = checkServer(s.profiles[index], output);
        } else if (!local::sync(pending.action, s))
            pending.result = Status::StorageError;
        else if (pending.action != local::Action::SaveTheme)
            pending.result = s.profiles.empty() ? Status::Empty : Status::Saved;
        PostMessage(window, resultMessage, 0, 0);
    });
    if (action == local::Action::SaveTheme) {
        // Paint immediately. Saving the preference must not delay the theme change.
        show(window, state);
        applyTheme(window, !saved.dark);
        return;
    }
    show(window, remote == Remote::Metrics       ? Status::Refreshing
                 : remote == Remote::Check       ? Status::Checking
                 : action == local::Action::Load ? Status::Loading
                                                 : Status::Saving);
}

void layout(HWND window, int width, int height) {
    const float d = scale(window);
    const float left = ui::contentLeft(width / d), w = width / d - 2 * left;
    float y = ui::contentTop(height / d);
    auto place = [d](HWND control, float x, float top, float size, float h) {
        MoveWindow(control, int(x * d), int(top * d), int(size * d), int(h * d), TRUE);
    };
    place(theme, width / d - 146, 13, 117, 44);
    place(refresh, left + w - 172, y + 19, 153, 50);
    if (hasSelection())
        y += 42;
    place(picker, left + 22, y + 262, w - 303, 240);
    place(add, left + w - 271, y + 252, 94, 50);
    place(removeProfile, left + w - 172, y + 252, 153, 50);
    place(address, left + 33, y + 360, w - 326, 24);
    place(save, left + w - 271, y + 346, 94, 50);
    place(test, left + w - 172, y + 346, 153, 50);
    LOGFONT lf{};
    if (!inputFont || !GetObject(inputFont, sizeof lf, &lf) || lf.lfHeight != -int(17 * d)) {
        auto font = CreateFont(-int(17 * d), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                               OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH,
                               L"Segoe UI");
        SendMessage(address, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
        SendMessage(picker, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
        DeleteObject(inputFont);
        inputFont = font;
    }
}

void paint(HWND window, HDC target) {
    RECT r;
    GetClientRect(window, &r);
    if (!r.right || !r.bottom)
        return;
    HDC buffer = CreateCompatibleDC(target);
    HBITMAP bmp = CreateCompatibleBitmap(target, r.right, r.bottom);
    auto previous = SelectObject(buffer, bmp);
    {
        Gdiplus::Graphics g(buffer);
        float dpi = scale(window);
        g.ScaleTransform(dpi, dpi);
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        g.SetTextRenderingHint(Gdiplus::TextRenderingHintClearTypeGridFit);
        ui::dashboard(g, r.right / dpi, r.bottom / dpi, state, GetFocus() == address, saved.profiles.size(),
                      hasSelection(), readings);
    }
    BitBlt(target, 0, 0, r.right, r.bottom, buffer, 0, 0, SRCCOPY);
    SelectObject(buffer, previous);
    DeleteObject(bmp);
    DeleteDC(buffer);
}

LRESULT CALLBACK procedure(HWND window, UINT msg, WPARAM w, LPARAM l) {
    switch (msg) {
    case WM_CREATE: {
        auto button = [&](const wchar_t *text, INT_PTR id) {
            return CreateWindow(L"BUTTON", text, WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW, 0, 0, 0,
                                0, window, reinterpret_cast<HMENU>(id), nullptr, nullptr);
        };
        theme = button(L"Light mode", 2);
        summary = CreateWindow(L"STATIC", L"", WS_CHILD | WS_VISIBLE | SS_OWNERDRAW, 0, 0, 0, 0, window,
                               reinterpret_cast<HMENU>(3), nullptr, nullptr);
        picker = CreateWindow(L"COMBOBOX", L"",
                              WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST, 0, 0, 0,
                              0, window, reinterpret_cast<HMENU>(7), nullptr, nullptr);
        add = button(L"New", 8);
        removeProfile = button(L"Remove", 9);
        CreateWindow(L"STATIC", L"SSH address", WS_CHILD | WS_VISIBLE | SS_OWNERDRAW, 0, 0, 0, 0, window,
                     reinterpret_cast<HMENU>(6), nullptr, nullptr);
        address = CreateWindow(L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL, 0, 0, 0,
                               0, window, reinterpret_cast<HMENU>(4), nullptr, nullptr);
        SendMessage(address, EM_SETLIMITTEXT, 325, 0);
        save = button(L"Save", 1);
        test = button(L"Test connection", 5);
        refresh = button(L"Refresh metrics", 10);
        applyTheme(window, true);
        run(window, local::Action::Load);
        return 0;
    }
    case WM_GETMINMAXINFO: {
        auto size = reinterpret_cast<MINMAXINFO *>(l);
        size->ptMinTrackSize = {LONG(720 * scale(window)), LONG(615 * scale(window))};
        return 0;
    }
    case WM_DPICHANGED: {
        auto r = reinterpret_cast<RECT *>(l);
        SetWindowPos(window, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top,
                     SWP_NOZORDER);
        return 0;
    }
    case WM_SIZE: {
        static bool minimized = false;
        const bool wasMinimized = minimized;
        minimized = w == SIZE_MINIMIZED;
        if (!minimized)
            layout(window, LOWORD(l), HIWORD(l));
        if (sample && minimized != wasMinimized)
            updateReadings(window);
        InvalidateRect(window, nullptr, FALSE);
        return 0;
    }
    case WM_TIMER:
        if (w == staleTimer)
            updateReadings(window);
        return 0;
    case WM_CTLCOLORLISTBOX:
    case WM_CTLCOLOREDIT:
    case WM_CTLCOLORSTATIC: {
        auto dc = reinterpret_cast<HDC>(w);
        SetTextColor(dc, ui::colors.text.ToCOLORREF());
        SetBkColor(dc, ui::colors.background.ToCOLORREF());
        return reinterpret_cast<LRESULT>(inputBrush);
    }
    case WM_COMMAND:
        if (LOWORD(w) == 4) {
            if (HIWORD(w) == EN_CHANGE && IsWindowEnabled(address)) {
                auto value = input();
                bool changed = hasSelection() ? value != saved.profiles[selected] : !value.empty();
                if (changed)
                    sample.reset();
                auto next = changed ? Status::Editing : selectionStatus();
                if (state != next)
                    show(window, next);
            }
            if (HIWORD(w) == EN_SETFOCUS || HIWORD(w) == EN_KILLFOCUS)
                InvalidateRect(window, nullptr, FALSE);
        } else if (LOWORD(w) == 7 && HIWORD(w) == CBN_SELCHANGE && IsWindowEnabled(picker)) {
            auto index = size_t(SendMessage(picker, CB_GETCURSEL, 0, 0));
            if (index < saved.profiles.size()) {
                selectProfile(index);
                show(window, Status::Saved);
            }
        } else if (!worker.joinable() && HIWORD(w) == BN_CLICKED) {
            if (LOWORD(w) == 1 && IsWindowEnabled(save))
                run(window,
                    state == Status::StorageError ? local::Action::Load : local::Action::SaveProfiles);
            if (LOWORD(w) == 2 && IsWindowEnabled(theme))
                run(window, local::Action::SaveTheme);
            if (LOWORD(w) == 5 && IsWindowEnabled(test))
                run(window, local::Action::Load, Remote::Check);
            if (LOWORD(w) == 10 && IsWindowEnabled(refresh))
                run(window, local::Action::Load, Remote::Metrics);
            if (LOWORD(w) == 8 && IsWindowEnabled(add)) {
                if (state == Status::ConfirmRemove)
                    run(window, local::Action::SaveProfiles);
                else {
                    const bool adding = hasSelection() && input() == saved.profiles[selected];
                    selectProfile(adding ? saved.profiles.size() : hasSelection() ? selected : 0);
                    show(window, selectionStatus());
                    SetFocus(address);
                }
            }
            if (LOWORD(w) == 9 && IsWindowEnabled(removeProfile))
                show(window, state == Status::ConfirmRemove ? Status::Saved : Status::ConfirmRemove);
        }
        return 0;
    case resultMessage:
        if (!worker.joinable())
            return 0;
        worker.join();
        if (closing) {
            DestroyWindow(window);
            return 0;
        }
        if (pending.remote == Remote::Metrics) {
            if (pending.reading)
                sample = pending.reading;
            else if (sample)
                sample->failed = true;
        }
        if (pending.result != Status::StorageError) {
            saved = std::move(pending.settings);
            if (pending.action != local::Action::SaveTheme &&
                (pending.result == Status::Empty || pending.result == Status::Saved)) {
                SendMessage(picker, CB_RESETCONTENT, 0, 0);
                for (const auto &value : saved.profiles)
                    SendMessage(picker, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(value.c_str()));

                selectProfile(hasSelection() ? selected : 0);
            }
        }
        if (bool(darkMode) != saved.dark)
            applyTheme(window, saved.dark);
        show(window, pending.result);
        return 0;
    case WM_CLOSE:
        if (worker.joinable()) {
            closing = true;
            ShowWindow(window, SW_HIDE);
        } else
            DestroyWindow(window);
        return 0;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(window, &ps);
        paint(window, dc);
        EndPaint(window, &ps);
        return 0;
    }
    case WM_PRINTCLIENT:
        paint(window, reinterpret_cast<HDC>(w));
        return 0;
    case WM_DRAWITEM:
        if (w != 3 && w != 6)
            ui::button(*reinterpret_cast<DRAWITEMSTRUCT *>(l), scale(window));
        return TRUE;
    case WM_DESTROY:
        KillTimer(window, staleTimer);
        DeleteObject(inputBrush);
        DeleteObject(inputFont);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProc(window, msg, w, l);
}
} // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, LPWSTR, int show) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    ULONG_PTR token;
    Gdiplus::GdiplusStartupInput input;
    if (Gdiplus::GdiplusStartup(&token, &input, nullptr) != Gdiplus::Ok)
        return 1;
    WNDCLASS wc{};
    wc.hInstance = instance;
    wc.lpszClassName = L"Nexdock";
    wc.lpfnWndProc = procedure;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    RegisterClass(&wc);
    const int dpi = GetDpiForSystem();
    HWND window = CreateWindow(wc.lpszClassName, L"Nexdock", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
                               CW_USEDEFAULT, CW_USEDEFAULT, MulDiv(828, dpi, 96), MulDiv(630, dpi, 96),
                               nullptr, nullptr, instance, nullptr);
    if (!window)
        return 1;
    ShowWindow(window, show);
    MSG msg;
    while (GetMessage(&msg, nullptr, 0, 0) > 0) {
        if (msg.message == WM_KEYDOWN && msg.wParam == VK_TAB) {
            SetFocus(GetNextDlgTabItem(window, GetFocus(), GetKeyState(VK_SHIFT) < 0));
            continue;
        }
        if (msg.message == WM_KEYDOWN && msg.wParam == VK_RETURN && msg.hwnd != window &&
            msg.hwnd != picker) {
            SendMessage(msg.hwnd == address ? save : msg.hwnd, BM_CLICK, 0, 0);
            continue;
        }
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }
    Gdiplus::GdiplusShutdown(token);
    return 0;
}
