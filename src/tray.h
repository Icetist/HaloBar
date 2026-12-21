#pragma once
#include <windows.h>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

struct TrayItem {
    HWND owner = nullptr; // the app's window that gets the clicks
    UINT id = 0;
    GUID guid{};
    bool hasGuid = false;
    UINT callback = 0; // message the app wants its clicks as, 0 = none
    UINT version = 0; // NOTIFYICON_VERSION_4 apps get the click position and a context menu message
    HICON icon = nullptr; // our own copy, the app may destroy its one
    uint32_t from = 0; // the app's handle it was copied from: many apps resend the same one every second
    std::wstring tip;
    bool hidden = false;
    bool system = false; // windows' own volume, network and power: the bar's quick settings have those
    bool Shown() const { return !hidden && !system; }
    uint64_t key = 0; // stable per icon, for ui ids and bitmap caching
    uint64_t ver = 0; // bumps whenever the icon image changes
    UINT told = 0; // NIF_* fields explorer took from the app since we're here: its copy of those matches ours
};

// The notification area: the bar takes the place explorer's taskbar has for apps' tray icons.
// Every message that changes something is also handed on to explorer, so its own copy stays complete if the bar goes away.
class TrayHost {
public:
    TrayHost(HWND notify, UINT msg); // msg is posted whenever an icon comes, changes or goes
    void Posted() { pending = false; } // the bar took the change message
    ~TrayHost();
    TrayHost(const TrayHost&) = delete;
    TrayHost& operator=(const TrayHost&) = delete;

    void Claim(); // become the tray apps talk to, and ask every app to add its icons again
    void Reassert(); // stay in front of explorer's tray window, without asking again
    void StepBack(); // step behind explorer's tray for a moment, so a shell call made right now reaches explorer itself
    void Prune(); // drop icons whose app quit without removing them
    const std::vector<TrayItem>& Items() const { return items; }
    int Visible() const;
    void SaveDue(); // writes icons that came or went at once, if the file doesn't have them yet
    void Click(size_t i, bool right, POINT screen); // as if the icon itself was clicked
    std::function<bool(uint64_t key, RECT& at)> iconAt; // where an icon shows on screen, for apps that place their flyout by it
    std::function<bool(RECT& at, UINT& edge)> barAt; // the dock's strip and edge, for apps asking where the taskbar is

private:
    static LRESULT CALLBACK Proc(HWND, UINT, WPARAM, LPARAM);
    LRESULT OnCopy(HWND from, const COPYDATASTRUCT* cds);
    struct Relay { // what explorer still has to hear of an icon message
        bool needed = true; // false: nothing in it is new to explorer
        uint64_t key = 0; // the icon it was about, 0 none
        UINT fields = 0; // NIF_* that match ours once explorer has taken it
    };
    LRESULT Notify(const void* data, DWORD size, Relay& relay);
    LRESULT IconRect(const void* data, DWORD size) const; // 0: not ours to answer
    LRESULT TaskbarPos(const void* data, DWORD size) const;
    void LogNotify(const void* data, DWORD size, LRESULT result, bool sent) const;
    bool pending = false; // a change message is already on its way to the bar
    bool debug = false; // DebugTray set: every icon request goes to a log in %TEMP%
    static bool IsSystemIcon(const GUID& g, HWND owner);
    LRESULT Forward(WPARAM wp, LPARAM lp) const; // hand a message on to explorer's tray
    void Free(TrayItem& it);
    void Save(); // every icon and how to reach its app, for the next start
    void SaveSoon();
    bool unsaved = false; // icons came or went since the last write: the timer runs
    void Restore();

    HWND hwnd = nullptr, notify = nullptr;
    UINT msg = 0;
    std::vector<TrayItem> items;
    uint64_t lastKey = 0, lastClick = 0; // double clicks
};
