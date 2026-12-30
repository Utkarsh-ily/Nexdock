#pragma once
#include <gdiplus.h>
#include <string>

namespace ui {
using namespace Gdiplus;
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
    Text title, hint, api, database;
};
inline Message describe(State state) {
    switch (state) {
    case State::Ready:
        return {L"All systems ready", L"The local API and database are responding fine and as expected.",
                L"Online", L"Ready"};
    case State::Unavailable:
        return {L"Database unavailable", L"Check PostgreSQL and run pnpm db:migrate.", L"Online",
                L"Unavailable"};
    case State::Offline:
        return {L"Control plane offline", L"Start the local API with pnpm dev, and then retry.", L"Offline",
                L"Unknown"};
    case State::Invalid:
        return {L"Unexpected response", L"Check that the local port belongs to Nexdock.", L"Unverified",
                L"Unknown"};
    default:
        return {L"Checking connection", L"Waiting for the local control plane please wait.", L"Checking",
                L"Checking"};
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

// The stack lights reflect the latest probe. No animation loop while idle.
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

inline void dashboard(Graphics &g, float width, float height, State state, Text updated) {
    const auto &c = colors;
    const auto content = describe(state);
    const Color tone = state == State::Ready ? c.accent : state == State::Checking ? c.muted : c.warning;
    g.Clear(c.background);
    Pen rule(c.line);
    g.DrawLine(&rule, 0.f, 70.f, width, 70.f);

    Pen mark(c.accent, 5);
    Point logo[] = {{35, 47}, {35, 24}, {55, 46}, {55, 23}};
    g.DrawLines(&mark, logo, 4);
    label(g, L"Nexdock", {68, 10, 160, 50}, c.text, 22, true);

    float left = (width - (std::min)(width - 64, 900.f)) / 2;
    float w = width - 2 * left;
    float y = 96 + (std::min)((height - 500) * 0.32f, 84.f);
    panel(g, {left, y, w, 174}, c.panel, c.line);
    SolidBrush dot(tone);
    g.FillEllipse(&dot, left + 30, y + 35, 8.f, 8.f);
    label(g, L"CONTROL PLANE", {left + 46, y + 25, 200, 26}, tone, 12, true);
    label(g, content.title, {left + 26, y + 51, w - 224, 56}, c.text, 32, true);
    label(g, content.hint, {left + 28, y + 102, w - 260, 52}, c.muted, 16);
    auto clip = g.Save();
    g.SetClip(RectF(left + w - 230, y + 1, 215, 172));
    stack(g, left + w - 116, y + 105, tone);
    g.Restore(clip);

    y += 196;
    label(g, L"Connection details", {left, y, 245, 32}, c.text, 18, true);
    label(g, updated, {left + w - 244, y, 244, 32}, c.muted, 14, false, StringAlignmentFar);
    y += 44;
    panel(g, {left, y, w, 128}, c.panel, c.line);
    g.DrawLine(&rule, left + 22, y + 64, left + w - 22, y + 64);
    auto row = [&](float rowY, Text name, Text detail, Text status, Color color) {
        label(g, name, {left + 22, rowY, 156, 64}, c.text, 15, true);
        label(g, detail, {left + 185, rowY, 220, 64}, c.muted, 15);
        label(g, status, {left + w - 174, rowY, 150, 64}, color, 15, true, StringAlignmentFar);
    };
    row(y, L"Control API", endpoint, content.api, state == State::Unavailable ? c.accent : tone);
    row(y + 64, L"PostgreSQL", L"Database readiness", content.database,
        state == State::Offline || state == State::Invalid ? c.muted : tone);
}

inline void button(const DRAWITEMSTRUCT &item, float scale) {
    const auto &c = colors;
    Graphics g(item.hDC);
    g.ScaleTransform(scale, scale);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
    g.Clear(c.background);
    float w = item.rcItem.right / scale, h = item.rcItem.bottom / scale;
    bool primary = item.CtlID == 1;
    Color fill = primary ? c.accent : c.panel;
    if (item.itemState & (ODS_SELECTED | ODS_DISABLED))
        fill = c.muted;
    panel(g, {3, 3, w - 6, h - 6}, fill, primary ? fill : c.line, 8);
    wchar_t text[32]{};
    GetWindowText(item.hwndItem, text, 32);
    label(g, text, {0, 0, w, h}, primary ? c.ink : c.text, 14, true, StringAlignmentCenter);
    if (item.itemState & ODS_FOCUS) {
        Pen focus(c.text, 1.5f);
        g.DrawRectangle(&focus, 1.f, 1.f, w - 2, h - 2);
    }
}
} // namespace ui
