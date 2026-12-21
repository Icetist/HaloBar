// What rises over the dock from a widget: the forecast, the load, the clipboard, a folder, a note, the day's events, lists,
// clocks; and the gallery in the dock's editor, where widgets are picked by category, previewed live, sized and set up.
#include "bar.h"
#include "duration.h"

#include <shellapi.h>
#include <shlobj.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "faces_state.h"
#include "glyphs.h"
#include "setui.h"
#include "widgets.h"

int WgToday();
int WgDayShift(int ymd, int days);
std::wstring WgDeg(double c, bool f);
int WgWxIcon(int code, bool day);
const wchar_t* WgWxText(int code);
double WgFrac(int kind);

namespace {

constexpr float kHead = 30; // a panel's title row
constexpr float kRow = 30; // a list's row
constexpr int kListRows = 8;
constexpr int kFileCols = 4;
constexpr float kFileCell = 92, kFileRowH = 84;
constexpr int kGalCols = 3;
constexpr float kCardH = 106, kGalGap = 9, kTabsH = 30, kSelH = 52;
constexpr float kSongW = 170; // the song's switch, beside the search
constexpr float kSplitW = 200; // over apps in the editor: their own widgets or the desktop's

}

namespace {

constexpr float kGripW = 20, kChipW = 64, kLift = 6; // the drag handle, the date chip; how far a held row may float past the list
const Color kLate{0.96f, 0.38f, 0.38f, 1}; // a date that has passed

SYSTEMTIME YmdDay(int ymd) {
    SYSTEMTIME st{};
    st.wYear = (WORD)(ymd / 10000), st.wMonth = (WORD)(ymd / 100 % 100), st.wDay = (WORD)(ymd % 100);
    return st;
}

std::wstring DueText(int due, int today) { // today and tomorrow by name, this week by day, further by date, as astraeus says it
    if (due == today) return L"Today";
    if (due == WgDayShift(today, 1)) return L"Tomorrow";
    if (due == WgDayShift(today, -1)) return L"Yesterday";
    SYSTEMTIME st = YmdDay(due);
    bool soon = due > today && due <= WgDayShift(today, 6);
    wchar_t buf[32] = L"";
    GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, 0, &st, soon ? L"ddd d" : L"d MMM", buf, 32, nullptr);
    return buf;
}

std::wstring WeekDay(int ymd) {
    SYSTEMTIME st = YmdDay(ymd);
    wchar_t buf[16] = L"";
    GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, 0, &st, L"ddd", buf, 16, nullptr);
    return buf;
}

void GripDots(Canvas& c, D2D1_POINT_2F o, Color ink) { // two columns of three dots: it can be picked up
    for (int col = 0; col < 2; ++col)
        for (int row = 0; row < 3; ++row) c.Dot({o.x - 2.5f + col * 5, o.y - 5 + row * 5.0f}, 1.2f, ink);
}

}

bool Bar::TodoDueOn(int y, int m, int d) const {
    int ymd = y * 10000 + m * 100 + d;
    return std::any_of(todos.begin(), todos.end(), [ymd](const Todo& x) { return !x.done && x.due == ymd; });
}

void Bar::DrawTodos(const Theme& t, const D2D1_RECT_F& r) {
    Canvas& c = ui.C();
    int n = (std::min)((int)todos.size(), kListRows - 1);
    if (todoPick >= n) todoPick = -1;
    if (todoHeld >= n) todoHeld = -1;
    int today = WgToday();
    float top = r.top + kHead;
    std::vector<int> order(n);
    for (int i = 0; i < n; ++i) order[i] = i;
    const std::vector<int> asIs = order;
    if (todoHeld >= 0) { // the rest make room where it would land
        int slot = (std::clamp)((int)std::lround((input.mouse.y - todoHeldDy - top) / kRow), 0, n - 1);
        order.erase(std::find(order.begin(), order.end(), todoHeld));
        order.insert(order.begin() + slot, todoHeld);
    }
    int flip = -1, drop = -1;
    auto drawRow = [&](int idx, D2D1_RECT_F rr, bool lifted) {
        Todo& todo = todos[idx];
        float cy = (rr.top + rr.bottom) / 2;
        bool hot = lifted || (todoHeld < 0 && Inside(rr, input.mouse));
        float hov = ui.Smooth(Ui::Id("wg.todo.hov", idx), hot ? 1.0f : 0, 16);
        if (lifted) c.Fill(Inset(rr, -2, 0), 10, t.cardHi), c.Stroke(Inset(rr, -2, 0), 10, t.hairTop, 1);
        else if (hov > 0.01f) c.Fill(rr, 10, t.text.Alpha(0.07f * hov));
        uint32_t gid = Ui::Id("wg.todo.grip", idx);
        Ui::Hit g = lifted ? Ui::Hit{} : ui.Button(gid, {rr.left, rr.top, rr.left + kGripW, rr.bottom});
        GripDots(c, {rr.left + kGripW / 2 + 2, cy}, t.textLow.Mix(t.text, g.hover || lifted ? 0.8f : 0.0f).Alpha(0.3f + 0.7f * hov));
        if (todoHeld < 0 && ui.IsActive(gid) && input.down && std::hypot(input.mouse.x - input.pressPos.x, input.mouse.y - input.pressPos.y) > 4) // picked up
            todoHeld = idx, todoHeldDy = input.pressPos.y - rr.top, todoPick = -1;
        float chipX = rr.right - 6 - kChipW;
        D2D1_POINT_2F o = {rr.left + kGripW + 12, cy};
        D2D1_RECT_F words = {rr.left + kGripW + 26, rr.top, chipX - 6, rr.bottom};
        if (!lifted) {
            Ui::Hit h = ui.Button(Ui::Id("wg.todo", idx), {rr.left + kGripW, rr.top, chipX - 4, rr.bottom});
            if (h.clicked && todoHeld < 0) flip = idx;
            if (input.rclick && Inside(rr, input.mouse)) drop = idx;
        }
        c.Ring(o, 7, todo.done ? t.accent : t.textDim, 1.5f);
        if (todo.done) c.Dot(o, 4.5f, t.accent);
        c.Text(todo.text, words, Weight::Regular, 12.5f, todo.done ? t.textLow : t.text);
        if (todo.done) c.Line({words.left, cy}, {(std::min)(words.right, words.left + TextW(todo.text, Weight::Regular, 12.5f)), cy}, t.textLow, 1);
        D2D1_RECT_F chip = Rect(chipX, cy - 10, kChipW, 20);
        if (todo.due) { // the date, red once it's passed
            Ui::Hit h = lifted ? Ui::Hit{} : ui.Button(Ui::Id("wg.todo.due", idx), chip);
            Color ink = todo.due < today && !todo.done ? kLate : todo.done ? t.textLow : t.accentHi;
            c.Fill(chip, 10, ink.Alpha(h.hover || todoPick == idx ? 0.22f : 0.12f));
            c.Text(DueText(todo.due, today), chip, Weight::Medium, 10.5f, ink, Align::Center);
            if (h.clicked) todoPick = todoPick == idx ? -1 : idx;
        } else if (!lifted && (hov > 0.01f || todoPick == idx)) { // no date yet: a calendar to give it one
            if (w::IconBtn(ui, t, Ui::Id("wg.todo.cal", idx), {chip.right - 12, cy}, 22, glyph::Calendar, 14)) todoPick = todoPick == idx ? -1 : idx;
        }
    };
    float y = top;
    for (int idx : order) {
        D2D1_RECT_F rr = Rect(r.left - 6, y, Width(r) + 12, kRow - 2);
        if (idx != todoHeld) drawRow(idx, rr, false);
        y += kRow;
        if (idx != todoPick || todoHeld >= 0) continue;
        Todo& todo = todos[idx]; // the date picker, under its row
        float x = r.left + kGripW + 20;
        auto pick = [&](int k, const std::wstring& label, int due) {
            float w = TextW(label, Weight::Medium, 11) + 18;
            if (x + w > r.right + 6) return; // what doesn't fit on the panel is left off
            D2D1_RECT_F q = Rect(x, y + 3, w, kRow - 8);
            Ui::Hit h = ui.Button(Ui::Id("wg.todo.pick", k), q);
            bool on = due != 0 && todo.due == due;
            c.Fill(q, Height(q) / 2, on ? t.accent.Alpha(0.3f) : t.text.Alpha(h.hover ? 0.12f : 0.06f));
            c.Text(label, q, Weight::Medium, 11, on || h.hover ? t.text : t.textDim, Align::Center);
            if (h.clicked) todo.due = due, todoPick = -1, SaveLists(), Redraw();
            x += w + 5;
        };
        pick(0, L"Today", today);
        pick(1, L"Tomorrow", WgDayShift(today, 1));
        if (todo.due) pick(8, L"Clear", 0); // early, so the narrow panel never leaves it off
        for (int d = 2; d <= 6; ++d) pick(d, WeekDay(WgDayShift(today, d)), WgDayShift(today, d));
        pick(7, L"Next week", WgDayShift(today, 7));
        y += kRow;
    }
    if (todoHeld >= 0) { // the held one floats under the mouse
        float hy = (std::clamp)(input.mouse.y - todoHeldDy, top - kLift, top + (n - 1) * kRow + kLift);
        drawRow(todoHeld, Rect(r.left - 6, hy, Width(r) + 12, kRow - 2), true);
        ui.Button(Ui::Id("wg.todo.grip", todoHeld), Rect(r.left - 6, hy, kGripW, kRow - 2)); // the press stays with it
        if (!input.down) { // let go: the list takes the new order
            if (order != asIs) {
                std::vector<Todo> next;
                for (int idx : order) next.push_back(todos[idx]);
                for (size_t i = (size_t)n; i < todos.size(); ++i) next.push_back(todos[i]); // any past what the panel shows keep their place
                todos = std::move(next);
                SaveLists();
            }
            todoHeld = -1;
        }
        ui.KeepAlive();
    }
    if (flip >= 0) todos[flip].done = !todos[flip].done, SaveLists(), Redraw();
    if (drop >= 0) {
        todos.erase(todos.begin() + drop), SaveLists(), Redraw();
        if (todoPick == drop) todoPick = -1;
        else if (todoPick > drop) --todoPick;
    }
}

float Bar::WidgetPanelW() const { return wgKind == kWgGallery ? kGalleryW : wgKind == kWgClip ? ClipW() : kWgW; }

float Bar::WidgetRise() const {
    static_assert(!IsFace(kWgGallery), "the gallery can't share a number with a widget");
    if (IsFace(wgKind)) return faces::PanelH(wgKind - kWgFaces, kWgW);
    auto list = [&](size_t n) { return kHead + 14 + (float)(std::max)((size_t)1, (std::min)(n, (size_t)kListRows)) * kRow + 46; };
    switch (wgKind) {
    case kWgGallery: return 0; // it lives in the dock's editor, over the wallpaper: the island doesn't grow for it
    case kWgWeather: return 214;
    case kWgStats: return stats.gpu >= 0 ? kPcRise : kPcRise - kPcGpuH;
    case kWgNet: return kNetRise;
    case kWgBattery: return kBatRise;
    case kWgClip: return ClipRise();
    case kWgFiles:
    case kWgFolder: return kHead + 14 + (float)(std::max)(1, ((int)files.size() + kFileCols - 1) / kFileCols) * kFileRowH + 20;
    case kWgNotes: return 240;
    case kWgTodo: return list(todos.size() + 1) + (todoPick >= 0 ? kRow : 0); // the date picker opens a row under its to-do
    case kWgHabit: return list(habits.size() + 1);
    case kWgCalendar: {
        SYSTEMTIME st;
        GetLocalTime(&st);
        return list(Cals().Day(st.wYear, st.wMonth, st.wDay).size()) + 10;
    }
    case kWgClock: return 196;
    case kWgProgress: return 196;
    case kWgApps: return kHead + 14 + (float)(std::max)(1, (moreN + kFileCols - 1) / kFileCols) * kFileRowH + 20;
    case kWgDrives: return list(drives.size());
    default: return 120;
    }
}

void Bar::DrawWidgetPanel(const Theme& t, ID2D1Geometry* shape) {
    float rise = (std::max)(0.0f, wgSpring.value);
    if (rise < 1 || !shape || wgKind < 0) return;
    Canvas& c = ui.C();
    ID2D1RenderTarget* rt = c.Target();
    float a = anim::Clamp01((rise - 30) / (WidgetRise() - 30));
    if (a <= 0.01f) return;
    rt->PushLayer(D2D1::LayerParameters(pill, shape, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE, D2D1::IdentityMatrix(), a), nullptr);
    float pw = WidgetPanelW();
    D2D1_RECT_F r = {W / 2 - pw / 2 + 18, pill.top + CallH() + 14, W / 2 + pw / 2 - 18, rowTop - 12};
    auto head = [&](const wchar_t* title) { c.TextSp(title, Rect(r.left, r.top, Width(r), 14), Weight::Medium, 10, t.textLow, 1.4f); };
    auto row = [&](uint32_t id, float y) { // a hoverable row the panel's width
        D2D1_RECT_F rr = Rect(r.left - 6, y, Width(r) + 12, kRow - 2);
        Ui::Hit h = ui.Button(id, rr);
        if (h.hover) c.Fill(rr, 10, t.text.Alpha(0.07f));
        return std::pair{rr, h};
    };
    auto field = [&](float y, const wchar_t* hint) { // the line being typed, with its caret
        D2D1_RECT_F f = Rect(r.left - 6, y, Width(r) + 12, kRow);
        c.Fill(f, 10, t.text.Alpha(0.06f));
        bool blink = Caret();
        if (draft.empty()) c.Text(hint, Inset(f, 12, 0), Weight::Regular, 12.5f, t.textLow);
        c.Text(draft + (blink ? L"│" : L""), Inset(f, 12, 0), Weight::Regular, 12.5f, t.text);
    };
    bool closeOnRight = true;
    if (IsFace(wgKind)) {
        bool ran = faces::state::WatchRunning();
        faces::Panel(ui, t, wgKind - kWgFaces, r, faceHost = FaceHost());
        SyncBell(); // the countdown may have been started or stopped in it
        if (ran != faces::state::WatchRunning()) FaceTick();
        closeOnRight = false; // a list's rows take the right click themselves
    }
    switch (wgKind) {
    case kWgWeather: {
        head(L"WEATHER");
        if (!wx.valid) {
            c.Text(Forecast().State() == sys::WxSvc::kCityMissing ? L"City not found. Try another in the dock's editor" : L"Finding the forecast…", Rect(r.left, r.top + 60, Width(r), 18), Weight::Regular, 13, t.textDim, Align::Center);
            break;
        }
        float y = r.top + 24;
        c.Icon(WgWxIcon(wx.code, wx.isDay), {r.left + 26, y + 26}, 44, t.accentHi, true);
        c.Text(WgDeg(wx.tempC, fahrenheit), Rect(r.left + 60, y, 120, 44), Weight::Light, 34, t.text);
        c.Text(WgWxText(wx.code), Rect(r.left + 170, y + 4, Width(r) - 170, 18), Weight::Medium, 13, t.text);
        c.Text(wx.place + L"  ·  H " + WgDeg(wx.highC, fahrenheit) + L"  L " + WgDeg(wx.lowC, fahrenheit), Rect(r.left + 170, y + 24, Width(r) - 170, 16), Weight::Regular, 11.5f, t.textDim);
        y += 64;
        int n = (std::min)(wx.nHours, 6);
        float cw = Width(r) / (float)(std::max)(1, n);
        for (int i = 0; i < n; ++i) { // the next hours
            const sys::WxHour& hr = wx.hours[i];
            float hx = r.left + cw * i + cw / 2;
            wchar_t lab[8];
            swprintf_s(lab, L"%02d:00", hr.hour);
            c.Text(lab, Rect(hx - 30, y, 60, 14), Weight::Regular, 10.5f, t.textDim, Align::Center);
            c.Icon(WgWxIcon(hr.code, hr.day), {hx, y + 28}, 20, t.text, true);
            c.Text(WgDeg(hr.tempC, fahrenheit), Rect(hx - 30, y + 42, 60, 16), Weight::Medium, 12, t.text, Align::Center);
        }
        y += 66;
        c.Line({r.left, y}, {r.right, y}, t.text.Alpha(0.06f), 1);
        int d = (std::min)(wx.nDays, 5);
        float dw = Width(r) / (float)(std::max)(1, d);
        for (int i = 0; i < d; ++i) { // the days after today
            const sys::WxDay& dy = wx.days[i];
            SYSTEMTIME st{(WORD)dy.y, (WORD)dy.m, 0, (WORD)dy.d};
            wchar_t day[16] = {};
            GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, 0, &st, L"ddd", day, 16, nullptr);
            float dx = r.left + dw * i + dw / 2;
            c.Icon(WgWxIcon(dy.code, true), {dx - 20, y + 18}, 16, t.textDim, true);
            c.Text(day, Rect(dx - 8, y + 10, 40, 16), Weight::Medium, 11.5f, t.text);
            c.Text(WgDeg(dy.hiC, fahrenheit) + L" " + WgDeg(dy.loC, fahrenheit), Rect(dx - 30, y + 28, 60, 14), Weight::Regular, 10.5f, t.textDim, Align::Center);
        }
        break;
    }
    case kWgStats:
        head(L"THIS PC");
        DrawPc(t, r);
        break;
    case kWgNet:
        head(L"NETWORK");
        DrawNet(t, r);
        break;
    case kWgBattery:
        head(L"BATTERY");
        DrawBattery(t, r);
        break;
    case kWgClip:
        DrawClip(t, r);
        closeOnRight = false;
        break;
    case kWgFiles:
    case kWgFolder: {
        static const wchar_t* const kNames[] = {L"DOCUMENTS", L"DESKTOP", L"PICTURES", L"MUSIC", L"VIDEOS"};
        head(wgKind == kWgFiles ? L"DOWNLOADS" : kNames[folderPick]);
        if (LabelButton(t, Ui::Id("wg.files.open"), Rect(r.right - 96, r.top - 6, 96, 26), glyph::OpenNew, L"Open") && !filesDir.empty()) { // empty only until the folder's first read lands
            std::wstring dir = filesDir;
            SetPanel(Panel::None);
            ShellExecuteW(nullptr, L"open", dir.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
            break;
        }
        float y = r.top + kHead, gx = (r.left + r.right) / 2 - kFileCols * kFileCell / 2;
        if (files.empty() && filesRead) c.Text(L"Nothing in here yet", Rect(r.left, y + 20, Width(r), 18), Weight::Regular, 12.5f, t.textDim, Align::Center);
        int open = -1, show = -1;
        for (size_t i = 0; i < files.size(); ++i) {
            FileRow& f = files[i];
            D2D1_RECT_F cell = Rect(gx + (i % kFileCols) * kFileCell + 3, y + (i / kFileCols) * kFileRowH, kFileCell - 6, kFileRowH - 6);
            Ui::Hit h = ui.Button(Ui::Id("wg.file", (int)i), cell);
            if (h.hover) c.Fill(cell, 12, t.text.Alpha(0.07f));
            if (!f.icon && f.pixels && ctx) ctx->CreateBitmapFromWicBitmap(f.pixels.Get(), nullptr, &f.icon);
            D2D1_RECT_F ic = Rect((cell.left + cell.right) / 2 - 18, cell.top + 8, 36, 36);
            if (f.icon) c.Pixels(f.icon.Get(), ic, 1);
            else c.Icon(glyph::SysFolder, {(ic.left + ic.right) / 2, (ic.top + ic.bottom) / 2}, 26, t.textDim);
            c.Text(f.name, Rect(cell.left + 4, ic.bottom + 6, Width(cell) - 8, 14), Weight::Regular, 10.5f, t.text, Align::Center);
            if (h.clicked) open = (int)i;
            if (input.rclick && Inside(cell, input.mouse)) show = (int)i;
        }
        if (open >= 0) {
            std::wstring path = files[open].path;
            SetPanel(Panel::None);
            ShellExecuteW(nullptr, L"open", path.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        } else if (show >= 0) { // right click: shown in explorer, selected
            if (PIDLIST_ABSOLUTE pidl = ILCreateFromPathW(files[show].path.c_str())) SHOpenFolderAndSelectItems(pidl, 0, nullptr, 0), ILFree(pidl);
            SetPanel(Panel::None);
        }
        closeOnRight = false;
        break;
    }
    case kWgDrives: { // every drive: how full, open it, eject the removable ones
        head(L"DRIVES");
        float y = r.top + kHead;
        if (drives.empty()) c.Text(drivesBusy ? L"Reading your drives\u2026" : L"No drives found", Rect(r.left, y + 6, Width(r), 18), Weight::Regular, 12.5f, t.textDim, Align::Center);
        int open = -1, eject = -1;
        for (size_t i = 0; i < drives.size() && i < (size_t)kListRows; ++i, y += kRow) {
            const DriveRow& d = drives[i];
            D2D1_RECT_F ej = Rect(r.right - 28, y + 1, 26, kRow - 4);
            Ui::Hit eh = d.removable ? ui.Button(Ui::Id("wg.eject", (int)i), ej) : Ui::Hit{}; // before the row's own: the first button under a press takes it
            auto [rr, h] = row(Ui::Id("wg.drive", (int)i), y);
            float used = d.total ? 1.0f - (float)((double)d.free / (double)d.total) : 0;
            c.Icon(d.removable ? glyph::SysUsb : glyph::SysDrive, {rr.left + 18, (rr.top + rr.bottom) / 2}, 17, used > 0.9f ? Color::Rgb(0xFF6B6B) : t.accentHi);
            std::wstring name = std::wstring(1, d.letter) + L":  " + d.label;
            c.Text(name, Rect(rr.left + 34, rr.top, Width(rr) * 0.5f, Height(rr)), Weight::Medium, 12.5f, t.text);
            wchar_t sz[48];
            swprintf_s(sz, L"%.1f GB free of %.0f GB", d.free / 1073741824.0, d.total / 1073741824.0);
            c.Text(sz, Rect(rr.left, rr.top, Width(rr) - (d.removable ? 40 : 12), Height(rr)), Weight::Regular, 11, t.textDim, Align::Right);
            if (d.removable) {
                c.Fill(ej, 8, t.text.Alpha(eh.hover ? 0.12f : 0.05f));
                c.Icon(glyph::ExpandLess, {(ej.left + ej.right) / 2, (ej.top + ej.bottom) / 2}, 16, eh.hover ? t.accentHi : t.textDim);
            }
            if (eh.clicked) eject = (int)i;
            else if (h.clicked) open = (int)i;
        }
        c.Text(L"Click to open  \u00b7  the arrow ejects", Rect(r.left, r.bottom - 18, Width(r), 14), Weight::Regular, 10.5f, t.textLow, Align::Center);
        if (open >= 0) {
            wchar_t root[] = {drives[(size_t)open].letter, L':', L'\\', 0};
            SetPanel(Panel::None);
            ShellExecuteW(nullptr, L"open", root, nullptr, nullptr, SW_SHOWNORMAL);
        } else if (eject >= 0) {
            Eject(drives[(size_t)eject].letter);
            LoadDrives(); // windows tells us when it's gone, too
        }
        closeOnRight = false;
        break;
    }
    case kWgApps: { // the apps the dock had no room for
        head(L"MORE APPS");
        if (!tasks) break;
        const auto& apps = tasks->Apps();
        float y = r.top + kHead, gx = (r.left + r.right) / 2 - kFileCols * kFileCell / 2;
        int pick = -1, menu = -1;
        for (int i = dockCount; i < (int)apps.size(); ++i) {
            int k = i - dockCount;
            const TaskApp& a = apps[(size_t)i];
            D2D1_RECT_F cell = Rect(gx + (k % kFileCols) * kFileCell + 3, y + (k / kFileCols) * kFileRowH, kFileCell - 6, kFileRowH - 6);
            Ui::Hit h = ui.Button(Ui::Id("wg.more", k), cell);
            if (h.hover) c.Fill(cell, 12, t.text.Alpha(0.07f));
            float mx = (cell.left + cell.right) / 2;
            DrawApp(&a, Rect(mx - 18, cell.top + 8, 36, 36), 1, t, (UINT)std::lround(36 * scale));
            if (!a.wins.empty()) c.Fill(Rect(mx - 4, cell.top + 48, 8, 3), 1.5f, t.text.Alpha(0.45f)); // running, as the dock's dot
            c.Text(a.name, Rect(cell.left + 4, cell.top + 56, Width(cell) - 8, 14), Weight::Regular, 10.5f, t.text, Align::Center);
            if (h.clicked) pick = i;
            if (input.rclick && Inside(cell, input.mouse)) menu = i;
        }
        if (pick >= 0) {
            SetPanel(Panel::None);
            tasks->Click(pick);
        } else if (menu >= 0) { // its menu, as in the dock
            menuApp = apps[(size_t)menu].key;
            PostMessageW(hwnd, WM_APP_MENU, 4, 0);
        }
        closeOnRight = false;
        break;
    }
    case kWgNotes: {
        head(L"NOTE");
        D2D1_RECT_F box = Rect(r.left - 4, r.top + 22, Width(r) + 8, Height(r) - 24);
        c.Fill(box, 12, t.text.Alpha(0.05f));
        std::wstring shown = note + (Caret() ? L"│" : L" "); // a blinking caret at the end
        ComPtr<IDWriteTextLayout> lay;
        if (SUCCEEDED(gfx::DWrite()->CreateTextLayout(shown.c_str(), (UINT32)shown.size(), gfx::TextFmt(Weight::Regular, 13, Align::Left), Width(box) - 20, Height(box) - 16, &lay))) {
            lay->SetWordWrapping(DWRITE_WORD_WRAPPING_WRAP);
            ComPtr<ID2D1SolidColorBrush> ink;
            rt->CreateSolidColorBrush(D2D1::ColorF(t.text.r, t.text.g, t.text.b, t.text.a), &ink);
            if (ink) rt->DrawTextLayout({box.left + 10, box.top + 8}, lay.Get(), ink.Get(), D2D1_DRAW_TEXT_OPTIONS_CLIP);
        }
        if (note.empty()) c.Text(L"Type a note… it's kept between restarts", Rect(box.left + 22, box.top + 8, Width(box) - 30, 18), Weight::Regular, 13, t.textLow);
        break;
    }
    case kWgTodo: {
        head(L"TO-DO");
        DrawTodos(t, r); // drag by the grip, tick, date, delete
        field(r.top + kHead + (float)(std::min)((int)todos.size(), kListRows - 1) * kRow + (todoPick >= 0 ? kRow : 0) + 4, L"Type a to-do and press Enter");
        c.Text(L"Drag to reorder  ·  right click to delete", Rect(r.left, r.bottom - 16, Width(r), 14), Weight::Regular, 10.5f, t.textLow, Align::Center);
        closeOnRight = false;
        break;
    }
    case kWgHabit: {
        head(L"HABITS");
        int today = WgToday(), yesterday = WgDayShift(today, -1);
        float y = r.top + kHead;
        int flip = -1, drop = -1;
        for (size_t i = 0; i < habits.size() && i < (size_t)kListRows - 1; ++i, y += kRow) {
            auto [rr, h] = row(Ui::Id("wg.habit", (int)i), y);
            bool done = habits[i].last == today;
            D2D1_POINT_2F o = {rr.left + 16, (rr.top + rr.bottom) / 2};
            c.Fill(Rect(o.x - 8, o.y - 8, 16, 16), 5, done ? t.accent : t.text.Alpha(0.1f));
            if (done) c.Icon(glyph::Check, o, 13, t.onAccent);
            c.Text(habits[i].name, Rect(rr.left + 32, rr.top, Width(rr) - 120, Height(rr)), Weight::Regular, 12.5f, t.text);
            int streak = habits[i].last >= yesterday ? habits[i].streak : 0; // a missed day breaks it
            c.Text(std::to_wstring(streak) + (streak == 1 ? L" day" : L" days"), Rect(rr.left, rr.top, Width(rr) - 12, Height(rr)), Weight::Semi, 11.5f, streak ? t.accentHi : t.textLow, Align::Right);
            if (h.clicked) flip = (int)i;
            if (input.rclick && Inside(rr, input.mouse)) drop = (int)i;
        }
        field(y + 4, L"Name a new habit and press Enter");
        if (flip >= 0) { // done today, or undone
            Habit& hb = habits[flip];
            if (hb.last == today) hb.streak = (std::max)(0, hb.streak - 1), hb.last = hb.streak ? yesterday : 0;
            else hb.streak = (hb.last == yesterday ? hb.streak : 0) + 1, hb.last = today;
            SaveLists(), Redraw();
        }
        if (drop >= 0) habits.erase(habits.begin() + drop), SaveLists(), Redraw();
        closeOnRight = false;
        break;
    }
    case kWgCalendar: {
        head(L"TODAY");
        SYSTEMTIME st;
        GetLocalTime(&st);
        std::vector<sys::cal::Event> today = Cals().Day(st.wYear, st.wMonth, st.wDay);
        float y = r.top + kHead;
        if (today.empty()) c.Text(L"Nothing on today", Rect(r.left, y + 6, Width(r), 18), Weight::Regular, 12.5f, t.textDim, Align::Center);
        for (size_t i = 0; i < today.size() && i < (size_t)kListRows; ++i, y += kRow) {
            const auto& e = today[i];
            std::wstring when = L"All day";
            if (!e.allDay) {
                ULONGLONG u = ((ULONGLONG)e.start + 11644473600ULL) * 10000000ULL;
                FILETIME f = {(DWORD)u, (DWORD)(u >> 32)};
                SYSTEMTIME utc, loc;
                FileTimeToSystemTime(&f, &utc);
                SystemTimeToTzSpecificLocalTime(nullptr, &utc, &loc);
                wchar_t tm[16] = {};
                GetTimeFormatEx(LOCALE_NAME_USER_DEFAULT, TIME_NOSECONDS, &loc, nullptr, tm, 16);
                when = tm;
            }
            c.Fill(Rect(r.left, y + 7, 3, kRow - 14), 1.5f, t.accent);
            c.Text(when, Rect(r.left + 12, y, 74, kRow), Weight::Semi, 12, t.textDim);
            c.Text(e.title, Rect(r.left + 90, y, Width(r) - 90, kRow), Weight::Regular, 12.5f, t.text);
        }
        if (LabelButton(t, Ui::Id("wg.cal.all"), Rect(r.left + Width(r) / 2 - 60, r.bottom - 30, 120, 26), glyph::Calendar, L"Calendar")) Anchor(anchorX, false), SetPanel(Panel::Calendar);
        break;
    }
    case kWgClock: { // the world's time: a few places
        head(L"WORLD CLOCK");
        struct Zone {
            const wchar_t* key;
            const wchar_t* name;
        };
        static const Zone kZones[] = {{L"UTC", L"UTC"}, {L"GMT Standard Time", L"London"}, {L"Eastern Standard Time", L"New York"}, {L"Tokyo Standard Time", L"Tokyo"}};
        SYSTEMTIME utc;
        GetSystemTime(&utc);
        DYNAMIC_TIME_ZONE_INFORMATION tz{};
        for (DWORD i = 0; EnumDynamicTimeZoneInformation(i, &tz) == ERROR_SUCCESS; ++i)
            for (int z = 0; z < 4; ++z) {
                if (wcscmp(tz.TimeZoneKeyName, kZones[z].key)) continue;
                SYSTEMTIME loc;
                if (!SystemTimeToTzSpecificLocalTimeEx(&tz, &utc, &loc)) continue;
                wchar_t tm[16] = {};
                GetTimeFormatEx(LOCALE_NAME_USER_DEFAULT, TIME_NOSECONDS, &loc, nullptr, tm, 16);
                float ry = r.top + kHead + z * 36;
                c.Text(kZones[z].name, Rect(r.left, ry, 160, 30), Weight::Medium, 13, t.text);
                c.Text(tm, Rect(r.left, ry, Width(r), 30), Weight::Semi, 15, t.accentHi, Align::Right);
            }
        break;
    }
    case kWgProgress: {
        head(L"PROGRESS");
        static const wchar_t* const kNames[] = {L"Today", L"This week", L"This month", L"This year"};
        float y = r.top + kHead + 4;
        for (int i = 0; i < 4; ++i, y += 36) {
            double v = WgFrac(i);
            c.Text(kNames[i], Rect(r.left, y, 140, 16), Weight::Medium, 12.5f, t.text);
            c.Text(std::to_wstring((int)(v * 100)) + L"%", Rect(r.left, y, Width(r), 16), Weight::Semi, 12, t.accentHi, Align::Right);
            D2D1_RECT_F lane = Rect(r.left, y + 20, Width(r), 6);
            c.Fill(lane, 3, t.text.Alpha(0.1f));
            c.Fill(Rect(lane.left, lane.top, (std::max)(6.0f, Width(lane) * (float)v), 6), 3, t.accentHi);
        }
        break;
    }
    }
    if (closeOnRight && ui.RClick(pill) && input.mouse.y < rowTop) SetPanel(Panel::None); // right click closes, as the other panels
    rt->PopLayer();
}

void Bar::DrawCity(const Theme& t, const D2D1_RECT_F& box) {
    constexpr float kClearW = 24, kGap = 4, kIconW = 26, kStateW = 66;
    Canvas& c = ui.C();
    std::wstring city = Forecast().City();
    int state = Forecast().State();
    D2D1_RECT_F f = box;
    if (!city.empty() && !cityTyping) f.right -= kClearW + kGap; // room to clear it
    const wchar_t* said = cityTyping ? L"" : state == sys::WxSvc::kCitySearching ? L"Searching…" : state == sys::WxSvc::kCityMissing ? L"Not found" : L"";
    bool bad = !cityTyping && state == sys::WxSvc::kCityMissing;
    Ui::Hit h = ui.Button(Ui::Id("gal.city"), f);
    ui.Name(L"City", cityTyping ? draftCity : (city.empty() ? std::wstring(L"Automatic") : city) + (*said ? std::wstring(L", ") + said : L""));
    c.Fill(f, 12, t.track.Alpha(0.6f));
    c.Stroke(f, 12, bad ? Color::Rgb(0xFF6B6B) : cityTyping ? t.accent : h.hover ? t.text.Alpha(0.4f) : t.hairTop, 1);
    c.Icon(glyph::Location, {f.left + 14, (f.top + f.bottom) / 2}, 14, cityTyping ? t.accentHi : t.textDim);
    D2D1_RECT_F words = {f.left + kIconW, f.top, f.right - 10, f.bottom};
    if (cityTyping) {
        bool blink = Caret();
        if (draftCity.empty()) c.Text(L"Paris, France, then Enter", Inset(words, 4, 0), Weight::Regular, 11.5f, t.textLow);
        std::wstring shown = draftCity;
        while (!shown.empty() && c.Measure(shown, Weight::Regular, 11.5f) > Width(words) - 6) shown.erase(0, 1); // longer than the field: its end is what's being typed
        c.Text(shown + (blink ? L"│" : L""), words, Weight::Regular, 11.5f, t.text);
    } else {
        if (*said) {
            c.Text(said, words, Weight::Regular, 11, bad ? Color::Rgb(0xFF6B6B) : t.textDim, Align::Right);
            words.right -= kStateW;
        }
        c.Text(city.empty() ? std::wstring(L"Automatic, by IP address") : city, words, Weight::Medium, 11.5f, city.empty() ? t.textDim : t.text);
    }
    if (h.clicked && !cityTyping) {
        cityTyping = true, draftCity = city;
    } else if (!city.empty() && !cityTyping) {
        bool clear = w::IconBtn(ui, t, Ui::Id("gal.city.x"), {box.right - kClearW / 2, (box.top + box.bottom) / 2}, kClearW, glyph::Close, 14);
        ui.Name(L"Find the city automatically");
        if (clear) SetCity({});
    }
}

void Bar::DrawGallery(const Theme& t, const D2D1_RECT_F& r) {
    Canvas& c = ui.C();
    auto chip = [&](uint32_t id, const D2D1_RECT_F& b, const std::wstring& label, bool on, bool can = true) { // a pill choice
        Ui::Hit h = can ? ui.Button(id, b) : Ui::Hit{};
        c.Fill(b, Height(b) / 2, on ? t.accent : t.text.Alpha(h.hover ? 0.12f : 0.07f));
        c.Text(label, b, Weight::Medium, 11.5f, on ? t.onAccent : can ? t.textDim.Mix(t.text, h.hover ? 0.6f : 0) : t.textLow, Align::Center);
        return h.clicked;
    };
    faceHost = FaceHost();
    bool appsTab = editing && studioCtx == 1; // the editor on over apps: whether they keep widgets of their own
    float splitW = appsTab ? kSplitW + 10 : 0;
    D2D1_RECT_F find = Rect(r.left - 6, r.top - 6, Width(r) + 12 - kSongW - 16 - splitW, 26); // typing searches every widget
    if (appsTab) {
        bool flip = false;
        setui::Toggle(ui, t, "gal.split", Rect(find.right + 10, r.top - 6, kSplitW, 26), L"Own widgets over apps", cfg.wgSplit != 0, flip);
        if (flip) {
            if (!cfg.wgSplit && sys::ReadText(L"WidgetLayoutApps").empty()) wgSlotsOther = wgSlots, SaveSet(true), ShareSlots(); // first time: they start as the desktop's
            SetDock(&prefs::Settings::wgSplit, L"WidgetSplit", cfg.wgSplit ? 0 : 1);
        }
    }
    c.Fill(find, 13, t.text.Alpha(0.06f));
    c.Icon(glyph::Search, {find.left + 15, find.top + 13}, 14, t.textDim);
    D2D1_RECT_F words = {find.left + 28, find.top, find.right - 8, find.bottom};
    if (draft.empty()) c.Text(L"Type to search widgets", words, Weight::Regular, 11.5f, t.textLow);
    else c.Text(draft + (Caret() ? L"│" : L""), words, Weight::Regular, 11.5f, t.text);
    bool song = false; // the song is a widget like the rest: whether it shows lives here, beside them
    setui::Toggle(ui, t, "gal.song", Rect(r.right + 6 - kSongW, r.top - 6, kSongW, 26), L"Song in the dock", cfg.song != 0, song);
    if (song) SetDock(&prefs::Settings::song, L"Song", cfg.song ? 0 : 1);

    // the picked widget: its size and its options, or how edit mode works
    float y = r.top + 26;
    D2D1_RECT_F sel = Rect(r.left - 6, y, Width(r) + 12, kSelH - 8);
    c.Fill(sel, 14, t.text.Alpha(0.05f));
    int picked = wgSel >= 0 && wgSel < (int)wgSlots.size() ? wgSlots[wgSel].kind : -1;
    if ((focusTyping && picked != kWgFocus) || (cityTyping && !WxKind(picked))) StopTyping(); // another widget, or none: its field is gone
    if (picked >= 0) {
        WgSlot& s = wgSlots[wgSel];
        const wg::Meta& m = wg::Info(s.kind);
        float x = sel.left + 12, cy = (sel.top + sel.bottom) / 2;
        c.Icon(m.glyph, {x + 10, cy}, 18, t.accentHi, true);
        c.Text(m.name, Rect(x + 26, sel.top, 120, Height(sel)), Weight::Semi, 12.5f, t.text);
        x += 150;
        static const wchar_t* const kSizes[] = {L"S", L"M", L"L"};
        if (s.kind == kWgSpace) { // a space: any width, by steps here or by pulling its edge in the dock
            if (chip(Ui::Id("gal.narrow"), Rect(x, cy - 12, 30, 24), L"−", false, s.size > kSpaceMin)) s.size = (std::max)((int)kSpaceMin, s.size - kSpaceStep), SaveSlots();
            c.Text(std::to_wstring(s.size), Rect(x + 30, cy - 12, 38, 24), Weight::Medium, 11.5f, t.textDim, Align::Center);
            if (chip(Ui::Id("gal.wider"), Rect(x + 68, cy - 12, 30, 24), L"+", false, s.size < kSpaceMax)) s.size = (std::min)((int)kSpaceMax, s.size + kSpaceStep), SaveSlots();
        } else
            for (int z = 0; z < 3; ++z) {
                bool can = (m.sizes >> z) & 1;
                if (chip(Ui::Id("gal.size", z), Rect(x + z * 34, cy - 12, 30, 24), kSizes[z], s.size == z && can, can) && s.size != z) s.size = z, SaveSlots();
            }
        x += 3 * 34 + 14;
        auto opt = [&](const char* id, const std::vector<std::wstring>& labels, int cur, auto set) { // one option: a row of choices
            float ox = x;
            for (size_t i = 0; i < labels.size(); ++i) {
                float w = TextW(labels[i], Weight::Medium, 11.5f) + 18;
                if (chip(Ui::Id(id, (int)i), Rect(ox, cy - 12, w, 24), labels[i], (int)i == cur)) set((int)i);
                ox += w + 5;
            }
        };
        static const int kGoals[] = {6, 8, 10, 12};
        constexpr float kRemoveW = 92; // the button at the far end, with its margin
        if (WxKind(s.kind)) {
            const std::vector<std::wstring> units = {L"°C", L"°F"};
            opt("gal.wx", units, fahrenheit ? 1 : 0, [&](int i) { // on every screen, as it's saved
                prefs::SaveNum(L"WgFahrenheit", i);
                for (Bar* b : Docks()) b->fahrenheit = i == 1, b->Redraw();
            });
            float fx = x;
            for (const std::wstring& l : units) fx += TextW(l, Weight::Medium, 11.5f) + 23; // past the chips, as opt lays them
            constexpr float kCityMinW = 120, kCityMaxW = 260;
            DrawCity(t, Rect(fx, cy - 12, (std::clamp)(sel.right - kRemoveW - 12 - fx, kCityMinW, kCityMaxW), 24));
        } else if (s.kind == kWgFocus) {
            static const struct { int work, rest; } kPairs[] = {{25, 5}, {50, 10}, {90, 15}}; // minutes of focus, then of break
            int cur = -1; // none: lengths that were typed
            std::vector<std::wstring> labels;
            for (int i = 0; i < (int)std::size(kPairs); ++i) {
                labels.push_back(std::to_wstring(kPairs[i].work) + L"/" + std::to_wstring(kPairs[i].rest));
                if (kPairs[i].work == focusMin && kPairs[i].rest == breakMin) cur = i;
            }
            opt("gal.focus", labels, cur, [&](int i) { SetFocusMins(kPairs[i].work, kPairs[i].rest); });
            float fx = x;
            for (const std::wstring& l : labels) fx += TextW(l, Weight::Medium, 11.5f) + 23; // past the chips: their width and gap, as opt lays them
            constexpr float kFocusFieldW = 120;
            D2D1_RECT_F box = Rect(fx, cy - 12, kFocusFieldW, 24);
            Ui::Hit fh = ui.Button(Ui::Id("gal.focus.field"), box);
            ui.Name(cur < 0 ? L"Focus " + std::to_wstring(focusMin) + L" minutes, break " + std::to_wstring(breakMin) : std::wstring(L"Custom focus and break length"));
            int work = 0, rest = 0;
            bool bad = focusTyping && !draftFocus.empty() && !FocusTyped(work, rest);
            c.Fill(box, 12, t.track.Alpha(0.6f));
            c.Stroke(box, 12, bad ? Color::Rgb(0xFF6B6B) : focusTyping ? t.accent : fh.hover ? t.text.Alpha(0.4f) : t.hairTop, 1);
            D2D1_RECT_F words = Inset(box, 10, 0);
            if (focusTyping) {
                c.Text(draftFocus + ((int)(ui.Now() * 2) % 2 == 0 ? L"|" : L""), words, Weight::Regular, 11.5f, t.text);
                ui.KeepAlive(); // the caret blinks
            } else {
                c.Text(cur < 0 ? std::to_wstring(focusMin) + L"/" + std::to_wstring(breakMin) : std::wstring(L"Custom"), words, Weight::Medium, 11.5f, cur < 0 ? t.accentHi : t.textDim);
            }
            if (fh.clicked && !focusTyping) focusTyping = true, draftFocus.clear();
        } else if (s.kind == kWgWater) {
            int cur = 1;
            for (int i = 0; i < 4; ++i) cur = kGoals[i] == waterGoal ? i : cur;
            opt("gal.water", {L"6", L"8", L"10", L"12"}, cur, [&](int i) {
                prefs::SaveNum(L"WgWaterGoal", kGoals[i]);
                for (Bar* b : Docks()) b->waterGoal = kGoals[i], b->Redraw();
            });
        } else if (s.kind == kWgClip) {
            clip::Store& st = clip::History();
            opt("gal.clipview", {L"List", L"Grid"}, st.opt.view, [&](int i) { st.opt.view = i, st.SaveOptions(), Redraw(); });
            if (chip(Ui::Id("gal.clipmore"), Rect(x + 110, cy - 12, 100, 24), L"More options", false)) OpenClip(W / 2, true);
        } else if (s.kind == kWgFolder) {
            opt("gal.folder", {L"Docs", L"Desktop", L"Pics", L"Music", L"Videos"}, folderPick, [&](int i) {
                prefs::SaveNum(L"WgFolder", i);
                for (Bar* b : Docks()) b->folderPick = i, b->Redraw();
            });
        } else if (IsFace(s.kind) && faces::WantsKeys(s.kind - kWgFaces)) {
            if (chip(Ui::Id("gal.faceset"), Rect(x, cy - 12, 70, 24), L"Set up", false)) {
                OpenWidget(s.kind, W / 2);
                return;
            }
        }
        if (s.kind != kWgApps && chip(Ui::Id("gal.remove"), Rect(sel.right - kRemoveW, cy - 12, 80, 24), L"Remove", false)) {
            wgSlots.erase(wgSlots.begin() + wgSel);
            wgSel = -1;
            SaveSlots();
        }
    } else {
        c.Text(L"Click a widget in the dock to size it or set it up  ·  drag to reorder  ·  × to remove", Inset(sel, 14, 0), Weight::Regular, 11.5f, t.textDim, Align::Center);
    }
    y += kSelH;

    // the categories, then every widget in the chosen one as a card with a live preview
    float tx = r.left;
    for (int k = 0; k < wg::kCatCount; ++k) {
        float w = TextW(wg::CatName(k), Weight::Medium, 11.5f) + 15;
        if (chip(Ui::Id("gal.cat", k), Rect(tx, y, w, kTabsH - 6), wg::CatName(k), galleryCat == k)) galleryCat = k, galleryScroll = 0;
        tx += w + 5;
    }
    y += kTabsH + 2;
    D2D1_RECT_F grid = {r.left - 6, y, r.right + 6, r.bottom};
    std::vector<int> kinds;
    auto found = [&](const wg::Meta& m) { // what's typed, anywhere in its name or what it says of itself
        if (draft.empty()) return true;
        auto has = [&](const wchar_t* text) {
            std::wstring hay = text, needle = draft;
            CharLowerBuffW(hay.data(), (DWORD)hay.size());
            CharLowerBuffW(needle.data(), (DWORD)needle.size());
            return hay.find(needle) != std::wstring::npos;
        };
        return has(m.name) || has(m.about);
    };
    for (int k = 0; k < kWgFaces + faces::Count(); ++k) {
        if (k == kWgRetired || k == kWgApps) continue;
        if (IsFace(k) && faces::Info(k - kWgFaces).anotherFace) continue; // the dock has its own, richer one
        if ((!draft.empty() || galleryCat == wg::kCatAll || wg::Info(k).cat == galleryCat) && found(wg::Info(k))) kinds.push_back(k); // a search looks everywhere
    }
    int rows = ((int)kinds.size() + kGalCols - 1) / kGalCols;
    float maxScroll = (std::max)(0.0f, rows * (kCardH + kGalGap) - Height(grid));
    if (float n = ui.Wheel(grid); n != 0) galleryScroll = (std::clamp)(galleryScroll - n * (kCardH + kGalGap) * 0.6f, 0.0f, maxScroll);
    float scroll = ui.Smooth(Ui::Id("gal.scroll"), galleryScroll, 18);
    float cw = (Width(grid) - (kGalCols - 1) * kGalGap) / kGalCols;
    c.PushClip(grid);
    int toggle = -1;
    for (size_t i = 0; i < kinds.size(); ++i) {
        int k = kinds[i];
        float cy = grid.top + (i / kGalCols) * (kCardH + kGalGap) - scroll;
        if (cy + kCardH < grid.top || cy > grid.bottom) continue; // out of view: not drawn, not hit
        D2D1_RECT_F card = Rect(grid.left + (i % kGalCols) * (cw + kGalGap), cy, cw, kCardH);
        const wg::Meta& m = wg::Info(k);
        bool in = HasWg(k) && !Many(k); // dividers and spaces are never "in": each click adds another
        Ui::Hit h = ui.Button(Ui::Id("gal.card", k), card);
        c.Fill(card, 16, t.text.Alpha(h.hover ? 0.09f : 0.05f));
        if (in) c.Stroke(card, 16, t.accent.Alpha(0.8f), 1.5f);
        else c.StrokeV(card, 16, t.hairTop, t.hairBot, 1);
        int size = (m.sizes & 2) ? 1 : 0; // previewed at medium when it comes in it
        float pw = (std::min)(WidgetW(k, size), Width(card) - 20);
        D2D1_RECT_F pv = Rect((card.left + card.right) / 2 - pw / 2, card.top + 10, pw, kIcon);
        c.Fill(pv, TileRadius(), t.bg.Alpha(1).Mix(t.text, 0.04f)); // a sliver of dock under it
        c.PushClip(pv);
        faces::Sampling(!HasWg(k)); // not in the dock, nothing's fetched for it: made-up numbers rather than "Fetching…" forever
        DrawWg(t, k, size, pv, false); // its real face; live data once it's in
        faces::Sampling(false);
        c.PopClip();
        c.Text(m.name, Rect(card.left + 12, pv.bottom + 8, Width(card) - 40, 16), Weight::Semi, 12, t.text);
        c.Text(m.about, Rect(card.left + 12, pv.bottom + 25, Width(card) - 20, 14), Weight::Regular, 10, t.textDim);
        D2D1_POINT_2F o = {card.right - 16, pv.bottom + 16}; // in the dock or not
        c.Dot(o, 8, in ? t.accent : t.text.Alpha(0.1f));
        c.Icon(in ? glyph::Check : glyph::Add, o, 12, in ? t.onAccent : t.textDim);
        if (h.clicked) toggle = k;
    }
    c.PopClip();
    if (toggle >= 0) { // in or out of the dock, at the end of the widgets, at its usual size
        auto it = std::find_if(wgSlots.begin(), wgSlots.end(), [&](const WgSlot& s) { return s.kind == toggle; });
        if (it != wgSlots.end() && !Many(toggle)) wgSlots.erase(it), wgSel = -1;
        else wgSlots.push_back({toggle, toggle == kWgSpace ? kSpaceDef : wg::Info(toggle).defSize}), wgSel = (int)wgSlots.size() - 1;
        SaveSlots();
    }
}
