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
HWND save, theme, summary, address, test;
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

void show(HWND window, Status next) {
    state = next;
    bool busy = worker.joinable();
    bool retry = state == Status::StorageError;
    const auto info = ui::describe(state);
    SetWindowText(summary, (std::wstring(info.title) + L". " + info.hint).c_str());
    NotifyWinEvent(EVENT_OBJECT_NAMECHANGE, summary, OBJID_CLIENT, CHILDID_SELF);
    SetWindowText(save, retry ? L"Retry" : L"Save");
    SetWindowText(test, state == Status::Checking ? L"Checking..." : L"Test connection");
    EnableWindow(save, !busy && (retry || state == Status::Editing || state == Status::Invalid));
    EnableWindow(address, !busy && !retry);
    EnableWindow(theme, !busy && !retry);
    EnableWindow(test, !busy && !retry && !saved.server.empty() && input() == saved.server);
    InvalidateRect(window, nullptr, FALSE);
}

// The worker owns pending until the UI thread joins it on completion.
struct Task {
    local::Action action;
    local::Settings settings;
    Status result;
} pending;

void run(HWND window, local::Action action, bool connect = false) {
    if (worker.joinable())
        return;
    pending = {action, saved, state};
    if (action == local::Action::SaveServer) {
        pending.settings.server = input();
        if (!parseServer(pending.settings.server)) {
            show(window, Status::Invalid);
            return;
        }
    }
    if (action == local::Action::SaveTheme)
        pending.settings.dark = !saved.dark;
    worker = std::thread([window, connect] {
        auto &s = pending.settings;
        if (connect)
            pending.result = checkServer(s.server);
        else if (!local::sync(pending.action, s))
            pending.result = Status::StorageError;
        else if (pending.action != local::Action::SaveTheme)
            pending.result = s.server.empty() ? Status::Empty : Status::Saved;
        PostMessage(window, resultMessage, 0, 0);
    });
    if (action == local::Action::SaveTheme) {
        // Paint immediately. Saving the preference must not delay the theme change.
        show(window, state);
        applyTheme(window, !saved.dark);
        return;
    }
    show(window, connect                         ? Status::Checking
                 : action == local::Action::Load ? Status::Loading
                                                 : Status::Saving);
}

void layout(HWND window, int width, int height) {
    const float d = scale(window);
    const float left = ui::contentLeft(width / d), w = width / d - 2 * left, y = ui::contentTop(height / d);
    auto place = [d](HWND control, float x, float top, float size, float h) {
        MoveWindow(control, int(x * d), int(top * d), int(size * d), int(h * d), TRUE);
    };
    place(theme, width / d - 146, 13, 117, 44);
    place(address, left + 33, y + 300, w - 326, 24);
    place(save, left + w - 271, y + 286, 94, 50);
    place(test, left + w - 172, y + 286, 153, 50);
    LOGFONT lf{};
    if (!inputFont || !GetObject(inputFont, sizeof lf, &lf) || lf.lfHeight != -int(17 * d)) {
        auto font = CreateFont(-int(17 * d), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                               OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH,
                               L"Segoe UI");
        SendMessage(address, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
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
        ui::dashboard(g, r.right / dpi, r.bottom / dpi, state, GetFocus() == address);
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
        CreateWindow(L"STATIC", L"SSH address", WS_CHILD | WS_VISIBLE | SS_OWNERDRAW, 0, 0, 0, 0, window,
                     reinterpret_cast<HMENU>(6), nullptr, nullptr);
        address = CreateWindow(L"EDIT", L"", WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL, 0, 0, 0,
                               0, window, reinterpret_cast<HMENU>(4), nullptr, nullptr);
        SendMessage(address, EM_SETLIMITTEXT, 325, 0);
        save = button(L"Save", 1);
        test = button(L"Test connection", 5);
        applyTheme(window, true);
        run(window, local::Action::Load);
        return 0;
    }
    case WM_GETMINMAXINFO: {
        auto size = reinterpret_cast<MINMAXINFO *>(l);
        size->ptMinTrackSize = {LONG(720 * scale(window)), LONG(550 * scale(window))};
        return 0;
    }
    case WM_DPICHANGED: {
        auto r = reinterpret_cast<RECT *>(l);
        SetWindowPos(window, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top,
                     SWP_NOZORDER);
        return 0;
    }
    case WM_SIZE:
        if (w != SIZE_MINIMIZED)
            layout(window, LOWORD(l), HIWORD(l));
        InvalidateRect(window, nullptr, FALSE);
        return 0;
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
                auto next = input() != saved.server ? Status::Editing
                            : saved.server.empty()  ? Status::Empty
                                                    : Status::Saved;
                if (state != next)
                    show(window, next);
            }
            if (HIWORD(w) == EN_SETFOCUS || HIWORD(w) == EN_KILLFOCUS)
                InvalidateRect(window, nullptr, FALSE);
        } else if (!worker.joinable() && HIWORD(w) == BN_CLICKED) {
            if (LOWORD(w) == 1 && IsWindowEnabled(save))
                run(window,
                    state == Status::StorageError ? local::Action::Load : local::Action::SaveServer);
            if (LOWORD(w) == 2 && IsWindowEnabled(theme))
                run(window, local::Action::SaveTheme);
            if (LOWORD(w) == 5 && IsWindowEnabled(test))
                run(window, local::Action::Load, true);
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
        if (pending.result != Status::StorageError) {
            saved = pending.settings;
            if (pending.action == local::Action::Load &&
                (pending.result == Status::Empty || pending.result == Status::Saved))
                SetWindowText(address, saved.server.c_str());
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
                               CW_USEDEFAULT, CW_USEDEFAULT, MulDiv(828, dpi, 96), MulDiv(552, dpi, 96),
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
        if (msg.message == WM_KEYDOWN && msg.wParam == VK_RETURN && msg.hwnd != window) {
            SendMessage(msg.hwnd == address ? save : msg.hwnd, BM_CLICK, 0, 0);
            continue;
        }
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }
    Gdiplus::GdiplusShutdown(token);
    return 0;
}
