// The system stats and network widgets' panels: the last minute as lines, the busiest apps, the adapter and its addresses.
// Their workers live only while the panel is open, and the public address is asked for only when the user clicks it.
#include "bar.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <memory>
#include <mutex>
#include <thread>

#include "glyphs.h"

std::wstring WgRate(double bps);

struct Bar::ProcRun { // shared with the sampler's thread, so closing the panel never waits for it
    std::mutex lock;
    std::condition_variable wake;
    bool stop = false;
};

struct Bar::WanAsk { // one lookup, which can be ended from here
    std::atomic<bool> stop{false};
    std::atomic<void*> slot{nullptr};
};

namespace {

constexpr int kProcRows = 5;
constexpr auto kProcFirst = std::chrono::milliseconds(600), kProcEvery = std::chrono::milliseconds(2000); // the first numbers need two looks: the second comes soon
constexpr double kHot = 0.85; // past this a load turns red
constexpr float kTaskW = 120, kTaskH = 26; // task manager's button, in the title row
constexpr float kPcTop = 30, kGap = 12; // under the title; between the two graphs
constexpr float kLabelW = 64, kLabelH = 16, kGraphTop = 22, kGraphH = 48, kGraphPad = 5; // a graph under its label; its line's room inside the box
constexpr float kPcAfter = kGraphTop + kGraphH + 14; // from one block to the next
constexpr float kAppsHead = 20, kAppRow = 22, kAppCpuW = 60, kAppMemW = 76; // the list, and its two number columns
constexpr float kSpeedH = 46, kNetGraphH = 60, kCapH = 14, kNetRow = 28, kNetLabelW = 118, kCopyW = 26; // the network panel's parts
constexpr double kRateFloor = 64 * 1024; // the network graph's least height: a trickle doesn't look like a flood
constexpr double kMb = 1024.0 * 1024, kGb = kMb * 1024;
constexpr int kLocalRow = 1, kPublicRow = 2; // netCopied's rows

Color HotInk() { return Color::Rgb(0xFF6B6B); }

std::wstring Bytes(uint64_t n) {
    wchar_t b[24];
    if ((double)n >= kGb) swprintf_s(b, L"%.1f GB", (double)n / kGb);
    else swprintf_s(b, L"%.0f MB", (double)n / kMb);
    return b;
}

void GraphBox(Canvas& c, const Theme& t, const D2D1_RECT_F& r) { c.Fill(r, 8, t.text.Alpha(0.05f)); }

void Graph(Canvas& c, const D2D1_RECT_F& box, const float* ring, int n, int at, double most, Color ink) { // a ring of samples, oldest first, its area fading under the line
    D2D1_RECT_F r = Inset(box, kGraphPad, kGraphPad); // inside the box: no clip needed at its round corners
    ComPtr<ID2D1PathGeometry> area, line;
    ComPtr<ID2D1GeometrySink> a, l;
    if (most <= 0 || n < 2 || FAILED(gfx::D2D()->CreatePathGeometry(&area)) || FAILED(area->Open(&a)) || FAILED(gfx::D2D()->CreatePathGeometry(&line)) || FAILED(line->Open(&l))) return;
    a->BeginFigure({r.left, r.bottom}, D2D1_FIGURE_BEGIN_FILLED);
    for (int i = 0; i < n; ++i) {
        D2D1_POINT_2F p = {r.left + Width(r) * (float)i / (float)(n - 1), r.bottom - Height(r) * anim::Clamp01((float)(ring[(at + i) % n] / most))};
        a->AddLine(p);
        if (i == 0) l->BeginFigure(p, D2D1_FIGURE_BEGIN_HOLLOW);
        else l->AddLine(p);
    }
    a->AddLine({r.right, r.bottom});
    a->EndFigure(D2D1_FIGURE_END_CLOSED), l->EndFigure(D2D1_FIGURE_END_OPEN);
    if (FAILED(a->Close()) || FAILED(l->Close())) return;
    c.FillGeoV(area.Get(), r, ink.Alpha(0.28f), ink.Alpha(0.02f));
    c.StrokeGeo(line.Get(), ink, 1.5f);
}

}

// ---- what they need while open ----

void Bar::SyncLoad() {
    bool pc = wgOpen && wgKind == kWgStats && !full;
    if (!pc && procRun) {
        {
            std::lock_guard<std::mutex> hold(procRun->lock);
            procRun->stop = true;
        }
        procRun->wake.notify_all();
        procRun.reset(); // its thread ends by itself, its buffers with it
    } else if (pc && !procRun) {
        procs.clear(); // last time's numbers are old
        procRun = std::make_shared<ProcRun>();
        std::thread([h = hwnd, run = procRun] {
            sys::ProcSrc src;
            src.Top(1); // the baseline
            for (auto wait = kProcFirst;; wait = kProcEvery) {
                {
                    std::unique_lock<std::mutex> hold(run->lock);
                    if (run->wake.wait_for(hold, wait, [&] { return run->stop; })) return;
                }
                auto* got = new std::vector<sys::ProcRow>(src.Top(kProcRows));
                if (PostMessageW(h, WM_APP_PROCS, 0, (LPARAM)got)) continue;
                delete got; // the window went
                return;
            }
        }).detach();
    }
    if (!wgOpen || wgKind != kWgNet || full) ForgetWan(); // covered again
}

void Bar::OnProcs(LPARAM lp) {
    std::unique_ptr<std::vector<sys::ProcRow>> got(reinterpret_cast<std::vector<sys::ProcRow>*>(lp));
    if (!got || !procRun) return; // closed while this was on its way
    procs = std::move(*got);
    Redraw();
}

void Bar::AskNet() {
    netTicks = 0;
    std::thread([h = hwnd] {
        auto* got = new sys::Net(sys::ReadNet());
        if (!PostMessageW(h, WM_APP_NET, 0, (LPARAM)got)) delete got;
    }).detach();
}

void Bar::OnNet(LPARAM lp) {
    std::unique_ptr<sys::Net> got(reinterpret_cast<sys::Net*>(lp));
    if (!got || !wgOpen || wgKind != kWgNet) return;
    if (netRead && *got == net) return;
    if (netRead) ForgetWan(), netCopied = -1; // another network: the public address is another one too
    net = std::move(*got), netRead = true;
    Redraw();
}

void Bar::AskWan() {
    ForgetWan();
    wanAsk = std::make_shared<WanAsk>();
    std::thread([h = hwnd, ask = wanAsk, nth = wanNth] {
        auto* got = new std::wstring(sys::PublicIp(ask->stop, ask->slot));
        if (ask->stop || !PostMessageW(h, WM_APP_WANIP, nth, (LPARAM)got)) delete got;
    }).detach();
}

void Bar::ForgetWan() {
    ++wanNth; // an answer still on its way is for nobody
    if (wanAsk) sys::detail::HttpCancel(wanAsk->stop, wanAsk->slot), wanAsk.reset();
    wanIp.clear(), wanFailed = false;
    if (netCopied == kPublicRow) netCopied = -1;
}

void Bar::OnWan(WPARAM nth, LPARAM lp) {
    std::unique_ptr<std::wstring> got(reinterpret_cast<std::wstring*>(lp));
    if (!got || nth != wanNth) return;
    wanAsk.reset();
    wanIp = std::move(*got), wanFailed = wanIp.empty();
    Redraw();
}

// ---- the panels, under their titles ----

bool Bar::TaskMan(const Theme& t, const D2D1_RECT_F& r) {
    if (!LabelButton(t, Ui::Id("load.taskmgr"), Rect(r.right - kTaskW, r.top - 6, kTaskW, kTaskH), glyph::OpenNew, L"Task Manager")) return false;
    After({.what = Do::Open, .key = L"taskmgr.exe"});
    SetPanel(Panel::None);
    return true;
}

void Bar::DrawPc(const Theme& t, const D2D1_RECT_F& r) {
    Canvas& c = ui.C();
    if (TaskMan(t, r)) return;
    float y = r.top + kPcTop, half = (Width(r) - kGap) / 2;
    auto graph = [&](float x, const wchar_t* label, const std::wstring& value, const float* ring, double v) {
        c.Text(label, Rect(x, y, kLabelW, kLabelH), Weight::Medium, 12.5f, t.text);
        c.Text(value, Rect(x + kLabelW, y, half - kLabelW, kLabelH), Weight::Regular, 11.5f, t.textDim, Align::Right);
        D2D1_RECT_F box = Rect(x, y + kGraphTop, half, kGraphH);
        GraphBox(c, t, box);
        Graph(c, box, ring, kHist, cpuAt, 1, v > kHot ? HotInk() : t.accentHi);
    };
    wchar_t buf[64];
    swprintf_s(buf, L"%.0f%%  \u00b7  %d threads", stats.cpu * 100, stats.threads);
    graph(r.left, L"Processor", buf, cpuHist, stats.cpu);
    swprintf_s(buf, L"%.1f of %.1f GB", stats.memUsedGb, stats.memTotalGb);
    graph(r.left + half + kGap, L"Memory", buf, memHist, stats.mem);
    y += kPcAfter;
    if (stats.gpu >= 0) {
        c.Text(L"Graphics", Rect(r.left, y, 120, kLabelH), Weight::Medium, 12.5f, t.text);
        c.Text(std::to_wstring((int)std::lround(stats.gpu * 100)) + L"%", Rect(r.left + 120, y, Width(r) - 120, kLabelH), Weight::Regular, 11.5f, t.textDim, Align::Right);
        D2D1_RECT_F lane = Rect(r.left, y + kGraphTop, Width(r), 6);
        c.Fill(lane, 3, t.text.Alpha(0.1f));
        c.Fill(Rect(lane.left, lane.top, (std::max)(6.0f, Width(lane) * anim::Clamp01((float)stats.gpu)), 6), 3, stats.gpu > kHot ? HotInk() : t.accentHi);
        y += kPcGpuH;
    }
    float memX = r.right - kAppMemW, cpuX = memX - kAppCpuW;
    c.TextSp(L"BUSIEST APPS", Rect(r.left, y, cpuX - r.left, 14), Weight::Medium, 10, t.textLow, 1.4f);
    c.Text(L"CPU", Rect(cpuX, y, kAppCpuW, 14), Weight::Medium, 10, t.textLow, Align::Right);
    c.Text(L"Memory", Rect(memX, y, kAppMemW, 14), Weight::Medium, 10, t.textLow, Align::Right);
    y += kAppsHead;
    if (procs.empty()) c.Text(L"Reading\u2026", Rect(r.left, y, Width(r), kAppRow), Weight::Regular, 12, t.textDim);
    for (const sys::ProcRow& p : procs) {
        swprintf_s(buf, L"%.1f%%", p.cpu * 100);
        c.Text(p.name, Rect(r.left, y, cpuX - r.left - 8, kAppRow), Weight::Regular, 12.5f, t.text);
        c.Text(buf, Rect(cpuX, y, kAppCpuW, kAppRow), Weight::Regular, 12, t.textDim, Align::Right);
        c.Text(Bytes(p.memBytes), Rect(memX, y, kAppMemW, kAppRow), Weight::Regular, 12, t.textDim, Align::Right);
        y += kAppRow;
    }
}

void Bar::DrawNet(const Theme& t, const D2D1_RECT_F& r) {
    Canvas& c = ui.C();
    if (TaskMan(t, r)) return;
    float y = r.top + kPcTop, half = Width(r) / 2;
    auto speed = [&](float x, int g, const wchar_t* label, double bps, Color ink) {
        c.Icon(g, {x + 9, y + 16}, 20, ink);
        c.Text(WgRate(bps), Rect(x + 28, y, half - 32, 20), Weight::Semi, 15, t.text);
        c.Text(label, Rect(x + 28, y + 20, half - 32, 14), Weight::Regular, 10.5f, t.textDim);
    };
    speed(r.left, glyph::Down, L"Down", netDown, t.accentHi);
    speed(r.left + half, glyph::Up, L"Up", netUp, t.textDim);
    y += kSpeedH;
    double top = 0;
    for (int i = 0; i < kHist; ++i) top = (std::max)(top, (double)(std::max)(downHist[i], upHist[i]));
    D2D1_RECT_F box = Rect(r.left, y, Width(r), kNetGraphH);
    GraphBox(c, t, box);
    Graph(c, box, upHist, kHist, netHistAt, (std::max)(top, kRateFloor), t.textDim); // one scale for both, so they compare
    Graph(c, box, downHist, kHist, netHistAt, (std::max)(top, kRateFloor), t.accentHi);
    y += kNetGraphH + 4;
    c.Text(L"Last minute", Rect(r.left, y, half, kCapH), Weight::Regular, 10.5f, t.textLow);
    c.Text(L"Most " + WgRate(top), Rect(r.left + half, y, half, kCapH), Weight::Regular, 10.5f, t.textLow, Align::Right);
    y += kCapH + 8;

    std::wstring none = !netRead ? L"Reading\u2026" : L"Not connected";
    bool on = netRead && net.online, ask = false;
    auto label = [&](const wchar_t* s) { c.Text(s, Rect(r.left, y, kNetLabelW, kNetRow), Weight::Medium, 12.5f, t.text); };
    auto value = [&](const std::wstring& s, Color ink, bool copies) { c.Text(s, Rect(r.left + kNetLabelW, y, Width(r) - kNetLabelW - (copies ? kCopyW + 4 : 0), kNetRow), Weight::Regular, 12, ink, Align::Right); };
    auto copy = [&](int row, const std::wstring& s, const wchar_t* name) { // after the frame: the clipboard can be another app's for a while
        bool done = netCopied == row;
        if (w::IconBtn(ui, t, Ui::Id("net.copy", row), {r.right - kCopyW / 2, y + kNetRow / 2}, kCopyW, done ? glyph::Check : glyph::Copy, 15)) After({.what = Do::Copy, .key = s, .button = row});
        ui.Name(done ? std::wstring(name) + L", copied" : name);
    };
    label(L"Adapter");
    value(on ? net.adapter : none, t.textDim, false);
    y += kNetRow;
    label(L"Local address");
    value(on ? net.lanIp : none, t.textDim, on);
    if (on) copy(kLocalRow, net.lanIp, L"Copy local address");
    y += kNetRow;
    label(L"Public address");
    if (!on) return value(none, t.textDim, false);
    bool shown = !wanIp.empty();
    std::wstring says = shown ? wanIp : wanAsk ? L"Looking it up\u2026" : wanFailed ? L"No answer, click to try again" : L"Hidden, click to ask ipify.org";
    if (!wanAsk) { // shown, a click covers it again
        D2D1_RECT_F hit = Rect(r.left + kNetLabelW, y + 2, Width(r) - kNetLabelW - (shown ? kCopyW + 4 : 0), kNetRow - 4);
        Ui::Hit h = ui.Button(Ui::Id("net.public"), hit);
        ui.Name(shown ? L"Hide public address " + wanIp : wanFailed ? L"Public address, " + says : std::wstring(L"Show public address, asks ipify.org"));
        value(says, h.hover ? t.text : shown ? t.textDim : t.accentHi, shown);
        ask = h.clicked;
    } else {
        value(says, t.textDim, false);
    }
    if (shown) copy(kPublicRow, wanIp, L"Copy public address");
    if (!ask) return;
    if (shown) ForgetWan();
    else AskWan();
    Redraw();
}
