// What the pc tells the dock by itself: plugged in, unplugged and running low, an app with the microphone or the camera, a browser's
// download, the volume and the brightness. Windows says when each changes, so nothing polls; the main dock listens for every screen,
// and stops behind a game for all but the level.
#include "bar.h"

#include <shellapi.h>
#include <shlobj.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>
#include <thread>

#include "glyphs.h"

std::wstring WgRate(double bps);

namespace {

constexpr GUID kAcdc = {0x5d3e9a59, 0xe9d5, 0x4b00, {0xa6, 0xbd, 0xff, 0x34, 0xff, 0x51, 0x65, 0x48}}; // GUID_ACDC_POWER_SOURCE, without initguid
constexpr GUID kBatPct = {0xa7ad8041, 0xb45a, 0x4cae, {0x87, 0xa3, 0xee, 0xcb, 0xb4, 0x68, 0xa9, 0xe1}}; // GUID_BATTERY_PERCENTAGE_REMAINING
constexpr UINT kLowMs = 12000; // running low: up long enough to find the charger by
constexpr int kLowSpare = 3; // percent over the low level: charged since it warned, not just wavering
constexpr wchar_t kPowerPill[] = L"power", kInUsePill[] = L"inuse", kLevelPill[] = L"level"; // each kind's newest word takes the last one's place
constexpr UINT kLevelMs = 1600; // the volume or the brightness: gone soon after the last press, as astraeus' own
constexpr float kVolStep = 0.02f; // a press, as windows' own volume keys
constexpr ULONGLONG kOwnVolMs = 300, kOwnBrightMs = 1500; // a change of ours comes back within this; the brightness is set on a worker, which takes its time
constexpr float kBatTop = 24, kBatHead = 60, kBatRow = 24; // the panel's title, the level with its words, one figure
constexpr float kBatIcon = 44, kBatPctX = 60, kBatWordsX = 170; // the level's icon, its number, and the words beside them
constexpr float kBatBtnW = 140, kBatBtnH = 30;
constexpr double kGb = 1024.0 * 1024 * 1024, kMb = 1024.0 * 1024, kKb = 1024.0;

std::wstring Span(int secs) { // "3 h 12 min"; empty when it's unknown or not a whole minute
    if (secs < 60) return L"";
    int h = secs / 3600, m = secs / 60 % 60;
    return (h ? std::to_wstring(h) + L" h " : L"") + std::to_wstring(m) + L" min";
}

std::wstring Left(int secs) {
    std::wstring s = Span(secs);
    return s.empty() ? s : L"about " + s + L" left";
}

std::wstring Came(double bytes) {
    wchar_t b[24];
    if (bytes >= kGb) swprintf_s(b, L"%.2f GB", bytes / kGb);
    else if (bytes >= kMb) swprintf_s(b, L"%.0f MB", bytes / kMb);
    else swprintf_s(b, L"%.0f KB", bytes / kKb);
    return b;
}

std::wstring Wh(int mwh) {
    wchar_t b[24];
    swprintf_s(b, L"%.1f Wh", mwh / 1000.0);
    return b;
}

const wchar_t* Devices(bool mic, bool cam) { return mic && cam ? L"your microphone and camera" : cam ? L"your camera" : L"your microphone"; }

}

// ---- what's watched ----

void Bar::SyncLive() {
    if (lead) return lead->SyncLive();
    bool away = AllAway(), wantFiles = cfg.downloadPill != 0;
    for (const Bar* b : Docks()) wantFiles = wantFiles || b->HasWg(kWgFiles);
    WatchPower(!away && status.battery);
    if (cfg.inUsePill && !away) {
        inUseWatch.Start(hwnd, WM_APP_INUSE);
    } else if (inUseWatch.On()) {
        inUseWatch.Stop();
        inUse.clear(); // who has them by then is read afresh
        PillDone(kInUsePill);
        for (Bar* b : Docks())
            if (!b->Hidden()) b->Redraw();
    }
    if (wantFiles && !away) {
        downloadWatch.Start(hwnd, WM_APP_DOWNLOADS);
    } else if (downloadWatch.On()) {
        downloadWatch.Stop();
        going.clear();
        for (Bar* b : Docks())
            if (b->HasWg(kWgFiles) && !b->Hidden()) b->Redraw();
    }
    SyncWorkspaces(away);
    SyncHud();
    OnMeet(true); // a meeting that came due behind a game is told now, if it only just began
}

void Bar::SetLive(int prefs::Settings::*field, const wchar_t* name, int value) {
    prefs::SaveNum(name, value);
    for (Bar* b : Docks()) b->cfg.*field = value;
    AskLive(); // not from here: a frame is being drawn
    Redraw();
}

// ---- the battery ----

void Bar::WatchPower(bool on) {
    if (on == (acNote || batNote)) return;
    if (on) {
        acNow = -1; // windows says how things are right away: not news
        acNote = RegisterPowerSettingNotification(hwnd, &kAcdc, DEVICE_NOTIFY_WINDOW_HANDLE);
        batNote = RegisterPowerSettingNotification(hwnd, &kBatPct, DEVICE_NOTIFY_WINDOW_HANDLE);
        return;
    }
    if (acNote) UnregisterPowerSettingNotification(acNote);
    if (batNote) UnregisterPowerSettingNotification(batNote);
    acNote = batNote = nullptr;
}

void Bar::OnPower(const POWERBROADCAST_SETTING& s) { // plugged in, unplugged, a percent more or less
    if ((s.PowerSetting != kAcdc && s.PowerSetting != kBatPct) || s.DataLength < sizeof(DWORD)) return;
    sys::Status now = status;
    sys::ReadPower(now);
    for (Bar* b : Docks()) b->TakeStatus(now, -1); // the icon at once, not at the slow look
    std::wstring pct = now.percent >= 0 ? std::to_wstring(now.percent) + L"%" : L"";
    bool changed = false;
    if (s.PowerSetting == kAcdc) {
        int ac = *reinterpret_cast<const DWORD*>(s.Data) == 0 ? 1 : 0; // 0 plugged in, 1 the battery, 2 a ups
        changed = acNow >= 0 && ac != acNow; // the first notice only says how things are
        acNow = ac;
        if (ac) lowShown = false, PillDone(kPowerPill); // the next discharge may warn again
    }
    if (lowShown && now.percent > cfg.batLow + kLowSpare) lowShown = false, PillDone(kPowerPill); // charged behind a game, where nobody told us: it may warn again, and an unseen warning is old
    if (changed)
        for (Bar* b : Docks())
            if (b->wgOpen && b->wgKind == kWgBattery) b->AskBattery(); // its rate turned around
    if (!cfg.powerPills) return;
    auto also = [&](const std::wstring& a, const std::wstring& b) { return a.empty() ? b : b.empty() ? a : a + L"  \u00b7  " + b; };
    if (acNow != 1 && !now.charging && !lowShown && now.percent >= 0 && now.percent <= cfg.batLow) { // once per discharge, even in do not disturb; behind a game it waits for the next percent
        lowShown = ShowPill({.kind = PillKind::BatteryLow, .id = kPowerPill, .title = L"Battery low" + (L", " + pct), .body = also(L"Plug in soon", Left(sys::ReadBattery(false).secsLeft)), .ms = kLowMs});
        if (lowShown) return;
    }
    if (!changed) return;
    if (acNow == 1) ShowPill({.kind = PillKind::Power, .icon = glyph::BatteryCharging, .id = kPowerPill, .title = L"Charging", .body = also(pct, L"Plugged in")});
    else ShowPill({.kind = PillKind::Power, .icon = glyph::Battery, .id = kPowerPill, .title = L"On battery", .body = also(pct, Left(sys::ReadBattery(false).secsLeft))});
}

void Bar::AskBattery() {
    std::thread([h = hwnd] {
        HRESULT co = CoInitializeEx(nullptr, COINIT_MULTITHREADED); // the report is winrt
        auto* got = new sys::BatteryInfo(sys::ReadBattery(true));
        if (!PostMessageW(h, WM_APP_BATTERY, 0, (LPARAM)got)) delete got; // the window went: nobody to tell
        if (SUCCEEDED(co)) CoUninitialize();
    }).detach();
}

void Bar::OnBattery(LPARAM lp) {
    std::unique_ptr<sys::BatteryInfo> got(reinterpret_cast<sys::BatteryInfo*>(lp));
    if (!got) return;
    batInfo = *got, batRead = true;
    if (wgOpen && wgKind == kWgBattery) Redraw();
}

void Bar::DrawBattery(const Theme& t, const D2D1_RECT_F& r) { // under its title: the level, how long it lasts, how it has aged
    Canvas& c = ui.C();
    const sys::BatteryInfo& b = batInfo;
    float y = r.top + kBatTop;
    c.Icon(BatteryGlyph(status), {r.left + 26, y + 26}, kBatIcon, t.accentHi, true);
    c.Text(status.percent >= 0 ? std::to_wstring(status.percent) + L"%" : L"--", Rect(r.left + kBatPctX, y, kBatWordsX - kBatPctX - 8, 44), Weight::Light, 34, t.text);
    bool filling = status.charging && batRead && b.charging;
    const wchar_t* state = !status.charging ? L"On battery" : filling ? L"Charging" : L"Plugged in";
    std::wstring sub;
    if (filling && b.rateMw > 0 && b.fullMwh > b.remainMwh && b.remainMwh >= 0) {
        sub = Span((int)((std::min)(3600.0 * (b.fullMwh - b.remainMwh) / b.rateMw, 86400.0)));
        if (!sub.empty()) sub = L"about " + sub + L" to full";
    } else if (!status.charging && batRead) {
        sub = Left(b.secsLeft);
    }
    if (status.saver) sub += (sub.empty() ? L"" : L"  \u00b7  ") + std::wstring(L"Energy saver");
    float wx0 = r.left + kBatWordsX, ww = r.right - wx0;
    c.Text(state, Rect(wx0, sub.empty() ? y + 13 : y + 4, ww, 18), Weight::Medium, 13, t.text);
    if (!sub.empty()) c.Text(sub, Rect(wx0, y + 24, ww, 16), Weight::Regular, 11.5f, t.textDim);
    y += kBatHead;
    std::wstring none = batRead ? L"Not reported" : L"Reading\u2026", holds = none, wear = none, rate = none;
    if (batRead && b.report) {
        holds = Wh(b.fullMwh);
        if (b.designMwh > 0) {
            holds += L" of " + Wh(b.designMwh) + L" when new";
            wear = std::to_wstring((std::max)(0, 100 - (int)std::lround(100.0 * b.fullMwh / b.designMwh))) + L"%"; // a new one often holds a little more than it says
        }
        wchar_t w[24];
        swprintf_s(w, L"%.1f W", std::abs(b.rateMw) / 1000.0);
        rate = w;
    }
    auto row = [&](const wchar_t* label, const std::wstring& value) {
        c.Text(label, Rect(r.left, y, 140, 16), Weight::Medium, 12.5f, t.text);
        c.Text(value, Rect(r.left + 140, y, Width(r) - 140, 16), Weight::Regular, 12, t.textDim, Align::Right);
        y += kBatRow;
    };
    row(L"Capacity", holds);
    row(L"Wear", wear);
    row(batRead && b.rateMw > 0 ? L"Charging at" : L"Using", rate);
    if (LabelButton(t, Ui::Id("bat.settings"), Rect(r.left, r.bottom - kBatBtnH, kBatBtnW, kBatBtnH), glyph::Settings, L"Battery settings")) {
        After({.what = Do::Open, .key = L"ms-settings:powersleep"});
        SetPanel(Panel::None);
    }
}

// ---- the microphone and the camera ----

std::wstring Bar::InUseSays() const { // "Zoom is using your microphone"
    std::wstring names;
    bool mics = false, cams = false;
    const auto& users = InUse();
    for (size_t i = 0; i < users.size(); ++i) {
        names += (i == 0 ? L"" : i + 1 == users.size() ? L" and " : L", ") + users[i].name;
        mics = mics || users[i].mic, cams = cams || users[i].cam;
    }
    return names + (users.size() > 1 ? L" are using " : L" is using ") + Devices(mics, cams);
}

void Bar::OnInUse(bool first) {
    if (!inUseWatch.On()) return; // switched off while this was on its way
    std::vector<sys::inuse::User> now = inUseWatch.Now();
    for (const auto& u : now) {
        if (first) break; // had them before we looked: not news, its icon says so
        auto was = std::find_if(inUse.begin(), inUse.end(), [&](const sys::inuse::User& w) { return w.name == u.name; });
        bool known = was != inUse.end();
        if ((!u.mic || (known && was->mic)) && (!u.cam || (known && was->cam))) continue;
        ShowPill({.kind = PillKind::InUse, .icon = u.cam ? glyph::Camera : glyph::Mic, .id = kInUsePill, .title = u.name, .body = std::wstring(L"Using ") + Devices(u.mic, u.cam)});
        break; // one at a time
    }
    inUse = std::move(now);
    if (inUse.empty()) PillDone(kInUsePill);
    for (Bar* b : Docks())
        if (!b->Hidden()) b->Redraw();
}

// ---- downloads ----

Bar::GoingWords Bar::Going() const {
    const auto& all = lead ? lead->going : going;
    if (all.empty()) return {};
    double bytes = 0, rate = 0;
    for (const auto& g : all) bytes += (double)g.bytes, rate += g.perSec;
    return {all.size() == 1 ? all.front().name : std::to_wstring(all.size()) + L" downloads", Came(bytes), WgRate(rate)};
}

void Bar::OnDownloads() {
    if (!downloadWatch.On()) return;
    GoingWords was = Going();
    going = downloadWatch.Now();
    GoingWords is = Going();
    bool moved = was.name != is.name || was.size != is.size || was.speed != is.speed, finished = false;
    for (sys::downloads::Done d; downloadWatch.TakeDone(d);) {
        finished = true;
        if (cfg.downloadPill) ShowPill({.kind = PillKind::Download, .id = L"download." + d.path, .app = L"Downloaded", .title = d.name, .body = L"Click to show it in its folder", .path = d.path});
    }
    for (Bar* b : Docks()) {
        if (!b->HasWg(kWgFiles)) continue;
        if (finished && !(b->wgOpen && b->wgKind == kWgFolder)) b->LoadFiles(FOLDERID_Downloads); // the newest one is on its face now, not at the next minute
        if (moved && !b->Hidden()) b->Redraw();
    }
}

// ---- the volume and the brightness ----

void Bar::SyncHud() {
    if (lead) return lead->SyncHud();
    if (!spk) return;
    spk->Refresh(); // the default output may be another one by now
    if (!spk->Ready()) volWatch.Stop(), volFor = 0;
    else if (!volWatch.On() || volFor != spk->Binds()) volFor = volWatch.Start(hwnd, WM_APP_VOLUME) ? spk->Binds() : 0;
    bool want = cfg.hud != 0;
    if (want != brightOn) {
        brightOn = want;
        if (want) brightWatch.Start(hwnd, WM_APP_BRIGHTNOW);
        else brightWatch.Stop();
    }
    bool keys = want && spk->Ready() && PillOurs(PillKind::Volume); // nothing to turn up, a game in front, or astraeus answers them: they pass
    if (keys == hudKeys) return;
    hudKeys = keys;
    SyncKeyHook();
}

void Bar::OnVolumeKey(int slot) {
    SyncHud(); // headphones may have come or gone since the last press
    if (!spk || !spk->Ready()) return;
    DWORD key = kVolKeys[slot];
    if (key == VK_VOLUME_MUTE) SetSpkMuted(!spk->Muted());
    else SetVol(spk->Level() + (key == VK_VOLUME_UP ? kVolStep : -kVolStep));
    ShowVolume(); // from here, not from the watch: a press at the very top or bottom changes nothing, and still gets its answer
}

void Bar::OnVolume(float level, bool muted) {
    if (GetTickCount64() - volSetAt < kOwnVolMs) return; // shown as it was set, and a drag has moved on since
    bool moved = std::lround(level * 100) != std::lround(volShown * 100) || muted != muteShown;
    TakeToggles(toggles, level, muted);
    ShareToggles();
    if (moved) ShowVolume();
}

void Bar::OnBrightness(int percent) {
    if (GetTickCount64() - brightSetAt < kOwnBrightMs) return;
    for (Bar* b : Docks()) {
        b->brightPct = percent;
        if (!b->Hidden()) b->Redraw(); // an open panel's slider, and the brightness face
    }
    ShowLevel(glyph::Bright, percent / 100.0f, L"Brightness", L"");
}

void Bar::ShowVolume() { ShowLevel(VolumeGlyph(volShown, muteShown), muteShown ? 0 : volShown, L"Volume", muteShown ? L"Muted" : L""); }

void Bar::ShowLevel(int icon, float level, const wchar_t* title, const wchar_t* says) {
    if (!cfg.hud || AnyOpen()) return; // an open panel hides the pill: it would only turn up stale as that closes
    ShowPill({.kind = PillKind::Volume, .icon = icon, .id = kLevelPill, .title = title, .body = says, .level = level, .ms = kLevelMs}); // one id for both: the newest level takes over
}
