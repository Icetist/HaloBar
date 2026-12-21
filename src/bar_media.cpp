#include "bar.h"

#include <algorithm>
#include <cmath>
#include <utility>

#include "glyphs.h"
#include "popmenu.h"

namespace {

constexpr float kPi = 3.14159265f;
constexpr int kBlobs = 5; // a few big soft blobs across the player, as on island's media card
constexpr double kQuietRebindSec = 2.5; // a song this long without a sound is listened for on the default output again
constexpr WPARAM kIslandStage = 110; // astraeus' host opens its fullscreen player on this command
constexpr float kCoverBlurSigma = 26; // the player's backdrop and the box behind a wide cover, for a cover at its full 512 px
constexpr UINT kCoverBlurPx = 128; // so soft that this many pixels show all of it
constexpr float kFolded = 0.5f; // dips of the player still up: under this it's shut
constexpr float kArtBgSigma = 3; // album art background: just softened, the cover clearly itself; the default look is already a color wash
constexpr float kArtBgDim = 0.18f, kArtBgVeilTop = 0.08f, kArtBgVeilBot = 0.55f; // clear at the top, deeper under the row; white text still holds on a white cover

std::wstring Clock(double seconds) {
    int s = (int)(std::max)(0.0, seconds);
    wchar_t buf[16];
    if (s >= 3600) swprintf_s(buf, L"%d:%02d:%02d", s / 3600, s / 60 % 60, s % 60);
    else swprintf_s(buf, L"%d:%02d", s / 60, s % 60);
    return buf;
}

std::wstring Upper(std::wstring s) {
    if (!s.empty()) CharUpperBuffW(s.data(), (DWORD)s.size());
    return s;
}

void WaveLine(Canvas& c, float a0, float a1, float cy, float amp, double now, Color col, float width, float wavelen) {
    if (a1 <= a0) return;
    if (amp < 0.05f) { // flat: plain line, skip geometry
        c.Line({a0, cy}, {a1, cy}, col, width);
        return;
    }
    const float taper = 16; // edge taper px
    float phase = (float)std::fmod(now * 2 * kPi * 0.75, 2 * kPi); // 0.75 hz scroll, wrapped
    ComPtr<ID2D1PathGeometry> path;
    ComPtr<ID2D1GeometrySink> sink;
    if (FAILED(gfx::D2D()->CreatePathGeometry(&path)) || FAILED(path->Open(&sink))) return;
    auto yAt = [&](float px) {
        float k = (std::min)(1.0f, (std::min)((px - a0) / taper, (a1 - px) / taper)); // ramp amp to 0 at both ends
        return cy + amp * (std::max)(0.0f, k) * std::sin(2 * kPi * px / wavelen - phase);
    };
    sink->BeginFigure({a0, yAt(a0)}, D2D1_FIGURE_BEGIN_HOLLOW);
    for (float px = a0 + 2; px < a1; px += 2) sink->AddLine({px, yAt(px)}); // 2px polyline steps
    sink->AddLine({a1, yAt(a1)});
    sink->EndFigure(D2D1_FIGURE_END_OPEN);
    sink->Close();
    c.StrokeGeo(path.Get(), col, width);
}

}

namespace {
constexpr double kLyricLead = 0.015; // wake just past a line's edge, never just before it
constexpr double kLyricMaxWait = 60; // seconds: a long gap still checks back
constexpr UINT kLyricRetryMs = 15000; // a lookup that hasn't answered by kLyricWaitMs, offline say: asked again this slowly
constexpr int kNudgeMs = 250, kNudgeMax = 5000; // one step of the lyrics' timing, and as far as it's kept on disk
constexpr float kWordsSize = 17, kWordsInset = 8, kWordsAnchor = 0.34f; // the player's lyrics: their type, the air over and under the column, how far down it the sung line sits
constexpr float kStrongDim = 0.8f, kStrongUnsung = 0.6f; // in high contrast: the lines out of turn, and the words still to come
constexpr float kWordsGap = 4; // between the song's own room and the column
constexpr float kStillStiff = 9216; // reduced motion: a spring this tight is there within a few frames, a jump rather than a glide; much tighter and its steps overshoot
constexpr size_t kMenuApps = 12, kMenuHint = 32; // apps in the follow list; a song's title beside its app, letters
sys::LyricSrc& Lyrics() { // one lookup for every screen's dock
    static sys::LyricSrc src;
    return src;
}
}

void Bar::SyncLyrics() {
    KillTimer(hwnd, kLyricTimer);
    int line = -1;
    std::wstring words;
    UINT wait = 0; // until the timer's next turn, 0 for none
    auto within = [&](UINT ms) { wait = wait ? (std::min)(wait, ms) : ms; };
    bool dock = DockWords(), player = PlayerWords(), want = dock || player || (HasWords() && !lyrAskKey.empty()); // versions asked for are waited for, whatever closed meanwhile
    std::shared_ptr<const sys::Lyrics> doc;
    bool show = false;
    if (!want) lyrKey.clear(), lyrAskKey.clear(), lyrOld.reset();
    if (want) {
        std::wstring key = sys::LyricSrc::Key(track.title, track.artist);
        ULONGLONG tick = GetTickCount64();
        if (key != lyrKey) lyrKey = key, lyrSince = tick, Lyrics().Want(track.title, track.artist, track.album, track.duration / 1e7);
        auto ly = Lyrics().Get(key);
        if (lyrOld && (ly != lyrOld || tick > lyrOldUntil)) lyrOld.reset();
        if (lyrOld) within(kLyricPollMs); // the version just picked is still on its way
        if (player) {
            bool known = ly && ly->done;
            if (known && !ly->lines.empty()) doc = ly;
            show = doc || (!known && lyrShow && tick - lyrSince < kLyricHoldMs); // a song without lyrics has the narrow player; the next song's get a moment to arrive
            if (known && ly->interim && tick - lyrSince < kLyricWaitMs) within(kLyricPollMs); // a word-timed version may still replace it
        }
        if (!ly || !ly->done) {
            bool late = tick - lyrSince > kLyricWaitMs; // it failed, or nearly: no fast looks for the rest of the song
            if (late) Lyrics().Want(track.title, track.artist, track.album, track.duration / 1e7); // nothing while it's under way or failed a moment ago
            if (!late || track.playing) within(late ? kLyricRetryMs : kLyricPollMs); // still being looked up; paused, the song carrying on asks again
        } else if (dock && !ly->lines.empty()) {
            double at = track.Elapsed() / 1e7 - ly->offsetMs / 1000.0, next = -1;
            for (size_t i = 0; i < ly->lines.size(); ++i) {
                const sys::LyricLine& l = ly->lines[i];
                if (at >= l.start && at < l.end) { line = (int)i, words = l.text, next = l.end; break; }
                if (l.start > at) { next = l.start; break; }
            }
            if (track.playing && next > at) within((UINT)((std::min)(next - at + kLyricLead, kLyricMaxWait) * 1000));
        }
        if (lyrAskKey != key) {
            lyrAskKey.clear(); // the song moved on: nobody waits for its versions now
        } else if (lyrAskUntil) {
            std::vector<sys::LyricChoice> list;
            int current = 0;
            if (!popmenu::Up() && (Lyrics().Versions(key, list, current) || tick > lyrAskUntil)) { // never over a menu being read: their turn comes as it closes
                lyrAskUntil = 0;
                PostMessageW(hwnd, WM_APP_MENU, kMenuVersions, 0); // a menu runs its own loop: not from here
            } else {
                line = -2, words = L"Finding versions\u2026"; // in the song's place until their menu opens
                within(kLyricPollMs);
            }
        }
    }
    if (wait) SetTimer(hwnd, kLyricTimer, wait, nullptr);
    if (mediaOpen && (doc != lyrDoc || show != lyrShow)) lyrDoc = doc, lyrShow = show, Redraw(); // closing, it keeps what it shows until it has folded away
    if (line == lyrLine && words == lyrText) return; // another version's line can have the same place and other words
    lyrLine = line;
    lyrPrev = lyrText;
    lyrText = words;
    lyrSwap = ui.Now();
    Redraw();
}

void Bar::SyncWords() {
    if ((!mediaOpen && mediaSpring.value < 0.5f) || (!lyrShow && lyrWide <= 0)) { // folded away, or narrow again: nothing of them is kept
        lyrView.reset(), lyrDoc.reset();
        lyrShow = false, lyrWide = 0;
        return;
    }
    if (!lyrView) lyrView = std::make_unique<LyricView>();
    LyricView::Look l;
    l.anchor = kWordsAnchor;
    if (look.reduceMotion) l.stiff = kStillStiff, l.stiffStep = 0, l.damp = 1;
    if (theme::Contrast()) l.dim = kStrongDim, l.dimLit = kStrongUnsung, l.dimStep = 0, l.haze = 0; // nothing faint or out of focus
    lyrView->Style(l);
    lyrView->Sync(ctx.Get(), lyrDoc, kLyrW, kWordsSize);
    ctx->SetDpi(96 * scale, 96 * scale); // baked for the screen's real pixels: the passes scale by their transform instead
    lyrView->Prepare(ctx.Get());
    ctx->SetDpi(96, 96);
    ctx->SetTransform(D2D1::Matrix3x2F::Identity());
}

void Bar::DrawWords(float x, const Theme& t) {
    float a = anim::Clamp01((lyrWide - 0.4f) / 0.6f); // in once there's room for them
    if (!lyrView || a <= 0.01f) return;
    Canvas& c = ui.C();
    D2D1_RECT_F r = Rect(x, pill.top + CallH() + kWordsInset, kLyrW, kMediaRise - 2 * kWordsInset);
    if (!lyrDoc || !lyrView->Has()) {
        if (lyrShow) lyrView->Waiting(c, r, a, t, ui.Now()), ui.KeepAlive(); // three dots while the next song's are looked up
        return;
    }
    double shift = lyrDoc->offsetMs / 1000.0;
    double jump = lyrView->Draw(ctx.Get(), c, ui, r, track.Elapsed() / 1e7 - shift, a, t, track.playing);
    if (jump >= 0 && track.canSeek && track.duration > 0) Player().Seek((std::clamp)((jump + shift) * 1e7 / (double)track.duration, 0.0, 1.0)); // a line clicked: the song goes there
    if (lyrView->Busy()) ui.Wake(); // lines gliding: every frame counts its time in full
    else if (track.playing) ui.KeepAlive(); // the sung words light up as they go
}

void Bar::SongMenu() {
    constexpr UINT kOpen = 1, kAuto = 2, kWrong = 3, kEarlier = 4, kLater = 5, kApp = 100;
    bool song = hasTrack && !track.title.empty(), lyrics = LyricsOn();
    const std::wstring key = sys::LyricSrc::Key(track.title, track.artist); // the song this menu is about
    std::vector<sys::MediaSource> apps;
    std::wstring pinned;
    Player().Sources(apps, pinned);
    if (!song && apps.empty()) return; // nothing to open, follow or fix
    if (apps.size() > kMenuApps) apps.resize(kMenuApps);

    std::vector<popmenu::Item> items;
    if (song && !mediaOpen) items.push_back({.id = kOpen, .glyph = glyph::Music, .label = L"Open player"}), items.push_back(popmenu::Sep());
    items.push_back(popmenu::Section(L"Follow"));
    items.push_back({.id = kAuto, .glyph = glyph::Refresh, .label = L"Automatic", .checked = pinned.empty()});
    for (size_t i = 0; i < apps.size(); ++i) {
        std::wstring title = apps[i].title;
        if (title.size() > kMenuHint) title = title.substr(0, kMenuHint - 1) + L"\u2026";
        items.push_back({.id = kApp + (UINT)i, .glyph = apps[i].music ? glyph::Music : glyph::Movie, .label = apps[i].app, .hint = title, .checked = !pinned.empty() && apps[i].id == pinned});
    }
    if (lyrics) {
        auto ly = Lyrics().Get(key);
        bool known = ly && ly->done, timed = known && !ly->lines.empty();
        std::wstring head = L"Lyrics";
        if (timed && ly->offsetMs) {
            wchar_t by[32];
            swprintf_s(by, L"  \u00B7  %.2f s %s", std::abs(ly->offsetMs) / 1000.0, ly->offsetMs > 0 ? L"later" : L"earlier");
            head += by;
        }
        items.push_back(popmenu::Sep());
        items.push_back(popmenu::Section(head));
        items.push_back({.id = kWrong, .glyph = glyph::Edit, .label = L"Wrong lyrics?", .disabled = !known || !lyrAskKey.empty()});
        items.push_back({.id = kEarlier, .glyph = glyph::ChevronLeft, .label = L"Lyrics earlier", .disabled = !timed});
        items.push_back({.id = kLater, .glyph = glyph::ChevronRight, .label = L"Lyrics later", .disabled = !timed});
    }
    POINT p{};
    GetCursorPos(&p);
    popmenu::Head head{.title = song ? track.title : L"Nothing playing", .sub = song ? track.artist : L"", .glyph = glyph::Music};
    songMenuUp = true;
    UINT pick = popmenu::Pick(hwnd, items, {.at = p, .h = popmenu::Place::Left, .v = popmenu::Place::Auto}, shellNow, scale, &head);
    songMenuUp = false;
    HWND back = tasks ? tasks->Fore() : nullptr; // the bar never keeps the keyboard
    if (back && back != hwnd && IsWindow(back)) SetForegroundWindow(back);
    if (pick == kAuto) return Player().Follow(L"");
    if (pick >= kApp && pick < kApp + apps.size()) return Player().Follow(apps[pick - kApp].id);
    if (pick == kOpen) {
        if (hasTrack) Anchor(Mid(mediaR), false), SetMediaOpen(true);
        return;
    }
    if (!pick || !LyricsOn() || key != sys::LyricSrc::Key(track.title, track.artist)) return; // the song may have changed under the menu
    if (pick == kWrong) {
        Lyrics().AskVersions(track.title, track.artist, track.album, track.duration / 1e7);
        lyrAskKey = key, lyrAskUntil = GetTickCount64() + kLyricWaitMs, lyrAskAt = p;
        SyncLyrics();
        return;
    }
    auto ly = Lyrics().Get(key); // as it is now: the final version may have replaced an early one
    if (!ly) return;
    Lyrics().SetOffset(key, std::clamp(ly->offsetMs + (pick == kLater ? kNudgeMs : -kNudgeMs), -kNudgeMax, kNudgeMax));
    for (Bar* b : Docks()) b->SyncLyrics(); // every screen's dock sings the same line
}

void Bar::VersionsMenu() {
    constexpr UINT kNone = 1, kVersion = 100;
    if (popmenu::Up()) { // one opened while this was on its way: asked again until it has gone
        lyrAskUntil = GetTickCount64();
        SetTimer(hwnd, kLyricTimer, kLyricPollMs, nullptr);
        return;
    }
    const std::wstring key = std::exchange(lyrAskKey, std::wstring{});
    auto same = [&] { return LyricsOn() && key == sys::LyricSrc::Key(track.title, track.artist); };
    if (key.empty() || !same()) return;
    std::vector<sys::LyricChoice> list;
    int current = -2;
    Lyrics().Versions(key, list, current); // given up on: the list stays empty, and says so
    std::vector<popmenu::Item> items;
    if (list.empty()) items.push_back({.glyph = glyph::Search, .label = L"No versions found", .disabled = true});
    for (size_t i = 0; i < list.size(); ++i)
        items.push_back({.id = kVersion + (UINT)i, .glyph = list[i].worded ? glyph::Music : glyph::Doc, .label = list[i].source + (i == 0 ? L"  \u00B7  best match" : L""),
                         .hint = std::wstring(list[i].worded ? L"Word by word" : L"Line by line") + L"  \u00B7  " + std::to_wstring(list[i].lines) + L" lines", .checked = current == (int)i});
    if (!list.empty()) {
        items.push_back(popmenu::Sep());
        items.push_back({.id = kNone, .glyph = glyph::Close, .label = L"No lyrics", .checked = current == -1});
    }
    popmenu::Head head{.title = L"Wrong lyrics?", .sub = track.title, .glyph = glyph::Music};
    songMenuUp = true;
    UINT pick = popmenu::Pick(hwnd, items, {.at = lyrAskAt, .h = popmenu::Place::Left, .v = popmenu::Place::Auto}, shellNow, scale, &head);
    songMenuUp = false;
    HWND back = tasks ? tasks->Fore() : nullptr;
    if (back && back != hwnd && IsWindow(back)) SetForegroundWindow(back);
    int to = pick >= kVersion ? (int)(pick - kVersion) : -1;
    if (!pick || to == current || !same()) return;
    auto old = Lyrics().Get(key);
    Lyrics().PickVersion(track.title, track.artist, track.album, track.duration / 1e7, to);
    for (Bar* b : Docks()) {
        b->lyrKey.clear(); // asked for again
        b->lyrOld = old, b->lyrOldUntil = GetTickCount64() + kLyricWaitMs; // swapped on the lyrics' own thread, a moment from now
        b->SyncLyrics();
    }
}

void Bar::OnMedia() {
    sys::Track t;
    bool has = Player().Snapshot(t);
    bool started = has && t.playing && !(hasTrack && track.playing);
    track = std::move(t);
    hasTrack = has;
    if (started) Peaks().Refresh(); // follow whichever output it's playing on now
    if (!hasTrack && mediaOpen) SetMediaOpen(false);
    if (card.Shown()) ShowPreview(); // a card with the transport on it shows play or pause as it is now
    SyncLyrics(); // a new song, a seek or a pause: the sung line and its timer follow
    Redraw();
    if (!lead)
        for (Bar* b : Docks())
            if (b != this) b->OnMedia(); // one session watcher: every screen's dock shows its song
}

void Bar::SyncCover() {
    uint64_t id = hasTrack ? track.coverId : 0;
    bool bytes = hasTrack && track.cover && !track.cover->empty();
    if (id != coverId) { // a new song's art: decode once, colors from it
        coverId = id;
        cover.Reset();
        coverBlur.Reset();
        coverBg.Reset();
        coverSrc.Reset();
        if (canvas) canvas->ForgetImages(); // its brushes held the old song's pictures
        if (bytes) coverSrc = gfx::Decode(track.cover->data(), track.cover->size(), 512);
        coverTint = coverSrc != nullptr;
        if (coverTint) SetMedia(Make(mediaSeed = theme::FromBmp(coverSrc.Get())));
        else SetMedia(shellTo);
    }
    if (!coverTint || !ctx) return;
    if (!cover) {
        if (!coverSrc && bytes) coverSrc = gfx::Decode(track.cover->data(), track.cover->size(), 512); // a new device: the same art again
        if (coverSrc && SUCCEEDED(ctx->CreateBitmapFromWicBitmap(coverSrc.Get(), nullptr, &cover))) {
            coverBlur = gfx::BakeBlur(ctx.Get(), cover.Get(), kCoverBlurSigma, kCoverBlurPx); // heavy blur for the player's backdrop, baked once
            coverSrc.Reset(); // on the device now: its megabyte of pixels goes
        }
    }
}

void Bar::SyncArtBg() {
    bool wanted = artBg && cover && (mediaOpen || mediaSpring.value >= kFolded || Inside(mediaR, input.mouse)); // from the hover on: there before the player can open
    if (wanted) {
        if (!coverBg) coverBg = gfx::BakeBlur(ctx.Get(), cover.Get(), kArtBgSigma); // once per opening, never per frame
    } else if (coverBg) {
        coverBg.Reset();
        if (canvas) canvas->ForgetImages(); // its brush would keep the pixels
    }
}

void Bar::SetArtBg(bool on) {
    if (on == artBg) return;
    artBg = on;
    Redraw(); // the next frame bakes it or lets it go, see SyncArtBg
}

bool Bar::StepBars(float dt, double now) {
    bool playing = hasTrack && track.playing;
    float l = 0, r = 0;
    if (playing && !Peaks().Read(l, r)) Peaks().Refresh(); // the output changed under us: listen to the new one
    if (!playing || l + r > 0.0001f) quietSince = -1;
    else if (quietSince < 0) quietSince = now;
    else if (now - quietSince > kQuietRebindSec) Peaks().Refresh(), quietSince = now; // the old output still answers, with silence: headphones came along mid-song
    float level = std::sqrt((l + r) / 2) * vizGain / 100.0f; // sqrt lifts quiet passages so the bars stay alive; the sensitivity slider scales it
    bool moving = false;
    for (int i = 0; i < 4; ++i) {
        float wobble = 0.55f + 0.45f * std::sin((float)now * (5.0f + i * 1.7f) + i * 1.3f); // each bar on its own rhythm
        float want = playing ? anim::Clamp01(level * wobble * 1.4f) : 0;
        float& v = bars[i];
        v += (want - v) * (std::min)(1.0f, dt * 14); // quick attack, smooth fall
        moving = moving || std::fabs(want - v) > 0.01f || want > 0.01f;
    }
    bool seen = !full && sink < 0.999f && mediaShow > 0.02f && barsRect.right > barsRect.left; // tucked away, behind a fullscreen app, no room for the song, or the small size without bars: no frames at all
    return seen && (moving || playing); // a quiet moment must not stop the frames, or the bars stay flat once the music is back
}

void Bar::DrawBars(float dt, double now, bool step) { // the row's mini visualizer, as island's pill; a frame where only these move draws nothing else
    if (step) barsMoving = StepBars(dt, now);
    float a = anim::Clamp01((mediaShow - 0.4f) / 0.6f), cy = (barsRect.top + barsRect.bottom) / 2;
    if (a <= 0) return;
    const Theme& mt = inkNow ? *inkNow : mediaNow; // the song's own colors; clear: the bar's ink
    float cx = (barsRect.left + barsRect.right) / 2;
    for (int i = 0; i < 4; ++i) {
        float v = bars[i], bh = 3 + 11 * v; // island's pill bars
        barsDrawn[i] = v;
        if (Vert()) canvas->Fill(Rect(cx - bh / 2, barsRect.top + i * 6, bh, 3.5f), 1.75f, mt.accent.Mix(mt.accentHi, v).Alpha(a)); // a side dock: they grow across, as astraeus' side pill
        else canvas->Fill(Rect(barsRect.left + i * 6, cy - bh / 2, 3.5f, bh), 1.75f, mt.accent.Mix(mt.accentHi, v).Alpha(a));
    }
}

void Bar::Wave(const D2D1_RECT_F& r, const Theme& t) {
    Canvas& c = ui.C();
    uint32_t id = Ui::Id("mp.seek");
    bool known = track.duration > 0; // some apps (firefox-based browsers) never report length or position
    float v = !known ? 1.0f : preview >= 0 ? preview : (float)track.Progress();
    if (known && track.canSeek && ui.Slider(id, r, v, false)) preview = v; // preview seek while dragging
    if (ui.IsActive(id) && ui.In().released) { // commit seek on release only
        Player().Seek(v);
        preview = -1;
    }
    if (!ui.IsActive(id)) preview = -1;
    float amp = ui.Smooth(id + 1, track.playing && !ui.IsActive(id) ? 3.2f : 0, 5); // the wave flattens when paused or dragging
    float cy = (r.top + r.bottom) / 2;
    float x = w::ThumbAt(r.left, r.right, 2, anim::Clamp01(v)); // the 4 wide playhead's edge meets the ends
    const float gap = 7; // gap around the head
    float a0 = r.left + 2, a1 = known ? x - gap : r.right - 2;
    WaveLine(c, a0, a1, cy, amp, ui.Now(), t.accent, 3.5f, 28);
    if (amp >= 0.05f && a1 > a0) ui.KeepAlive();
    if (!known) return;
    if (x + gap < r.right - 2) c.Line({x + gap, cy}, {r.right - 2, cy}, t.accent.Alpha(0.3f), 3.5f);
    float grow = ui.Smooth(id + 2, ui.IsActive(id) || Inside(r, ui.In().mouse) ? 1.0f : 0, 16); // head grows on hover/drag
    c.Fill({x - 2, cy - 9 - 3 * grow, x + 2, cy + 9 + 3 * grow}, 2, t.accentHi);
}

bool Bar::StepSwell(float dt, bool playing) {
    float raw[sys::Spectrum::kBands] = {};
    if (playing) { // paused: the light sinks away and the analyser stops by itself
        spectrumAsked = ui.Now();
        if (!spectrum) spectrum = std::make_unique<sys::Spectrum>();
        spectrum->Read(raw);
    }
    const int first = 2, span = 52; // ~40 Hz to ~10 kHz, where music actually lives
    float sum = 0;
    bool alive = false;
    for (int i = 0; i < kBlobs; ++i) {
        int b0 = first + i * span / kBlobs, b1 = (std::max)(b0 + 1, first + (i + 1) * span / kBlobs);
        float want = 0;
        for (int b = b0; b < b1; ++b) want += raw[b];
        want /= (b1 - b0); // average: blobs swell, they don't spike
        float& g = swell.gain[i];
        g = (std::max)(want, g - dt * 0.12f); // its recent loudest, slowly forgotten: every blob uses its whole range at any volume
        want = anim::Clamp01((want / (std::max)(g, 0.18f) * vizGain / 100.0f - 0.30f) / 0.70f); // relative to that: quiet sinks, every hit stands up; the sensitivity slider scales it
        float& v = swell.level[i];
        v += (want - v) * (std::min)(1.0f, dt * (want > v ? 16.0f : 3.2f)); // swells fast, sinks soon after
        sum += v;
        alive = alive || v > 0.005f;
    }
    swell.heat += (sum / kBlobs - swell.heat) * (std::min)(1.0f, dt * 2.0f);
    return alive || swell.heat > 0.003f;
}

void Bar::DrawSwell(const D2D1_RECT_F& r, const Theme& t, double now) {
    Canvas& c = ui.C();
    float w = Width(r), h = Height(r), slot = w / kBlobs, tm = (float)now;
    if (swell.heat > 0.003f) c.Glow({(r.left + r.right) / 2, r.bottom}, w * 0.70f, h * (0.25f + 0.45f * swell.heat), t.accent.Alpha(0.12f + 0.33f * swell.heat)); // warm wash along the floor
    for (int i = 0; i < kBlobs; ++i) {
        float v = swell.level[i];
        if (v < 0.01f) continue;
        float drift = std::sin(tm * 0.22f + i * 2.3f) * slot * 0.35f; // each blob wanders slowly along the floor
        float x = r.left + slot * (i + 0.5f) + drift, base = r.bottom + h * 0.06f; // sits just below the edge, so only its top shows
        float rise = h * (0.35f + 1.05f * v);
        c.Glow({x, base}, slot * 1.6f * (0.85f + 0.35f * v), rise, t.accent.Alpha(0.13f + 0.52f * v)); // big and soft, melting into its neighbours
        c.Glow({x, base}, slot * 0.85f, rise * 0.70f, t.accentHi.Alpha(0.36f * v)); // a brighter heart
    }
}

void Bar::DrawPlayer(ID2D1Geometry* shape) {
    float grown = (std::max)(0.0f, mediaSpring.value);
    if (grown < 1 || !shape) return;
    Canvas& c = ui.C();
    const Theme& t = mediaNow;
    ID2D1RenderTarget* rt = c.Target();
    float a = anim::Clamp01((grown - 40) / (kMediaRise - 40));

    // the whole island takes on the song: its blurred cover and the music's light, kept inside the shape
    rt->PushLayer(D2D1::LayerParameters(pill, shape), nullptr);
    if (artBg && coverBg) { // album art background: the cover edge to edge, at full strength
        c.Image(coverBg.Get(), pill, 0, a);
        c.Fill(pill, 0, Color{0, 0, 0, kArtBgDim * a}); // darker first, whatever the cover
        c.FillV(pill, 0, t.veil.Alpha(kArtBgVeilTop * a), t.veil.Alpha(kArtBgVeilBot * a)); // then the look's own veil: the text keeps its contrast in light looks too
    } else if (coverBlur) {
        c.Image(coverBlur.Get(), pill, 0, 0.6f * a);
        c.FillV(pill, 0, t.veil.Alpha(0.58f * a), t.veil.Alpha(0.92f * a)); // darker toward the row, so it stays legible even over a white cover
    }
    if (StepSwell(ui.Real(), hasTrack && track.playing)) {
        ui.KeepAlive(); // animate until fully faded
        bool faint = artBg && coverBg;
        if (faint) rt->PushLayer(D2D1::LayerParameters(pill, nullptr, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE, D2D1::IdentityMatrix(), vizAlpha / 100.0f), nullptr);
        DrawSwell(Rect(pill.left, pill.top, Width(pill), rowTop - pill.top), t, ui.Now());
        if (faint) rt->PopLayer();
    }
    rt->PopLayer();
    if (a <= 0.01f) return;

    // widgets draw at full ink: fade them as one, clipped to the island while it grows
    rt->PushLayer(D2D1::LayerParameters(pill, shape, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE, D2D1::IdentityMatrix(), a), nullptr);
    float px = W / 2 - MediaW() / 2, y0 = pill.top + CallH() + 22; // laid out at full width, so nothing slides as it opens
    D2D1_RECT_F art = Rect(px + 24, y0, 134, 134);
    HWND island = hasTrack ? FindWindowW(L"AstraeusHost", nullptr) : nullptr; // astraeus is here: its fullscreen player, the one with the lyrics
    Ui::Hit artHit = island ? ui.Button(Ui::Id("mp.art"), art) : Ui::Hit{};
    float lift = ui.Smooth(Ui::Id("mp.art", 1), artHit.hover ? 1.0f : 0, 14);
    D2D1_RECT_F face = Inset(art, -Width(art) * 0.025f * lift, -Width(art) * 0.025f * lift); // very slightly bigger, as astraeus' cover
    c.Glow({(art.left + art.right) / 2, (art.top + art.bottom) / 2 + 8}, 84, 84, Color{0, 0, 0, 0.35f}); // a soft shadow under the art
    c.Fill(face, 20, t.cardHi);
    if (cover) c.Art(cover.Get(), coverBlur.Get(), face, 20);
    else c.Icon(glyph::Music, {(art.left + art.right) / 2, (art.top + art.bottom) / 2}, 52, t.textLow);
    if (lift > 0.01f) { // say what a click does, the tip astraeus shows on its own cover
        constexpr float kTipW = 104, kTipH = 28;
        D2D1_RECT_F tip = Rect((art.left + art.right) / 2 - kTipW / 2, art.bottom - kTipH - 10 + 4 * (1 - lift), kTipW, kTipH);
        Color fill = t.bg;
        fill.a = 0.94f; // solid even in glass, it sits on the cover
        c.Fill(tip, kTipH / 2, fill.Alpha(lift));
        c.StrokeV(tip, kTipH / 2, t.hairTop.Alpha(lift), t.hairBot.Alpha(lift), 1);
        c.Text(L"Fullscreen?", tip, Weight::Medium, 12, t.text.Alpha(lift), Align::Center);
    }
    if (artHit.clicked) {
        PostMessageW(island, WM_COMMAND, kIslandStage, 0);
        SetPanel(Panel::None);
    }

    float x = art.right + 22, w = px + kMediaW - 26 - x; // the song and its controls
    c.TextSp(Upper(track.app), Rect(x, y0, w, 14), Weight::Medium, 10.5f, t.accent, 1.6f);
    c.Text(track.title.empty() ? L"Nothing playing" : track.title, Rect(x, y0 + 16, w, 32), Weight::Medium, 24, t.text);
    std::wstring sub = track.album.empty() || track.album == track.artist ? track.artist : track.artist + L"  ·  " + track.album;
    c.Text(sub, Rect(x, y0 + 48, w, 20), Weight::Light, 14, t.textDim);

    float ww = (std::min)(w, 300.0f);
    D2D1_RECT_F seek = Rect(x, y0 + 72, ww, 22);
    Wave(seek, t);
    if (track.duration > 0) {
        double total = track.duration / 1e7, elapsed = preview >= 0 ? total * preview : track.Elapsed() / 1e7; // 100ns units
        c.Text(Clock(elapsed), Rect(x, seek.bottom - 2, 70, 14), Weight::Regular, 10.5f, t.textDim);
        c.Text(Clock(total), Rect(seek.right - 70, seek.bottom - 2, 70, 14), Weight::Regular, 10.5f, t.textDim, Align::Right);
    }

    float cy = y0 + 126, cx = x + ww / 2;
    const Theme ct = theme::Lift(t); // the play button leans toward the ink, so it stands clear of the glow behind it
    if (w::IconBtn(ui, ct, Ui::Id("mp.prev"), {cx - 58, cy}, 40, glyph::Prev, 26, track.canPrev)) Player().Previous();
    if (w::PlayBtn(ui, ct, Ui::Id("mp.play"), {cx, cy}, 48, track.playing, hasTrack)) Player().TogglePlay();
    if (w::IconBtn(ui, ct, Ui::Id("mp.next"), {cx + 58, cy}, 40, glyph::Next, 26, track.canNext)) Player().Next();
    Theme lit = t; // shuffle and repeat light up in the song's own accent, not the lifted one the transport uses
    lit.accent = t.accentHi;
    if (w::IconBtn(ui, lit, Ui::Id("mp.shuf"), {cx - 108, cy}, 34, glyph::Shuffle, 19, track.canShuf, track.shuffle)) Player().ToggleShuffle();
    if (w::IconBtn(ui, lit, Ui::Id("mp.rep"), {cx + 108, cy}, 34, track.repeat == 1 ? glyph::RepeatOne : glyph::Repeat, 19, track.canRep, track.repeat != 0))
        Player().CycleRepeat();
    if (track.shuffle) c.Dot({cx - 108, cy + 15}, 2.2f, t.accentHi); // on, as island marks it
    if (track.repeat) c.Dot({cx + 108, cy + 15}, 2.2f, t.accentHi);
    DrawWords(px + kMediaW + kWordsGap, t);
    rt->PopLayer();
    if (mediaOpen && ui.RClick(pill)) PostMessageW(hwnd, WM_APP_MENU, kMenuSong, 0); // the song's menu, after the frame
}

