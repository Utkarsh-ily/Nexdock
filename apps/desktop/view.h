#pragma once
#include <gdiplus.h>
#include <string>
#include "deploy.h"

namespace ui {
using namespace Gdiplus;
using ::Status;
using Text = const wchar_t *;

struct Palette {
    Color background, panel, line, text, muted, accent, warning, ink;
};
const Palette dark = {0xff101417, 0xff191f23, 0xff30393d, 0xfff1f6f7,
                      0xffa4b3ba, 0xff68e7c1, 0xffffbe77, 0xff0b2722};
const Palette light = {0xfff5f7f8, 0xffffffff, 0xffdce4e6, 0xff17252c,
                       0xff586971, 0xff087758, 0xffa34e06, 0xffffffff};
inline Palette colors = dark;

struct Message {
    Text title, hint;
};
inline Message describe(Status state) {
    switch (state) {
    case Status::Empty:
        return {L"Add your first server", L"Save a server address on this PC to get started."};
    case Status::Saved:
        return {L"Server saved", L"Refresh metrics to read usage over SSH from Ubuntu LTS."};
    case Status::NewProfile:
        return {L"Add a server", L"Enter the SSH address below to save another profile."};
    case Status::Duplicate:
        return {L"Already saved", L"This username, host and port are already in your list."};
    case Status::ConfirmRemove:
        return {
            L"Remove this profile?",
            L"Confirm to forget the selected address on this PC. Your server and SSH keys stay unchanged."};
    case Status::Editing:
        return {L"Unsaved changes", L"Save the address before testing the connection."};
    case Status::Invalid:
        return {L"Check the address",
                L"Enter a username, host and optional port from 1 to 65535. Leave out passwords."};
    case Status::Saving:
        return {L"Saving locally", L"Writing your settings to this Windows profile."};
    case Status::Checking:
        return {L"Checking access", L"Waiting for the SSH server to respond."};
    case Status::Refreshing:
        return {L"Reading server usage", L"Sampling CPU for one second and checking RAM and disk space."};
    case Status::Measured:
        return {L"Server usage", L"Refresh for a new snapshot. Each SSH connection closes after sampling."};
    case Status::BadMetrics:
        return {L"Metrics unavailable", L"Check access to /proc and df on Ubuntu LTS, then refresh."};
    case Status::TimedOut:
        return {L"Request timed out", L"Check the network and server load, then try again."};
    case Status::Verified:
        return {L"Connection verified", L"The SSH check succeeded. The test connection is now closed."};
    case Status::Failed:
        return {L"Could not connect", L"Check the server address, trusted host key and Windows SSH agent."};
    case Status::Missing:
        return {L"OpenSSH unavailable",
                L"Enable OpenSSH Client in Windows Optional Features, then try again."};
    case Status::StorageError:
        return {L"Storage unavailable",
                L"Check folder access or changes in another window. Reload discards unsaved edits."};
    default:
        return {L"Opening workspace", L"Loading your local settings."};
    }
}

inline void label(Graphics &g, Text value, RectF box, Color color, float size, bool bold = false,
                  StringAlignment align = StringAlignmentNear) {
    Font font(L"Segoe UI", size, bold ? FontStyleBold : FontStyleRegular, UnitPixel);
    SolidBrush brush(color);
    StringFormat format;
    format.SetAlignment(align);
    format.SetLineAlignment(StringAlignmentCenter);
    g.DrawString(value, -1, &font, box, &format, &brush);
}

inline void panel(Graphics &g, RectF r, Color fill, Color edge, float radius = 14) {
    GraphicsPath shape;
    const float d = 2 * radius, x = r.GetRight() - d, y = r.GetBottom() - d;
    shape.AddArc(r.X, r.Y, d, d, 180, 90);
    shape.AddArc(x, r.Y, d, d, 270, 90);
    shape.AddArc(x, y, d, d, 0, 90);
    shape.AddArc(r.X, y, d, d, 90, 90);
    shape.CloseFigure();
    SolidBrush brush(fill);
    Pen pen(edge);
    g.FillPath(&brush, &shape);
    g.DrawPath(&pen, &shape);
}

// Draw once per paint. No animation timer while idle.
inline void stack(Graphics &g, float x, float y, Color color) {
    auto saved = g.Save();
    g.TranslateTransform(x, y);
    Pen grid(Color(46, color.GetR(), color.GetG(), color.GetB()));
    for (int i = -3; i <= 3; ++i) {
        float offset = float(i * 20);
        g.DrawLine(&grid, -110.f, offset - 46, 110.f, offset + 46);
        g.DrawLine(&grid, 110.f, offset - 46, -110.f, offset + 46);
    }
    SolidBrush base(colors.panel), tint(Color(42, color.GetR(), color.GetG(), color.GetB())), led(color);
    Pen outline(color, 1.6f);
    Point sides[] = {{-62, 0}, {0, -26}, {62, 0}, {62, 13}, {0, 39}, {-62, 13}};
    Point top[] = {{-62, 0}, {0, -26}, {62, 0}, {0, 26}};
    for (int i = 0; i < 3; ++i) {
        g.FillPolygon(&base, sides, 6);
        g.FillPolygon(&tint, top, 4);
        g.DrawPolygon(&outline, sides, 6);
        g.DrawPolygon(&outline, top, 4);
        g.DrawLine(&outline, 0, 26, 0, 39);
        g.FillEllipse(&led, -53, 9, 4, 4);
        g.FillEllipse(&led, -45, 12, 4, 4);
        g.TranslateTransform(0, -24);
    }
    g.Restore(saved);
}

inline float contentLeft(float width) { return (std::max)(32.f, (width - 900.f) / 2); }
inline float contentTop(float height) { return 96 + (std::min)((height - 570) * 0.32f, 84.f); }

struct Readings {
    unsigned values[3]{};
    bool present = false, stale = false;
    std::wstring caption = L"No readings yet";
    inline static constexpr Text names[] = {L"CPU", L"RAM", L"Root disk (/)"};

    std::wstring value(int i) const { return present ? std::to_wstring(values[i]) + L"%" : L"—"; }
    std::wstring summary() const {
        std::wstring text = caption;
        for (int i = 0; present && i < 3; ++i)
            text += std::wstring(L". ") + names[i] + L" " + value(i);
        return text;
    }
};

inline void usage(Graphics &g, float x, float y, float w, Message status, const Readings &data) {
    const auto &c = colors;
    const auto tone = data.stale ? c.warning : c.accent;
    panel(g, {x, y, w, 216}, c.panel, c.line);
    label(g, status.title, {x + 22, y + 12, w - 200, 38}, c.text, 24, true);
    label(g, status.hint, {x + 23, y + 49, w - 205, 42}, c.muted, 14);
    const float column = (w - 100) / 3;
    for (int i = 0; i < 3; ++i) {
        float left = x + 24 + i * (column + 26);
        label(g, Readings::names[i], {left, y + 101, column - 64, 36}, c.muted, 14, true);
        label(g, data.value(i).c_str(), {left, y + 98, column, 38}, c.text, 21, true, StringAlignmentFar);
        SolidBrush track(c.line), fill(tone);
        g.FillRectangle(&track, left, y + 145, column, 5.f);
        if (data.present && data.values[i])
            g.FillRectangle(&fill, left, y + 145, column * data.values[i] / 100.f, 5.f);
    }
    label(g, data.caption.c_str(), {x + 23, y + 165, w - 46, 35}, data.stale ? tone : c.muted, 14,
          data.stale);
}

inline void header(Graphics &g, float width) {
    const auto &c = colors;
    g.Clear(c.background);
    Pen rule(c.line);
    g.DrawLine(&rule, 0.f, 70.f, width, 70.f);
    Pen mark(c.accent, 5);
    Point logo[] = {{35, 47}, {35, 24}, {55, 46}, {55, 23}};
    g.DrawLines(&mark, logo, 4);
    label(g, L"Nexdock", {68, 10, 160, 50}, c.text, 22, true);
}

inline Message buildMessage(builds::State state, bool busy) {
    using State = builds::State;
    if (busy)
        return {L"Contacting GitHub", L"Waiting for the Actions workflow."};
    switch (state) {
    case State::Saved:
        return {L"Saved run", L"Refresh to check this build. No request has been sent since reopening."};
    case State::Unsaved:
        return {L"Run ID not saved", L"Build submitted. Keep this run number and check local storage."};
    case State::Invalid:
        return {L"Check the source", L"Use owner/repo[/folder] and a full 40-character lowercase commit SHA."};
    case State::Missing:
        return {L"GitHub CLI unavailable", L"Install GitHub CLI in Program Files and sign in with gh auth login."};
    case State::Unknown:
        return {L"Status unknown", L"Check GitHub CLI access. Check the latest run before retrying."};
    case State::NoRuns:
        return {L"No runs found", L"No image builds were found on the main branch."};
    case State::Queued:
        return {L"Build requested", L"Refresh to check progress. The workflow runs even if you close Nexdock."};
    case State::Running:
        return {L"Build in progress", L"Refresh for the latest status or open the GitHub log."};
    case State::Succeeded:
        return {L"Image built", L"Open GitHub for logs and the image archive. Artifacts expire after three days."};
    case State::Failed:
        return {L"Build unsuccessful", L"Check the GitHub log for source, Dockerfile or export errors."};
    case State::Cancelled:
        return {L"Build cancelled", L"Check the GitHub log before starting another build."};
    default:
        return {L"Build history", L"Load the most recent image run on Utkarsh-ily/Nexdock."};
    }
}

inline void buildPage(Graphics &g, float width, float height, const builds::Run &run, bool busy,
                      bool sourceFocus, bool revisionFocus) {
    const auto &c = colors;
    const float x = contentLeft(width), w = width - 2 * x, y = contentTop(height);
    label(g, L"Build an image", {x, y - 6, 270, 40}, c.text, 26, true);
    label(g, L"GitHub Actions   /   Linux x64", {x + w - 280, y - 3, 280, 40}, c.muted, 14,
          false, StringAlignmentFar);
    panel(g, {x, y + 47, w, 252}, c.panel, c.line);
    label(g, L"Public GitHub source", {x + 22, y + 58, 200, 28}, c.text, 14, true);
    label(g, L"owner/repo  or  owner/repo/folder", {x + 196, y + 58, w - 218, 28}, c.muted, 14);
    panel(g, {x + 22, y + 91, w - 44, 43}, c.background, sourceFocus ? c.accent : c.line, 7);
    label(g, L"Commit SHA", {x + 22, y + 143, 125, 28}, c.text, 14, true);
    label(g, L"40 lowercase hexadecimal characters", {x + 142, y + 143, w - 164, 28}, c.muted, 14);
    panel(g, {x + 22, y + 176, w - 44, 43}, c.background, revisionFocus ? c.accent : c.line, 7);
    label(g, L"Runs publicly on Utkarsh-ily/Nexdock. No deployment.", {x + 22, y + 228, w - 207, 55},
          c.muted, 14);
    panel(g, {x, y + 316, w, 151}, c.panel, c.line);
    auto message = buildMessage(run.state, busy);
    auto title = std::wstring(message.title);
    if (!run.id.empty())
        title += L"   #" + run.id;
    label(g, title.c_str(), {x + 22, y + 327, w - 44, 35}, c.text, 20, true);
    label(g, message.hint, {x + 22, y + 361, w - 44, 41}, c.muted, 14);
    if (!run.source.empty() && !run.id.empty()) {
        auto name = run.source;
        if (name.size() > 19)
            name = L"…" + name.substr(name.size() - 18);
        label(g, name.c_str(), {x + 22, y + 406, w - 410, 24}, c.text, 13, true);
        label(g, run.revision.substr(0, 12).c_str(), {x + 22, y + 430, w - 410, 24}, c.accent, 13, true);
    }
}

inline Message deploymentMessage(deploy::Code code) {
    using Code = deploy::Code;
    switch (code) {
    case Code::NoBuild: return {L"Choose a successful build", L"Open Builds and refresh a completed image run."};
    case Code::NoTarget: return {L"Choose a saved server", L"Open Servers, select a profile and save any edits."};
    case Code::Checking: return {L"Checking the app", L"Requesting a fresh HTTP response over SSH."};
    case Code::Deploying: return {L"Deploying the image", L"Verifying the artifact, starting the app and checking HTTP."};
    case Code::Invalid: return {L"Check the variables", L"Use unique APP_ names with uppercase letters, digits or underscores. Values need 1–256 printable ASCII characters."};
    case Code::Storage: return {L"Could not save the run", L"Check local storage before deploying."};
    case Code::Artifact: return {L"Image unavailable", L"Check GitHub access and refresh the run. Rebuild expired images."};
    case Code::Ssh: return {L"Status unknown", L"Check SSH trust, the Windows agent and Python 3 on the server."};
    case Code::Timeout: return {L"Request timed out", L"Check status before retrying. The app may have started."};
    case Code::Docker: return {L"Docker unavailable", L"Check Docker Engine 28 or later and access to its local socket."};
    case Code::Image: return {L"Image rejected", L"Rebuild a Linux x64 image with a startup command and no volumes."};
    case Code::Transfer: return {L"Transfer failed", L"Check the network and artifact integrity. Check status before retrying."};
    case Code::Network: return {L"Private network unavailable", L"Check the Docker bridge and available private IPv4 ranges."};
    case Code::Start: return {L"Startup failed", L"Check the server resources and image compatibility."};
    case Code::Inject: return {L"Startup interrupted", L"Check that the image includes /bin/sh, mkfifo, sleep and cat."};
    case Code::Http: return {L"No successful HTTP response", L"Check that the app serves / on port 8080 and returns a 2xx response."};
    case Code::Conflict: return {L"Another release exists", L"The existing app was left in place. Select its build to check it."};
    case Code::Exists: return {L"Run already deployed", L"Variables are unchanged. Check status for the current address."};
    case Code::Absent: return {L"No deployment found", L"This server has no container for the selected source."};
    case Code::Live: return {L"App responded", L"HTTP check passed on the server’s private Docker network."};
    default: return {L"Ready to review", L"Only give values to trusted apps. The app receives them in memory."};
    }
}

inline void deploymentPage(Graphics &g, float width, float height, const builds::Run &run,
                           const std::wstring &target, const deploy::Result &result, HWND *fields) {
    const auto &c = colors;
    const float x = contentLeft(width), w = width - 2 * x, y = contentTop(height);
    label(g, L"Deploy an image", {x, y - 6, 300, 40}, c.text, 26, true);
    label(g, L"Private network   /   Port 8080", {x + w - 275, y - 3, 275, 40}, c.muted, 14,
          false, StringAlignmentFar);
    panel(g, {x, y + 47, w, 252}, c.panel, c.line);
    auto shorten = [](std::wstring value) {
        return value.size() > 41 ? value.substr(0, 19) + L"…" + value.substr(value.size() - 20) : value;
    };
    label(g, L"Server", {x + 22, y + 58, 76, 27}, c.muted, 14);
    label(g, target.empty() ? L"No saved selection" : shorten(target).c_str(),
          {x + 100, y + 58, w - 122, 27}, c.text, 15, true);
    label(g, L"Image", {x + 22, y + 87, 76, 27}, c.muted, 14);
    auto image = run.state == builds::State::Succeeded ? shorten(run.source) + L"   /   " +
                 run.revision.substr(0, 12) : L"No successful run selected";
    label(g, image.c_str(), {x + 100, y + 87, w - 122, 27}, c.text, 14);
    label(g, L"Name   /   APP_ prefix", {x + 22, y + 126, 225, 25}, c.muted, 14, true);
    label(g, L"Value   /   Optional, never saved", {x + 265, y + 126, w - 287, 25}, c.muted, 14, true);
    for (int i = 0; i < 4; ++i)
        panel(g, {x + (i % 2 ? 265 : 22), y + 160 + (i / 2) * 59.f, i % 2 ? w - 287 : 230.f, 43},
              c.background, GetFocus() == fields[i] ? c.accent : c.line, 7);
    panel(g, {x, y + 316, w, 151}, c.panel, c.line);
    auto info = deploymentMessage(result.code);
    auto title = std::wstring(info.title);
    if (!result.address.empty())
        title += L"   /   " + result.address;
    label(g, title.c_str(), {x + 22, y + 327, w - 44, 35}, c.text, 20, true);
    label(g, info.hint, {x + 22, y + 361, w - 44, 41}, c.muted, 14);
    if (run.state == builds::State::Succeeded)
        label(g, (L"Run #" + run.id).c_str(), {x + 22, y + 409, w - 340, 44}, c.accent, 14, true);
}

inline void dashboard(Graphics &g, float width, float height, Status state, bool focused, size_t count,
                      bool selected, const Readings &data) {
    const auto &c = colors;
    const auto content = describe(state);
    const bool warning = state == Status::StorageError || state == Status::Invalid ||
                         state == Status::Duplicate || state == Status::ConfirmRemove ||
                         state == Status::Failed || state == Status::Missing;
    const Color tone = warning ? c.warning : c.accent;
    const float left = contentLeft(width), w = width - 2 * left;
    float y = contentTop(height);
    if (selected) {
        usage(g, left, y, w, content, data);
        y += 42;
    } else {
        panel(g, {left, y, w, 174}, c.panel, c.line);
        SolidBrush dot(tone);
        g.FillEllipse(&dot, left + 30, y + 35, 8.f, 8.f);
        label(g, L"LOCAL WORKSPACE", {left + 46, y + 25, 200, 26}, c.muted, 12, true);
        label(g, content.title, {left + 26, y + 51, w - 224, 56}, c.text, 31, true);
        label(g, content.hint, {left + 28, y + 102, w - 260, 52}, c.muted, 16);
        auto clip = g.Save();
        g.SetClip(RectF(left + w - 230, y + 1, 215, 172));
        stack(g, left + w - 116, y + 105, tone);
        g.Restore(clip);
    }

    label(g, L"Server profiles", {left, y + 196, 245, 32}, c.text, 18, true);
    label(g, L"SSH  /  Key authentication", {left + w - 268, y + 196, 268, 32}, c.muted, 14, false,
          StringAlignmentFar);
    panel(g, {left, y + 240, w, 188}, c.panel, c.line);
    if (count < 2 || !selected)
        label(g,
              selected ? L"1 saved profile"
              : count  ? L"New profile"
                       : L"No profiles saved yet",
              {left + 22, y + 252, w - 303, 50}, c.muted, 16);
    label(g, L"SSH address", {left + 22, y + 310, 160, 32}, c.text, 14, true);
    label(g, L"user@host  or  user@host:port", {left + 148, y + 310, 290, 32}, c.muted, 14);
    panel(g, {left + 22, y + 349, w - 303, 44}, c.background, focused ? c.accent : c.line, 7);
    label(g, L"Port 22 by default. Saving makes no network request.", {left + 22, y + 394, w - 44, 30},
          c.muted, 13);
}

inline void button(const DRAWITEMSTRUCT &item, float scale) {
    const auto &c = colors;
    Graphics g(item.hDC);
    g.ScaleTransform(scale, scale);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
    g.Clear(item.CtlID == 2 || item.CtlID == 11 || item.CtlID == 18 ? c.background : c.panel);
    float w = item.rcItem.right / scale, h = item.rcItem.bottom / scale;
    bool primary = (item.CtlID == 1 || item.CtlID == 10 || item.CtlID == 14 || item.CtlID == 20) &&
                   !(item.itemState & ODS_DISABLED);
    Color fill = primary ? c.accent : c.panel;
    if (item.itemState & ODS_SELECTED)
        fill = c.muted;
    panel(g, {3, 3, w - 6, h - 6}, fill, primary ? fill : c.line, 8);
    wchar_t text[32]{};
    GetWindowText(item.hwndItem, text, 32);
    label(g, text, {0, 0, w, h},
          (item.itemState & ODS_DISABLED) ? c.muted
          : primary                       ? c.ink
                                          : c.text,
          14, true, StringAlignmentCenter);
    if (item.itemState & ODS_FOCUS) {
        Pen focus(c.text, 1.5f);
        g.DrawRectangle(&focus, 1.f, 1.f, w - 2, h - 2);
    }
}
} // namespace ui
