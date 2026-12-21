// The pill that rises out of the dock by itself: a notification, a mixer key, a session that's over. One at a time, the rest wait their turn;
// what it says, its level and its buttons come with it, and which of the two apps shows it is decided here, once for every kind.
#include "bar.h"

#include <shellapi.h>
#include <shlobj.h>

#include <algorithm>

#include "faces_state.h"
#include "glyphs.h"

namespace {

constexpr size_t kPillsMax = 4; // waiting behind the one that shows: more would still be rising minutes later
constexpr float kPillPad = 26, kPillIconR = 15, kPillTextX = 36; // from the pill's end to its icon, the icon's disc, and from there to the words
constexpr float kPillBtnH = 26, kPillBtnPad = 12, kPillBtnGap = 6, kPillBtnMax = 110, kPillBtnEnd = 16; // its buttons, and the room after the last one
constexpr float kPillEnd = 30; // with none: the words keep clear of the round end
constexpr float kLevelH = 4; // the level's track

enum Rank { kRankNews, kRankOwn, kRankAnswer, kRankKey }; // a higher one takes the place of a lower one, which comes back after

int RankOf(PillKind k) {
    switch (k) {
    case PillKind::Mixer:
    case PillKind::Volume: return kRankKey; // the answer to a key press: now or never
    case PillKind::Meeting:
    case PillKind::Alarm: return kRankAnswer; // waits to be answered: no notification pushes it away
    case PillKind::Focus:
    case PillKind::Timer:
    case PillKind::BatteryLow: return kRankOwn;
    default: return kRankNews;
    }
}

bool Waits(PillKind k) { // kept until it has been in sight
    int r = RankOf(k);
    return r == kRankOwn || r == kRankAnswer;
}

bool IsNews(PillKind k) { // what do not disturb keeps back; a timer they set, a key they pressed and a battery about to die still show
    switch (k) {
    case PillKind::Notif:
    case PillKind::Power:
    case PillKind::InUse:
    case PillKind::Download:
    case PillKind::Meeting: return true;
    default: return false;
    }
}

bool IsNotif(PillKind k) { return k == PillKind::Notif; }

int IconOf(PillKind k) {
    switch (k) {
    case PillKind::Mixer: return glyph::Tune;
    case PillKind::Focus:
    case PillKind::Timer: return glyph::Timer;
    case PillKind::Power: return glyph::Bolt;
    case PillKind::BatteryLow: return glyph::BatteryAlert;
    case PillKind::InUse: return glyph::Mic;
    case PillKind::Download: return glyph::Down;
    case PillKind::Volume: return glyph::VolumeUp;
    case PillKind::Meeting: return glyph::Event;
    default: return glyph::Bell;
    }
}

bool IslandShows(PillKind k) { // astraeus runs: its own switch for that kind, with its own defaults
    switch (k) {
    case PillKind::Notif: return true; // it takes ours over while it's up
    case PillKind::Power:
    case PillKind::BatteryLow: return prefs::ReadShared(L"PowerPills", 1) != 0;
    case PillKind::InUse: return prefs::ReadShared(L"InUsePill", 1) != 0;
    case PillKind::Download: return prefs::ReadShared(L"DownloadPill", 0) != 0; // it writes this one on its first run: missing is off
    case PillKind::Meeting: return prefs::ReadShared(L"MeetPill", 1) != 0;
    case PillKind::Volume: return prefs::ReadShared(L"Hud", 0) != 0;
    default: return false; // the dock's own mixer, focus and timers: nobody else knows of them
    }
}

}

bool Bar::PillOurs(PillKind k) const { // reads the registry: from a message, never from a frame
    bool kept = k == PillKind::Timer || k == PillKind::Focus; // rung only once: behind a game it's up unseen, and told as the game ends
    if (moon || (full && !kept)) return false;
    if (IsNews(k) && Quiet()) return false;
    bool keep = cfg.pillsOwn && k != PillKind::Volume; // the volume keys have one owner: astraeus, when it wants them
    return keep || !FindWindowW(L"AstraeusHost", nullptr) || !IslandShows(k);
}

bool Bar::PillsLive() const { return cfg.pills && PillOurs(PillKind::Notif); }

void Bar::RaisePill(DockPill p) {
    pillNow = std::move(p);
    pillUp = true;
    SetTimer(hwnd, kPillTimer, pillNow.ms, nullptr);
}

void Bar::QueuePill(DockPill p) { // behind the ones that matter as much or more
    auto at = std::find_if(pillQueue.begin(), pillQueue.end(), [r = RankOf(p.kind)](const DockPill& q) { return RankOf(q.kind) < r; });
    pillQueue.insert(at, std::move(p));
    if (pillQueue.size() <= kPillsMax) return;
    int least = RankOf(pillQueue.back().kind); // sorted: the last one matters least, and the oldest like it is the stalest
    pillQueue.erase(std::find_if(pillQueue.begin(), pillQueue.end(), [least](const DockPill& q) { return RankOf(q.kind) == least; }));
}

bool Bar::ShowPill(DockPill p) {
    if (lead) return lead->ShowPill(std::move(p)); // one pill for every screen
    if (!PillOurs(p.kind)) return false;
    int rank = RankOf(p.kind);
    if (!p.id.empty()) std::erase_if(pillQueue, [&p](const DockPill& q) { return q.id == p.id; }); // an older word on the same thing
    if (pillUp && !p.id.empty() && p.id == pillNow.id) {
        if (rank == kRankNews && !pillQueue.empty()) pillNow = std::move(p); // its time runs on, or one that keeps changing would never let the next one up
        else RaisePill(std::move(p));
    } else if (!pillUp) {
        RaisePill(std::move(p));
    } else if (int now = RankOf(pillNow.kind); rank > now || rank == kRankKey) {
        DockPill was = std::move(pillNow);
        RaisePill(std::move(p));
        if (now != kRankKey) QueuePill(std::move(was)); // cut short: it comes back
    } else {
        QueuePill(std::move(p));
    }
    Redraw();
    return true;
}

void Bar::NextPill() { // this one is done with; the island folds, or the next one is up
    KillTimer(hwnd, kPillTimer);
    std::erase_if(pillQueue, [this](const DockPill& q) { return q.kind == PillKind::Notif && (q.notif.id <= toggles.notifCleared || notifGone.count(q.notif.id)); }); // seen in the list meanwhile
    if (pillQueue.empty()) {
        pillUp = false; // pillNow stays: its words show while it folds away
    } else {
        DockPill p = std::move(pillQueue.front());
        pillQueue.erase(pillQueue.begin());
        RaisePill(std::move(p));
    }
    Redraw();
}

void Bar::PillDone(const std::wstring& id) {
    if (lead) return lead->PillDone(id);
    if (id.empty()) return;
    std::erase_if(pillQueue, [&id](const DockPill& q) { return q.id == id; });
    if (pillUp && pillNow.id == id) NextPill();
}

void Bar::HushPills(bool notifsOnly) {
    if (lead) return lead->HushPills(notifsOnly); // opened or hushed on another screen: the pills are the main dock's
    auto goes = notifsOnly ? IsNotif : IsNews;
    std::erase_if(pillQueue, [goes](const DockPill& q) { return goes(q.kind); });
    if (pillUp && goes(pillNow.kind)) NextPill();
}

void Bar::OnPillTimer() {
    if (!pillUp) return;
    bool unseen = full || AnyOpen();
    if (!unseen && Inside(CardOnScreen(), input.mouse)) { // read at leisure: it stays while the mouse rests on it
        SetTimer(hwnd, kPillTimer, pillNow.ms, nullptr);
        return;
    }
    if (unseen && Waits(pillNow.kind)) return; // nobody saw it: PillSeen gives it its time once it's in sight
    NextPill();
}

void Bar::PillSeen() {
    if (pillUp && !full && !AnyOpen() && Waits(pillNow.kind)) SetTimer(hwnd, kPillTimer, pillNow.ms, nullptr);
}

void Bar::RiseNotifs(int64_t since) { // the new ones in the list just read, oldest first
    constexpr size_t kAtOnce = 3; // a burst: its last few, the rest are in the list
    constexpr int64_t kFresh = 30LL * 10000000; // 100 ns units. after a game the newest still rises, but not what came before it
    FILETIME ft;
    GetSystemTimeAsFileTime(&ft);
    int64_t now = (int64_t)((uint64_t)ft.dwHighDateTime << 32 | ft.dwLowDateTime);
    std::vector<const sys::Notif*> rise;
    for (const auto& n : notifs)
        if (n.id > since && (n.id == pillSeen || now - n.arrived < kFresh)) rise.push_back(&n);
    std::sort(rise.begin(), rise.end(), [](const sys::Notif* a, const sys::Notif* b) { return a->id > b->id; });
    if (rise.size() > kAtOnce) rise.resize(kAtOnce);
    for (auto it = rise.rbegin(); it != rise.rend(); ++it) {
        const sys::Notif& n = **it;
        ShowPill({.kind = PillKind::Notif, .id = L"notif." + std::to_wstring(n.id), .app = n.app, .title = n.title, .body = n.body.substr(0, n.body.find(L'\n')), .notif = n});
    }
}

void Bar::PillAct(const DockPill& p, int button) { // after the frame that saw the click: the shell can take its time
    if (button == kPillDismiss) return;
    switch (p.kind) {
    case PillKind::Notif: // open what it's about
        sys::OpenNotifApp(p.notif);
        notifGone.insert(p.notif.id); // seen: not offered again
        break;
    case PillKind::Download: // the file, in its folder
        if (p.path.empty()) break;
        if (PIDLIST_ABSOLUTE pidl = ILCreateFromPathW(p.path.c_str())) SHOpenFolderAndSelectItems(pidl, 0, nullptr, 0), ILFree(pidl);
        break;
    case PillKind::Meeting:
        if (button == kPillOpen && p.url.rfind(L"https://", 0) == 0) ShellExecuteW(nullptr, L"open", p.url.c_str(), nullptr, nullptr, SW_SHOWNORMAL); // only its button joins: a stray click on the pill mustn't
        break;
    case PillKind::Timer:
        if (button == kPillAgain) faces::state::TimerStart(), SyncBell();
        break;
    case PillKind::Focus:
        if (button == kPillSkip) FocusNext(true);
        else if (button == kPillStop) FocusStop();
        break;
    default: break; // the rest only had something to say
    }
}

bool Bar::PillButton(const Theme& t, uint32_t id, const D2D1_RECT_F& r, const std::wstring& label, bool main) {
    Canvas& c = ui.C();
    Ui::Hit h = ui.Button(id, r);
    ui.Name(label);
    float hov = ui.Smooth(id + 1, h.hover ? 1.0f : 0, 16);
    c.Fill(r, Height(r) / 2, main ? t.accent.Alpha(0.24f + 0.14f * hov) : t.text.Alpha(0.06f + 0.07f * hov));
    c.Text(label, r, Weight::Medium, 11.5f, main ? t.accentHi : t.textDim.Mix(t.text, 0.4f + 0.6f * hov), Align::Center);
    return h.clicked;
}

void Bar::DrawPeek(const Theme& t, ID2D1Geometry* shape) {
    float h = PeekH();
    if (h < 1 || !shape || pill.right <= pill.left) return;
    Canvas& c = ui.C();
    ID2D1RenderTarget* rt = c.Target();
    float a = anim::Clamp01((h - 16) / (kPeekRise - 16));
    D2D1_RECT_F pr = Rect(pill.left, pill.top + CallH(), Width(pill), h); // under a call strip, if both are up
    const DockPill& p = pillNow;
    std::wstring head = p.app.empty() ? p.title : p.app + L"  \u00b7  " + p.title; // "App  \u00b7  Title", as island's pill
    std::wstring body = p.body.empty() && p.kind == PillKind::Notif ? L"Tap to open" : p.body, after = p.level < 0 ? L"" : body.empty() ? w::Pct(p.level) : body; // with a level, the words sit at its end
    if (a <= 0.01f) return;
    rt->PushLayer(D2D1::LayerParameters(pill, shape, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE, D2D1::IdentityMatrix(), a), nullptr);
    float cy = pr.top + kPeekRise / 2 + 3, x0 = W / 2 - kPeekW / 2 + kPillPad, end = W / 2 + kPeekW / 2 - kPillEnd;
    int hitBtn = kPillBody;
    bool tapped = false;
    if (!p.buttons.empty()) {
        float x1 = W / 2 + kPeekW / 2 - kPillBtnEnd;
        for (int i = (int)(std::min)(p.buttons.size(), DockPill::kButtons) - 1; i >= 0; --i) { // from the right; ahead of the pill itself, so a press on one is its own
            const auto& b = p.buttons[(size_t)i];
            float bw = (std::min)(TextW(b.label, Weight::Medium, 11.5f) + 2 * kPillBtnPad, kPillBtnMax);
            if (PillButton(t, Ui::Id("peek.btn", i), Rect(x1 - bw, cy - kPillBtnH / 2, bw, kPillBtnH), b.label, i == 0)) tapped = true, hitBtn = b.id;
            x1 -= bw + kPillBtnGap;
        }
        end = x1 - kPillBtnGap;
    }
    Ui::Hit hit = ui.Button(Ui::Id("peek"), pr);
    const std::wstring& more = p.level < 0 ? body : after;
    ui.Name(more.empty() ? head : head + L", " + more); // its buttons' words aren't its own
    c.Dot({x0 + 13, cy}, kPillIconR, t.accent.Alpha(0.22f));
    c.Icon(p.icon ? p.icon : IconOf(p.kind), {x0 + 13, cy}, 17, t.accentHi, true);
    float x = x0 + kPillTextX, w = (std::max)(end - x, 0.0f);
    bool one = p.level < 0 && body.empty(); // a single line sits in the middle
    c.Text(head, Rect(x, one ? cy - 9 : cy - 17, w, 18), Weight::Medium, 13, t.text);
    if (p.level >= 0) {
        float aw = (std::min)(TextW(after, Weight::Light, 11) + 2, w / 2), lw = (std::max)(w - aw - 10, 0.0f);
        float k = ui.Smooth(Ui::Id("peek.level"), anim::Clamp01(p.level), 18);
        D2D1_RECT_F track = Rect(x, cy + 8 - kLevelH / 2, lw, kLevelH);
        c.Fill(track, kLevelH / 2, t.text.Alpha(0.12f));
        if (lw * k > 0.5f) c.Fill(Rect(x, track.top, (std::max)(lw * k, kLevelH), kLevelH), kLevelH / 2, t.accent);
        c.Text(after, Rect(x + w - aw, cy + 1, aw, 15), Weight::Light, 11, t.textDim, Align::Right);
    } else if (!one) {
        c.Text(body, Rect(x, cy + 1, w, 15), Weight::Light, 11, t.textDim);
    }
    rt->PopLayer();
    if (!pillUp) return; // folding away: it's been answered
    if (hit.hover) SetTimer(hwnd, kPillTimer, p.ms, nullptr); // and a moment more once the mouse has gone
    if (tapped || hit.clicked) {
        After({.what = Do::Pill, .pill = p, .button = hitBtn});
        NextPill();
    } else if (ui.RClick(pr)) {
        NextPill(); // right click: away with it
    }
}
