#include "bar.h"

#include <algorithm>
#include <cmath>
#include <cwctype>
#include <functional>

#include "glyphs.h"
#include "chrome.h"
#include "starfall.h"
#include "overflow.h"

#include <psapi.h>
#include <shellapi.h>
#include <shlobj.h>
#include <unordered_set>

namespace {

constexpr double kPulseSec = 6; // an attention call pulses this long, then holds still: no endless frames

uint32_t TrayId(uint64_t key) { return (uint32_t)(key ^ (key >> 32)) & ~0xFu; } // low bits cleared: room for id + 1, + 8 and friends

std::wstring Lower(std::wstring s) {
    for (auto& ch : s) ch = (wchar_t)towlower(ch);
    return s;
}

float SpaceLevel(const std::vector<float>& want, float free, float least) { // the widest any space may be so the rest fits: the biggest give way first
    float total = 0;
    for (float x : want) total += x;
    if (total <= free) return 1e9f;
    std::vector<float> w = want; // sorted copy, only when they don't all fit
    std::sort(w.begin(), w.end(), std::greater<>());
    float above = 0; // those cut down to the level
    for (size_t i = 0; i < w.size(); ++i) {
        above += w[i];
        float level = (free - (total - above)) / (float)(i + 1); // the narrower ones keep their width
        if (i + 1 == w.size() || level >= w[i + 1]) return (std::max)(least, level);
    }
    return least;
}

}

float Bar::TrayRise() const {
    int n = TrayCount();
    int rows = (std::max)(1, (n + kTrayCols - 1) / kTrayCols); // rounded up; an empty tray still opens one row
    return rows * kTrayCell + 44; // and a line for the hovered icon's name
}

bool Bar::StepSprings(float dt) {
    callSpring.target = 0; // an app flashing for attention: its dock icon says so, nothing drops down
    peekSpring.target = pillUp && !AnyOpen() ? kPeekRise : 0; // a panel opening puts the pill away
    mediaSpring.target = mediaOpen && hasTrack ? kMediaRise : 0; // the player folds away when the song ends
    traySpring.target = trayOpen ? TrayRise() : 0;
    setSpring.target = setOpen ? kSetRise : 0;
    sheetSpring.target = sheetOpen ? SheetRise() : 0;
    qsSpring.target = qsOpen ? QuickRise() : 0;
    calSpring.target = calOpen ? CalRise() : 0;
    launchSpring.target = launchOpen ? LaunchRise() : 0;
    wgSpring.target = wgOpen ? WidgetRise() : 0;
    for (anim::Spring* s : {&peekSpring, &callSpring, &mediaSpring, &traySpring, &setSpring, &sheetSpring, &qsSpring, &calSpring, &launchSpring, &wgSpring})
        s->damp = s->target > 0 ? (look.reduceMotion ? 1.0f : 0.62f) : 0.92f; // island's feel: a little bounce opening, a calm settle closing
    bool a = callSpring.Step(dt) | peekSpring.Step(dt); // bitwise, so both always step; || would skip the second
    bool b = mediaSpring.Step(dt);
    bool c = traySpring.Step(dt);
    bool d = setSpring.Step(dt);
    bool e = sheetSpring.Step(dt);
    bool f = qsSpring.Step(dt);
    bool g = calSpring.Step(dt);
    bool h = launchSpring.Step(dt);
    bool i = wgSpring.Step(dt);
    return a || b || c || d || e || f || g || h || i; // any still moving keeps frames coming
}

namespace {
constexpr float kSideGap = 10; // between a side dock and the panel beside it
constexpr float kOverGap = 10; // and between a bottom dock and the panel over it
constexpr float kBodyReach = 4; // how far the dock's own pass reaches toward the panel: room for a focus ring, well short of the gap
constexpr float kBodyRoom = 24; // and everywhere else: its shadow
constexpr float kWordsRate = 11; // the player widening for its lyrics
constexpr float kShadeEps = 0.004f; // one step of an 8 bit color: nobody sees the rest
}

bool Bar::Layout(float dt) {
    // the dock hides while a window overlaps it; the toolbar always stays
    float hideTo = WantsTucked() ? 1.0f : 0.0f;
    bool sinking = anim::Approach(sink, hideTo, hideTo > 0 ? 7.0f : 12.0f, dt); // slips away gently, comes back quick
    // the top bar: off, or slipping up while a window reaches under it, back when the mouse touches the top edge
    float topTo = TopAuto() && topCovered && !topPeek && !(AnyOpen() && cardDown) && !Inside(capL, input.mouse) && !Inside(capR, input.mouse) ? 1.0f : 0.0f;
    if (!TopOn()) topSink = 1;
    else sinking = anim::Approach(topSink, topTo, topTo > 0 ? 7.0f : 12.0f, dt) || sinking;
    float lift = topSink * (kBarH + 2);
    barR = TopOn() ? D2D1_RECT_F{0, -lift, W, kBarH - lift} : D2D1_RECT_F{};
    sinking = anim::Approach(shadeTopNow, shadeTop, 5, dt) || sinking; // the glass smokes and clears gently
    sinking = anim::Approach(shadeBotNow, shadeBot, 5, dt) || sinking;
    bool shading = anim::Approach(glassShade, glassTo, 9, dt, kShadeEps); // what's behind a panel is read as it opens, the answer comes a moment in; only panels wear it, the dock holds still

    bool showMedia = cfg.song && hasTrack && !track.title.empty();
    if (showMedia && (track.title != mediaMeasured || track.artist != mediaMeasuredBy)) { // sized to the song, measured once per song; compared in place, no string built each frame
        mediaMeasured = track.title, mediaMeasuredBy = track.artist;
        std::wstring line = track.artist.empty() ? track.title : track.title + L" - " + track.artist;
        mediaTextW = (std::clamp)(TextW(line, Weight::Regular, kBarText) + 2, 40.0f, 220.0f); // a long one is cut with an ellipsis
    }
    bool moving = anim::Approach(mediaShow, showMedia ? 1.0f : 0.0f, 10, dt) || sinking;

    // the dock: start, show desktop, a separator, the apps, a separator, the recycle bin, the song; it packs closer before any app is left out
    int apps = tasks ? (int)tasks->Apps().size() : 0;
    float others = 0; // everything but the apps: start, the widgets with a gap after each (the apps' too), the status and show desktop
    std::vector<float>& spaces = spaceWs; // the spaces' own widths: they give way before an app is left out; kept, so no allocation per frame
    spaces.clear();
    for (const WgSlot& s : wgSlots)
        if (s.kind == kWgSpace) spaces.push_back((float)(s.size >= kSpaceMin ? s.size : kSpaceDef)), others += kWegGap;
        else if (float w = s.kind == kWgApps ? 0 : WidgetW(s.kind, s.size); w > 0 || s.kind != kWgMedia) others += w + kWegGap; // a song switched off takes no room
    float ends = 2 * kWegPad + kSlot + kWegSep + others + (editing ? kIcon + kWegGap : 0) + (TopOn() ? 0 : kWegSep + statusW);
    float dockSpan = Vert() ? winH : W, margin = Margin(); // the screen along the dock; floating off the edge, or stuck to it
    bool wideRow = Fixed(); // to one side, or stretched over a maximized window
    int lenPm = wideRow ? 0 : LenNow();
    float ownLen = lenPm > 0 ? (std::clamp)(dockSpan * lenPm / prefs::Settings::kLenMax, ends + kIcon + kWegGap, dockSpan - 2 * margin) : 0; // a length of its own, never so short its widgets and the "+N" tile can't sit in it
    float room = (ownLen > 0 ? ownLen : dockSpan - 2 * kIcon) - ends; // fitting its contents, the screen's edges keep a margin
    float free = room - apps * kAppSlot; // what the spaces may take with every app at full size
    spaceCap = SpaceLevel(spaces, free, (float)kSpaceMin);
    float spaced = 0;
    for (float s : spaces) spaced += (std::min)(s, spaceCap);
    spaceSlack = (std::max)(0.0f, free - spaced);
    ends += spaced, room -= spaced;
    SyncTrayOnly();
    int every = apps + (int)trayOnly.size(); // what fitting would hold, every app at full size, whatever length it has now
    fitLen = (std::min)(dockSpan - 2 * kIcon, ends + (every > 0 ? every * kAppSlot - kWegGap : 0));
    int extra = (std::min)((int)trayOnly.size(), (std::max)(0, (int)(room / kSlotMin) - 1)); // background apps from the tray, after the rest: they take room too
    trayOnly.resize((size_t)extra);
    slotW = apps + extra > 0 ? (std::clamp)(room / (apps + extra), kSlotMin, kAppSlot) : kAppSlot;
    dockCount = (std::clamp)((int)(room / slotW) - extra, 0, apps);
    if (dockCount < apps) dockCount = (std::clamp)((int)((room - kIcon - kWegGap) / slotW) - extra, 0, apps); // not all fit: one spot goes to the "+N" tile
    moreN = apps - dockCount;
    int shown = dockCount + extra;
    appsW = (shown > 0 ? shown * slotW - kWegGap : 0) + (moreN > 0 ? (shown > 0 ? kWegGap : 0) + kIcon : 0);
    rowContent = ends + appsW;
    float want = wideRow ? W - 2 * margin : ownLen > 0 ? ownLen : rowContent; // to one side: the dock runs the screen's width, its two groups at the ends
    if (rowW <= 0 || studioGrip == kGripStart || studioGrip == kGripEnd) rowW = want; // first frame: no ease in from nothing; an end being dragged follows the mouse
    moving = anim::Approach(rowW, want, 14, dt, kPosEps) || moving;
    dockEasing = moving; // from here on only the panel moves
    float floorY = winH - margin + sink * (kWegH + margin + 4); // tucked: the whole dock below the screen's edge
    rowTop = floorY - kWegH;
    wegR = {W / 2 - rowW / 2, rowTop, W / 2 + rowW / 2, floorY};
    wegHit = {wegR.left, rowTop, wegR.right, winH}; // down to the screen's edge, so the mouse can rest there
    if (Vert()) { // at a side: a column, centered on the screen's height; tucked, it slides out past that edge
        float out = sink * (kWegH + margin + 4), left = cfg.edge == 1 ? margin - out : W - margin - kWegH + out, top = winH / 2 - rowW / 2;
        rowTop = winH - margin - kWegH; // panels still lay out as over a bottom dock; cardOff carries them beside the column
        wegR = {left, top, left + kWegH, top + rowW};
        wegHit = cfg.edge == 1 ? D2D1_RECT_F{0, top, wegR.right, wegR.bottom} : D2D1_RECT_F{wegR.left, top, W, wegR.bottom};
    }
    if (!moon) { // the dock floats without reserving room: astraeus' sidebar reads how far it rises, to end above it
        static int reachSaved = -1;
        int reach = Vert() ? 0 : (int)std::lround((margin + kWegH) * scale); // at rest, whatever this frame's tuck
        if (reach != reachSaved) prefs::SaveNum(L"DockReach", reach), reachSaved = reach;
    }

    // a dropdown: laid out where it always grew, centered and rising from rowTop; cardOff hangs it under the toolbar, or over the dock
    float open = anim::Clamp01(mediaSpring.value / kMediaRise), pk = anim::Clamp01(PeekH() / kPeekRise);
    float tr = anim::Clamp01(traySpring.value / TrayRise()), set = anim::Clamp01(setSpring.value / kSetRise);
    float sheet = anim::Clamp01(sheetSpring.value / SheetRise());
    float qs = anim::Clamp01(qsSpring.value / QuickRise()), cal = anim::Clamp01(calSpring.value / CalRise()), ln = anim::Clamp01(launchSpring.value / LaunchRise());
    float wgRise = WidgetRise(), wg = wgRise > 0 ? anim::Clamp01(wgSpring.value / wgRise) : 0; // edit mode's gallery lives in the editor over the wallpaper: no rise
    float gridW = (std::clamp)(TrayCount(), 1, kTrayCols) * kTrayCell + 40; // the tray grid, with its margins
    bool widening = mediaOpen && anim::Approach(lyrWide, lyrShow ? 1.0f : 0.0f, kWordsRate, dt); // closing, it keeps the width it had
    moving = widening || moving;
    float wide = 0, openK = 0;
    for (auto [to, k] : {std::pair{MediaW(), open}, std::pair{kPeekW, pk}, std::pair{gridW, tr}, std::pair{(std::min)(kSetW, W - 24), set}, std::pair{kSheetW, sheet},
                         std::pair{kQsW, qs}, std::pair{kCalW, cal}, std::pair{kLaunchW, ln}, std::pair{WidgetPanelW(), wg}})
        if (k > 0.001f) wide = (std::max)(wide, to * (0.25f + 0.75f * k)), openK = (std::max)(openK, k); // grows out of its icon: narrow at first, full width once up
    float grown = Grown();
    if (!AnyOpen() && grown - PeekH() - CallH() < 0.5f) cardDown = true, anchorX = W - 8 - kPeekW / 2; // a notification arrives in the top right corner; a closing popup keeps its place until it's gone
    pill = grown > 0.5f && wide > 1 ? D2D1_RECT_F{W / 2 - wide / 2, rowTop - grown, W / 2 + wide / 2, rowTop} : D2D1_RECT_F{};
    bool side = Vert() && !cardDown; // beside a column: the anchor is a height, the panel centered on it
    float half = side ? grown / 2 : wide / 2, span = side ? winH : W;
    float cx = (std::clamp)(anchorX, half + 8, (std::max)(half + 8, span - half - 8)); // kept on screen
    float cardWant = anchorX + (cx - anchorX) * openK; // centered on the icon while it's small, sliding to where it fits as it opens
    if (grown < 0.5f || cardX == 0) cardX = cardWant, cardMoving = false; // nothing showing: it starts on the icon
    else cardMoving = anim::Approach(cardX, cardWant, 22, dt, kPosEps), moving = cardMoving || moving; // moved to another module while open: it glides there
    cardMoving = cardMoving || widening;
    cardOff = {cardX - W / 2, cardDown ? kCardTop - pill.top : -kOverGap};
    if (side && pill.right > pill.left) cardOff = {cfg.edge == 1 ? wegR.right + kSideGap - pill.left : wegR.left - kSideGap - pill.right, cardX - grown / 2 - pill.top}; // next to the column, toward the screen's middle
    return moving || shading;
}

D2D1_RECT_F Bar::DockBody() const {
    D2D1_RECT_F r = Inset(wegR, -kBodyRoom, -kBodyRoom);
    if (!Vert()) r.top = wegR.top - kBodyReach;
    else if (cfg.edge == 1) r.right = wegR.right + kBodyReach;
    else r.left = wegR.left - kBodyReach;
    return r;
}

D2D1_RECT_F Bar::CardRest() const { // Layout's own sums, with the springs at their targets and the dock fully out
    float rise = 0, wide = 0;
    float gridW = (std::clamp)(TrayCount(), 1, kTrayCols) * kTrayCell + 40;
    for (auto [s, w] : {std::pair{&mediaSpring, MediaRestW()}, std::pair{&peekSpring, kPeekW}, std::pair{&traySpring, gridW}, std::pair{&setSpring, (std::min)(kSetW, W - 24)}, std::pair{&sheetSpring, kSheetW},
                        std::pair{&qsSpring, kQsW}, std::pair{&calSpring, kCalW}, std::pair{&launchSpring, kLaunchW}, std::pair{&wgSpring, WidgetPanelW()}})
        if (s->target > 0) rise += s->target, wide = (std::max)(wide, w);
    if (rise <= 0) return {}; // closing, or nothing open
    bool side = Vert() && !cardDown;
    float half = side ? rise / 2 : wide / 2, span = side ? winH : W, off = Margin() + kWegH; // off: the dock's far side, from its screen edge
    float mid = (std::clamp)(anchorX, half + 8, (std::max)(half + 8, span - half - 8));
    if (side) return Rect(cfg.edge == 1 ? off + kSideGap : W - off - kSideGap - wide, mid - rise / 2, wide, rise);
    return Rect(mid - wide / 2, cardDown ? kCardTop : winH - off - kOverGap - rise, wide, rise);
}

void Bar::PaintShape(ID2D1Geometry* shape, const Theme& t) { // a panel: island's material, its gloss and rim
    if (!shape) return;
    Canvas& c = *canvas;
    c.FillGeometry(shape, Body(t), true); // the dock's opacity, so a panel reads as part of it. kept: an outline at rest is tessellated once
    if (t.stars) starfall::Sky(c, pill, 0, t, skyT, Body(t).a, 1, shape, 1, skyDrift); // island's starfall: its orb drifts while the dropdown is open
    else if (D2D1_RECT_F all{}; t.chrome && SUCCEEDED(shape->GetBounds(nullptr, &all)))
        chrome::Metal(c, all, 0, skyDrift ? skyT : 0, Body(t).a, shape); // chrome: the metal flows while the dropdown is open; over the whole shape, so its brush covers every pixel
    if (!t.glass) return;
    if (glassShade > 0.01f) c.FillGeometry(shape, Tint(glassShade), true);
    D2D1_RECT_F o = pill; // island's glass: gloss from the top, a bright rim
    c.FillGeoV(shape, {o.left, o.top, o.right, o.top + (std::min)(Height(o), 90.0f)}, t.sheen, t.sheen.Alpha(0), true);
    c.StrokeGeo(shape, Color{1, 1, 1, 0.26f}, 1.2f, true);
}

ComPtr<ID2D1Geometry> Bar::Shape() const { // the open dropdown's outline, in its own layout
    if (pill.right <= pill.left) return nullptr;
    if (shapeCache && std::fabs(pill.left - shapeFor.left) < 0.01f && std::fabs(pill.top - shapeFor.top) < 0.01f && std::fabs(pill.right - shapeFor.right) < 0.01f &&
        std::fabs(pill.bottom - shapeFor.bottom) < 0.01f)
        return shapeCache; // at rest: the same outline every frame, built once
    shapeFor = pill;
    shapeCache = BuildShape();
    return shapeCache;
}

ComPtr<ID2D1Geometry> Bar::BuildShape() const {
    ComPtr<ID2D1RoundedRectangleGeometry> g;
    float r = (std::min)(CardRadius(), Height(pill) / 2);
    if (FAILED(gfx::D2D()->CreateRoundedRectangleGeometry({pill, r, r}, &g))) return nullptr;
    return g;
}

const TaskApp* Bar::FindApp(const std::wstring& key) const {
    if (!tasks || key.empty()) return nullptr;
    for (const auto& a : tasks->Apps())
        if (a.key == key) return &a;
    return nullptr;
}

float Bar::TextW(const std::wstring& s, Weight w, float size) { // measured once per string, weight and size: tips, chips and labels ask every frame
    if (s.empty()) return 0;
    constexpr size_t kMeasuredMax = 256; // titles and tips come and go: forget them all now and then
    uint64_t key = 1469598103934665603ull; // fnv-1a over the words, then weight and size: looked up every frame without building a string
    for (wchar_t ch : s) key = (key ^ (uint64_t)ch) * 1099511628211ull;
    key = (key ^ (uint64_t)w) * 1099511628211ull;
    key = (key ^ (uint64_t)std::lround(size * 8)) * 1099511628211ull; // the same words in another weight or size measure differently
    if (auto it = textWs.find(key); it != textWs.end() && it->second.first == s) return it->second.second; // the words compared too: a hash alone could collide
    ComPtr<IDWriteTextLayout> lay;
    DWRITE_TEXT_METRICS m{};
    if (FAILED(gfx::DWrite()->CreateTextLayout(s.c_str(), (UINT32)s.size(), gfx::TextFmt(w, size, Align::Left), 4096, 64, &lay)) || // wide enough never to wrap
        FAILED(lay->GetMetrics(&m)))
        return 0;
    if (textWs.size() >= kMeasuredMax) textWs.clear();
    float width = std::ceil(m.widthIncludingTrailingWhitespace) + 1; // a box exactly this wide can come up a hair short: the words wrap and trim to "Affin..."
    textWs[key] = {s, width};
    return width;
}

void Bar::DrawApp(const TaskApp* a, const D2D1_RECT_F& r, float alpha, const Theme& t, UINT px) {
    if (alpha <= 0.01f || Width(r) < 1) return; // invisible: skip the icon lookup too
    Canvas& c = ui.C();
    if (ID2D1Bitmap* own = a && !iconPaths.empty() ? CustomIcon(a->key, px ? px : IconPx()) : nullptr) { // the one the user picked for it
        c.Pixels(own, r, alpha);
        return;
    }
    if (ID2D1Bitmap* bmp = a ? icons.Get(ctx.Get(), *a, px ? px : IconPx()) : nullptr) { // cached per app, at the largest pixel size asked for
        c.Pixels(bmp, r, alpha);
        return;
    }
    if (a && icons.Pending(a->key)) { // still being read: a faint plate where it'll be
        c.Fill(r, Width(r) * 0.3f, t.text.Alpha(0.06f * alpha));
        return;
    }
    c.Fill(r, Width(r) * 0.3f, t.cardHi.Alpha(alpha)); // no icon anywhere: its initial on a tile
    std::wstring letter(1, a && !a->name.empty() ? (wchar_t)std::towupper(a->name[0]) : L'?');
    float h = Height(r);
    c.Text(letter, Rect(r.left, r.top + h * 0.16f, Width(r), h * 0.75f), Weight::Semi, h * 0.5f, t.accentHi.Alpha(alpha), Align::Center);
}

void Bar::WinLogo(D2D1_POINT_2F o, float size, Color top, Color bottom) { // the windows logo: four panes
    float s = size * 0.92f, gap = s * 0.08f, q = (s - gap) / 2;
    for (int i = 0; i < 4; ++i) {
        float x = o.x - s / 2 + (i % 2) * (q + gap), y = o.y - s / 2 + (i / 2) * (q + gap);
        ui.C().FillV(Rect(x, y, q, q), q * 0.14f, top, bottom);
    }
}

bool Bar::LabelButton(const Theme& t, uint32_t id, const D2D1_RECT_F& r, int glyph, const wchar_t* label) {
    Canvas& c = ui.C();
    Ui::Hit h = ui.Button(id, r);
    float hov = ui.Smooth(id + 1, h.hover ? 1.0f : 0, 16), cy = (r.top + r.bottom) / 2;
    c.Fill(r, Height(r) / 2, t.text.Alpha(0.06f + 0.07f * hov));
    Color ink = t.textDim.Mix(t.text, 0.4f + 0.6f * hov);
    if (glyph == kLogo) WinLogo({r.left + 18, cy}, 13, t.accentHi, t.accent); // the logo isn't in the icon font: drawn
    else c.Icon(glyph, {r.left + 18, cy}, 17, ink);
    c.Text(label, Rect(r.left + 32, cy - 9, Width(r) - 40, 18), Weight::Medium, 11.5f, ink);
    return h.clicked;
}

ID2D1Bitmap* Bar::TrayBitmap(const TrayItem& it) { return IconBitmap(it.icon, it.key, it.ver); }

ID2D1Bitmap* Bar::IconBitmap(HICON icon, uint64_t key, uint64_t ver) {
    if (!icon || !ctx) return nullptr; // no device yet, or the app sent no icon
    TrayBmp& b = trayBmps[key];
    if (b.bmp && b.ver == ver) return b.bmp.Get(); // ver bumps whenever the app swaps its icon
    b.bmp.Reset();
    b.ver = ver;
    ComPtr<IWICBitmap> wic;
    ComPtr<IWICBitmapSource> pbgra;
    if (SUCCEEDED(gfx::Wic()->CreateBitmapFromHICON(icon, &wic)) && SUCCEEDED(WICConvertBitmapSource(GUID_WICPixelFormat32bppPBGRA, wic.Get(), &pbgra)))
        ctx->CreateBitmapFromWicBitmap(pbgra.Get(), nullptr, &b.bmp);
    return b.bmp.Get();
}

void Bar::OpenOverflow() {
    if (overflowUp || overflow::Shown()) return overflow::Close(); // a second click puts it away, as windows' chevron
    SetPanel(Panel::None); // one thing open at a time
    bool dock = !TopOn(); // the tray sits in the dock: the flyout rises over it instead
    float cx = (trayR.left + trayR.right) / 2;
    POINT anchor = ToScreen({cx, dock ? wegR.top : capR.bottom});
    int edge = ToScreen({0, dock ? wegR.top - 8 : kCardTop}).y; // just under the top bar, or just over the dock, as the panels
    overflowFore = GetForegroundWindow();
    if (overflow::Open(anchor, edge, !dock)) return; // shown and placed once explorer says so: Tasks::kOverflow
    Anchor(cx, !dock);
    SetTrayOpen(true); // explorer's hidden icon menu is off: the bar's own grid instead
}

void Bar::SyncPromoted() {
    bool changed = overflow::PromotedChanged();
    uint64_t set = 1469598103934665603ull; // fnv over the icons' keys: the list is worked out again only when they change
    if (tray)
        for (const TrayItem& it : tray->Items())
            if (it.Shown()) set = (set ^ it.key) * 1099511628211ull;
    if (!changed && set == promotedFor) return;
    promotedFor = set;
    promoted.clear();
    if (tray)
        for (const TrayItem& it : tray->Items())
            if (it.Shown() && overflow::Promoted(it.owner, it.id)) promoted.push_back(it.key);
}

void Bar::DrawTrayGrid(const Theme& t, ID2D1Geometry* shape) {
    float rise = (std::max)(0.0f, traySpring.value);
    if (rise < 1 || !tray || !shape) return;
    Canvas& c = ui.C();
    ID2D1RenderTarget* rt = c.Target();
    float a = anim::Clamp01((rise - 16) / (TrayRise() - 16));
    if (a <= 0.01f) return;
    rt->PushLayer(D2D1::LayerParameters(pill, shape, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE, D2D1::IdentityMatrix(), a), nullptr); // inside the island, fading in as it grows
    const auto& items = tray->Items();
    int n = TrayCount(), cols = (std::clamp)(n, 1, kTrayCols);
    float x0 = W / 2 - cols * kTrayCell / 2, y0 = pill.top + CallH() + 12; // centered, below a call strip if one is showing
    int k = 0, pick = -1;
    bool right = false;
    D2D1_POINT_2F at{};
    const std::wstring* tip = nullptr;
    for (size_t i = 0; i < items.size(); ++i) {
        if (!items[i].Shown()) continue;
        D2D1_RECT_F r = Rect(x0 + (k % cols) * kTrayCell, y0 + (k / cols) * kTrayCell, kTrayCell, kTrayCell);
        ++k;
        uint32_t id = TrayId(items[i].key) + 8; // keyed on the icon, not its cell, so hover survives a reshuffle
        Ui::Hit h = ui.Button(id, r);
        if (h.hover) tip = &items[i].tip;
        float hov = ui.Smooth(id + 1, h.hover ? 1.0f : 0, 16);
        if (hov > 0.01f) c.Fill(Inset(r, 3, 3), (kTrayCell - 6) / 2, t.text.Alpha(0.09f * hov));
        if (ID2D1Bitmap* b = TrayBitmap(items[i])) c.Image(b, Rect((r.left + r.right) / 2 - 10, (r.top + r.bottom) / 2 - 10, 20, 20), 0, 1);
        trayAt[items[i].key] = r;
        if (h.clicked || (input.rclick && Inside(r, input.mouse))) pick = (int)i, right = !h.clicked, at = {(r.left + r.right) / 2, r.top}; // acted on after the layer pops
    }
    int ghostPick = -1;
    for (size_t g = 0; g < ghosts.size(); ++g) { // icons only explorer heard of: windows' own picture of them; a click brings the app forward
        D2D1_RECT_F r = Rect(x0 + (k % cols) * kTrayCell, y0 + (k / cols) * kTrayCell, kTrayCell, kTrayCell);
        ++k;
        uint32_t id = Ui::Id("tray.ghost", (int)g);
        Ui::Hit h = ui.Button(id, r);
        if (h.hover) tip = &ghosts[g].tip;
        float hov = ui.Smooth(id + 1, h.hover ? 1.0f : 0, 16);
        if (hov > 0.01f) c.Fill(Inset(r, 3, 3), (kTrayCell - 6) / 2, t.text.Alpha(0.09f * hov));
        Ghost& gh = ghosts[g];
        if (!gh.bmp && gh.px && ctx) ctx->CreateBitmapFromWicBitmap(gh.px.Get(), nullptr, &gh.bmp); // made lazily, on the device that draws it
        if (gh.bmp) c.Image(gh.bmp.Get(), Rect((r.left + r.right) / 2 - 10, (r.top + r.bottom) / 2 - 10, 20, 20), 0, 1);
        if (h.clicked || (input.rclick && Inside(r, input.mouse))) ghostPick = (int)g; // its own menu lives with explorer: the app itself is the most we can open
    }
    if (tip && !tip->empty()) { // what the hovered icon is, in the strip below the grid
        std::wstring line = tip->substr(0, tip->find(L'\n')); // first line only: tooltips run long
        c.Text(line, Rect(pill.left + 20, rowTop - 22, Width(pill) - 40, 16), Weight::Medium, 11, t.textDim, Align::Center);
    }
    rt->PopLayer();
    if (pick >= 0) tray->Click((size_t)pick, right, ToScreen(at)); // the app may open a menu: never mid-draw
    if (ghostPick >= 0) {
        SetTrayOpen(false);
        GhostOpen(ghosts[ghostPick].exe);
    }
}

void Bar::GhostOpen(const std::wstring& exe) { // the app itself: its window if it has one, else start it, which brings an already running one forward
    if (tasks)
        for (int i = 0; i < (int)tasks->Apps().size(); ++i)
            if (!tasks->Apps()[i].wins.empty() && _wcsicmp(tasks->Apps()[i].exe.c_str(), exe.c_str()) == 0) return tasks->Click(i);
    ShellExecuteW(nullptr, L"open", exe.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

void Bar::DrawCalling(const Theme& t, ID2D1Geometry* shape) {
    HWND who = nullptr;
    int ai = tasks ? tasks->Calling(&who) : -1;
    if (ai >= 0) {
        const TaskApp& app = tasks->Apps()[ai];
        if (app.key != callKey || who != callWin) callSince = ui.Now(); // a new call: pulse again
        callKey = app.key;
        callName = app.name;
        callWin = who;
    }
    float h = CallH();
    if (h < 1 || callKey.empty() || !shape) return;
    Canvas& c = ui.C();
    ID2D1RenderTarget* rt = c.Target();
    float a = anim::Clamp01((h - 14) / (kCallRise - 14));
    D2D1_RECT_F pr = Rect(pill.left, pill.top, Width(pill), h);
    Ui::Hit hit = ui.Button(Ui::Id("calling"), pr);
    if (hit.clicked && callWin && IsWindow(callWin)) Tasks::Activate(callWin); // the window may have closed meanwhile
    bool pulsing = ai >= 0 && ui.Now() - callSince < kPulseSec;
    float pulse = pulsing ? 0.5f + 0.5f * std::sin((float)(ui.Now() - callSince) * 4.0f) : 0.6f; // about two-thirds of a beat a second
    if (pulsing) ui.KeepAlive(); // frames only while it actually pulses
    if (a <= 0.01f) return;

    rt->PushLayer(D2D1::LayerParameters(pill, shape, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE, D2D1::IdentityMatrix(), a), nullptr);
    float cy = pr.top + kCallRise / 2 + 2, x0 = W / 2 - kCallW / 2 + 24; // rides the top of the island as it grows
    c.Glow({x0 + 12, cy}, 48, 30, t.accent.Alpha(0.16f + 0.24f * pulse));
    DrawApp(FindApp(callKey), Rect(x0, cy - 13, 26, 26), 1, t);
    float x = x0 + 26 + 12, w = W / 2 + kCallW / 2 - 40 - x;
    c.Text(callName, Rect(x, cy - 17, w, 18), Weight::Medium, 13.5f, t.text);
    c.Text(L"wants your attention", Rect(x, cy + 1, w, 15), Weight::Light, 11, t.textDim);
    c.Dot({W / 2 + kCallW / 2 - 26, cy}, 3.5f + 1.5f * pulse, t.accentHi);
    rt->PopLayer();
}

void Bar::SyncGhosts() { // read when the tray opens and once after start: never on a timer
    if (ghostLoading) return;
    ghostLoading = true;
    std::vector<DWORD> owners; // apps that did give us their icon
    if (tray)
        for (const auto& it : tray->Items()) {
            DWORD pid = 0;
            GetWindowThreadProcessId(it.owner, &pid);
            if (pid) owners.push_back(pid);
        }
    HWND to = hwnd;
    std::thread([to, owners = std::move(owners)] { // opens every process and walks windows' icon list: too slow for the ui thread, the old list shows meanwhile
        HRESULT co = CoInitializeEx(nullptr, COINIT_MULTITHREADED); // the snapshots are decoded here
        auto* got = new std::vector<Ghost>(ReadGhosts(owners));
        if (!PostMessageW(to, WM_APP_GHOSTS, 0, (LPARAM)got)) delete got; // the bar went away meanwhile
        if (SUCCEEDED(co)) CoUninitialize();
    }).detach();
}

void Bar::OnGhosts(LPARAM lp) {
    ghostLoading = false;
    auto* got = reinterpret_cast<std::vector<Ghost>*>(lp);
    if (!got) return;
    bool changed = got->size() != ghosts.size();
    ghosts = std::move(*got);
    delete got;
    if (changed && trayOpen && TrayCount() == 0) SetTrayOpen(false); // the last icon went
    if (changed || trayOpen) Redraw(); // the same number may still be other apps
}

std::vector<Bar::Ghost> Bar::ReadGhosts(const std::vector<DWORD>& owners) { // on a worker: touches nothing of the bar's
    std::vector<Ghost> keep;
    std::unordered_set<std::wstring> running, owned;
    DWORD pids[1024], got = 0; // plenty for a desktop; extras are just not seen
    if (EnumProcesses(pids, sizeof(pids), &got)) // every exe running now, by full path
        for (DWORD i = 0; i < got / sizeof(DWORD); ++i)
            if (HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pids[i])) { // the limited right works even on elevated processes
                wchar_t path[MAX_PATH];
                DWORD n = MAX_PATH;
                if (QueryFullProcessImageNameW(p, 0, path, &n)) running.insert(Lower(path));
                CloseHandle(p);
            }
    for (DWORD pid : owners)
        if (HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid)) {
            wchar_t path[MAX_PATH];
            DWORD n = MAX_PATH;
            if (QueryFullProcessImageNameW(p, 0, path, &n)) owned.insert(Lower(path));
            CloseHandle(p);
        }
    HKEY root = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Control Panel\\NotifyIconSettings", 0, KEY_READ, &root) == ERROR_SUCCESS) {
        wchar_t sub[64];
        for (DWORD i = 0; i < 256; ++i) { // one subkey per icon windows has ever seen
            DWORD sn = 64;
            if (RegEnumKeyExW(root, i, sub, &sn, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS) break; // ERROR_NO_MORE_ITEMS ends it
            wchar_t exe[MAX_PATH * 2] = {}, tip[256] = {};
            DWORD en = sizeof(exe), tn = sizeof(tip);
            if (RegGetValueW(root, sub, L"ExecutablePath", RRF_RT_REG_SZ, nullptr, exe, &en) != ERROR_SUCCESS) continue;
            RegGetValueW(root, sub, L"InitialTooltip", RRF_RT_REG_SZ, nullptr, tip, &tn); // optional: stays empty if missing
            std::wstring path = exe;
            if (path.size() > 38 && path[0] == L'{') { // a known folder's id, then the rest of the path
                GUID g;
                PWSTR base = nullptr;
                if (SUCCEEDED(CLSIDFromString(path.substr(0, 38).c_str(), &g)) && SUCCEEDED(SHGetKnownFolderPath(g, 0, nullptr, &base))) path = std::wstring(base) + path.substr(38);
                CoTaskMemFree(base); // freed even on failure, as the docs ask
            }
            std::wstring low = Lower(path);
            if (!running.count(low) || owned.count(low)) continue; // not running, or we already have its real icon
            bool dup = false;
            for (const auto& gh : keep) dup = dup || Lower(gh.exe) == low;
            if (dup) continue; // one entry per exe, though windows may keep several
            DWORD bn = 0;
            if (RegGetValueW(root, sub, L"IconSnapshot", RRF_RT_REG_BINARY, nullptr, nullptr, &bn) != ERROR_SUCCESS || bn < 8 || bn > (1u << 20)) continue;
            std::vector<uint8_t> png(bn);
            if (RegGetValueW(root, sub, L"IconSnapshot", RRF_RT_REG_BINARY, nullptr, png.data(), &bn) != ERROR_SUCCESS) continue;
            Ghost gh;
            gh.exe = path;
            gh.tip = tip;
            gh.px = gfx::Decode(png.data(), png.size(), 64); // the snapshot is a png; 64 px is ample for a 20 dip cell
            if (gh.px) keep.push_back(std::move(gh));
        }
        RegCloseKey(root);
    }
    return keep;
}
