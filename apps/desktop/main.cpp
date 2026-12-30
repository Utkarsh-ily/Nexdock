#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <objidl.h>
#include <dwmapi.h>
#include <algorithm>
#include <thread>
#include "health.h"
#include "view.h"

namespace {
constexpr UINT resultMessage = WM_APP + 1;
HWND refresh, theme, summary;
State state = State::Offline;
BOOL darkMode = TRUE;
bool minimized = false;
wchar_t updated[48] = L"Checking now";

float scale(HWND window) { return GetDpiForWindow(window) / 96.f; }

void showStatus(HWND window, State current) {
    state = current;
    const auto info = ui::describe(state);
    SetWindowText(summary, (std::wstring(info.title) + L". " + info.hint + L" API: " + info.api +
                            L". PostgreSQL: " + info.database)
                               .c_str());
    NotifyWinEvent(EVENT_OBJECT_NAMECHANGE, summary, OBJID_CLIENT, CHILDID_SELF);
    SetWindowText(refresh, state == State::Checking ? L"Checking..."
                           : state == State::Ready  ? L"Refresh"
                                                    : L"Retry");
    EnableWindow(refresh, state != State::Checking);
    InvalidateRect(window, nullptr, FALSE);
}

void check(HWND window) {
    if (state == State::Checking || IsIconic(window))
        return;
    wcscpy_s(updated, L"Checking now");
    showStatus(window, State::Checking);
    // Only one request at a time. The worker owns all its handles and never touches UI state.
    std::thread([window] { PostMessage(window, resultMessage, static_cast<WPARAM>(probe()), 0); }).detach();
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
        ui::dashboard(g, r.right / dpi, r.bottom / dpi, state, updated);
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
        refresh = button(L"Refresh", 1);
        summary = CreateWindow(L"STATIC", L"", WS_CHILD | WS_VISIBLE | SS_OWNERDRAW, 0, 0, 0, 0, window,
                               reinterpret_cast<HMENU>(3), nullptr, nullptr);
        DwmSetWindowAttribute(window, DWMWA_USE_IMMERSIVE_DARK_MODE, &darkMode, sizeof darkMode);
        check(window);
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
    case WM_SIZE: {
        if (w == SIZE_MINIMIZED) {
            minimized = true;
            return 0;
        }
        float d = scale(window);
        MoveWindow(theme, LOWORD(l) - int(264 * d), int(13 * d), int(117 * d), int(44 * d), TRUE);
        MoveWindow(refresh, LOWORD(l) - int(140 * d), int(13 * d), int(111 * d), int(44 * d), TRUE);
        if (minimized) {
            minimized = false;
            check(window);
        }
        InvalidateRect(window, nullptr, FALSE);
        return 0;
    }
    case WM_COMMAND:
        if (LOWORD(w) == 1)
            check(window);
        if (LOWORD(w) == 2) {
            darkMode = !darkMode;
            ui::colors = darkMode ? ui::dark : ui::light;
            SetWindowText(theme, darkMode ? L"Light mode" : L"Dark mode");
            DwmSetWindowAttribute(window, DWMWA_USE_IMMERSIVE_DARK_MODE, &darkMode, sizeof darkMode);
            RedrawWindow(window, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN | RDW_UPDATENOW);
        }
        return 0;
    case resultMessage: {
        SYSTEMTIME now;
        GetLocalTime(&now);
        swprintf_s(updated, L"Last checked  %02d:%02d:%02d", now.wHour, now.wMinute, now.wSecond);
        showStatus(window, static_cast<State>(w));
        return 0;
    }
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
        if (w != 3)
            ui::button(*reinterpret_cast<DRAWITEMSTRUCT *>(l), scale(window));
        return TRUE;
    case WM_DESTROY:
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
        if (msg.message == WM_KEYDOWN && msg.wParam == VK_F5) {
            check(window);
            continue;
        }
        if (msg.message == WM_KEYDOWN && msg.wParam == VK_TAB) {
            SetFocus(GetFocus() == theme && IsWindowEnabled(refresh) ? refresh : theme);
            continue;
        }
        if (msg.message == WM_KEYDOWN && msg.wParam == VK_RETURN && msg.hwnd != window) {
            SendMessage(msg.hwnd, BM_CLICK, 0, 0);
            continue;
        }
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }
    Gdiplus::GdiplusShutdown(token);
    return 0;
}
