// Settings' search, as astraeus': a quiet field in the sheet's head, results in the cards' place while something's typed, and the
// picked card scrolled to and lit for a moment. The keyboard comes and goes as it does for a color's hex.
#include "bar.h"

#include <cmath>

#include "glyphs.h"
#include "setui.h"

namespace {

constexpr float kFindIcon = 15, kFindPad = 12, kFindText = 12.5f, kFindClear = 26; // the glass, the margin before it, the words, the room for its clear button
constexpr float kHitH = 52, kHitGap = 4, kHitR = 14, kHitPad = 16, kHitBar = 3, kHitSide = 96; // a result: its title, the line that matched, where it lives
constexpr size_t kFindMax = 40; // letters: plenty for a setting's name
constexpr double kGlowSec = 1.6; // how long a found card glows

void Lit(Canvas& c, const std::wstring& s, size_t at, size_t len, const D2D1_RECT_F& r, Weight w, float size, Color base, Color lit) { // the match picked out in the accent
    if (at == std::wstring::npos || at >= s.size() || !len) return c.Text(s, r, w, size, base);
    len = (std::min)(len, s.size() - at);
    float x = r.left;
    auto part = [&](const std::wstring& p, Color ink) {
        if (p.empty() || x >= r.right) return;
        c.Text(p, {x, r.top, r.right, r.bottom}, w, size, ink);
        x += c.Measure(p, w, size);
    };
    part(s.substr(0, at), base);
    part(s.substr(at, len), lit);
    part(s.substr(at + len), base);
}

}

bool Bar::AnyDockHas(int kind) {
    return std::any_of(Docks().begin(), Docks().end(), [kind](const Bar* b) { return b->HasWg(kind); });
}

void Bar::BeginFind() {
    if (hexFor == kTypeFind) return;
    if (hexFor >= 0) EndHex(true);
    TakeTyping(kTypeFind);
}

void Bar::SetFindText(const std::wstring& text) {
    findText = text;
    findSel = 0;
    findMouse = input.mouse; // the rows move under a resting mouse: it only picks once it moves
    unsigned hidden = 0; // what this dock's settings don't show
    if (!status.battery) hidden |= setsearch::Bit(setsearch::Spot::Battery);
    if (!cfg.song && !AnyDockHas(kWgMedia)) hidden |= setsearch::Bit(setsearch::Spot::Player);
    if (!AnyDockHas(kWgClip)) hidden |= setsearch::Bit(setsearch::Spot::Clips);
    setsearch::Find(findText, hidden, finds);
    Redraw();
}

void Bar::FindChar(wchar_t ch) {
    constexpr wchar_t kPaste = 0x16, kCtrlBack = 0x7F; // ctrl+v and ctrl+backspace, as characters
    std::wstring s = findText;
    if (ch == VK_RETURN) {
        findPick = !finds.empty();
        return Redraw();
    }
    if (ch == VK_ESCAPE) { // one step back at a time: the words, then the field
        if (s.empty()) return EndHex(false);
        s.clear();
    } else if (ch == VK_BACK) {
        if (!s.empty()) s.pop_back();
    } else if (ch == kCtrlBack) { // the last word
        while (!s.empty() && s.back() == L' ') s.pop_back();
        while (!s.empty() && s.back() != L' ') s.pop_back();
    } else if (ch == kPaste) {
        for (wchar_t p : ClipNow()) {
            if (s.size() >= kFindMax) break;
            if (p >= 32) s += p;
        }
    } else if (ch >= 32 && s.size() < kFindMax) {
        s += ch;
    }
    if (s != findText) SetFindText(s);
}

bool Bar::FindKey(WPARAM vk) { // the arrows go through the results; ctrl+f opens the search when the keyboard is in settings
    if (!setOpen) return false;
    if (hexFor == kTypeFind && (vk == VK_UP || vk == VK_DOWN)) {
        findSel += vk == VK_DOWN ? 1 : -1; // kept in range where they're drawn
        Redraw();
        return true;
    }
    if (panelKeys && hexFor < 0 && vk == 'F' && GetKeyState(VK_CONTROL) < 0) {
        BeginFind();
        return true;
    }
    return false;
}

void Bar::SetFind(const Theme& t, const D2D1_RECT_F& r) { // no box until it's used: a glass and a word
    Canvas& c = ui.C();
    bool typed = !findText.empty(), on = hexFor == kTypeFind;
    float mid = (r.top + r.bottom) / 2, rad = Height(r) / 2;
    Ui::Hit h = ui.Button(Ui::Id("set.find"), {r.left, r.top, typed ? r.right - kFindClear : r.right, r.bottom});
    ui.Name(L"Search settings", findText);
    if (h.clicked) BeginFind();
    else if (on && !typed && input.pressed && !Inside(r, input.mouse)) EndHex(false); // a click elsewhere puts an empty search away
    float hov = ui.Smooth(Ui::Id("set.find", 1), h.hover ? 1.0f : 0, 16), lit = ui.Smooth(Ui::Id("set.find", 2), on ? 1.0f : 0, 18);
    float fill = (std::max)(hov * 0.5f, lit);
    if (fill > 0.002f) c.Fill(r, rad, t.track.Alpha(0.75f * fill));
    if (lit > 0.002f) c.Stroke(r, rad, t.accent.Alpha(0.5f * lit), 1);
    D2D1_POINT_2F lens = {r.left + kFindPad + kFindIcon / 2 - 2, mid};
    c.Icon(glyph::Search, lens, kFindIcon + 2, t.textDim.Mix(t.accentHi, lit));
    float x = lens.x + kFindIcon / 2 + 8, room = r.right - (typed ? kFindClear : 10) - x;
    float wide = typed ? c.Measure(findText, Weight::Regular, kFindText) : 0, slid = (std::max)(0.0f, wide + 2 - room); // longer than the field: its end is what shows
    if (typed) {
        c.PushClip({x, r.top, x + room, r.bottom});
        c.Text(findText, Rect(x - slid, mid - 8, wide + 4, 16), Weight::Regular, kFindText, t.text);
        c.PopClip();
    } else {
        c.Text(on ? L"Search settings" : L"Search", Rect(x, mid - 8, room, 16), Weight::Regular, kFindText, t.textDim);
    }
    if (on && Caret()) c.Line({x + wide - slid + 1, mid - 7}, {x + wide - slid + 1, mid + 7}, t.accentHi, 1.5f);
    if (!typed) return;
    bool clear = w::IconBtn(ui, t, Ui::Id("set.find.x"), {r.right - rad, mid}, Height(r) - 4, glyph::Close, 13);
    ui.Name(L"Clear search");
    if (clear) SetFindText(L""), BeginFind();
}

void Bar::SetHits(const Theme& t, const D2D1_RECT_F& area) { // in place of the cards: best first, the match lit
    Canvas& c = ui.C();
    int fit = (std::max)(1, (int)((Height(area) + kHitGap) / (kHitH + kHitGap))), n = (std::min)((int)finds.size(), fit);
    if (n == 0) {
        findPick = false;
        return c.Text(L"Nothing in settings matches “" + findText + L"”", Rect(area.left, area.top + 36, Width(area), 20), Weight::Light, 13, t.textDim, Align::Center);
    }
    findSel = (std::clamp)(findSel, 0, n - 1);
    bool moved = input.mouse.x != findMouse.x || input.mouse.y != findMouse.y; // the arrows keep their pick under a resting mouse
    findMouse = input.mouse;
    int pick = -1;
    for (int i = 0; i < n; ++i) {
        const setsearch::Hit& f = finds[(size_t)i];
        const setsearch::Card& hitCard = setsearch::At(f.card);
        D2D1_RECT_F row = Rect(area.left, area.top + i * (kHitH + kHitGap), Width(area), kHitH);
        Ui::Hit h = ui.Button(Ui::Id("set.hit", i), row);
        ui.Name(hitCard.title, f.line);
        if (h.hover && moved) findSel = i;
        if (h.clicked) pick = i;
        float on = ui.Smooth(Ui::Id("set.hit.on", i), i == findSel ? 1.0f : 0, 26);
        if (on > 0.002f) {
            c.Fill(row, kHitR, setui::CardFill(t).Alpha(on));
            if (theme::Contrast()) c.Stroke(Inset(row, 1, 1), kHitR, t.accent.Alpha(on), 1); // card and panel are one color there
            c.Fill(Rect(row.left + 7, row.top + 15, kHitBar, kHitH - 30), kHitBar / 2, t.accent.Alpha(on));
        }
        float tx = row.left + kHitPad + 4, tw = Width(row) - 2 * kHitPad - kHitSide;
        Lit(c, hitCard.title, f.inTitle ? f.at : std::wstring::npos, f.len, Rect(tx, row.top + 9, tw, 19), Weight::Medium, 13.5f, t.text, t.accentHi);
        Lit(c, f.line, f.inTitle ? std::wstring::npos : f.at, f.len, Rect(tx, row.top + 29, tw, 16), Weight::Regular, 11.5f, t.textDim, t.accentHi);
        float cy = (row.top + row.bottom) / 2, chev = row.right - kHitPad - 2;
        if (hitCard.advanced) c.Text(L"Advanced", Rect(chev - kHitSide, cy - 8, kHitSide - 14, 16), Weight::Regular, 11, t.textDim, Align::Right);
        Color ink = t.textLow.Mix(t.accentHi, on);
        c.Line({chev - 3, cy - 5}, {chev + 2, cy}, ink, 1.6f);
        c.Line({chev + 2, cy}, {chev - 3, cy + 5}, ink, 1.6f);
    }
    if (findPick) findPick = false, pick = findSel;
    if (pick < 0) return;
    const setsearch::Card& hitCard = setsearch::At(finds[(size_t)pick].card); // the cards come back, gone to that one
    findTo = hitCard.spot, findAdv = hitCard.advanced, findAt = ui.Now();
    ClearFind();
    Redraw();
}

void Bar::ClearFind() {
    if (hexFor == kTypeFind) EndHex(false);
    findText.clear(), findText.shrink_to_fit();
    finds.clear(), finds.shrink_to_fit();
    findPick = false;
}

void Bar::Found(const Theme& t, setsearch::Spot s, const D2D1_RECT_F& r) {
    if (s == findTo) findR = r, findSeen = true;
    if (s != findLit) return;
    float left = 1 - (float)((ui.Now() - findLitAt) / kGlowSec);
    if (left <= 0) {
        findLit = setsearch::Spot::None;
        return;
    }
    ui.KeepAlive(); // bright, then easing away
    ui.C().Stroke(r, 16, t.accent.Alpha(0.85f * left * left), 1.5f);
}
