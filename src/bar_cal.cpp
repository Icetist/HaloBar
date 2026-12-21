// The calendar panel's events: the day's agenda under the month, connecting a calendar by copying its private link, and the word before a meeting starts.
#include "bar.h"

#include <shellapi.h>

#include <algorithm>
#include <ctime>

#include "glyphs.h"
#include "holidays.h"
#include "popmenu.h"

namespace {

constexpr int kAgendaRows = 3; // what fits under the month; more shows as a count
constexpr float kAgendaHead = 26, kAgendaRow = 26, kTimeW = 66; // dips; the time column fits "12:45 PM"
constexpr float kJoinW = 46, kJoinH = 20; // a meeting's button at its row's end
constexpr float kMoreW = 60, kConnectW = 130; // kept free after the day's name: "+3 more", or the way to connect a calendar
constexpr int64_t kMeetLeadSec = 5 * 60, kMeetLateSec = 5 * 60; // told this long before it starts, and still told this long after: a game or the pc's sleep was in the way
constexpr UINT kMeetMs = 30000; // up long enough to finish a sentence and join; its row in the agenda has the button after that
constexpr UINT kMeetSlackMs = 1000; // windows may batch it with other wakeups

SYSTEMTIME LocalOf(int64_t unix) {
    ULARGE_INTEGER u;
    u.QuadPart = (ULONGLONG)(unix + 11644473600LL) * 10000000ULL; // unix seconds to filetime
    FILETIME ft{u.LowPart, u.HighPart};
    SYSTEMTIME utc{}, loc{};
    FileTimeToSystemTime(&ft, &utc);
    SystemTimeToTzSpecificLocalTimeEx(nullptr, &utc, &loc); // the ex form applies the dst rule of that date, not today's
    return loc;
}

std::wstring TimeText(int64_t unix, int clock24) { // as the bar's own clock
    SYSTEMTIME st = LocalOf(unix);
    const wchar_t* fmt = clock24 == 1 ? L"HH:mm" : clock24 == 0 ? L"h:mm tt" : nullptr; // a null format uses the region's own
    wchar_t buf[32] = {};
    GetTimeFormatEx(LOCALE_NAME_USER_DEFAULT, TIME_NOSECONDS, &st, fmt, buf, 32);
    return buf;
}

std::wstring MeetId(int64_t start, const std::wstring& title) { return L"meet." + std::to_wstring(start) + L"." + title; }

LONGLONG DayNumber(const SYSTEMTIME& st) { // whole days, for "today" and "tomorrow"
    SYSTEMTIME d = st;
    d.wHour = d.wMinute = d.wSecond = d.wMilliseconds = 0; // midnight, so two times on one day give one number
    FILETIME ft;
    SystemTimeToFileTime(&d, &ft);
    return (LONGLONG)(((ULONGLONG)ft.dwHighDateTime << 32 | ft.dwLowDateTime) / (86400ULL * 10000000ULL));
}

std::wstring DayName(int y, int m, int d) { // "Today", "Tomorrow", or the date in the user's own words
    SYSTEMTIME now;
    GetLocalTime(&now);
    SYSTEMTIME st{};
    st.wYear = (WORD)y, st.wMonth = (WORD)m, st.wDay = (WORD)d;
    LONGLONG diff = DayNumber(st) - DayNumber(now);
    if (diff == 0) return L"Today";
    if (diff == 1) return L"Tomorrow";
    if (diff == -1) return L"Yesterday";
    FILETIME ft;
    SystemTimeToFileTime(&st, &ft);
    FileTimeToSystemTime(&ft, &st); // fills in the weekday
    wchar_t buf[64] = {};
    GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, 0, &st, L"ddd d MMM", buf, 64, nullptr); // short day and month names in the user's language
    return buf;
}

std::wstring Host(const std::wstring& url) { // which calendar it is, without showing the private part of its link
    size_t b = url.find(L"://"), cal = url.find(L"/ical/");
    if (cal != std::wstring::npos) { // google: the calendar's own address, e.g. someone@gmail.com
        size_t s = cal + 6, e = url.find(L'/', s);
        std::wstring id = url.substr(s, e == std::wstring::npos ? std::wstring::npos : e - s);
        for (size_t at; (at = id.find(L"%40")) != std::wstring::npos;) id.replace(at, 3, L"@"); // the link carries the @ url-encoded
        return id.size() > 40 ? id.substr(0, 37) + L"..." : id; // shared calendars have long random ids
    }
    b = b == std::wstring::npos ? 0 : b + 3;
    return url.substr(b, url.find(L'/', b) - b); // anything else: just its host, the path is the secret
}

constexpr int kClipTries = 10;
constexpr DWORD kClipWaitMs = 20;

std::wstring ClipText(HWND owner) {
    std::wstring text;
    if (!IsClipboardFormatAvailable(CF_UNICODETEXT)) return text;
    bool open = false;
    for (int i = 0; i < kClipTries && !(open = OpenClipboard(owner) != FALSE); ++i) Sleep(kClipWaitMs); // the app that just copied, or clipboard history, can hold it a moment
    if (!open) return text;
    if (HANDLE h = GetClipboardData(CF_UNICODETEXT)) {
        if (const wchar_t* p = static_cast<const wchar_t*>(GlobalLock(h))) {
            text.assign(p, wcsnlen(p, 4096)); // a link is short; a huge copy is not one
            GlobalUnlock(h);
        }
    }
    CloseClipboard(); // promptly: other apps can't touch the clipboard while it's open
    return text;
}

}

void Bar::StartCalWait(bool openGoogle) {
    if (!calWaiting && !clipListening) AddClipboardFormatListener(hwnd); // the link the user copies next, from any app, is the one
    calWaiting = true;
    SetTimer(hwnd, kCalWaitTimer, kCalWaitMs, nullptr); // gives up after a while, so the listener doesn't linger
    if (openGoogle) ShellExecuteW(nullptr, L"open", sys::cal::Calendars::GoogleSettings(), nullptr, nullptr, SW_SHOWNORMAL); // the settings page that shows the secret link
    OnClipboard(); // it may already be copied
    Redraw();
}

void Bar::StopCalWait() {
    if (!calWaiting) return;
    if (!clipListening) RemoveClipboardFormatListener(hwnd); // stop hearing every copy once there's nothing to wait for, unless the clipboard widget listens
    KillTimer(hwnd, kCalWaitTimer);
    calWaiting = false;
}

void Bar::OnClipboard() {
    if (!calWaiting) return;
    std::wstring text = ClipText(hwnd);
    if (!sys::cal::Calendars::LooksLikeCalendar(text) || !Cals().Add(text, CalsTo(), WM_APP_CAL)) return; // anything else copied meanwhile is left alone
    StopCalWait();
    SetPanel(Panel::Calendar); // connected: the calendar rises to show it, its events arriving a moment later
}

void Bar::CalMenu() { // what's connected, to add another or let one go
    auto links = Cals().Links();
    constexpr UINT kAddGoogle = 1, kAddAny = 2, kRemove = 100; // remove ids are kRemove + index, 0 means dismissed
    std::vector<popmenu::Item> items;
    if (!links.empty()) items.push_back(popmenu::Section(L"Remove a calendar"));
    for (size_t i = 0; i < links.size() && i < 50; ++i) items.push_back({.id = kRemove + (UINT)i, .glyph = glyph::Delete, .label = L"Remove " + links[i].name, .hint = Host(links[i].url), .danger = true});
    if (!links.empty()) items.push_back(popmenu::Sep());
    items.push_back({.id = kAddGoogle, .glyph = glyph::Calendar, .label = L"Connect Google Calendar"});
    items.push_back({.id = kAddAny, .glyph = glyph::Link, .label = L"Connect from a copied link", .hint = L"Outlook, iCloud..."});
    POINT p;
    GetCursorPos(&p);
    popmenu::Head head{.title = L"Calendars", .sub = links.empty() ? L"None connected" : links.size() == 1 ? L"1 connected" : std::to_wstring(links.size()) + L" connected", .glyph = glyph::Calendar};
    UINT pick = popmenu::Pick(hwnd, items, {.at = p, .h = popmenu::Place::Left, .v = popmenu::Place::Above}, shellNow, scale, &head); // grows up from the bar
    HWND back = tasks ? tasks->Fore() : nullptr; // the bar never keeps the keyboard
    if (back && back != hwnd && IsWindow(back)) SetForegroundWindow(back);
    if (pick == kAddGoogle) StartCalWait(true);
    else if (pick == kAddAny) StartCalWait(false);
    else if (pick >= kRemove && pick - kRemove < links.size()) Cals().Remove(pick - kRemove, CalsTo(), WM_APP_CAL);
    Redraw();
}

void Bar::DrawAgenda(const Theme& t, const D2D1_RECT_F& r, int y, int m, int d) { // the picked day's events, or how to connect a calendar
    Canvas& c = ui.C();
    int ymd = y * 10000 + m * 100 + d;
    std::vector<int> due; // the to-dos dated that day, done or not: a tick here counts
    for (int i = 0; i < (int)todos.size(); ++i)
        if (todos[i].due == ymd) due.push_back(i);
    const bool linked = Cals().Linked();
    const wchar_t* feast = Holiday(y, m, d);
    std::wstring day = DayName(y, m, d);
    if (feast) { // a holiday: named beside the day, or instead of it where both don't fit
        std::wstring both = day + L"  \u00b7  " + feast;
        day = TextW(both, Weight::Semi, 12) < Width(r) - (linked ? 66 + kMoreW : kConnectW + 8) ? both : std::wstring(feast);
    }
    if (!linked && due.empty()) { // nothing connected yet: the empty state teaches how
        if (feast) c.Text(day, Rect(r.left + 4, r.top, Width(r) - 8, kAgendaHead - 6), Weight::Semi, 12, t.accentHi);
        float cy = r.top + Height(r) / 2;
        if (calWaiting) {
            c.Text(L"Copy the “Secret address in iCal format”", Rect(r.left + 4, cy - 26, Width(r) - 8, 18), Weight::Medium, 12, t.text, Align::Center);
            c.Text(L"It connects on its own. Any calendar link works.", Rect(r.left + 4, cy - 6, Width(r) - 8, 16), Weight::Regular, 11, t.textDim, Align::Center);
            D2D1_RECT_F cancel = Rect(r.left + Width(r) / 2 - 40, cy + 14, 80, 22);
            if (ui.Button(Ui::Id("cal.wait.x"), cancel).clicked) StopCalWait(), Redraw();
            c.Text(L"Cancel", cancel, Weight::Medium, 11, t.accentHi, Align::Center);
            return;
        }
        D2D1_RECT_F btn = Rect(r.left + Width(r) / 2 - 110, cy - 22, 220, 34);
        uint32_t id = Ui::Id("cal.connect");
        Ui::Hit h = ui.Button(id, btn);
        float hov = ui.Smooth(id + 1, h.hover ? 1.0f : 0, 16);
        c.Fill(btn, 17, t.accent.Alpha(0.22f + 0.14f * hov));
        c.Icon(glyph::Calendar, {btn.left + 24, (btn.top + btn.bottom) / 2}, 17, t.accentHi);
        c.Text(L"Connect Google Calendar", Rect(btn.left + 40, btn.top, Width(btn) - 46, Height(btn)), Weight::Medium, 12, t.text);
        c.Text(L"Outlook, iCloud or any calendar link: right-click", Rect(r.left + 4, btn.bottom + 6, Width(r) - 8, 16), Weight::Regular, 10.5f, t.textLow, Align::Center);
        if (h.clicked) StartCalWait(true); // opens google's settings and listens for the copy
        if (ui.RClick(btn)) PostMessageW(hwnd, WM_APP_CALMENU, 0, 0); // menus run their own loop, so not from inside the frame
        return;
    }
    auto events = linked ? Cals().Day(y, m, d) : std::vector<sys::cal::Event>{};
    size_t total = events.size() + due.size();
    D2D1_RECT_F headR = Rect(r.left + 4, r.top, Width(r) - 66, kAgendaHead - 6);
    c.Text(day, headR, Weight::Semi, 12, feast ? t.accentHi : t.text);
    if (total > (size_t)kAgendaRows) c.Text(L"+" + std::to_wstring(total - kAgendaRows) + L" more", headR, Weight::Medium, 11, t.textDim, Align::Right);
    if (linked) {
        if (w::IconBtn(ui, t, Ui::Id("cal.new"), {r.right - 40, r.top + 9}, 24, glyph::Add, 17)) // google's own new-event page: saved there, it's in the account and shows here on the next sync
            ShellExecuteW(nullptr, L"open", sys::cal::Calendars::NewEventUrl(y, m, d).c_str(), nullptr, nullptr, SW_SHOWNORMAL), SetPanel(Panel::None);
        if (w::IconBtn(ui, t, Ui::Id("cal.links"), {r.right - 12, r.top + 9}, 24, glyph::Link, 15)) PostMessageW(hwnd, WM_APP_CALMENU, 0, 0); // connect another, or remove one
    } else { // only to-dos here: connecting stays one click away
        D2D1_RECT_F link = Rect(r.right - kConnectW, r.top, kConnectW - 4, kAgendaHead - 6);
        Ui::Hit h = ui.Button(Ui::Id("cal.connect.small"), link);
        c.Text(L"Connect a calendar", link, Weight::Medium, 11, h.hover ? t.accentHi : t.textDim, Align::Right);
        if (h.clicked) StartCalWait(true);
    }
    float ry = r.top + kAgendaHead;
    if (total == 0) {
        c.Text(Cals().Busy() ? L"Syncing…" : L"Nothing on", Rect(r.left + 4, ry, Width(r) - 8, kAgendaRow), Weight::Regular, 12, t.textDim);
        return;
    }
    size_t rows = 0;
    for (int i : due) { // the day's to-dos, a box to tick each
        if (rows++ >= (size_t)kAgendaRows) break;
        Todo& todo = todos[i];
        D2D1_RECT_F rowR = Rect(r.left, ry, Width(r), kAgendaRow);
        Ui::Hit h = ui.Button(Ui::Id("cal.todo", i), rowR);
        D2D1_POINT_2F o = {r.left + 12, ry + kAgendaRow / 2};
        c.Ring(o, 6, todo.done ? t.accent : t.textDim.Mix(t.text, h.hover ? 0.6f : 0.0f), 1.5f);
        if (todo.done) c.Dot(o, 3.8f, t.accent);
        c.Text(todo.text, Rect(r.left + 12 + kTimeW, ry, Width(r) - 16 - kTimeW, kAgendaRow), Weight::Medium, 12, todo.done ? t.textLow : t.text);
        c.Text(L"To-do", Rect(r.left + 24, ry, kTimeW - 12, kAgendaRow), Weight::Medium, 11.5f, t.textDim);
        if (h.clicked) todo.done = !todo.done, SaveLists(), Redraw();
        ry += kAgendaRow;
    }
    for (size_t i = 0; i < events.size() && rows < (size_t)kAgendaRows; ++i, ++rows, ry += kAgendaRow) {
        const auto& e = events[i];
        std::wstring when = e.allDay ? std::wstring(L"All day") : TimeText(e.start, cfg.clock24), title = e.title.empty() ? std::wstring(L"(No title)") : e.title;
        float joinW = e.link.empty() ? 0 : kJoinW + 6;
        c.Fill(Rect(r.left + 2, ry + 6, 3, kAgendaRow - 12), 1.5f, t.accent);
        c.Text(when, Rect(r.left + 12, ry, kTimeW, kAgendaRow), Weight::Medium, 11.5f, t.accentHi);
        c.Text(title, Rect(r.left + 12 + kTimeW, ry, Width(r) - 16 - kTimeW - joinW, kAgendaRow), Weight::Medium, 12, t.text);
        if (joinW == 0) continue;
        bool join = PillButton(t, Ui::Id("cal.join", (int)i), Rect(r.right - kJoinW, ry + (kAgendaRow - kJoinH) / 2, kJoinW, kJoinH), L"Join", true);
        ui.Name(L"Join " + title); // several can show: each says which
        if (join) After({.what = Do::Open, .key = e.link}), SetPanel(Panel::None);
    }
}

// ---- meeting reminders ----

void Bar::SyncCals(int maxAge) { Cals().Sync(CalsTo(), WM_APP_CAL, maxAge); }

void Bar::OnCals(bool again) {
    if (again) SyncCals(0); // a link came in while the last fetch ran: fetched now
    for (Bar* b : Docks())
        if (!b->Hidden() && (b->calOpen || b->HasWg(kWgCalendar) || (b->wgOpen && b->wgKind == kWgCalendar))) b->Redraw();
    OnMeet(false); // not fetched again from here: offline, every failed fetch would start the next
}

void Bar::OnMeet(bool fetch) {
    if (lead) return lead->OnMeet(fetch); // one reminder for every screen
    KillTimer(hwnd, kMeetTimer);
    const int64_t now = (int64_t)std::time(nullptr);
    if (meetTold > now + kMeetLeadSec) meetTold = 0; // told by a clock that was ahead: it would silence everything until then
    auto over = [now](const std::pair<int64_t, std::wstring>& m) { return now > m.first + kMeetLateSec; };
    for (const auto& m : meetSaid)
        if (!cfg.meetPill || over(m)) PillDone(MeetId(m.first, m.second)); // switched off, or well under way while a game or a panel covered its pill
    std::erase_if(meetSaid, over);
    if (full || !cfg.meetPill) return; // a pill would be dropped behind a game: SyncLive asks again as the dock comes back
    if (fetch && Cals().Linked() && PillOurs(PillKind::Meeting)) SyncCals(sys::cal::Calendars::kEvery); // kept fresh only by the app that reminds
    int64_t next = now + sys::cal::Calendars::kEvery; // looked at this often anyway: a change to sync, a game added to the calendar
    for (const auto& e : Cals().Upcoming(now - kMeetLateSec, next + kMeetLeadSec)) {
        if (e.start - kMeetLeadSec > now) { // soonest first: the rest are later still
            next = (std::min)(next, e.start - kMeetLeadSec);
            break;
        }
        std::pair<int64_t, std::wstring> key{e.start, e.title};
        if (e.start <= meetTold || std::find(meetSaid.begin(), meetSaid.end(), key) != meetSaid.end()) continue;
        meetSaid.push_back(std::move(key));
        prefs::SaveNum(L"MeetSaid", (int)(uint32_t)e.start); // only the time: the dock can restart in between, for a screen or an update
        RemindMeet(e, now);
    }
    for (const auto& m : meetSaid) next = (std::min)(next, m.first + kMeetLateSec + 1); // its pill, if still waiting, goes then
    SetCoalescableTimer(hwnd, kMeetTimer, (UINT)(std::max)(next - now, (int64_t)1) * 1000, nullptr, kMeetSlackMs);
}

void Bar::RemindMeet(const sys::cal::Event& e, int64_t now) { // do not disturb lets it pass, and so do we where astraeus says it
    DockPill p;
    p.kind = PillKind::Meeting;
    p.id = MeetId(e.start, e.title);
    p.title = e.title.empty() ? L"Meeting" : e.title;
    p.body = (e.start > now ? L"Starts at " : L"Started at ") + TimeText(e.start, cfg.clock24);
    if (e.link.empty() && !e.where.empty()) p.body += L"  \u00b7  " + e.where; // with a link, the place is mostly that link
    if (!e.link.empty()) p.buttons.push_back({L"Join", kPillOpen});
    p.buttons.push_back({L"Dismiss", kPillDismiss});
    p.ms = kMeetMs;
    p.url = e.link;
    ShowPill(std::move(p));
}

void Bar::LoadMeetSaid() { meetTold = (uint32_t)prefs::ReadNum(L"MeetSaid", 0); }

std::wstring Bar::ClipNow() const { return ClipText(hwnd); }
