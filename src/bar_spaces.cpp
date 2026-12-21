// The workspaces in the dock's status: a dot each, the one in front a longer accent pill. They are a tiling manager's while one
// runs, else windows' own virtual desktops, which can be added and closed from here too.
#include "bar.h"

#include <algorithm>
#include <cmath>
#include <cwctype>

#include "glyphs.h"
#include "popmenu.h"

namespace {

constexpr float kDot = 7, kDotOn = 20, kDotGap = 7; // a workspace, the one in front, and between two
constexpr float kPlus = 18, kPlusGap = 6, kPlusIcon = 15; // the new desktop button, and its room after the dots
constexpr int kMostDots = 10; // more than this slide along with the one in front: the dock isn't theirs alone
constexpr float kEmpty = 0.25f, kBusy = 0.5f, kHover = 0.3f; // a dot's ink: nothing on it, windows on it, and what the mouse adds
constexpr float kStrong = 0.35f; // and more of it in high contrast: a faint dot can't be told from the page
constexpr float kTipMax = 300;
constexpr UINT kNew = 1, kAll = 2, kShut = 3;

std::wstring NameOf(const sys::WsState& s, int i) { // a bare number says little on its own
    const std::wstring& n = s.list[(size_t)i].name;
    bool number = !n.empty() && std::all_of(n.begin(), n.end(), [](wchar_t ch) { return iswdigit(ch) != 0; });
    return number ? (s.source == sys::WsState::kDesktops ? L"Desktop " : L"Workspace ") + n : n;
}

}

float Bar::WorkspacesLen() const {
    const sys::WsState& s = Workspaces();
    int n = (std::min)((int)s.list.size(), kMostDots);
    if (n == 0) return 0;
    return 2 * kItemPad + (n - 1) * (kDot + kDotGap) + kDotOn + (s.source == sys::WsState::kDesktops ? kPlusGap + kPlus : 0);
}

void Bar::DrawWorkspaces(const Theme& t, const D2D1_RECT_F& r) {
    const sys::WsState& s = Workspaces();
    int count = (int)s.list.size(), n = (std::min)(count, kMostDots), first = (std::clamp)(s.current - n / 2, 0, count - n);
    if (n == 0) return;
    Canvas& c = ui.C();
    bool vert = Vert(), desktops = s.source == sys::WsState::kDesktops;
    float mid = vert ? (r.left + r.right) / 2 : (r.top + r.bottom) / 2, at = (vert ? r.top : r.left) + kItemPad;
    auto tip = [&](const D2D1_RECT_F& over, const std::wstring& name) {
        D2D1_RECT_F p = TipRect(over, (std::min)(TextW(name, Weight::Medium, 12) + 20, kTipMax));
        c.Fill(p, 12, t.bg.Alpha(1).Mix(t.text, 0.08f));
        c.StrokeV(p, 12, t.hairTop, t.hairBot, 1);
        c.Text(name, Inset(p, 10, 0), Weight::Medium, 12, t.text, Align::Center);
    };
    int pick = -1;
    for (int i = first; i < first + n; ++i) {
        bool here = i == s.current;
        float on = ui.Smooth(Ui::Id("tb.ws.on", i), here ? 1.0f : 0, 14), len = kDot + (kDotOn - kDot) * on;
        D2D1_RECT_F cell = vert ? Rect(r.left, at - kDotGap / 2, Width(r), len + kDotGap) : Rect(at - kDotGap / 2, r.top, len + kDotGap, Height(r)); // the gaps take the mouse too: a dot alone is small
        Ui::Hit h = ui.Button(Ui::Id("tb.ws", i), cell);
        ui.Mark(Ui::Role::Toggle, here);
        ui.Name(NameOf(s, i));
        float hov = ui.Smooth(Ui::Id("tb.ws.hov", i), h.hover ? 1.0f : 0, 18);
        D2D1_RECT_F dot = vert ? Rect(mid - kDot / 2, at, kDot, len) : Rect(at, mid - kDot / 2, len, kDot);
        c.Fill(dot, kDot / 2, t.text.Alpha((std::min)(1.0f, (s.list[(size_t)i].busy ? kBusy : kEmpty) + (theme::Contrast() ? kStrong : 0) + kHover * hov)).Mix(t.accent, on));
        if (h.hover) tip(cell, NameOf(s, i));
        if (h.clicked) pick = i;
        if (desktops && ui.RClick(cell)) wsMenu = i, PostMessageW(hwnd, WM_APP_MENU, kMenuDesk, 0); // its menu, after the frame
        at += len + kDotGap;
    }
    if (float notch = ui.Wheel(r); notch != 0) { // the wheel steps through them, down for the next
        wsWheel = notch * wsWheel < 0 ? notch : wsWheel + notch; // turned back: counted afresh
        int step = (int)wsWheel;
        wsWheel -= (float)step;
        if (step) pick = (std::clamp)(s.current - step, 0, count - 1);
    }
    if (pick >= 0 && pick != s.current) After({.what = Do::Workspace, .button = pick});
    if (!desktops) return; // a tiling manager's are set up in its own file
    float end = (vert ? r.bottom : r.right) - kItemPad - kPlus / 2;
    D2D1_POINT_2F o = vert ? D2D1_POINT_2F{mid, end} : D2D1_POINT_2F{end, mid};
    D2D1_RECT_F plus = Rect(o.x - kPlus / 2 - 2, o.y - kPlus / 2 - 2, kPlus + 4, kPlus + 4);
    if (Module(Ui::Id("tb.ws.add"), plus, false)) After({.what = Do::NewDesktop});
    ui.Name(L"New desktop");
    c.Icon(glyph::Add, o, kPlusIcon, t.textDim);
    if (Inside(plus, input.mouse)) tip(plus, L"New desktop");
}

void Bar::SyncWorkspaces(bool away) {
    bool shows = false;
    for (const Bar* b : Docks()) shows = shows || b->Shows(kModDesks);
    if (shows && !away) return wsWatch.Start(hwnd, WM_APP_WS);
    wsWatch.Stop();
    if (!shows) wsNow = {}; // switched on again: read afresh
}

void Bar::OnWorkspaces() {
    if (!wsWatch.On()) return; // stopped while this was on its way
    sys::WsState now = wsWatch.Snap();
    if (now.source == sys::WsState::kNone) return; // just started again: the old answer stands until the first one
    wsNow = std::move(now);
    for (Bar* b : Docks())
        if (b->Shows(kModDesks) && !b->Hidden()) b->Redraw();
}

void Bar::NewDesktop() { // windows' own shortcut: a new desktop, and straight onto it
    if (Workspaces().source == sys::WsState::kDesktops) Keys({VK_LCONTROL, VK_LWIN, 'D'});
}

void Bar::DesktopMenu() {
    if (Workspaces().source != sys::WsState::kDesktops || wsMenu < 0 || wsMenu >= (int)Workspaces().list.size()) return;
    const std::vector<popmenu::Item> items = {{.id = kNew, .glyph = glyph::Add, .label = L"New desktop", .hint = L"Win+Ctrl+D"},
                                              {.id = kAll, .glyph = glyph::TaskView, .label = L"Task view", .hint = L"Win+Tab"},
                                              popmenu::Sep(),
                                              {.id = kShut, .glyph = glyph::Close, .label = L"Close desktop", .disabled = Workspaces().list.size() < 2, .danger = true}};
    POINT p;
    GetCursorPos(&p);
    int at = wsMenu;
    popmenu::Head head{.title = NameOf(Workspaces(), at), .sub = at == Workspaces().current ? L"You're on it" : L"Another desktop", .glyph = glyph::Desktop};
    UINT pick = popmenu::Pick(hwnd, items, {.at = p, .h = popmenu::Place::Left, .v = popmenu::Place::Auto}, shellNow, scale, &head);
    HWND back = tasks ? tasks->Fore() : nullptr; // the bar never keeps the keyboard
    if (back && back != hwnd && IsWindow(back)) SetForegroundWindow(back);
    const sys::WsState& s = Workspaces(); // the menu ran its own loop: they may have changed meanwhile
    if (pick == kNew) NewDesktop();
    else if (pick == kAll) Keys({VK_LWIN, VK_TAB});
    else if (pick == kShut && s.source == sys::WsState::kDesktops && s.list.size() > 1 && at < (int)s.list.size()) { // windows closes only the one in front: go there first. its windows move next door
        (lead ? lead : this)->wsWatch.Focus(at);
        Keys({VK_LCONTROL, VK_LWIN, VK_F4});
    }
}
