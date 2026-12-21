#pragma once
#include <windows.h>
#include <d3d11.h>
#include <dcomp.h>
#include <ole2.h>

#include <algorithm>
#include <atomic>
#include <thread>
#include <functional>
#include <cmath>
#include <memory>
#include <string>
#include <unordered_map>
#include <map>
#include <vector>

#include "anim.h"
#include "battery.h"
#include "bt.h"
#include "radios.h"
#include "status.h"
#include "sys.h"
#include "sys_downloads.h"
#include "sys_inuse.h"
#include "wifi.h"
#include "gfx.h"
#include "hud.h"
#include "icons.h"
#include "lyrics.h"
#include "lyricview.h"
#include "media.h"
#include "desk.h"
#include "mixer.h"
#include "notifs.h"
#include "apps.h"
#include "calendar.h"
#include "clips.h"
#include "faces.h"
#include "accent.h"
#include "access.h"
#include "toggles.h"

#include <unordered_set>
#include "prefs.h"
#include "preview.h"
#include "settings_search.h"
#include "spectrum.h"
#include "tasks.h"
#include "theme.h"
#include "tray.h"
#include "ui.h"
#include "workspaces.h"

constexpr UINT WM_APP_TASKS = WM_APP + 1; // wparam: Tasks::kChanged, kRescan or kTrayShown
constexpr UINT WM_APP_MEDIA = WM_APP + 2;
constexpr UINT WM_APP_APPBAR = WM_APP + 3;
constexpr UINT WM_APP_MENU = WM_APP + 4; // the bar's own menu, opened after the frame that saw the right click
constexpr UINT WM_APP_TRAY = WM_APP + 5; // a tray icon came, changed or went
constexpr UINT WM_APP_RADIOS = WM_APP + 6; // wi-fi or bluetooth went on or off
constexpr UINT WM_APP_BRIGHT = WM_APP + 7; // wparam: the screen's brightness, -1 if it can't be set
constexpr UINT WM_APP_WIFI = WM_APP + 8; // networks found or a connection changed
constexpr UINT WM_APP_BT = WM_APP + 9; // bluetooth devices came, went or connected
constexpr UINT WM_APP_HOTSPOT = WM_APP + 12; // the mobile hotspot's state is known, or a switch finished
constexpr UINT WM_APP_APPS = WM_APP + 11; // lparam: the app list and icons, read off the ui thread
constexpr UINT WM_APP_UPDATE = WM_APP + 17; // wparam: sys::Updater::Result
constexpr UINT WM_APP_POLLED = WM_APP + 18; // lparam: a new Bar::Polled, from the poller thread
constexpr UINT WM_APP_WX = WM_APP + 19; // the forecast arrived
constexpr UINT WM_APP_PHOTO = WM_APP + 24; // lparam: a photo's pixels, decoded off the ui thread
constexpr WORD kIslandBack = 120; // astraeus sends this as its fullscreen player, opened from our cover, closes
constexpr UINT WM_APP_HALOICON = WM_APP + 25; // clicks on halobar's own tray icon
constexpr UINT WM_APP_WINKEY = WM_APP + 26; // win + a number: wparam the spot, from 0; past them, keyhook.h
constexpr UINT WM_APP_ICON = WM_APP + 22; // lparam: an app icon read on the icon thread
constexpr UINT WM_APP_STATSRC = WM_APP + 21; // lparam: a new sys::StatSrc, made off the ui thread
constexpr UINT WM_APP_PICK = WM_APP + 20; // the color picker finished: wparam 0x00RRGGBB, lparam 1 picked, 0 cancelled
constexpr UINT WM_APP_CAL = WM_APP + 15; // calendar events fetched
constexpr WPARAM kMenuSong = 7, kMenuVersions = 8, kMenuDesk = 9; // WM_APP_MENU's wparam: the song's menu, its lyrics' versions once they're gathered, a windows desktop's
constexpr UINT WM_APP_CALMENU = WM_APP + 16; // the connected calendars' menu, opened after the frame
constexpr UINT WM_APP_RESTYLE = WM_APP + 13; // wparam 1: re-place too. a setting that rebuilds the device, applied after the frame that clicked it
constexpr UINT WM_APP_CLIP = WM_APP + 27; // wparam: a clipboard picture whose files are written; lparam: a link's fetched title
constexpr UINT WM_APP_CLIPTITLE = WM_APP + 28;
constexpr UINT WM_APP_SHADE = WM_APP + 29; // wparam: how bright the screen is where a panel opens, in thousandths; lparam: which opening asked
constexpr UINT WM_APP_GHOSTS = WM_APP + 30; // lparam: a new std::vector<Bar::Ghost>*, read off the ui thread
constexpr UINT WM_APP_DOCKACT = WM_APP + 31; // a click in the dock or an app's sheet, carried out after the frame that saw it
constexpr UINT WM_APP_FILES = WM_APP + 32; // lparam: a new Bar::FilesRead, a folder's newest files, read off the ui thread
constexpr UINT WM_APP_DRIVES = WM_APP + 33; // lparam: a new std::vector<Bar::DriveRow>*, read off the ui thread
constexpr UINT WM_APP_CLIPVIEW = WM_APP + 34; // lparam: a new clip::View, a clipboard item's preview
constexpr UINT WM_APP_LIVE = WM_APP + 35; // a switch or a widget changed what's watched: started and stopped after the frame, as stopping waits for its thread
constexpr UINT WM_APP_BATTERY = WM_APP + 36; // lparam: a new sys::BatteryInfo, the battery's own report, read off the ui thread
constexpr UINT WM_APP_INUSE = WM_APP + 37; // an app took or let go of the microphone or the camera; wparam 1: who had them as the watch started
constexpr UINT WM_APP_DOWNLOADS = WM_APP + 38; // a browser's download grew, finished or went
constexpr UINT WM_APP_BACKUP = WM_APP + 39; // wparam: kBackupExport and on, from settings: windows' dialogs and menus run their own loop, not from a frame
constexpr WPARAM kBackupExport = 0, kBackupImport = 1, kBackupReset = 2;
constexpr UINT WM_APP_ACCENT = WM_APP + 43; // windows' accent changed, or a dock began or stopped wearing it
constexpr UINT WM_APP_PROCS = WM_APP + 44; // lparam: a new std::vector<sys::ProcRow>, the busiest apps, sampled on a worker while their panel is open
constexpr UINT WM_APP_NET = WM_APP + 45; // lparam: a new sys::Net, the adapter and its address, read off the ui thread
constexpr UINT WM_APP_WANIP = WM_APP + 46; // the public address came; wparam: which lookup, lparam: a new std::wstring, empty with no answer
constexpr UINT WM_APP_WS = WM_APP + 47; // the workspaces, or which one is in front, changed
constexpr UINT WM_APP_VOLUME = WM_APP + 48; // the speakers' level or mute changed: wparam 0..1000, lparam muted
constexpr UINT WM_APP_BRIGHTNOW = WM_APP + 49; // the panel's brightness changed, whoever did it: wparam percent
constexpr UINT WM_APP_FEEDS = WM_APP + 60; // a widget's feed has something new
constexpr UINT WM_APP_NOTIFS = WM_APP + 10; // lparam: a new std::vector<sys::Notif>*, read off the ui thread

struct Swell { // soft light that rises from the floor and swells with the music, as on astraeus island's media page
    static constexpr int kMax = 8;
    float level[kMax] = {}, gain[kMax] = {}, heat = 0; // eased blob sizes, each blob's recent loudest, overall warmth
};

enum class PillKind : uint8_t { Notif, Mixer, Focus, Timer, Power, BatteryLow, InUse, Download, Volume, Meeting, Alarm }; // what a pill is about: its icon, its click, and who shows it while astraeus runs
enum { kPillBody = -1, kPillDismiss, kPillOpen, kPillAgain, kPillSkip, kPillStop }; // what was pressed: the pill itself, or a button by its id

struct DockPill { // rises out of the island by itself, see Bar::ShowPill
    static constexpr UINT kMs = 6000; // it shows this long, longer while the mouse is on it
    static constexpr size_t kButtons = 2; // as many as fit beside the words
    struct Button {
        std::wstring label;
        int id = kPillDismiss;
    };
    PillKind kind = PillKind::Notif;
    int icon = 0; // 0 the kind's own
    std::wstring id; // a newer one with the same id takes its place, a live one says the same id every time; PillDone takes it back. empty: on its own
    std::wstring app, title, body; // "app \u00b7 title" over the body's one line
    float level = -1; // 0..1 draws a bar, with the body, or the percent, at its end
    std::vector<Button> buttons; // the first one stands out
    UINT ms = kMs;
    std::wstring path, url; // a download's file; a meeting's link
    sys::Notif notif;
};

// The taskbar as one floating island: the song, the apps and the tray in a single black pill that grows up
// into the player, the whole tray, or an app asking for attention. One window, one composition surface;
// frames are drawn only while something moves, and then only where it moved.
void RestoreBanners(); // windows' toast banners back as the user had them: on exit and from the crash handler
void Keys(std::initializer_list<WORD> keys); // bar_quick.cpp: a windows shortcut, as if typed
int WifiGlyph(const sys::Status& s);
int BatteryGlyph(const sys::Status& s);
int VolumeGlyph(float level, bool muted);
bool TheDeskIdle(); // no mixer groups for this app to apply: the sessions can go

class Bar {
public:
    void SetMoon(HMONITOR m, Bar* main) { moon = true, moonScreen = m, lead = main; } // another screen's dock: the taskbar, the tray and updates stay with the main one, which shares its windows, song, status and forecast
    bool SameScreen() const { // a moon's screen is still there, where it was
        MONITORINFO mi = {sizeof(mi)};
        return GetMonitorInfoW(moonScreen, &mi) && EqualRect(&mi.rcMonitor, &monitor);
    }
    HMONITOR Screen() const { return mon; }
    static HMONITOR MainScreen(); // the main dock's screen: the one picked in settings, else windows' main one
    static std::vector<HMONITOR> Screens(); // every screen, left to right
    Bar();
    ~Bar();
    Bar(const Bar&) = delete;
    Bar& operator=(const Bar&) = delete;

    bool Create(HINSTANCE instance);
    HWND Hwnd() const { return hwnd; }
    void HandBack(); // on the way out: the strips, the tray, the keys and explorer's own hooks go back, with no wait on a worker. the taskbar itself is main's to give
    void SaveForRestart(); // main, on the way to another dock: keep awake, the timer and a focus session, which that one carries on
    bool NeedsFrame() const { return needsFrame; }
    static bool NextMessage(MSG* m); // for a loop of a menu's own: waits for a message, and draws the docks' frames meanwhile. false when quitting
    HANDLE FrameWait() const { return frameWait; } // waitable timer that paces frames while something moves
    HANDLE PrefsWait() const { return prefsEv; } // set when island's settings change, null without island
    DWORD DragOver(POINT screen, bool files); // a file held over the dock: the app under it comes up; says whether a drop opens it there
    void DragGone();
    DWORD Drop(POINT screen, const std::vector<std::wstring>& files);
    void OnPrefs();
    HANDLE NotifWait() const { return notifWatch; } // set when windows' notification store is written: a new one may have come
    void OnNotifWrite();
    HANDLE PinsWait() const { return pinsEv; } // set when the windows taskbar's pins change
    void OnPins();
    std::vector<PinItem> PinList() const { return tasks ? tasks->PinList() : std::vector<PinItem>{}; }
    void Frame();
    bool Pass(const D2D1_RECT_F& area, const std::function<void()>& draw); // one region of the surface, drawn; false when the device went
    void DrawCard(const Theme& t, ID2D1Geometry* shape);

    // the top bar: two floating capsules, one each side, the middle left free for astraeus island
    static constexpr float kBarH = 32, kItemH = 24, kItemPad = 6, kItemGap = 4; // the strip, edge to edge; one module's hover plate
    static constexpr float kBarIcon = 15, kBarText = 13;
    // the dock: an island-like pill over the bottom edge
    static constexpr float kIcon = 40, kWegPad = 8, kWegGap = 6, kWegMargin = 8, kWegRadius = 22; // an item's spot, inner padding, between items, off the screen's edge
    static constexpr float kAppIcon = 28, kTileRadius = 12; // the app's icon, and its hover plate's corners
    static constexpr float kWegSep = kWegGap + 20, kMediaTileW = 176; // a separator's slot, room either side of its hairline; the song's wide spot
    static constexpr float kWegZoom = 1.0f, kWegReach = 2.6f; // no magnification unless raised here
    static constexpr float kWegH = kIcon + 2 * kWegPad;
    static constexpr float kSlot = kIcon + kWegGap, kSlotMin = 30;
    static constexpr float kAppSlot = kIcon + 14; // an app's spot: wider than the rest, so the icons breathe
    static constexpr float kRowH = kWegH; // the dock's row, for the code that rests on it
    static constexpr float kCardTop = kBarH + 6, kCardRadius = 22; // panels hang just under the top bar, island-round
    static constexpr float kArt = 30, kBarsW = 18; // the song's cover (player) and the toolbar's mini visualizer
    static constexpr float kPosEps = 0.1f; // dips: a place this near its target is there, the rest is under a pixel and only costs frames
    static constexpr float kPinCell = 26; // a tray icon kept out on the taskbar in windows' settings, in the toolbar
    static constexpr float kRoom = 600; // the tallest a dropdown gets: quick settings, plus a little
    static constexpr int kTrayCols = 8;
    static constexpr float kTrayCell = 38; // one icon in the grown tray
    static constexpr float kCallRise = 48, kCallW = 360; // the island grows this much taller when an app wants attention
    static constexpr float kMediaRise = 196, kMediaW = 520; // and this much into the player
    static constexpr float kLyrW = 248, kLyrRight = 28, kLyrAdd = kLyrW + kLyrRight; // a song's lines at the player's right: their column, the margin after it, and how much wider the player gets
    static constexpr float kSetRise = 470, kSetW = 760; // and into its settings
    static constexpr float kWgW = 420, kGalleryW = 660; // and into a widget's panel, or edit mode's gallery
    static constexpr float kSheetW = 380; // and into an app's sheet
    static constexpr float kStudioRadius = 26; // the dock's editor, its panel's corners
    static constexpr float kLaunchW = 800; // and into the apps menu
    static constexpr float kQsW = 460, kCalW = 720, kNotifW = 360; // and into quick settings, or the clock: notifications beside the calendar
    static constexpr UINT_PTR kPreviewTimer = 9, kPreviewHideTimer = 10, kCoverTimer = 11, kPeekTimer = 12, kMixTimer = 14, kMixCloseTimer = 15, kGhostTimer = 16, kNotifReadTimer = 17, kPillTimer = 18, kAppsTimer = 19, kNotifPollTimer = 20, kFullTimer = 21, kPosTimer = 22, kCalWaitTimer = 24, kUpdateTimer = 25, kShadeTimer = 26, kTitleTimer = 27, kStatsTimer = 28, kFocusTimer = 29, kLangTimer = 30, kCaretTimer = 32, kClipPasteTimer = 33, kClipSaveTimer = 34, kThemeTimer = 35, kFaceTimer = 97;
    static constexpr UINT_PTR kLyricTimer = 41; // the next lyric line starts or ends, or a lookup is still out
    static constexpr UINT_PTR kBellTimer = 42; // the countdown's own end
    static constexpr UINT_PTR kMeetTimer = 43; // the next meeting's reminder, or the calendars' next sync
    static constexpr ULONGLONG kLyricHoldMs = 6000; // the next song's lyrics still on their way: the player holds its width this long
    static constexpr UINT kLyricPollMs = 500; // how often an unfinished lookup is asked after
    static constexpr ULONGLONG kLyricWaitMs = 20000; // versions not gathered or not swapped in by then: stop asking
    static constexpr UINT kTitleMs = 200; // title changes: at most five top bar frames a second
    static constexpr UINT kUpdateFirstMs = 60 * 1000, kUpdateEveryMs = 6 * 60 * 60 * 1000; // a minute after start, then a few times a day
    static constexpr UINT kCalWaitMs = 5 * 60 * 1000;
    static constexpr float kPeekRise = 52, kPeekW = 380; // the pill that rises by itself
    static constexpr UINT kPreviewMs = 450, kPreviewHideMs = 300, kCoverMs = 60, kPeekMs = 700; // rest before the card shows; grace before it goes; event burst; stay up after the mouse leaves

private:
    static LRESULT CALLBACK Proc(HWND, UINT, WPARAM, LPARAM);
    LRESULT Handle(UINT msg, WPARAM wp, LPARAM lp);

    void Place(); // screen, dpi, window and the reserved strip
    void Reserve();
    void Unreserve();
    void SetFull(bool on); // a fullscreen app in front: step aside
    bool FullInFront() const; // the window in front really fills the screen, with no frame: a game or a video, not a maximized app
    void SyncRegion(); // the window takes clicks only on the island
    D2D1_POINT_2F ToDip(LPARAM lp) const;
    POINT ToScreen(D2D1_POINT_2F p) const;
    void TrackLeave();
    void ArmClock();
    void StartMenu();
    void ShowPreview(); // the hovered app's window thumbnails, over its slot
    bool AutoHide() const { return cfg.room != 0; } // windows take the whole screen; the dock slips away while one covers it
    enum Mod { kModDesks, kModTitle, kModTray, kModLang, kModBt, kModNet, kModVol, kModBat, kModBell, kModQs, kModClock, kModDesktop, kModCount, kModInUse = kModCount }; // the status modules, in order, a bit each in cfg.mods; desktop: show desktop, at the dock's far right; in use: no module to pick, there only while an app has the microphone or the camera
    bool Shows(int m) const { return (cfg.mods >> m) & 1; }
    float modAt[kModCount] = {}; // each status module's middle this frame, negative when it isn't shown: panels opened from elsewhere hang from it
    bool TopOn() const { return false; } // the top bar is retired: its status sits at the dock's end, the top edge is astraeus'
    bool TopAuto() const { return false; } // it slips up out of the way while a window covers it
    void SampleShade(); // how bright the screen is around the top bar and the dock: glass smokes over white pages
    void SampleInk(); // clear: black or white ink for each bar, from what's on screen beside it
    bool Unseen() const { return full; } // behind a fullscreen app: the toolbar is otherwise always in sight
    bool Hidden() const { return full || (sink > 0.999f && Grown() < 0.5f && !AnyOpen()); } // nothing of this dock on screen: tucked away with nothing risen, or behind a fullscreen app
    bool StatsUnseen() const { return full || (sink > 0.5f && !wgOpen); } // the load and network numbers can't be seen: not read
    bool statsParked = false, facesParked = false, shadeStale = false; // a tick or a screen read skipped while unseen: done as the dock comes back
    bool ScreensMoved() const; // a screen came or went since start, or a moon's own one moved
    static const std::vector<Bar*>& Docks(); // every dock, main one first
    static bool AllAway(); // every screen's dock is behind a fullscreen app: the shared list, status and priority may rest
    Bar* lead = nullptr; // a moon's main dock: one window list, one song, one status read and one forecast for every screen
    sys::Media& Player() { return lead ? lead->media : media; }
    sys::Meter& Peaks() { return lead ? lead->meter : meter; }
    void RefreshWx(); // the main dock fetches; the answer goes to every dock
    static bool WxKind(int k); // a widget that shows the forecast
    bool WantsWx() const; // one is in the dock
    void SetCity(std::wstring city); // where the forecast is for, on every screen; empty: found by ip
    void DrawCity(const Theme& t, const D2D1_RECT_F& box); // its field, in edit mode
    void TakeStatus(const sys::Status& s, int bin); // the poller's read, applied to this dock
    void FollowNotifs(); // a moon: the main dock saw windows' notification store change
    bool PillsLive() const; // a new notification would rise as a pill right now: the store is looked at often
    bool notifPolling = false; // the quick look at the store is armed
    double hideAt = 0; // explorer showing its taskbar back: this second's count, and how many seconds in a row it kept on
    int hideCount = 0, hideStrikes = 0;
    void CheckCovered(bool lift = true); // does a window sit where the island rests; lift: also climb back over a plain window that rose above us
    static constexpr UINT_PTR kCoverPollTimer = 36;
    static constexpr UINT kCoverPollMs = 2000, kCoverPollSlackMs = 500; // auto-hide's slow look: a window that moved with no event we follow, out of the front or by a tiling tool, is still caught
    void HookCover(bool on);
    static void CALLBACK OnCoverEvent(HWINEVENTHOOK, DWORD ev, HWND h, LONG obj, LONG child, DWORD, DWORD);
    void ShowDesktop();
    static constexpr int kLogo = 0; // LabelButton's glyph for the windows logo
    bool LabelButton(const Theme& t, uint32_t id, const D2D1_RECT_F& r, int glyph, const wchar_t* label); // a pill with an icon and words, the same everywhere
    void WinLogo(D2D1_POINT_2F c, float size, Color top, Color bottom); // windows' four panes, drawn: the icon font has no logo
    float LaunchRise() const; // bar_launch.cpp: the app launcher
    void OpenLauncher();
    void SetAccessCard(const Theme& t, const D2D1_RECT_F& r);
    void SetReport(const Theme& t, const D2D1_RECT_F& r);
    void OnApps(WPARAM step, LPARAM lp);
    void LoadApps(bool withIcons);
    void LaunchKey(WPARAM vk);
    void LaunchChar(wchar_t ch);
    void LaunchPick(int i);
    void DrawLauncher(const Theme& t, ID2D1Geometry* shape);
    LONG CornerPx() const { return (LONG)std::lround(8 * scale); } // the show-desktop strip at the screen's far right
    void ShowMenu();
    void GhostOpen(const std::wstring& exe);
    enum class Panel { None, Media, Tray, Settings, Sheet, Quick, Calendar, Launch, Widget }; // what the island has grown into: one at a time
    void SetPanel(Panel p);
    void SetMediaOpen(bool open) { open ? SetPanel(Panel::Media) : mediaOpen ? SetPanel(Panel::None) : void(); }
    void SetTrayOpen(bool open) { open ? SetPanel(Panel::Tray) : trayOpen ? SetPanel(Panel::None) : void(); }
    void SetSettingsOpen(bool open) { open ? SetPanel(Panel::Settings) : setOpen ? SetPanel(Panel::None) : void(); }
    void SetSheet(const std::wstring& key); // an app's sheet, empty closes it
    void CloseAll() { SetPanel(Panel::None); }
    bool AnyOpen() const { return mediaOpen || trayOpen || setOpen || sheetOpen || qsOpen || calOpen || launchOpen || wgOpen; }
    void SetPref(int& field, const wchar_t* name, int value); // saved, and applied right away
    void ShareSettings(); // the settings page's choices as this dock has them, both themes too, to the other screens' docks
    void SetEdge(int e); // the dock moves to another screen edge, in every dock, with no restart
    void ToEdge(int e); // this dock's share of it
    void ClaimTray(); // apps' tray icons come to the bar from now on

    bool EnsureDev();
    void FreeDev();
    void Retry(); // the device or a draw failed: try again shortly, give the taskbar back if it keeps failing
    UINT IconPx() const { return (UINT)(std::max)(16L, std::lround(kAppIcon * (iconScale > 0 ? iconScale : scale))); } // the size on the dock's tiles, in pixels: drawn 1:1 there, so it stays sharp; held while a resize is dragged, so icons aren't read again every frame
    void Redraw();
    void Arm(UINT refreshes); // the next frame, this many refreshes after the one being drawn began
    void ArmAt(double at);
    void Wake(); // a frame as soon as the screen can show one: never two for the same refresh
    double OnRefresh(double from) const; // the first moment past a refresh of the screen, at or after this one
    bool AtRest() const { return !needsFrame && !AnyOpen(); }
    bool Caret(); // a text field's blinking caret: shown now or not, with a frame booked for its next flip
    void Idle(); // still for a while: efficiency mode
    void Trim(); // a game in front, or memory running out: the caches and the hover card go, short of memory the device too
    bool HeldOpen() const { // a panel, an app's card, the editor, the tour or a look coming in: what fills the caches
        return AnyOpen() || Grown() - PeekH() - CallH() > 0.5f || card.Shown() || FullPass() || shellT < 1 || revealStage != 0 || revealT < 1;
    }
    bool Easing() const { return needsFrame && lastBusy; } // something is moving: no moment to clean up
    bool wasOpen = false; // HeldOpen as NoteOpen last saw it
    void NoteOpen(); // books the clean-up as the last of it closes
    void SweepSoon();
    void Sweep(); // one clean-up after real use, however often the clock or the stats redraw meanwhile
    void DropCaches(); // what's made again as it's drawn: text layouts, brushes, effects, d2d's cache, the launcher's icons
    void DropSpares(); // the launcher's icons and names and the mixer's icons, made again as they open
    void FreeAway(); // nothing of this dock can be seen: its whole graphics device goes, and the next frame in sight makes it again
    bool WantsTucked() const { // auto-hide: a window covers its spot and nothing calls it up. the tour keeps it up
        return AutoHide() && covered && !peek && !(AnyOpen() && !cardDown) && !card.Shown() && tourStep < 0 && !Inside(wegHit, input.mouse);
    }
    bool TuckedAway() const; // a small pc's dock, fully tucked and staying so, with nothing about to rise: it can do without its device
    void BookTuck(); // the device goes once it has been tucked for a good while; out again, it stays
    bool tuckBooked = false, parked = false; // that's booked; it went, and a frame that would still show nothing doesn't make it again
    void LowMemory(); // the pc is running out: every dock with no panel up trims now

    int LookNow() const; // the look in use: 0 dark, 1 light, 2 glass, 3 island's custom, kClear
    bool appHere = false; // a window is maximized on this screen
    int setNow = 0, setTab = -1; // the theme in the live fields: 0 the desktop's, 1 over apps; the one settings is editing, -1 whichever applies
    void SyncThemeSet(); // the theme that should be live now
    void SyncAppHere(); // is a window maximized on this screen: asked of windows itself, the app list lags a new window
    bool NeedsAppHere() const { return cfg.appsTheme || cfg.wgSplit || cfg.dockBodyApps != prefs::Settings::kBodySame; } // only then are the windows walked
    int studioCtx = 0; // which the editor is shaping: 0 on the desktop, 1 over apps
    bool CtxApps() const { return editing ? studioCtx == 1 : appHere; } // the context the dock shows now
    int BodyNow() const { return CtxApps() && cfg.dockBodyApps != prefs::Settings::kBodySame ? cfg.dockBodyApps : cfg.dockBody; }
    int bodyShown = -1; // the body last styled for: a context change restyles only when it differs
    void SyncCtx(); // the widget set and the body for the context now
    bool Frosted() const { return LookNow() == 2 || (Clear() && !glassFailed); } // the blur's tree is up: glass, or clear's panels
    int TintNow() const { return Clear() ? (wallLight ? 0xFFFFFF : -1) : cfg.look == prefs::Settings::kFollow ? look.glassTint : cfg.glassTint; } // clear's panels take the wallpaper's side; following astraeus, its tint
    bool DarkInk() const { return Frosted() && theme::TintIsPale(TintNow()); } // glass, turned over by a pale tint
    Color Tint(float k) const; // what keeps the ink readable where the page fights it: smoke, or frost, in the tint's color
    float TintFor(float lum) const { return anim::Clamp01(DarkInk() ? (0.58f - lum) / 0.38f : (lum - 0.42f) / 0.38f); } // white ink struggles on bright, black ink on dark; colourful middles stay clear either way
    bool Clear() const { return LookNow() == prefs::Settings::kClear; } // the dock and top bar paint nothing but ink; panels are glass, to be read over anything
    const Theme* inkNow = nullptr; // clear: the ink of the bar being drawn, for what doesn't get a theme handed to it
    float WegRadius() const { return kWegRadius; }
    float CardRadius() const { return kCardRadius; }
    float TileRadius() const { return kTileRadius; }
    void BelowIsland(); // astraeus hangs over the toolbar's middle: the bar keeps just under it
    void KeepOnTop(); // windows can lift a maximized app over topmost windows: the dock climbs back
    void HaloIcon(bool show); // halobar's own icon in the tray, its dashboard a click away
    float Blur() const;
    bool OwnOpacity() const { return cfg.look != prefs::Settings::kFollow || !islandHere; } // following island: its opacity, as its look
    float Opacity() const { return (OwnOpacity() ? cfg.opacity : look.bgOpacity) / 100.0f; }
    Color Body(const Theme& t) const { return t.glass || theme::Contrast() || Clear() ? t.bg : t.bg.Alpha(Opacity()); } // the material's body: the solid looks let the desktop through, glass is the blur's
    float Zoom() const { float base = (zoomLive > 0 ? zoomLive : cfg.zoom) / 100.0f; return base * TextZoom(base); } // its size, live while its edge is dragged
    float TextZoom(float base) const; // the text size on top of the size setting, as far as settings still fit this screen
    int TextPct() const; // the larger of the size picked here and windows'
    bool HighContrast() const;
    void SetAccess(int prefs::Settings::*field, const wchar_t* name, int value); // an accessibility choice, in every dock
    static void ApplyAccess(); // windows' high contrast and text size, and ours, reach every dock
    bool KeyNav(WPARAM key, LPARAM lp); // tab, enter and the arrows, in a panel the keyboard opened; true if it was for them
    void EnterKeys(HWND back); // the keyboard moves into an open panel
    void LeaveKeys(); // and back to the app it came from
    bool panelKeys = false;
    HWND panelBack = nullptr;
    Access access; // what a screen reader sees
    bool focusTyping = false; // a custom length for the focus timer, in edit mode
    std::wstring draftFocus;
    bool cityTyping = false; // the forecast's city, in edit mode
    std::wstring draftCity;
    void StopTyping() { focusTyping = cityTyping = false, draftFocus.clear(), draftCity.clear(); } // an option's field is left without enter: what was typed is dropped
    Theme MakeShell() const; // the bar's own palette: with astraeus' accent picked, exactly the accent astraeus shows
    Theme Make(Seed s) const; // a palette in the bar's current look
    void SyncLook();
    sys::WinAccent winAccent; // the main dock's: listens only while a dock wears windows' accent
    bool winAccentOn = false; // this dock does, as the main one last heard
    bool UsesWinAccent() const; // in either of its themes, or by following astraeus into it
    void OnWinAccent(); // the main dock: read it, pass it on, and listen or stop listening
    bool TakeWinAccent(int hex); // this dock's share; true when it shows
    bool SyncWall(); // true if the wallpaper gave a new seed
    bool SyncWallTone(); // clear: true if the wallpaper went from dark to light or back
    void SetShell(const Theme& t);
    void SetMedia(const Theme& t);
    bool StepTheme(float dt);

    // bar_draw.cpp
    bool StepSprings(float dt);
    float CallH() const { return (std::max)(0.0f, callSpring.value); }
    float Grown() const { // height above the row
        return CallH() + PeekH() + (std::max)(0.0f, mediaSpring.value) + (std::max)(0.0f, traySpring.value) + (std::max)(0.0f, setSpring.value) +
               (std::max)(0.0f, sheetSpring.value) + (std::max)(0.0f, qsSpring.value) + (std::max)(0.0f, calSpring.value) + (std::max)(0.0f, launchSpring.value) +
               (std::max)(0.0f, wgSpring.value);
    }
    float TrayRise() const;
    bool Layout(float dt); // where everything sits this frame, before drawing: true while widths still ease
    ComPtr<ID2D1Geometry> Shape() const;
    ComPtr<ID2D1Geometry> BuildShape() const;
    mutable ComPtr<ID2D1Geometry> shapeCache; // the outline for shapeFor, reused while the island holds still
    mutable D2D1_RECT_F shapeFor{};
    D2D1_RECT_F Outer() const { return Union(Union(barR, DockArea()), CardOnScreen()); } // all a frame paints: the dock's tooltips rise above it
    const TaskApp* FindApp(const std::wstring& key) const;
    float TextW(const std::wstring& s, Weight w, float size);
    void DrawApp(const TaskApp* a, const D2D1_RECT_F& r, float alpha, const Theme& t, UINT px = 0); // its icon (px: the pixels wanted, 0 the dock's), or its initial on a tile
    void DrawStart(const Theme& t);
    void DrawDock(const Theme& t); // bar_dock.cpp, with the two below
    void DrawApps(const Theme& t, const D2D1_RECT_F& r, bool live); // the apps as one block among the widgets, and a "+N" for those without room
    void DrawSheet(const Theme& t, ID2D1Geometry* shape);
    void DrawProgress(const Badge& b, float cx, float y, float w, float grow, const Theme& t);
    float SheetRise() const;
    ID2D1Bitmap* IconBitmap(HICON icon, uint64_t key, uint64_t ver);
    void DrawCalling(const Theme& t, ID2D1Geometry* shape);
    // bar_pill.cpp: what rises out of the island by itself
    void DrawPeek(const Theme& t, ID2D1Geometry* shape);
    bool PillButton(const Theme& t, uint32_t id, const D2D1_RECT_F& r, const std::wstring& label, bool main);
    bool ShowPill(DockPill p); // from any dock, shown on the main one, now or after the one that's up. false: not ours to show, or behind a fullscreen app
    void PillDone(const std::wstring& id); // what it was about is over
    bool PillOurs(PillKind k) const; // such a pill would show here now, or wait here for a game to end: not quiet, and not astraeus' job
    void RaisePill(DockPill p);
    void QueuePill(DockPill p);
    void NextPill();
    void HushPills(bool notifsOnly); // the news among them go: do not disturb, or the notifications' own list is open
    void OnPillTimer();
    void PillSeen(); // a panel or a game no longer covers it
    void RiseNotifs(int64_t since);
    void PillAct(const DockPill& p, int button);
    float PeekH() const { return (std::max)(0.0f, peekSpring.value); }
    bool Quiet() const; // do not disturb: no pills (and, with pills off, no windows banners)
    bool Hush() const; // windows' banners hidden: our pills or astraeus' show them, or quiet
    void SetQuiet(bool on);
    void Banners(bool hush); // windows' own toast banners off while our pills show them, back as they were after
    void PaintShape(ID2D1Geometry* shape, const Theme& t);

    // bar_live.cpp: the battery, who has the microphone or the camera, and downloads as they come. windows tells us of each, nothing polls; the main dock listens for all
    void SyncLive(); // starts and stops what's watched: nothing while every screen is behind a game
    void AskLive() const { PostMessageW((lead ? lead : this)->hwnd, WM_APP_LIVE, 0, 0); } // from a frame: after it
    void SetLive(int prefs::Settings::*field, const wchar_t* name, int value); // one of its switches, in every dock
    void WatchPower(bool on);
    void OnPower(const POWERBROADCAST_SETTING& s);
    void OnInUse(bool first);
    void OnDownloads();
    void AskBattery(); // its capacity and rate, read on a worker as the panel opens
    void OnBattery(LPARAM lp);
    void DrawBattery(const Theme& t, const D2D1_RECT_F& r);
    static constexpr float kBatRise = 222; // the battery's panel: the level, three figures and the way to windows' settings
    const std::vector<sys::inuse::User>& InUse() const { return lead ? lead->inUse : inUse; }
    std::wstring InUseSays() const;
    struct GoingWords {
        std::wstring name, size, speed; // no name: nothing is coming
    };
    GoingWords Going() const; // the downloads under way, as one
    HPOWERNOTIFY acNote = nullptr, batNote = nullptr; // plugged in or out, and the battery's percent
    int acNow = -1; // 1 plugged in, 0 on battery; -1 until windows first says
    bool lowShown = false; // once per discharge
    sys::BatteryInfo batInfo;
    bool batRead = false; // batInfo is there for the panel that's open
    sys::inuse::Watch inUseWatch;
    std::vector<sys::inuse::User> inUse;
    sys::downloads::Watch downloadWatch;
    std::vector<sys::downloads::Going> going;
    // the volume and the brightness, the main dock's: the icon follows at once, and with cfg.hud the keys and the pill are ours
    void SyncHud(); // the level's watch on the output in use, and whose the keys are. asks windows and the registry: never from a frame
    void OnVolumeKey(int slot); // one windows never saw: the change is made here
    void OnVolume(float level, bool muted);
    void OnBrightness(int percent);
    void ShowVolume();
    void ShowLevel(int icon, float level, const wchar_t* title, const wchar_t* says);
    void SetBright(int percent); // from our own sliders
    static constexpr DWORD kVolKeys[] = {VK_VOLUME_MUTE, VK_VOLUME_DOWN, VK_VOLUME_UP}; // by their slot in the keyboard hook
    sys::VolumeWatch volWatch;
    sys::BrightWatch brightWatch; // only with cfg.hud
    unsigned volFor = 0; // spk's Binds as the watch started: another number is another device
    bool brightOn = false, hudKeys = false; // the brightness watch runs; the volume keys are ours now
    ULONGLONG volSetAt = 0, brightSetAt = 0; // our own last change, from any dock: windows' word on it is no news

    // bar_tool.cpp: the toolbar across the top and the dock at the bottom
    void DrawToolbar(const Theme& t);
    void DrawWeg(const Theme& t);
    void PaintPlate(const D2D1_RECT_F& r, float radius, const Theme& t, float shade, const D2D1_RECT_F* only = nullptr); // a capsule or the dock: the material, its gloss, a hairline rim; only: the one box a pass repaints
    static bool Within(const D2D1_RECT_F& in, const D2D1_RECT_F& r, float radius, float depth); // a box at least depth inside a rounded rect
    float DrawStatus(const Theme& t, float x, float cy, float h, bool dock); // tray, keyboard, the status cluster, the clock, left to right from x; returns the width
    void DrawMediaTile(const Theme& t, bool live); // the song's spot in the dock; live false: pixels only, for the visualizer's own frames
    void SyncClockText(); // the clock's words, formatted once a minute
    ComPtr<ID2D1Geometry> Chrome(); // toolbar, dock and an open dropdown, on screen: what the blur shows through
    bool Module(uint32_t id, const D2D1_RECT_F& r, bool lit); // one toolbar module's hover plate; true when clicked
    float ModuleW(const std::wstring& text, int icons, Weight weight = Weight::Regular); // padding, icons and text
    void Anchor(float x, bool down) { anchorX = x, cardDown = down; } // where the next dropdown hangs from: a point along the dock
    bool Vert() const { return cfg.edge == 1 || cfg.edge == 2; } // the dock stands at the left or right edge
    float Along(D2D1_POINT_2F p) const { return Vert() ? p.y : p.x; } // where along the dock a point is
    float Mid(const D2D1_RECT_F& r) const { return Vert() ? (r.top + r.bottom) / 2 : (r.left + r.right) / 2; } // an item's middle along the dock
    D2D1_RECT_F Spot(float at, float len, float cross) const { return Vert() ? Rect(cross, at, kIcon, len) : Rect(at, cross, len, kIcon); } // an item's tile: along the row, or down the column
    D2D1_RECT_F TipRect(const D2D1_RECT_F& over, float tw) const;
    mutable D2D1_RECT_F tipNow{}; // the name pills drawn this frame: they sit off the dock, so the window region takes them in // a hovered item's name pill: over the row, or beside the column
    D2D1_RECT_F DockArea() const; // the dock, its shadow and its tooltips
    D2D1_RECT_F DockBody() const; // the dock and its shadow, short of an open panel: what it paints with no tooltip showing
    bool HitsApart(bool ofCard) const; // last frame's controls of the open card, or of the dock, can be told from the rest by their place
    void DrawWegCol(const Theme& t); // the dock standing at a side edge
    void ShowPowerMenu();
    void ShowUserMenu();
    void AppMenu(); // menuApp's menu, after the frame that right clicked it
    std::wstring menuApp;
    enum class Do { Click, Launch, Show, Recent, Pin, Unpin, CloseAll, Pill, Open, Copy, Workspace, NewDesktop, Icon };
    struct DockAct { // by key, not index: the list may change before the message arrives
        Do what = Do::Click;
        std::wstring key; // the app's, Icon's too; Open: the address, for the shell; Copy: the text
        bool admin = false;
        HWND win = nullptr; // Show: which window
        std::vector<BYTE> pidl; // Recent: which file
        DockPill pill; // Pill: the one pressed, it may be gone from the dock by then
        int button = kPillBody; // Copy: the network panel's row it came from; Workspace: which one; Icon: the pixels wanted
    };
    std::vector<DockAct> dockActs; // waiting for WM_APP_DOCKACT
    void After(DockAct act); // not now: the shell and other apps' windows can stall the frame that's being drawn
    void RunDockActs();
    void SyncUser();
    void OpenQuick(int page, float x);
    void DrawTile(const Theme& t, const D2D1_RECT_F& tile, float hover, float alpha);
    std::wstring userName;
    ComPtr<IWICBitmapSource> avatarSrc;
    ComPtr<ID2D1Bitmap> avatarBmp;

    // bar_spaces.cpp: the workspaces module, a tiling manager's or windows' own virtual desktops
    const sys::WsState& Workspaces() const { return lead ? lead->wsNow : wsNow; }
    float WorkspacesLen() const; // along the dock; 0 with nothing read yet
    void DrawWorkspaces(const Theme& t, const D2D1_RECT_F& r);
    void SyncWorkspaces(bool away); // the main dock's: read only while the module shows and a dock is in sight
    void OnWorkspaces();
    void NewDesktop();
    void DesktopMenu(); // wsMenu's, after the frame that right clicked it
    sys::Workspaces wsWatch; // one for every screen
    sys::WsState wsNow; // as it last said; kept behind a game, so the dock comes back as it left
    float wsWheel = 0; // a touchpad's part notches, until they make a step
    int wsMenu = -1;
    D2D1_RECT_F CardOnScreen() const { return pill.right > pill.left ? D2D1_RECT_F{pill.left + cardOff.x, pill.top + cardOff.y, pill.right + cardOff.x, pill.bottom + cardOff.y} : D2D1_RECT_F{}; }
    D2D1_RECT_F CardRest() const; // where the open dropdown settles once its springs are done, on screen; empty with none open or rising
    bool OnChrome(D2D1_POINT_2F p) const { return Inside(capL, p) || Inside(capR, p) || Inside(wegHit, p) || Inside(CardOnScreen(), p); }
    void DrawTrayGrid(const Theme& t, ID2D1Geometry* shape);
    ID2D1Bitmap* TrayBitmap(const TrayItem& it);
    int TrayCount() const { return (tray ? tray->Visible() : 0) + (int)ghosts.size(); } // real icons and the ones windows remembers
    void SyncGhosts(); // apps whose icon went to explorer before we took the tray: shown from windows' own snapshot of it, read on a worker; WM_APP_GHOSTS brings them
    void OpenOverflow(); // windows' own flyout over the tray button, or the bar's grid when explorer has none
    void SyncPromoted(); // the icons windows' settings keep out on the taskbar: those sit in the row, beside the button
    void DrawPromoted(const Theme& t);
    float PromotedW() const { return (float)promoted.size() * kPinCell; }
    int HiddenCount() const { return (std::max)(0, TrayCount() - (int)promoted.size()); } // what the flyout holds

    // bar_quick.cpp: quick settings, calendar
    void SyncLang(); // the keyboard layout in front, shown only when there is more than one
    void SyncAudio();
    void PollStatus();
    struct Toggles { // what the quick tiles and the toggles widget show: registry, power and device reads, never made by a frame
        bool nightOn = false, nightCan = false, saverOn = false;
        bool micMuted = false, micReady = false;
        int notifCleared = 0; // notifications up to this id were cleared here
        bool operator==(const Toggles&) const = default;
    };
    Toggles toggles;
    void ReadToggles(); // read again, the volume too, for every dock
    void TakeToggles(const Toggles& s, float vol, bool muted); // another dock's read, or our own
    void ShareToggles(); // ours to the other docks
    void SetVol(float v); // the bar's own switches: set, and shown at once in every dock
    void SetSpkMuted(bool muted);
    void SetMicMuted(bool muted);
    bool SetSaver(bool on); // false: windows' settings opened instead
    void SetNight(bool on);
    struct Polled {
        sys::Status status;
        int bin = -1; // -1 not read this time, else 1 full
    };
    void StartPoller();
    void StopPoller();
    void OnPolled(LPARAM lp);
    std::thread poller; // network, battery and the bin, read off the ui thread
    HANDLE pollWake = nullptr;
    std::atomic<bool> pollStop{false}, binAsk{false};
    float QuickRise() const;
    void OpenQuickPage(int page); // 0 main, 1 wi-fi, 2 bluetooth, 3 sound output
    void DrawQuick(const Theme& t, ID2D1Geometry* shape);
    void QuickMain(const Theme& t, const D2D1_RECT_F& r);
    void QuickList(const Theme& t, const D2D1_RECT_F& r);
    float MixRows(const Theme& t, const D2D1_RECT_F& r, float y); // the mixer under the outputs: mic, groups, apps, chat mix
    float MixHeight() const; // what it wants, inside what the panel leaves it
    float MixList(const Theme& t, const D2D1_RECT_F& r, float y); // the rows, returns where they end
    bool MixLine(const Theme& t, const D2D1_RECT_F& row, uint32_t id, const sys::MixApp* app, int glyph, Color tint, const std::wstring& name, float& v, bool muted, float peak, bool& tap); // icon, name, slider, meter
    void MixEditor(const Theme& t, const D2D1_RECT_F& r); // one group's name, color, icon, output, chat side and ducking
    void MixOptions(const Theme& t, const D2D1_RECT_F& r); // ducking depth, shortcuts, profiles
    void DeskTick(float dt, bool fast); // the main dock applies the shared mixer setup, unless astraeus does
    void DeskSave(); // an edit: stored for astraeus too, applied at once
    void DeskKey(int k); // a mixer shortcut
    void SyncDesk(); // its timer and shortcuts, only while something needs them
    void CommitMixName();
    D2D1_RECT_F lastTile{}; // the quick tile just drawn, for a badge over its icon
    void BeginPass(const sys::WifiNet& n); // a password field under that network; the bar takes the keyboard while it's typed
    void EndPass(); // the field goes, its text wiped, the keyboard handed back
    void SubmitPass(); // every app's own volume, island's mixer
    float CalRise() const;
    void LoadNotifs(); // reads them on a worker; WM_APP_NOTIFS brings them back
    void DrawNotifs(const Theme& t, const D2D1_RECT_F& r);
    void DrawCalendar(const Theme& t, ID2D1Geometry* shape);

    // bar_widgets.cpp, bar_wgdraw.cpp, bar_wgpanel.cpp: the dock's widgets, picked, ordered and sized in its edit mode; the song and the bin are widgets too
    enum Wg { kWgMedia, kWgBin, kWgWeather, kWgStats, kWgFocus, kWgWater, kWgClip, kWgPicker, kWgShot, kWgEmoji, kWgFiles, kWgNotes, kWgCalendar, kWgTodo,
              kWgClock, kWgProgress, kWgToggles, kWgAudio, kWgSearch, kWgSwitch, kWgFolder, kWgNet, kWgBattery, kWgHabit, kWgRetired, kWgPhoto, kWgDivider, kWgApps, kWgDrives, kWgSpace,
              kWgFaces, kWgCount = kWgFaces + 120 }; // retired: once crypto, its number kept so saved layouts still line up. from kWgFaces on: the faces, by their place in that catalogue
    static constexpr bool IsFace(int k) { return k >= kWgFaces && k < kWgCount; }
    bool NeedsStats() const; // something in this dock reads the load
    std::vector<int> FaceKinds() const; // the faces in this dock, by their own numbers
    faces::Host FaceHost(); // what they need of what the dock already reads
    faces::Host faceHost; // as of this frame
    void SyncFaces(); // every dock's faces: what to fetch, and when to draw again
    void FaceTick();
    void SyncBell(); // after anything that may have started or stopped the countdown: its bell is booked on the main dock, its face ticks on each
    void ArmBell();
    double bellAt = 0; // the end its timer is booked for
    void OnBell();
    static constexpr int kSpaceMin = 8, kSpaceMax = 480, kSpaceDef = 48, kSpaceStep = 16; // the space widget: its width in dips lives in its slot's size
    static bool Many(int kind) { return kind == kWgDivider || kind == kWgSpace; } // added again on every pick, never "in"
    int spaceFrom = 0; // the space's width as its edge was grabbed
    float spaceCap = 1e9f, spaceSlack = 0; // no space wider than the cap, so every app fits; the room still free for them to grow into
    std::vector<float> spaceWs; // Layout's scratch: each space's own width this frame
    static constexpr int kWgGallery = kWgCount; // wgKind while edit mode's gallery is up: past every widget, so it's never taken for one
    struct WgSlot {
        int kind = 0, size = 1; // size: 0 small, 1 medium, 2 large
    };
    std::vector<WgSlot> wgSlots; // in dock order: the set shown now
    std::vector<WgSlot> wgSlotsOther; // the other context's set, swapped in as the context changes; with no split, the over-apps one waiting
    bool slotsApps = false; // wgSlots holds the over-apps set
    const std::vector<WgSlot>& DeskSlots() const { return slotsApps ? wgSlotsOther : wgSlots; }
    const std::vector<WgSlot>& AppsSlots() const { return slotsApps ? wgSlots : wgSlotsOther; }
    void SaveSet(bool apps) const; // one set to its key, nothing else
    void SyncSlotSet(); // the set for the context now in wgSlots
    float fitW[kWgCount] = {}; // net, battery and weather: as wide as their words, measured as the numbers change; 0 until first measured
    double fitLow[kWgCount] = {}; // since when a shorter text has wanted less room
    void SyncFit(); // grows a fitted widget at once, shrinks it only once a shorter text has held a while
    bool HasWg(int w) const;
    float WidgetW(int kind, int size) const;
    float WidgetsW() const; // the group, without separators; 0 with none
    void LoadSlots();
    void SaveSlots();
    void ShareSlots(); // both widget sets, to the other screens' docks
    void DrawWidgets(const Theme& t, float x, float top); // the group, left to right from x; in edit mode, each one movable and removable
    void DrawWg(const Theme& t, int kind, int size, const D2D1_RECT_F& r, bool live); // one widget's face; live: its own buttons work
    void WgClick(int kind, bool right, float cx); // a click on a widget outside edit mode
    std::wstring WgTip(int kind) const;
    void DrawWidgetPanel(const Theme& t, ID2D1Geometry* shape);
    void DrawGallery(const Theme& t, const D2D1_RECT_F& r);
    float WidgetRise() const;
    float WidgetPanelW() const;
    void OpenWidget(int w, float x);
    void StartEdit(); // the dock's edit mode: the gallery rises over it
    bool editing = false;
    int wgSel = -1, dragSlot = -1; // the slot picked in edit mode, and the one being dragged
    float wgGrab = 0; // where in the held widget the mouse took it
    int galleryCat = 0;
    float galleryScroll = 0;
    void SyncWidgets(); // starts and stops what the widgets in the dock need, nothing for the rest
    void WidgetTick(); // the 2 s tick, only while a live widget is in sight
    int OnClipboard2(); // bar_clip.cpp from here: 1 kept, 0 skipped, -1 the clipboard was busy
    void OnClipDone(WPARAM id, LPARAM lp); // a picture's files written, or a link's title fetched
    void SyncClip(); // the listener and the quick key, held by the main dock for every dock with the widget
    void OpenClip(float x, bool setup);
    void ClipClosed();
    void ClipFilter(); // the shown list: the picked kind, what's typed; made again only when one of them or the history changed
    void ClipPick(int at, bool plain); // onto the clipboard and, unless only copying, pasted into the app the panel was opened over
    void ClipPaste();
    void ClipPin(int at);
    void ClipDrop(int at);
    bool ClipKey(WPARAM vk, bool down);
    void ClipChar(wchar_t ch);
    void ClipThumb(clip::Item& it); // asks for its preview, once while it's on screen
    void OnClipView(LPARAM lp); // a preview came: kept if its item and the panel are still there
    void ClipMenu();
    void ClipNoteDone(bool keep); // the note being typed: kept or dropped
    void ClipClearSince(int64_t secs); // the shown items copied within secs, 0 all; pins and notes stay
    void ClipDragOut(); // the item pulled out of the panel, dragged with ole
    ID2D1SolidColorBrush* ClipInk(Color c);
    IDWriteTextLayout* ClipLayout(const clip::Item& it, const std::wstring& text, float w, float h, float size, const Theme& t, bool peek);
    float ClipW() const;
    float ClipRise() const;
    void DrawClip(const Theme& t, const D2D1_RECT_F& r);
    int DrawClipItems(const Theme& t, const D2D1_RECT_F& body);
    void DrawClipRow(const Theme& t, const D2D1_RECT_F& r, clip::Item& it, int place);
    void DrawClipCard(const Theme& t, const D2D1_RECT_F& r, clip::Item& it);
    void DrawClipPeek(const Theme& t, const D2D1_RECT_F& body, clip::Item& it);
    void DrawClipSetup(const Theme& t, const D2D1_RECT_F& area);
    std::wstring clipQuery;
    int clipTab = 0, clipSel = 0, clipMenuAt = -1, clipKeyOn = 0, clipShownTab = -1;
    int clipCounts[8] = {}; // per kind tab
    UINT clipPasteTries = 0;
    int clipTries = 0; // the clipboard was busy: read again shortly, a few times
    float clipScroll = 0, clipSetupScroll = 0, clipAnchor = 0; // clipAnchor: the widget's middle along the dock, where the quick key opens the panel
    bool clipSetup = false, clipPeek = false, clipFollow = false, clipMenuUp = false, clipSlideHot = false, clipWipeArmed = false;
    bool clipDragged = false; // an item was pulled out: its release isn't a click
    uint64_t clipNoteId = 0, clipDragId = 0; // the item a note is being typed for; the one about to be dragged out
    std::wstring clipNoteText;
    HWND clipTarget = nullptr, clipPasteTo = nullptr; // the app the panel opened over; the one a paste is on its way to
    std::vector<int> clipShown; // indices into the history, in the order shown
    uint64_t clipShownVer = ~0ull, clipPeekId = 0, clipPeekImg = 0, clipPeekFull = 0; // the last two: whose picture and whose whole text were asked for
    std::wstring clipPeekText; // a long item's whole text, once it's read
    std::wstring clipShownQ;
    D2D1_POINT_2F clipMouse{};
    std::unordered_map<uint64_t, ComPtr<IDWriteTextLayout>> clipLays; // the grid's snippets, wrapped and coloured
    ComPtr<IDWriteTextLayout> clipPeekLay;
    ComPtr<IWICBitmapSource> clipPeekSrc; // read, not on the device yet
    ComPtr<ID2D1Bitmap> clipPeekBmp;
    std::unordered_map<uint32_t, ComPtr<ID2D1SolidColorBrush>> clipInks;
    void OnPick(WPARAM rgb, LPARAM ok);
    // a focus session: work and breaks in turn until it's stopped. the main dock runs it, every dock's widget shows it
    struct FocusRun {
        double end = 0, held = 0, len = 0; // running: ends at this uptime second; paused: the seconds held; how long the block is
        bool rest = false; // on the break
        int round = 1;
        bool On() const { return end > 0 || held > 0; }
    };
    FocusRun focusRun;
    void TakeFromRestart(); // what the dock before us left with SaveForRestart
    const FocusRun& Focus() const { return lead ? lead->focusRun : focusRun; }
    std::wstring FocusWord() const { return Focus().rest ? std::wstring(L"BREAK") : L"Round " + std::to_wstring(Focus().round); }
    void FocusToggle(); // start, pause or carry on
    void FocusStop();
    void FocusNext(bool skipped); // from work to the break and back; reached by itself, it rings and says so. never from a frame
    void StepFocus();
    void FocusMoved(); // every dock's widget draws it
    void SetFocusMins(int work, int rest);
    bool FocusTyped(int& work, int& rest) const; // draftFocus as whole minutes: 40, or 40/8 with its break
    void LoadFiles(const GUID& folder); // a known folder's newest few, read on a worker
    void OnFiles(LPARAM lp);
    struct DriveRow {
        wchar_t letter = 0;
        std::wstring label;
        ULONGLONG total = 0, free = 0;
        bool removable = false;
        bool operator==(const DriveRow&) const = default;
    };
    std::vector<DriveRow> drives; // read when the drives widget opens or windows says a drive came or went
    bool drivesBusy = false, drivesAgain = false; // a read is out; another was wanted meanwhile
    void LoadDrives(); // on a worker: a sleeping disk or a lost network drive can take seconds to answer
    static void ReadDrives(HWND to);
    void OnDrives(LPARAM lp);
    static void Eject(wchar_t letter); // the shell's own eject: windows says when it's safe
    static bool TypingKind(int k) { return k == kWgNotes || k == kWgTodo || k == kWgHabit || k == kWgClip || k == kWgGallery || (IsFace(k) && faces::WantsKeys(k - kWgFaces)); } // panels that take the keyboard
    bool Typing() const { return wgOpen && TypingKind(wgKind); }
    int wgShown = -1; // the widget panel showing as SetPanel last left it
    void WgChar(wchar_t ch);
    void SaveNote();
    void SaveLists();
    void DrawTodos(const Theme& t, const D2D1_RECT_F& r); // the to-do panel's rows: a grip to drag, a box to tick, a chip for the date
    bool TodoDueOn(int y, int m, int d) const; // anything not done due that day: the calendar marks it
    void PickPhoto();
    bool wgOpen = false;
    int wgKind = -1;
    anim::Spring wgSpring;
    std::unique_ptr<sys::StatSrc> statSrc; // made only while the stats widget is in the dock
    bool statMaking = false; // a stat source is being made on its thread
    sys::Stats stats;
    static constexpr int kHist = 30; // a minute, at a tick every 2 s
    float cpuHist[kHist] = {}, memHist[kHist] = {}; // the last minute of load, for the large card's graph and the panel's
    int cpuAt = 0;
    // bar_load.cpp: the stats and the network widget's panels
    void DrawPc(const Theme& t, const D2D1_RECT_F& r);
    void DrawNet(const Theme& t, const D2D1_RECT_F& r);
    bool TaskMan(const Theme& t, const D2D1_RECT_F& r); // either panel's way to task manager; true when it was pressed
    static constexpr float kPcRise = 314, kPcGpuH = 42, kNetRise = 276; // how tall each is; the graphics bar's share, gone where windows can't say
    void SyncLoad(); // starts and stops what the two panels need as they open and close
    struct ProcRun;
    std::shared_ptr<ProcRun> procRun; // the sampler's thread, only while the stats panel shows; null without one
    std::vector<sys::ProcRow> procs;
    void OnProcs(LPARAM lp);
    void AskNet();
    void OnNet(LPARAM lp);
    sys::Net net; // read as the network panel opens, and every few ticks while it stays
    bool netRead = false;
    int netTicks = 0, netCopied = -1; // ticks since it was read; the row last copied from
    struct WanAsk;
    std::shared_ptr<WanAsk> wanAsk; // a lookup on its way, null without one
    unsigned wanNth = 0;
    bool wanFailed = false;
    std::wstring wanIp; // only once it's asked for, and gone with the panel
    void AskWan();
    void ForgetWan();
    void OnWan(WPARAM nth, LPARAM lp);
    sys::WxSvc weather;
    sys::WxSvc& Forecast() { return lead ? lead->weather : weather; }
    sys::Wx wx;
    int water = 0, waterDay = 0; // glasses, and the day they were drunk on, yyyymmdd
    void StepWater();
    bool clipListening = false;
    int pickHex = -1; // the last picked color
    struct FileRow {
        std::wstring name, path;
        ULONGLONG size = 0, at = 0; // when it was last written: a changed file gets a new picture
        UINT px = 0; // what its picture is made at
        ComPtr<ID2D1Bitmap> icon;
        ComPtr<IWICBitmapSource> pixels;
        bool Same(const FileRow& o) const { return path == o.path && size == o.size && at == o.at && px == o.px; }
    };
    struct FilesRead {
        unsigned ask = 0; // which LoadFiles it answers
        bool last = false; // names come first, their pictures after
        std::wstring dir;
        std::vector<FileRow> rows;
    };
    static void ReadFiles(HWND to, unsigned ask, const GUID& folder, UINT px, std::vector<FileRow> have);
    std::vector<FileRow> files;
    GUID filesOf{}; // the folder they're from
    unsigned filesAsk = 0;
    bool filesBusy = false, filesRead = false; // a read is out; this folder has been read at least once
    bool filesAgain = false; // asked for again while one was out: its listing may be older than what's wanted
    std::wstring filesDir;
    std::wstring note, draft; // the note; the todo or habit being typed
    bool noteLoaded = false, listsLoaded = false;
    struct Todo {
        std::wstring text;
        bool done = false;
        int due = 0; // yyyymmdd, 0 none: as astraeus dates its own
    };
    std::vector<Todo> todos;
    int todoPick = -1, todoHeld = -1; // the to-do whose date picker is open; the one being dragged
    float todoHeldDy = 0; // where in its row it was taken
    struct Habit {
        std::wstring name;
        int last = 0, streak = 0; // the day (yyyymmdd) last done, and days in a row
    };
    std::vector<Habit> habits;
    ComPtr<IWICBitmapSource> photoSrc;
    ComPtr<ID2D1Bitmap> photoBmp;
    std::map<std::wstring, std::wstring> iconPaths; // an app's own icon picked by the user, by app key
    struct CustomPic {
        ComPtr<IWICBitmapSource> px; // kept: a new device after a game doesn't read the files again in its first frame
        ComPtr<ID2D1Bitmap> bmp;
        UINT size = 0, asked = 0; // pixels it was read at, and the most asked for: the launcher and a bigger dock want more
        bool bad = false; // won't load: not tried again every frame
    };
    std::map<std::wstring, CustomPic> customPics; // read once, and made on the device
    ID2D1Bitmap* CustomIcon(const std::wstring& key, UINT px);
    void ReadCustom(const std::wstring& key, UINT px);
    void LoadIconPaths();
    void PickIcon(const std::wstring& key); // a file picker; empty key: the choice is cleared
    ComPtr<ID2D1Bitmap> haloLogo; // the start button's face when it's halobar's own
    void StartMark(D2D1_POINT_2F o, float size, const Theme& t);
    void StartMark(D2D1_POINT_2F o, float size, int face, Color hi, Color lo); // either face, in any ink: settings shows both
    int dockKey = -1; // win + t: the app the keyboard is on, -1 none
    HWND keyBack = nullptr; // where the keyboard came from, and goes back to
    void FocusDock(int step); // win + t, with shift backwards
    void DockKey(WPARAM vk);
    void LeaveDock(bool back);
    int dropApp = -1; // the app a dragged file is held over
    ULONGLONG dropSince = 0;
    bool dropRaised = false;
    ComPtr<IDropTarget> dropper;
    void SyncDrop();
    int AppAt(POINT screen) const;
    std::unordered_map<uint64_t, D2D1_RECT_F> trayAt; // each tray icon's place in the last full frame: apps ask where theirs is
    bool ScreenRect(const D2D1_RECT_F& r, RECT& out) const;
    void SyncKeyHook(); // win + 1..9 and win alone, only while the taskbar is ours and the settings ask for them
    bool maxHere = false; // a maximized window on this screen: an adaptive dock runs the full width
    float rowContent = 0; // what the dock's items need along it, whatever width it's drawn at
    std::vector<size_t> trayOnly; // tray icons of apps with no window on the taskbar: shown among the apps
    void SyncTrayOnly();
    std::wstring photoPath;
    std::atomic<bool> photoBusy{false};
    uint64_t netIn = 0, netOut = 0; // byte counters at the last tick
    double netDown = 0, netUp = 0; // bytes a second
    double netAt = 0;
    float downHist[kHist] = {}, upHist[kHist] = {}; // the last minute of both, for the network panel's graph
    int netHistAt = 0;
    int focusMin = 25, breakMin = 5, waterGoal = 8; // per widget options, from edit mode
    bool fahrenheit = false;
    int folderPick = 0; // documents, desktop, pictures, music, videos
    int mediaSize = 1; // the song widget's size, for DrawMediaTile

    // bar_settings.cpp
    void DrawSettings(const Theme& t, ID2D1Geometry* shape);
    void SetHero(const Theme& t, const D2D1_RECT_F& r);
    void SetMaterial(const Theme& t, const D2D1_RECT_F& r);
    void SetWheel(const Theme& t, D2D1_POINT_2F o, float r); // the custom look: accent and background, any color, off one wheel
    void SetChip(const Theme& t, const D2D1_RECT_F& r, int which, const wchar_t* name);
    void SetThemeTabs(const Theme& t, const D2D1_RECT_F& r); // a whole second theme: on, and which one the page is editing
    void SetShade(const Theme& t, const D2D1_RECT_F& r);
    void SetGlassRow(const Theme& t, const D2D1_RECT_F& r); // under the swatches, with glass picked: glass or clear, and its tint
    int& WheelColor(int which) { return which == 0 ? cfg.accentHex : cfg.customBg; }
    void StoreWheel(int which, int hex, bool done);
    void KeepAccent(int mode, int hex, bool win); // the accent picked, saved, and in every dock
    static constexpr int kTypeFind = 2;
    int hexFor = -1; // the color whose hex is being typed: 0 accent, 1 custom background; kTypeFind: settings' search
    std::wstring hexEdit; // what's typed so far, without the #
    HWND hexBack = nullptr; // the app that had the keyboard
    void TakeTyping(int what); // the keyboard, for one of those
    void BeginHex(int which, int hex);
    void EndHex(bool keep); // keep: applied if it's a color
    void HexChar(wchar_t ch);
    void SetCards(const Theme& t, const D2D1_RECT_F& view); // the sheet's cards, scrolled

    // bar_find.cpp: settings' search
    std::wstring findText; // what's typed; the results stand in the cards' place while there's any
    std::vector<setsearch::Hit> finds;
    int findSel = 0; // the lit one, for enter
    bool findPick = false; // enter was pressed
    D2D1_POINT_2F findMouse{-1, -1}; // where the mouse last was over the results
    setsearch::Spot findTo = setsearch::Spot::None, findLit = setsearch::Spot::None; // the card to go to, and the one that glows
    bool findAdv = false, findSeen = false; // it's under advanced; it was drawn this frame, at findR
    D2D1_RECT_F findR{};
    double findAt = 0, findLitAt = 0;
    static bool AnyDockHas(int kind); // a widget, on any screen
    void BeginFind();
    void SetFindText(const std::wstring& text);
    void FindChar(wchar_t ch);
    bool FindKey(WPARAM vk); // true if the key was for it
    void ClearFind(); // the cards are back, nothing of the search kept
    void SetFind(const Theme& t, const D2D1_RECT_F& r);
    void SetHits(const Theme& t, const D2D1_RECT_F& area);
    void Found(const Theme& t, setsearch::Spot s, const D2D1_RECT_F& r); // where a card landed, with a ring while it's the one found

    std::wstring ClipNow() const; // the clipboard's text
    int wheelPick = 0; // the handle being edited: 0 accent, 1 background
    void SetRoom(const Theme& t, const D2D1_RECT_F& r);
    void SetMods(const Theme& t, const D2D1_RECT_F& r); // which status modules the dock shows
    void SetApp(const Theme& t, const D2D1_RECT_F& r); // updates, settings to a file and back, and handing the taskbar back to windows
    void SetAdvanced(const Theme& t, const D2D1_RECT_F& r); // options most never need
    void SetStart(const Theme& t, const D2D1_RECT_F& r); // the start button's face
    void SetScreens(const Theme& t, const D2D1_RECT_F& r); // one screen or every screen, and which is the main one
    void SetPlace(const Theme& t, const D2D1_RECT_F& r); // a little monitor: tap where the dock goes, an edge or a spot along the bottom
    float setScroll = 0; // how far the settings sheet is scrolled, eased toward
    bool slideHot = false; // the mouse sat on a slider last frame: the wheel steps it rather than scrolling the sheet
    void SetAlerts(const Theme& t, const D2D1_RECT_F& r); // alert pills: the dock's own choices moved to its editor
    void SetClock(const Theme& t, const D2D1_RECT_F& r);
    void SetCustomize(const Theme& t, const D2D1_RECT_F& r); // the way into the dock's editor

    // bar_studio.cpp: the dock's editor over the wallpaper, as astraeus' long pill's; a right click on the dock opens it
    float studioK = 0; // its fade: the dim over the screen, and the panel
    int studioTab = 0, studioTabNth = 0; // 0 the dock, 1 its widgets, 2 the clock and the start button; each page fades in afresh
    bool Studio() const { return studioK > 0.001f; } // its frames are one pass over the whole screen
    D2D1_RECT_F StudioRect() const; // the panel, clear of the dock
    void DrawStudio(const Theme& t, const Theme& dock, const Theme* ink); // the dim, the dock as it is, the panel over the wallpaper
    void StudioPanel(const Theme& t, const D2D1_RECT_F& r);
    void StudioDock(const Theme& t, const D2D1_RECT_F& r); // its shape, body, size and status
    void StudioClock(const Theme& t, const D2D1_RECT_F& r); // the clock and the start button
    void StudioSize(const Theme& t, const D2D1_RECT_F& r); // its size and length as they are, and a way back to compact and to fitting
    bool StudioHistory(const Theme& t, D2D1_POINT_2F at); // undo and redo; true when one acted
    void SetDock(int prefs::Settings::*field, const wchar_t* name, int value); // an editor choice, in every dock
    std::vector<int> StudioSnap() const; // the editor's choices and the widgets, as numbers
    void StudioLoad(const std::vector<int>& s);
    std::vector<int> StudioDefaults() const;
    std::vector<std::vector<int>> studioBack, studioAhead; // undo and redo
    std::vector<int> studioNow;
    bool ClearDock() const { return BodyNow() == prefs::Settings::kBodyClear || (BodyNow() == prefs::Settings::kBodyTheme && Clear()); } // nothing but ink: its own pick, or the clear look's
    bool AccentDock() const { return BodyNow() == prefs::Settings::kBodyAccent; }
    float Margin() const { return cfg.dockFloat ? kWegMargin : 0; } // off the screen's edge, or stuck to it
    float ShelfH() const { return kWegH + 2 * Margin(); } // the dock with its margins: the strip kept free when it doesn't auto-hide
    D2D1_RECT_F PlateR(const D2D1_RECT_F& r) const; // its plate: stuck, it runs past the screen's edge, so only the far corners round
    Theme DockTheme(const Theme& t) const; // the accent's body, and the ink that reads on it
    enum Grip { kGripNone, kGripSize, kGripStart, kGripEnd }; // the editor's handles on the dock: its inner edge sizes it, its ends set its length
    int studioGrip = kGripNone; // the one held
    POINT gripFrom{}; // where it was taken, in screen pixels: the dips change under a resize
    float gripZoom = 0, gripLen = 0; // the size and the length as it was taken
    int zoomLive = 0, lenLive = -1; // what's being dragged to, before it's let go and kept; 0 and -1: none
    float iconScale = 0; // the icons' scale while a resize is dragged
    LPCWSTR cursorNow = nullptr; // a handle under the mouse: its arrows, else the hand or the arrow
    void StudioGrips(); // the handles: pressed and dragged before the dock's own controls, drawn over it
    D2D1_RECT_F GripRect(int g) const;
    bool Fixed() const { return !Vert() && (cfg.align || (cfg.adaptive && maxHere && !AutoHide())); } // the dock runs the screen's width: no length of its own
    int LenNow() const { return lenLive >= 0 ? lenLive : cfg.dockLen; }
    float fitLen = 0; // how long it is when it fits what's in it: a dragged end snaps back to it
    void Rescale(); // a new size while it's dragged: everything measured again in the same window; the strip follows once it's let go

    // bar_tour.cpp: a few steps over the dock on the first start, a soft light on each part and a card saying what it does
    static constexpr UINT_PTR kTourTimer = 40;
    static constexpr UINT kTourDelayMs = 2500; // once the dock has settled in after the start
    int tourStep = -1, tourNth = 0, tourRun = 0; // the step showing, -1 none; each step and each run fades in afresh
    bool tourAgain = false; // the last card's switch: the tour comes again at the next start
    int tourNext = -1; // settings' switch for it, read once: -1 not yet
    float tourK = 0; // its fade: the dim and the card
    D2D1_RECT_F spotApps{}, spotWidgets{}, spotStatus{}; // where the dock last drew its apps, its widgets and its status: the tour's light falls there
    bool FullPass() const { return Studio() || tourK > 0.001f; } // the editor or the tour: one pass over the whole screen
    bool TourShows(int i) const; // that step has what it shows in this dock
    void TourGo(int from, int dir); // to the next step this dock has, that way
    void TourStart();
    void TourEnd(); // done: the last card's switch says whether it comes at the next start
    void DrawTour(const Theme& t);
    void SetTour(const Theme& t, const D2D1_RECT_F& r); // settings: play it now, and whether it plays at the next start

    // bar_glass.cpp: the glass look, the island over a live blur of what's behind it
    struct Glass;
    bool OpenGlass();
    void FreeGlass();
    void GlassMask(ID2D1Geometry* shape);
    void SyncMask(); // GlassMask with this frame's chrome, only when it moved
    void SampleBehind(); // how bright the screen is where the island grows: bright pages get island's smoked glass
    void AskBehind(); // the read itself, from the first frame that knows where the panel goes
    bool HidesBehind() const; // this frame's panel, or the editor's dim, covers enough of that spot to be measured itself
    void TakeBehind(WPARAM wp, LPARAM lp);
    bool behindWanted = false;
    UINT behindNth = 0; // which opening the read out now is for
    D2D1_RECT_F behindR{}; // the spot being read, in dips
    std::shared_ptr<std::atomic<bool>> behindHid; // set just before a frame that covers it shows: the worker then keeps its answer to itself
    HRESULT BeginSurface(const RECT& px, IDXGISurface** out, POINT* off);
    void EndSurface();
    void TrimSurface(const RECT* keep, UINT n);
    void Present();

    // bar_media.cpp
    void OnMedia();
    void SyncLyrics(); // the line being sung now, if lyrics show in the dock, and the open player's lines; books a timer for the next change
    bool HasWords() const { return hasTrack && track.music && !track.title.empty(); } // a song that may have lyrics
    bool DockWords() const { return cfg.dockLyrics && cfg.song && HasWords(); } // they're wanted in the dock
    bool PlayerWords() const { return cfg.playerLyrics && mediaOpen && W >= kMediaW + kLyrAdd + 16 && HasWords(); } // and in the player, open now on a screen wide enough
    bool LyricsOn() const { return DockWords() || (cfg.playerLyrics && HasWords()); } // shown somewhere: the song's menu has their entries
    void SyncWords(); // the player's lines laid out and their blur baked, before any pass begins; let go once it's closed
    void DrawWords(float x, const Theme& t);
    float MediaW() const { return kMediaW + kLyrAdd * lyrWide; } // the player's width this frame
    float MediaRestW() const { return kMediaW + (lyrShow ? kLyrAdd : 0); } // and once it has settled
    void SongMenu(); // right click on the song or its player: which app to follow, and its lyrics
    void VersionsMenu(); // the lyrics every source has for this song, to pick from
    void SyncCover();
    void SyncArtBg(); // the art backdrop baked as the player is hovered or opens, before any pass begins; let go once it's closed
    void SetArtBg(bool on); // the player's album art backdrop, from our switch or astraeus'
    bool StepBars(float dt, double now);
    void DrawBars(float dt, double now, bool step = true);
    void DrawPlayer(ID2D1Geometry* shape);
    void Wave(const D2D1_RECT_F& r, const Theme& t);
    bool StepSwell(float dt, bool playing);
    void DrawSwell(const D2D1_RECT_F& r, const Theme& t, double now);

    HWND hwnd = nullptr;
    HMONITOR mon = nullptr, moonScreen = nullptr; // where the dock is; a moon's screen, fixed
    bool moon = false;
    int screensAt = 0; // screens at start: every screen's docks are made again when that changes
    RECT monitor{};
    float dpi = 1; // the screen's own scale; scale adds the bar's size setting on top
    float scale = 1, W = 0, winH = 0; // dips; the window spans the screen's width, the island floats kGap above its bottom
    int winPxW = 0, winPxH = 0, barPx = 0;
    int surfPxW = 0, surfPxH = 0; // the drawing surface: the window at the largest size
    double hz = 60;
    UINT ambientSync = 2; // refreshes per frame for slow motion, ~30 fps at any refresh rate
    bool appbar = false, full = false, tracking = false, hand = false;
    bool reserving = false; // inside Reserve: the shell's own notice about it is ignored
    bool took = false; // the windows taskbar is put away only once a frame of ours is really on screen
    UINT tbMsg = 0; // TaskbarCreated: explorer restarted, or the tray host asked apps to re-add their icons
    double tbSelfAt = -10; // when we sent TaskbarCreated ourselves, so we don't answer our own call

    std::shared_ptr<Tasks> tasks; // the main dock's, shared by the moons: one walk of the windows, one pin list
    std::unique_ptr<TrayHost> tray;
    Icons icons;
    sys::Media media;
    sys::Meter meter;
    std::unique_ptr<sys::Spectrum> spectrum; // only while the player shows the music
    double spectrumAsked = 0;

    HANDLE frameWait = nullptr, prefsEv = nullptr, pinsEv = nullptr;
    bool needsFrame = false, fullNext = true, barsOnly = false;
    bool allNext = true; // something changed that either bar may show: both passes draw, nothing skipped
    bool topLive = true, botLive = true, cardLive = true; // that pass still animates: it draws again next frame
    bool overTop = false, overBot = false, overCard = false; // the mouse was over that part last frame: its hover has to fade out
    bool dockEasing = false; // the dock itself still moves or fades this frame, not just the panel over it
    double lastFrame = 0; // when the last one began
    double dueAt = 0; // when the next one's timer goes off
    bool armed = false, lastBusy = false; // a frame is booked; the last one had something easing in it
    int devTries = 0;
    D2D1_RECT_F drawnTop{}, drawnBottom{}, drawnCard{}; // what the surface holds at the top, the dock, and a panel over or beside the dock: a full frame repaints these and the new bounds
    D2D1_RECT_F barsRect{}; // the media spot's little bars: all a frame repaints while only they move

    struct MouseStep { // what the mouse did, in order
        enum Kind { kMove, kPress, kRelease, kRight, kMiddle } kind;
        D2D1_POINT_2F at;
    };
    void Feed(const MouseStep& s); // to the next frame, or behind the press or click it has yet to see
    void TakeStep(const MouseStep& s);
    bool NextSteps(); // after a frame: on to the next press or click; false when none waited
    bool EdgeWaits() const { return input.pressed || input.released || input.rclick || midClick; }
    void DropMouse(); // no frames for a while: a click nobody saw land must not fire when they're back
    std::vector<MouseStep> mouseNext; // one press or click a frame, each where it happened: later moves wait their turn
    bool pressHeld = false; // the left button is down on us; input.down is what the frame knows

    Input input;
    Ui ui;
    bool midClick = false, menuWanted = false;

    D2D1_RECT_F pill{}; // an open dropdown, laid out as it always was (growing up from rowTop, centered); cardOff moves it on screen
    D2D1_POINT_2F cardOff{};
    bool cardMoving = false; // a panel's spring or glide is still under way
    D2D1_RECT_F cardClicks{}; // the dropdown's share of the window region: set once as it opens, and once when it's done closing
    bool trimPending = false; // something shrank: its tiles go back once nothing moves
    float anchorX = 0; // the module or dock item it hangs from
    bool cardDown = true; // from the toolbar, or rising over the dock
    D2D1_RECT_F barR{}, wegR{}, wegHit{}, wegDrawn{}; // the top bar's strip; the dock's pill at rest, the room its magnified icons take, and the pill as drawn
    D2D1_RECT_F capL{}, capR{}; // the top bar's strip as drawn, and (unused while it's one strip) a second part
    float topSink = 0; // auto-hide: 0 showing, 1 slipped up off the screen
    bool topCovered = false, topPeek = false; // a window reaches under the top bar; the mouse came to the top edge
    float statusW = 0; // the status group's width in the dock, last frame: the dock sizes to it
    float shadeTop = 0, shadeBot = 0, shadeTopNow = 0, shadeBotNow = 0; // brightness behind the glass, measured and eased
    std::wstring clockTime, clockDate; // formatted for clockMin
    float clockWBar = 0, clockWDock = 0; // their widths: on one line in the top bar, stacked in the dock
    float cardX = 0; // where the open panel's middle is drawn: glides to anchorX when it moves to another module
    bool qsRight = false; // a quick tile took this frame's right click: the panel doesn't also step back
    int clockMin = -1;
    int shadeWaits = 0; // how often a screen read was put off for something moving
    int shadeTick = 0; // status ticks: the glass looks behind itself every third
    HWND shelf = nullptr; // an unseen window holding the dock's strip: one appbar per window, and the bar's own holds the top
    bool shelfBar = false;
    bool lowering = false; // inside BelowIsland's own z-order move
    HWND taskmanWas = nullptr; // explorer's taskman window, given back on exit
    bool handed = false; // HandBack ran: our tray icon is gone already
    bool titleArmed = false, topAsk = false; // a title change waits on kTitleTimer; then only the top bar draws
    std::vector<float> wegX, wegW, wegS; // each app's place in the dock this frame: left edge, width, magnification
    ComPtr<ID2D1Bitmap> binBmp[2]; // the recycle bin, empty and full
    bool binFull = false;
    void SyncBin(); // empty or not: asked on the slow timer, windows doesn't say
    void BinMenu();
    std::unordered_map<uint64_t, std::pair<std::wstring, float>> textWs; // strings' widths, measured once each, by a hash of words, weight and size
    D2D1_RECT_F mediaR{}, trayR{}, startR{}; // modules other code aims at: the song, the tray chevron, the start button
    std::wstring lang, langSub, langName; // "ENG" over "US", and the layout's full name; empty with a single layout
    uint64_t langKey = 0; // the layout and installed list those were read for: naming a variant walks the whole registry list
    float rowTop = 0, rowW = 0, dockX = 0;
    float mediaShow = 0, mediaTextW = 0;
    int dockCount = 0; // apps that fit in the row on this screen
    int moreN = 0; // and those that don't: behind the "+N" tile
    float appsW = 0; // the apps block's width, worked out in Layout
    float slotW = kSlot; // each app's room in the row this frame
    std::wstring mediaMeasured, mediaMeasuredBy; // title and artist the row was last sized for
    anim::Spring peekSpring; // the pill
    anim::Spring callSpring, mediaSpring, traySpring, setSpring, sheetSpring, qsSpring, calSpring, launchSpring; // how much taller the island has grown for each
    bool mediaOpen = false, trayOpen = false, setOpen = false, sheetOpen = false, qsOpen = false, calOpen = false, launchOpen = false; // set together by SetPanel
    bool hoverArmed = false, closeArmed = false;
    std::wstring sheetKey; // whose sheet, kept while it shrinks away
    struct Recent {
        std::wstring name; // what the file is called
        std::vector<BYTE> pidl; // where it is, to open it as the jump list would
    };
    std::vector<Recent> sheetRecent; // the app's own recent files, read as its sheet opens
    void ReadRecent(const TaskApp& a);
    int dragFrom = -1; // the app being dragged along the row
    bool dragging = false, dragged = false;
    prefs::Settings cfg;

    Preview card; // the hovered app's window thumbnails
    std::wstring hoverApp, previewMuted; // the app under the mouse; one whose card was just used, quiet until the mouse moves on
    D2D1_RECT_F hoverSlot{};
    std::unordered_map<std::wstring, D2D1_RECT_F> slots; // each app's place in the row this frame: thumbnails and minimize animations aim there
    float sink = 0; // auto-hide: 0 showing, 1 tucked below the screen's edge
    bool covered = false, peek = false; // a window sits where the island rests; the mouse came to the edge to call it back
    POINT parkedAt{LONG_MIN, LONG_MIN}; // the cursor as the dock tucked away: the edge strip appearing under a still cursor is no call back

    sys::Radios radios;
    sys::Bright bright;
    sys::Wifi wifi; // both lists open only while their page shows
    sys::Bt bt;
    sys::Hotspot hotspot;
    bool hotspotSwitching = false; // the user flipped it and windows hasn't answered yet: only then does the tile say so
    struct Ghost {
        std::wstring exe, tip; // the running app, and what its icon said
        ComPtr<IWICBitmapSource> px;
        ComPtr<ID2D1Bitmap> bmp;
    };
    std::vector<Ghost> ghosts;
    bool ghostLoading = false; // a worker is reading them
    static std::vector<Ghost> ReadGhosts(const std::vector<DWORD>& owners); // owners: processes whose real icon we have
    void OnGhosts(LPARAM lp);
    std::wstring wheelApp; // the app whose own volume the wheel last turned, and when: its ring shows a moment
    double wheelAt = -10;
    float wheelVol = 0;
    sys::Mixer mixer; // per-app volume: holds nothing until its page, a wheel over an app or a mixer group needs it
    std::vector<sys::OutDev> mics; // input choices, read while the sound page shows
    std::wstring micId;
    std::vector<uint8_t> mixUnfold = std::vector<uint8_t>(sys::Desk::kMaxGroups); // a group shows its apps
    int mixEdit = -1, mixName = -1; // the group being edited, and whose name is being typed
    std::wstring mixNameEdit;
    bool mixOpts = false; // the options card instead of the rows
    float mixScroll = 0;
    UINT mixTimerMs = 0; // the mixer timer's period now, 0 stopped
    int mixTicks = 0;
    bool mixKeys = false;
    std::unordered_map<std::wstring, ComPtr<ID2D1Bitmap>> mixIcons; // each app's icon on the mixer page, made once per device
    std::unique_ptr<sys::AudioDev> spk, mic;
    sys::Status status;
    int brightPct = -1; // -1: this screen's brightness can't be set
    float volShown = 0;
    bool muteShown = false, powerRow = false;
    int qsPage = 0, calYear = 0, calMonth = 0;
    int calPick = 0; // the day tapped in the shown month, 0 = today
    sys::cal::Calendars cals; // the user's own calendars, from their private links; the main dock's are used on every screen, see Cals
    sys::cal::Calendars& Cals() { return lead ? lead->cals : cals; }
    const sys::cal::Calendars& Cals() const { return lead ? lead->cals : cals; }
    HWND CalsTo() const { return (lead ? lead : this)->hwnd; } // who hears of new events: it tells the others
    void SyncCals(int maxAge); // seconds the events may be behind, 0 fetches now
    void OnCals(bool again); // events fetched; again: something was added meanwhile
    void OnMeet(bool fetch); // the main dock's look at what's about to start: told once, then the next look is booked. fetch: also sync what's older than kEvery
    void RemindMeet(const sys::cal::Event& e, int64_t now);
    void LoadMeetSaid();
    std::vector<std::pair<int64_t, std::wstring>> meetSaid; // told already, by start and title, until they're well under way
    int64_t meetTold = 0; // the last start told before this run
    sys::Updater updater;
    bool updateReady = false; // a new exe is in place: restart into it once nothing is open
    std::wstring updateNote; // what the last check asked from the menu found
    void OnUpdate(WPARAM result);
    void RunBackup(WPARAM what); // WM_APP_BACKUP: export, import or reset; the last two restart into the new settings
    bool SureReset(); // a small menu that asks first
    bool backupUp = false; // settings stay open under its dialogs
    std::wstring backupNote; // how the last export went, until settings close
    bool calWaiting = false; // "connect" was pressed: the next calendar link copied anywhere is taken
    void StartCalWait(bool openGoogle);
    void StopCalWait();
    void OnClipboard();
    void CalMenu();
    void DrawAgenda(const Theme& t, const D2D1_RECT_F& r, int y, int m, int d);
    bool qsMore = false; // quick settings' rarer tiles shown
    std::vector<sys::WifiNet> nets;
    std::vector<sys::AppEntry> appList; // everything start can launch, read once on a worker
    std::vector<ComPtr<IWICBitmapSource>> appIcons; // their icons, same order
    std::unordered_map<int, ComPtr<ID2D1Bitmap>> appBmps; // gpu copies of the ones shown
    bool appsLoading = false, appIconsDone = false;
    double appsAt = 0;
    std::wstring query; // what's typed in the launcher
    std::vector<int> launchHits; // what it shows: indices into apps, or -(row place + 1) for a pin
    int launchSel = 0;
    bool launchAll = false; // all apps rather than the favourites
    struct LaunchRow {
        int kind = 0, idx = 0, sel = -1; // kind: 0 a letter (idx is it), 1 an app, 2 a folder, 3 an app inside an open folder; sel: its place among the pickable rows
        float y = 0, h = 0;
    };
    std::vector<LaunchRow> launchRows; // all apps as start lists it: letters, apps and folders, laid out once per change
    std::vector<int> launchListHits; // the pickable rows' targets, as launchHits holds them
    std::vector<std::wstring> launchFolders, launchOpenDirs; // the folders in the list; the ones opened
    double launchRowsAt = -1; // the list the rows were made from
    int launchDirsVer = 0, launchRowsVer = -1;
    void BuildLaunchRows();
    void DrawLaunchList(const Theme& t, const D2D1_RECT_F& body, int& pick);
    bool LaunchList() const { return launchAll && query.empty(); } // all apps: start's list, not the grid
    float launchScroll = 0;
    D2D1_POINT_2F lastLaunchMouse{};
    std::unordered_map<std::wstring, ComPtr<IDWriteTextLayout>> launchLabels; // the tiles' two-line names, laid out once while the launcher is open
    std::vector<sys::Notif> notifs; // what windows' notification centre holds, newest first, read when the clock opens
    std::unordered_set<int64_t> notifGone; // dismissed here
    int64_t notifStamp = 0; // the database's last change, checked on the slow timer: a new one lights the clock's dot
    bool notifUnread = false, notifLoading = false, dnd = false;
    float notifScroll = 0;
    HANDLE notifWatch = INVALID_HANDLE_VALUE; // the notifications folder, watched by the kernel: free while nothing changes
    int64_t pillSeen = 0; // newest notification already shown as a pill
    DockPill pillNow; // the one showing, or the last one while it folds away
    std::vector<DockPill> pillQueue; // next up first
    bool pillUp = false;
    std::unordered_map<std::wstring, int64_t> notifSeen; // per app (its id, lowercased): the newest notification already seen
    std::unordered_map<std::wstring, int> unread; // per app: notifications since, drawn as a count on its icon
    void CountUnread();
    void SeeNotifs(const std::wstring& appKey); // that app came to the front: its count clears; empty clears them all
    std::string passFor; // the network a password is being typed for (its raw ssid), empty when none
    std::wstring pass; // what's typed so far: never logged, zeroed when done
    std::vector<sys::BtDev> devs;
    std::vector<sys::OutDev> outs;
    std::wstring outId;
    bool ringDrag = false; // dragging around the settings' hue ring

    std::wstring callKey, callName; // who wants attention, kept while the island shrinks back
    HWND callWin = nullptr;
    double callSince = 0;

    struct TrayBmp {
        uint64_t ver = 0;
        ComPtr<ID2D1Bitmap> bmp;
    };
    std::unordered_map<uint64_t, TrayBmp> trayBmps; // per icon, rebuilt when its image changes
    int trayShown = 0; // icons the row knew of at the last redraw
    std::vector<uint64_t> promoted; // keys of the tray icons sitting in the row
    uint64_t promotedFor = 0; // the icon set they were worked out for
    HWND overflowFore = nullptr; // in front when windows' flyout opened: it gets the focus back after
    bool overflowUp = false;
    D2D1_RECT_F pinsR{}; // the promoted icons, left of the tray button

    prefs::Look look;
    bool islandHere = false; // astraeus island is installed: only then can the bar follow its look
    Seed shellSeed, mediaSeed;
    Theme shellFrom, shellTo, shellNow, mediaFrom, mediaTo, mediaNow; // from/to lerp into now
    float shellT = 1, mediaT = 1;
    // a new look pours in from the dock's own edge over the old look's last frame (bar_reveal.cpp)
    ComPtr<ID2D1Bitmap1> revealSnap; // that frame: the top bar and the dock drawn once into memory, the old look still on
    int revealStage = 0; // 0 idle, 1 the next frame goes into revealSnap in the old look, never to the screen
    double revealAskAt = 0; // when the new look was asked for: a frame that never comes doesn't hold it back
    Theme revealTo; // the new look, waiting for that frame
    float revealT = 1; // 0 .. 1 through the pour
    int revealStyle = 0; // the new look's own touch on the lip
    D2D1_POINT_2F revealAt{}; // the pointer: the front leads there
    ComPtr<ID2D1Geometry> revealOld, revealNew; // this frame's two sides of the front, in dips
    std::vector<D2D1_POINT_2F> revealFront;
    bool RevealWanted(const Theme& next) const; // a change worth pouring in, where it can be seen
    bool RevealStep(float dt); // the front for this frame; true while it pours
    void RevealApply(); // the new look in whole: the pour begins, or the crossfade when there's no frame to pour over
    void RevealOver(); // in a pass, after its drawing: the old look past the front, and the lip
    std::wstring wallKey;
    bool wallSeeded = false; // shellSeed came from the wallpaper at wallKey: an unchanged file isn't decoded again

    sys::Track track;
    std::wstring lyrKey; // the song the lyrics were asked for
    ULONGLONG lyrSince = 0; // and when
    std::wstring lyrText, lyrPrev; // the line sung now and the one before it, empty between lines: what fades in and out
    int lyrLine = -1; // which line is sung now, -1 between lines
    double lyrSwap = -10; // when the line last changed, on ui's clock
    std::wstring lyrAskKey; // the song whose versions are being gathered for a menu, empty when none are
    ULONGLONG lyrAskUntil = 0; // when to give up on them; 0: their menu is on its way
    POINT lyrAskAt{}; // where it was asked for, in screen pixels: the second menu opens there
    std::shared_ptr<const sys::Lyrics> lyrOld; // what showed when another version was picked: asked after until it's replaced
    ULONGLONG lyrOldUntil = 0;
    std::unique_ptr<LyricView> lyrView; // the player's lines, on the device: only while they show
    std::shared_ptr<const sys::Lyrics> lyrDoc; // the song they're from; null while it's looked up
    bool lyrShow = false; // the player has its lyrics column, or holds its width for the next song's
    float lyrWide = 0; // 0 the plain player .. 1 with the column, eased
    bool songMenuUp = false; // the player stays open under its own menu
    bool hasTrack = false;
    uint64_t coverId = 0;
    ComPtr<IWICBitmapSource> coverSrc; // the decoded art, only until it's on the device: decoded again from the song's bytes if the device goes
    bool coverTint = false; // the song has art, and its colors tint the media
    ComPtr<ID2D1Bitmap1> cover;
    ComPtr<ID2D1Bitmap> coverBlur; // small, always there with a cover: the dock shows it behind a wide one
    ComPtr<ID2D1Bitmap> coverBg; // the player's full-bleed backdrop, only just softened: there while the player is up or about to be, and only with artBg on
    bool artBg = false; // "album art background", shared with astraeus as MediaArtBg
    int vizAlpha = prefs::kVizAlphaDef, vizGain = prefs::kVizGainDef; // the visualizer's opacity over the art and its sensitivity, percent, shared too
    float bars[4] = {}; // the row's mini visualizer, eased per frame
    bool mediaCalm = false; // the song's pill was last drawn at rest: only then may the bars' fast frames repaint their square
    double quietSince = -1; // playing yet silent since then: maybe the sound moved to another output
    float barsDrawn[4] = {}; // as last put on screen: a frame that wouldn't move them is skipped
    bool barsMoving = false;
    bool BarsStirred() const { // one of them moved by half a pixel since it was drawn
        for (int i = 0; i < 4; ++i)
            if (std::fabs(bars[i] - barsDrawn[i]) * 11 > 0.5f) return true;
        return false;
    }
    float orbTop = 1, orbBot = 1; // starfall's orb: seconds of drift each bar has had; it moves only while that bar is hovered or a dropdown hangs from it
    float skyT = 0; // the drift time of the pass being drawn, handed to the sky
    bool skyDrift = false; // starfall and motion allowed: the bloom sits where its drift time puts it
    float preview = -1; // seek drag preview, -1 = none
    Swell swell;

    ComPtr<ID3D11Device> d3d;
    ComPtr<ID2D1DeviceContext> ctx;
    ComPtr<IDCompositionDevice> dcomp;
    ComPtr<IDCompositionTarget> target;
    ComPtr<IDCompositionVisual> visual;
    ComPtr<IDCompositionVirtualSurface> surface; // keeps what was drawn: a frame updates only the part that changed
    Glass* glass = nullptr; // while the glass look is on: composition draws the blur and our surface over it
    bool glassFailed = false; // this pc has no backdrop blur: glass wears its dark twin
    bool glassWorked = false; // it has had it: one failure on a new device is not for good
    int glassTries = 0;
    bool wallLight = false; // clear: the wallpaper is a light one
    std::wstring wallToneKey; // the wallpaper that was read for it
    float glassShade = 0, glassTo = 0; // 0 over dark or colourful screens, 1 over a white page; eased to what was read
    std::unique_ptr<Canvas> canvas;
    std::vector<RECT> regionNow;
};
