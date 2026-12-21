// Glass look, as island's: the island sits on a live blur of whatever is behind it, cut to its exact shape.
// Only built while glass is the look; dark and light keep the plain composition path and never load any of this.
// windows headers first: they declare their own Color, which must not bind to ours from gfx.h
#include <windows.h>
#include <dwmapi.h>
#include <DispatcherQueue.h>
#include <windows.graphics.interop.h>
#include <windows.ui.composition.interop.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Numerics.h>
#include <winrt/Windows.Graphics.h>
#include <winrt/Windows.Graphics.DirectX.h>
#include <winrt/Windows.System.h>
#include <winrt/Windows.UI.Composition.Desktop.h>
#include <winrt/Windows.UI.Composition.h>

#include <array>

#include "bar.h"

namespace WUC = winrt::Windows::UI::Composition;
namespace abi = ABI::Windows::UI::Composition;

namespace {

constexpr DWORD kUseHostBackdrop = 17; // DWMWA_USE_HOSTBACKDROPBRUSH, older sdks don't name it

bool EnsureQueue() { // composition needs a dispatcher queue on the ui thread, made once on first use
    static const bool ok = [] {
        if (winrt::Windows::System::DispatcherQueue::GetForCurrentThread()) return true;
        using MakeQueue = HRESULT(WINAPI*)(DispatcherQueueOptions, ABI::Windows::System::IDispatcherQueueController**);
        HMODULE lib = LoadLibraryExW(L"CoreMessaging.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32); // loaded only once glass is used
        auto make = lib ? reinterpret_cast<MakeQueue>(GetProcAddress(lib, "CreateDispatcherQueueController")) : nullptr;
        if (!make) return false;
        DispatcherQueueOptions o = {sizeof(o), DQTYPE_THREAD_CURRENT, DQTAT_COM_NONE}; // com is already set up on this thread
        ABI::Windows::System::IDispatcherQueueController* q = nullptr;
        return SUCCEEDED(make(o, &q)); // kept on purpose: it lives as long as the ui thread
    }();
    return ok;
}

struct ShapeSource // hands our d2d outline to composition as a clip path
    : winrt::implements<ShapeSource, winrt::Windows::Graphics::IGeometrySource2D, ABI::Windows::Graphics::IGeometrySource2DInterop> {
    ComPtr<ID2D1Geometry> geo;
    explicit ShapeSource(ID2D1Geometry* g) : geo(g) {}
    HRESULT __stdcall GetGeometry(ID2D1Geometry** value) override { return geo.CopyTo(value); }
    HRESULT __stdcall TryGetGeometryUsingFactory(ID2D1Factory*, ID2D1Geometry** value) override {
        *value = nullptr;
        return E_NOTIMPL;
    }
};

}

struct Bar::Glass {
    WUC::Compositor comp{nullptr};
    WUC::Desktop::DesktopWindowTarget target{nullptr};
    WUC::SpriteVisual frost{nullptr}; // the blur layer, its opacity is the blur setting
    WUC::CompositionPathGeometry outline{nullptr}; // clips the blur to the island
    WUC::CompositionGraphicsDevice gfx{nullptr};
    WUC::CompositionVirtualDrawingSurface surface{nullptr}; // our frames, kept like the plain path's virtual surface
    winrt::com_ptr<abi::ICompositionDrawingSurfaceInterop> draw;
    float blurShown = -1;
    std::array<float, 15> maskFor{}; // the outline composition holds now: the chrome's rects, the scale, a clear dock, the editor
    bool maskSet = false;
};

bool Bar::OpenGlass() {
    std::unique_ptr<Glass> g;
    try {
        if (!EnsureQueue()) return false;
        g = std::make_unique<Glass>();
        BOOL hostBackdrop = TRUE; // windows 11: without this the backdrop brush stays transparent, no blur
        DwmSetWindowAttribute(hwnd, kUseHostBackdrop, &hostBackdrop, sizeof(hostBackdrop));
        g->comp = WUC::Compositor();
        auto interop = g->comp.as<abi::Desktop::ICompositorDesktopInterop>();
        winrt::check_hresult(interop->CreateDesktopWindowTarget(hwnd, TRUE, reinterpret_cast<abi::Desktop::IDesktopWindowTarget**>(winrt::put_abi(g->target))));
        ComPtr<ID2D1Device> dev;
        ctx->GetDevice(&dev);
        winrt::check_hresult(g->comp.as<abi::ICompositorInterop>()->CreateGraphicsDevice(
            dev.Get(), reinterpret_cast<abi::ICompositionGraphicsDevice**>(winrt::put_abi(g->gfx))));
        g->surface = g->gfx.CreateVirtualDrawingSurface({surfPxW, surfPxH}, winrt::Windows::Graphics::DirectX::DirectXPixelFormat::B8G8R8A8UIntNormalized,
                                                        winrt::Windows::Graphics::DirectX::DirectXAlphaMode::Premultiplied);
        g->draw = g->surface.as<abi::ICompositionDrawingSurfaceInterop>();

        winrt::Windows::Foundation::Numerics::float2 size{(float)surfPxW, (float)surfPxH};
        auto frost = g->comp.CreateSpriteVisual(); // what's behind the window, blurred by windows itself, clipped to the island
        frost.Size(size);
        frost.Brush(g->comp.CreateHostBackdropBrush());
        g->outline = g->comp.CreatePathGeometry();
        frost.Clip(g->comp.CreateGeometricClip(g->outline));
        frost.IsVisible(false); // until the first frame hands us a shape
        auto brush = g->comp.CreateSurfaceBrush(g->surface); // 1:1 pixels, top-left
        brush.Stretch(WUC::CompositionStretch::None);
        brush.HorizontalAlignmentRatio(0);
        brush.VerticalAlignmentRatio(0);
        auto content = g->comp.CreateSpriteVisual(); // everything we draw, on top of the blur
        content.Size(size);
        content.Brush(brush);
        auto root = g->comp.CreateContainerVisual();
        root.Size(size);
        root.Children().InsertAtBottom(frost);
        root.Children().InsertAtTop(content);
        g->target.Root(root);
        g->frost = frost;
        glass = g.release();
        return true;
    } catch (...) {
        try { // closed, not just dropped: a target left half made keeps the window, and the next try would fail on it
            if (g && g->target) g->target.Close();
            if (g && g->comp) g->comp.Close();
        } catch (...) {
        }
        BOOL off = FALSE;
        DwmSetWindowAttribute(hwnd, kUseHostBackdrop, &off, sizeof(off));
        return false; // no composition: the caller falls back to the plain path
    }
}

void Bar::FreeGlass() {
    if (!glass) return;
    BOOL hostBackdrop = FALSE; // dark and light don't need dwm sampling what's behind us
    DwmSetWindowAttribute(hwnd, kUseHostBackdrop, &hostBackdrop, sizeof(hostBackdrop));
    try { // closed outright: only dropping them leaves windows to clean up later, and meanwhile the empty glass layer covers what's drawn next
        glass->draw = nullptr;
        glass->target.Root(nullptr);
        glass->target.Close();
        glass->surface.Close();
        glass->gfx.Close();
        glass->comp.Close();
    } catch (...) {
    }
    delete glass;
    glass = nullptr;
}

void Bar::SyncMask() { // the outline goes to composition only when it moved: a new clip path each frame has dwm redo the blur behind it
    if (!glass) return;
    D2D1_RECT_F c = CardOnScreen(), plate = PlateR(wegDrawn); // stuck, the plate runs past the edge
    const std::array<float, 15> want = {capL.left, capL.top, capL.right, capL.bottom, plate.left, plate.top, plate.right, plate.bottom,
                                        c.left, c.top, c.right, c.bottom, scale, ClearDock() ? 1.0f : 0.0f, Studio() ? 1.0f : 0.0f}; // the radii are constants; a clear dock and the editor's panel change what's frosted
    if (glass->maskSet && want == glass->maskFor) return;
    glass->maskFor = want;
    glass->maskSet = true;
    GlassMask(Chrome().Get());
}

void Bar::GlassMask(ID2D1Geometry* shape) {
    if (!glass) return;
    ComPtr<ID2D1TransformedGeometry> placed; // in pixels, like the visual
    bool ok = shape && SUCCEEDED(gfx::D2D()->CreateTransformedGeometry(shape, D2D1::Matrix3x2F::Scale(scale, scale), &placed));
    D2D1_RECT_F box{};
    ok = ok && SUCCEEDED(placed->GetBounds(nullptr, &box)) && box.right - box.left >= 4 && box.bottom - box.top >= 4; // a sliver makes composition fail fast
    try {
        if (ok) glass->outline.Path(WUC::CompositionPath(winrt::make<ShapeSource>(placed.Get())));
        glass->frost.IsVisible(ok);
    } catch (...) {
        glass->frost.IsVisible(false); // no clip, no blur: never frost the whole window
        glass->maskSet = false; // tried again on the next frame, as before
    }
}

HRESULT Bar::BeginSurface(const RECT& px, IDXGISurface** out, POINT* off) {
    if (glass) return glass->draw ? glass->draw->BeginDraw(&px, __uuidof(IDXGISurface), (void**)out, off) : E_FAIL;
    return surface ? surface->BeginDraw(&px, IID_PPV_ARGS(out), off) : E_FAIL;
}

void Bar::EndSurface() {
    if (glass) {
        if (glass->draw) glass->draw->EndDraw();
    } else if (surface) {
        surface->EndDraw();
    }
}

void Bar::TrimSurface(const RECT* keep, UINT n) { // every tile outside these goes; none kept, all go
    if (glass) {
        try {
            winrt::Windows::Graphics::RectInt32 r[4];
            n = (std::min)(n, 4u);
            for (UINT i = 0; i < n; ++i) r[i] = {keep[i].left, keep[i].top, keep[i].right - keep[i].left, keep[i].bottom - keep[i].top};
            if (n == 0) glass->surface.Trim({});
            else glass->surface.Trim({r, n});
        } catch (...) {
        }
    } else if (surface) {
        surface->Trim(n ? keep : nullptr, n);
    }
}

void Bar::Present() {
    if (!glass) {
        if (dcomp) dcomp->Commit();
        return;
    }
    float amount = Blur(); // composition commits its own batch on this thread's queue
    if (amount != glass->blurShown) {
        try {
            glass->frost.Opacity(amount); // 0 = clear glass, 1 = full backdrop blur
            glass->blurShown = amount;
        } catch (...) {
        }
    }
}

namespace {

float Brightness(const RECT& r) { // average luminance 0..1 of what's on screen there, from one tiny downscaled copy, as island's
    constexpr int kW = 24, kH = 12; // a thumbnail is plenty for "is this a white page"
    if (r.right <= r.left || r.bottom <= r.top) return 0;
    HDC screen = GetDC(nullptr);
    HDC mem = CreateCompatibleDC(screen);
    BITMAPINFO bi = {};
    bi.bmiHeader = {sizeof(BITMAPINFOHEADER), kW, -kH, 1, 32, BI_RGB};
    void* bits = nullptr;
    HBITMAP dib = CreateDIBSection(mem, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    float lum = 0;
    if (dib && bits) {
        HGDIOBJ old = SelectObject(mem, dib);
        SetStretchBltMode(mem, HALFTONE); // averages instead of picking single pixels
        StretchBlt(mem, 0, 0, kW, kH, screen, r.left, r.top, r.right - r.left, r.bottom - r.top, SRCCOPY);
        GdiFlush();
        const auto* px = static_cast<const BYTE*>(bits);
        double sum = 0;
        for (int i = 0; i < kW * kH; ++i) sum += 0.0722 * px[i * 4] + 0.7152 * px[i * 4 + 1] + 0.2126 * px[i * 4 + 2]; // bgr
        lum = (float)(sum / (kW * kH) / 255.0);
        SelectObject(mem, old);
        DeleteObject(dib);
    }
    DeleteDC(mem);
    ReleaseDC(nullptr, screen);
    return lum;
}

}

void Bar::SampleInk() {
    if (full || sink > 0.5f || AnyOpen()) return; // nobody sees the ink, or a panel would be measured instead of the page; the next look reads
    constexpr float kToBlack = 0.52f, kToWhite = 0.42f; // apart, so a mid gray wallpaper doesn't flip it back and forth
    constexpr float kBeside = 160, kOff = 6; // how far along the screen it looks, and its gap from the dock
    auto ink = [&](float lum, float was) { return was > 0.5f ? (lum < kToWhite ? 0.0f : 1.0f) : (lum > kToBlack ? 1.0f : 0.0f); };
    float top = shadeTop, bot = shadeBot;
    LONG band = (LONG)std::lround(8 * scale), q = winPxW / 4;
    if (TopOn()) { // the top bar spans the screen: just below it
        LONG y = monitor.top + (LONG)std::lround(kBarH * scale);
        top = ink(Brightness({monitor.left + q, y, monitor.right - q, y + band}), top);
    }
    POINT a = ToScreen({wegR.left, wegR.top}), b = ToScreen({wegR.right, wegR.bottom}); // at the dock's own height, on both sides: right under it would only read its own icons
    LONG off = (LONG)std::lround(kOff * scale), reach = (LONG)std::lround(kBeside * scale);
    RECT one{}, two{};
    if (Vert()) {
        one = {a.x, (std::max)(monitor.top, a.y - off - reach), b.x, a.y - off};
        two = {a.x, b.y + off, b.x, (std::min)(monitor.bottom, b.y + off + reach)};
    } else {
        one = {(std::max)(monitor.left, a.x - off - reach), a.y, a.x - off, b.y};
        two = {b.x + off, a.y, (std::min)(monitor.right, b.x + off + reach), b.y};
    }
    bool hasOne = one.right > one.left && one.bottom > one.top, hasTwo = two.right > two.left && two.bottom > two.top;
    float lum = hasOne && hasTwo ? (Brightness(one) + Brightness(two)) / 2 : hasOne ? Brightness(one) : hasTwo ? Brightness(two) : Brightness({monitor.left + q, a.y - band - off, monitor.right - q, a.y - off}); // a dock the screen's whole width: just above it
    bot = ink(lum, bot);
    if (top == shadeTop && bot == shadeBot) return;
    shadeTop = top, shadeBot = bot;
    Redraw();
}

void Bar::SampleShade() { // two thin bands beside the bars, never under them: what shows there is what the glass sits over
    if (ClearDock()) return SampleInk(); // the clear look, or a dock of nothing but ink: black or white for it
    float top = 0, bot = 0;
    if (LookNow() == 2 && (full || sink > 0.5f)) return; // tucked or behind a game: a screen read for nobody; the next tick after it's back reads
    if (LookNow() == 2 && !AnyOpen() && !full) { // an open panel would be measured instead of the page
        auto k = [this](float l) { return TintFor(l); };
        LONG band = (LONG)std::lround(8 * scale), y = monitor.top + (LONG)std::lround(kBarH * scale), q = winPxW / 4; // thin and only the middle half: a screen read costs by its size
        if (TopOn()) top = k(Brightness({monitor.left + q, y, monitor.right - q, y + band}));
        LONG b = monitor.bottom - (LONG)std::lround((ShelfH() + 4) * scale);
        bot = k(Brightness({monitor.left + q, b - band, monitor.right - q, b}));
    } else if (LookNow() == 2) {
        return; // keep what was measured while a panel is up
    }
    if (std::fabs(top - shadeTop) > 0.04f || std::fabs(bot - shadeBot) > 0.04f) shadeTop = top, shadeBot = bot, Redraw();
}

namespace {
constexpr float kLumSteps = 1000; // a brightness travels as a whole number in the message
constexpr float kHidePart = 0.12f; // of the spot under the rising panel: less than this barely moves its average
constexpr float kHideFade = 0.15f; // the editor's or the tour's dim, this far in: the screen no longer reads as itself
}

void Bar::SampleBehind() { // a panel opens: it starts out as the dock is tinted, and the next frame has its own spot read
    behindWanted = Frosted();
    behindHid.reset(), ++behindNth; // an answer still on its way was for another panel
    glassTo = !behindWanted ? 0 : ClearDock() && DarkInk() ? 1 - shadeBotNow : shadeBotNow; // a clear dock's shade says white page or dark, never which of the two needs the frost
    if (Grown() < 0.5f) glassShade = glassTo; // nothing showing yet: no ease from the last panel's
}

bool Bar::HidesBehind() const {
    if (FullPass()) return (std::max)(studioK, tourK) > kHideFade;
    D2D1_RECT_F c = CardOnScreen();
    float w = (std::min)(c.right, behindR.right) - (std::max)(c.left, behindR.left), h = (std::min)(c.bottom, behindR.bottom) - (std::max)(c.top, behindR.top);
    return w > 0 && h > 0 && w * h > kHidePart * Width(behindR) * Height(behindR);
}

void Bar::AskBehind() { // read once, on a worker, before the island covers that spot: a screen read waits for the compositor, and the panel's first frames can't
    behindWanted = false;
    behindR = editing ? StudioRect() : CardRest();
    if (!Frosted() || behindR.right <= behindR.left || HidesBehind()) return; // another panel still folding away over it: the dock's own shade does
    POINT a = ToScreen({behindR.left, behindR.top}), b = ToScreen({behindR.right, behindR.bottom});
    RECT px = {(std::max)(a.x, monitor.left), (std::max)(a.y, monitor.top), (std::min)(b.x, monitor.right), (std::min)(b.y, monitor.bottom)};
    if (px.right <= px.left || px.bottom <= px.top) return;
    behindHid = std::make_shared<std::atomic<bool>>(false);
    std::thread([h = hwnd, px, hid = behindHid, nth = behindNth] {
        float lum = Brightness(px);
        if (!*hid) PostMessageW(h, WM_APP_SHADE, (WPARAM)std::lround(lum * kLumSteps), (LPARAM)nth); // the panel got there first: it would have measured itself
    }).detach();
}

void Bar::TakeBehind(WPARAM wp, LPARAM lp) {
    if ((UINT)lp != behindNth || !Frosted()) return; // another panel opened since, or the glass went
    behindHid.reset();
    glassTo = TintFor((float)wp / kLumSteps);
    if (AnyOpen()) Redraw(); // eased in from the dock's shade
}
