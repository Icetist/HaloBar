#pragma once
#include <windows.h>

#include <algorithm>

namespace prefs {

struct Look { // astraeus island's appearance, so the two read as one desktop
    int look = 0; // 0 dark, 1 light, 2 glass, 3 custom, 5 starfall
    bool accentFixed = false; // false: the accent comes from the wallpaper
    bool accentWin = false; // fixed, to windows' own accent: it changes when windows' does
    int accentHex = 0xB8C4FF;
    int customBg = 0x121826;
    int glassBlur = 100; // 0 clear glass .. 100 full backdrop blur
    int glassTint = -1; // glass' tint in astraeus, 0xRRGGBB; -1 the plain dark one
    int bgOpacity = 100; // the solid looks' body, percent; 100 while island follows the bar back, as its look falls to dark
    bool followsBar = false; // island's look is set to follow the bar's: following it back would only loop to dark
    bool reduceMotion = false; // the bar's own choice, else island's switch, else windows' own "animation effects" off
};

struct Settings { // the bar's own choices; "follow" means whatever island uses
    static constexpr int kFollow = -1;
    static constexpr int kClear = 6; // the bar's own: past astraeus' numbers, which it reads as following us
    static constexpr int kChrome = 7; // polished metal, numbered as astraeus numbers it: either can follow the other into it
    int look = kFollow; // the astraeus theme's material: kFollow, or 0 dark, 1 light, 2 glass, 3 custom, kClear, kChrome
    struct ThemeSet { int look, accent, accentHex, customBg, blur, opacity, glassTint, accentWin; };
    int appsTheme = 0; // a whole theme of its own while a window is maximized on its screen
    ThemeSet otherSet{}; // the theme not in the live fields: every reader keeps reading those, so nothing can be missed
    int blur = 100; // glass frost when the bar picks its own look
    int glassTint = -1; // glass: the tint, 0xRRGGBB; -1 plain dark. pale ones take black icons, and frost over dark pages instead of smoking over bright ones
    static constexpr int kMinOpacity = 40; // island's floor: below this the dock floats on nothing
    int opacity = 100; // the solid looks: how much of the desktop shows through the body, when the bar picks its own look
    int accent = kFollow; // kFollow, 0 wallpaper, 1 the hex below
    int accentHex = 0x5B8CFF;
    int accentWin = 0; // with accent 1: the hex is windows' own accent, kept in step with it. a value apart, as astraeus reads only -1 to 1 in accent
    int customBg = 0x121826; // the custom look's background, off the wheel
    static constexpr int kZoomMin = 80, kZoomMax = 125, kZoomDef = 90; // the dock's size, percent: its edge dragged in its editor; compact to start
    int zoom = kZoomDef;
    int pills = 1; // 1 new notifications rise from the island as pills, and windows' own banners stay quiet; 0 windows shows its banners
    int pillsOwn = 0; // 1 the pills rise here even while astraeus runs, and it leaves them to us; 0 it shows them while it's up
    static constexpr int kBatLowMin = 5, kBatLowMax = 50;
    int powerPills = 1; // a pill when it's plugged in, unplugged or running low; only with a battery
    int batLow = 20; // running low is this percent
    int inUsePill = 1; // an app takes the microphone or the camera: a pill, and its icon by the status while it lasts
    int meetPill = 1; // a pill with a way to join, five minutes before an event in the calendar starts
    int hud = 0; // the volume keys are ours and a pill shows the level, the brightness' too; 0 windows has them, with its own popup
    int downloadPill = 0; // a pill as a browser's download finishes; off to start, as in astraeus
    int launcher = 1; // 1 the logo opens halobar's launcher, 0 windows' own start
    int room = 1; // the dock. 1 auto-hide: windows take the whole screen and it slips away under them; 0 always shown, its strip kept free
    int mods = 0xFFE; // which status modules show, a bit each: workspaces, app, tray, keyboard, bluetooth, network, volume, battery, bell, quick settings, clock, show desktop; all but workspaces to start
    int top = 2; // the top bar. 0 always shown, its strip kept free; 1 auto-hide; 2 off: gone, the dock carries everything and astraeus has the top edge to itself
    int widgets = 0x117; // the dock's widgets, a bit each: weather, stats, focus, water, clipboard, picker, screenshot, emoji, downloads, notes
    int song = 1; // the playing song sits in the bar
    int winKeys = 1; // win + 1..9 opens, shows or tucks away the app in that spot, as windows' taskbar
    int adaptive = 0; // the centered dock stretches across the screen while a maximized window sits on it
    int trayApps = 0; // apps that only live in the tray show among the dock's apps, a grey dot under them
    int startIcon = 0; // the start button's face: 0 windows' logo, 1 halobar's
    int edge = 0; // the screen edge the dock stands on: 0 bottom, 1 left, 2 right; astraeus reads it to stay off that side
    int align = 0; // 0 the dock in the middle, sized to what's in it; 1 across the screen, apps from the left and the status at the right end; 2 the same, mirrored
    int screens = 1; // 0 the dock on one screen, the one picked or the main one; 1 a dock on every screen, as windows' own taskbar
    int hoverPlay = 0; // resting on the song opens the player; off: a click does
    int dockLyrics = 0; // while a line is sung it takes the song's place in the dock, as on astraeus' long pill; off by default
    int playerLyrics = 0; // the song's lines beside it in the player, lit word by word; off by default, as on astraeus' media page
    int date = 1; // the date under the time
    int dockFloat = 1; // 1 the dock floats off the screen's edge, 0 it's stuck to it
    enum { kBodyTheme, kBodyAccent, kBodyClear };
    int dockBody = kBodyTheme; // the dock's body: the look's material, the accent, or nothing but its ink
    static constexpr int kBodySame = -1;
    int dockBodyApps = kBodySame; // its body while a window is maximized on its screen; kBodySame keeps the desktop's
    int wgSplit = 0; // 1 the dock keeps a widget set of its own while a window is maximized on its screen
    static constexpr int kLenFit = 0, kLenMax = 1000;
    int dockLen = kLenFit; // its length in thousandths of the screen's, its ends dragged in its editor; 0 fits what's in it
    int clock24 = kFollow; // kFollow = the system's clock format, 0 12-hour, 1 24-hour
    enum { kContrastAuto, kContrastOn, kContrastOff };
    static constexpr int kTextMin = 100, kTextMax = 200;
    int a11yContrast = kContrastAuto; // high contrast: as windows has it, or always, or never
    int a11yFollow = 1; // windows' "make text bigger" counts
    int a11yText = kTextMin; // percent, the text size picked here
    int reduceMotion = kFollow; // kFollow: astraeus' switch or windows' own, 0 full motion, 1 reduced
    int a11yKeys = 1; // tab, enter and the arrows
    int a11yReader = 1; // screen readers can see the dock
    int autoUpdate = 1; // looks for a new version by itself; off: only when asked
};

inline constexpr wchar_t kBarKeyPath[] = L"Software\\HaloBar", kIslandKeyPath[] = L"Software\\Astraeus"; // the bar's settings, and island's (read only)
Look IslandLook(bool notOnDesktop = false); // island's settings, or its defaults when it isn't installed; its not-on-desktop theme, if it has one
bool IslandInstalled(); // astraeus island is on this pc: its installed copy, its autostart entry, or it running
void KeepWinAccent(int hex); // windows' accent as last read: IslandLook runs in frames, and asks windows nothing
int WinAccent(int fallback); // that, or fallback before the first read
void SaveAccentHex(int hex, bool apps); // into the desktop's theme or the not-on-desktop one, whichever is being edited
HANDLE WatchIsland(); // auto-reset event set when island's settings change, null without island
void Rearm(HANDLE ev); // after the event fired: watch for the next change
void Unwatch(HANDLE ev);

void MoveOldKey(); // settings kept under the bar's old name come over to HaloBar, once
Settings Load(); // the bar's own settings, HKCU\Software\HaloBar, each clamped to its range
int ReadNum(const wchar_t* name, int fallback);
int ReadShared(const wchar_t* name, int fallback); // what halobar and astraeus share, under astraeus' key: do not disturb
void SaveShared(const wchar_t* name, int value);
inline constexpr wchar_t kMediaArtBg[] = L"MediaArtBg"; // shared: the player's album art as its whole background, 0 or 1
inline constexpr wchar_t kAutoUpdate[] = L"AutoUpdate"; // the bar's own: the dock reads it with the rest, the tray icon on its own
inline constexpr wchar_t kVizAlpha[] = L"VizAlpha"; // shared: the visualizer's opacity over that background, percent
inline constexpr wchar_t kVizGain[] = L"VizGain"; // shared: how hard the visualizer reacts, percent
inline constexpr int kVizAlphaMin = 10, kVizAlphaMax = 100, kVizAlphaDef = 60;
inline constexpr int kVizGainMin = 50, kVizGainMax = 200, kVizGainDef = 100;
inline int VizAlpha() { return (std::clamp)(ReadShared(kVizAlpha, kVizAlphaDef), kVizAlphaMin, kVizAlphaMax); } // astraeus clamps the same
inline int VizGain() { return (std::clamp)(ReadShared(kVizGain, kVizGainDef), kVizGainMin, kVizGainMax); }
void SaveNum(const wchar_t* name, int value);
void SaveForApps(bool on); // theme values go to the over-apps set from here on
void Delete(const wchar_t* name);

}
