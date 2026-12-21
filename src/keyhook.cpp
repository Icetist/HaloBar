// Every key press on the pc waits for this hook's answer, and windows drops a hook that answers late. So it has a thread that
// does nothing else: the ui thread is busy for tens of milliseconds at times.
#include "keyhook.h"

#include <atomic>
#include <future>
#include <thread>

namespace keyhook {

namespace {

constexpr WORD kMaskKey = 0xE8; // unassigned: sent so a win + number never leaves the start menu to open
constexpr WPARAM kNotOurs = (WPARAM)-1;
constexpr DWORD kStopWaitMs = 2000; // never longer: the taskbar comes back after this on the way out

std::atomic<HWND> target{nullptr}; // the main dock
std::atomic<UINT> targetMsg{0};
std::atomic<bool> takeNumbers{false}, takeWin{false}, behindFull{false};
std::atomic<DWORD> extras[kExtras] = {};

bool winHeld = false, tap = false; // the hook thread's alone. tap: win went down and nothing else has yet

std::thread worker; // the ui thread's alone, as its id
DWORD workerId = 0;

void Mask() { // an unassigned key while win is still down: windows no longer sees a tap, so its release opens no start menu
    INPUT mask[2] = {};
    mask[0].type = mask[1].type = INPUT_KEYBOARD;
    mask[0].ki.wVk = mask[1].ki.wVk = kMaskKey;
    mask[1].ki.dwFlags = KEYEVENTF_KEYUP;
    SendInput(2, mask, sizeof(INPUT));
}

int ExtraSlot(DWORD vk) {
    for (int i = 0; i < kExtras; ++i)
        if (vk && extras[i].load() == vk) return i;
    return -1;
}

LRESULT CALLBACK OnKey(int code, WPARAM wp, LPARAM lp) { // win + 1..9: taken before explorer's own hotkey, the app's spot in our dock instead
    HWND to = target.load();
    if (code == HC_ACTION && to) {
        const auto* k = reinterpret_cast<const KBDLLHOOKSTRUCT*>(lp);
        bool down = wp == WM_KEYDOWN || wp == WM_SYSKEYDOWN;
        bool real = !(k->flags & LLKHF_INJECTED);
        bool plain = real && GetAsyncKeyState(VK_CONTROL) >= 0 && GetAsyncKeyState(VK_MENU) >= 0;
        bool shift = GetAsyncKeyState(VK_SHIFT) < 0;
        WPARAM what = k->vkCode >= '1' && k->vkCode <= '9' && !shift ? k->vkCode - '1' : k->vkCode == 'T' ? (shift ? kKeyBack : kKeyNext) : k->vkCode == 'B' && !shift ? kKeyTray : kNotOurs;
        bool isWin = k->vkCode == VK_LWIN || k->vkCode == VK_RWIN;
        if (winHeld && GetAsyncKeyState(VK_LWIN) >= 0 && GetAsyncKeyState(VK_RWIN) >= 0) winHeld = false; // let go on the lock screen, where no hook hears it: the next plain 1 would be taken. its own release still reads as held here
        if (!takeNumbers) what = kNotOurs; // the launcher alone keeps the hook: the numbers and win + t stay windows'
        if (isWin) {
            if (down && real && !winHeld) tap = true; // a held key's repeats aren't a new press
            if (!down && tap && takeWin && !behindFull) { // tapped alone: ours instead of windows' start
                Mask(); // our own input last: windows lets the launcher take the keyboard. sent before the post: the ui thread may act on that at once
                PostMessageW(to, targetMsg, kKeyStart, 0);
            }
            if (!down) tap = false;
            winHeld = down;
        } else if (down && real) {
            tap = false; // a combination: win + e, win + shift + s and the rest stay windows' or ours
        }
        if (int slot = ExtraSlot(k->vkCode); slot >= 0) { // injected ones too: keyboard software sends media keys that way
            if (down) PostMessageW(to, targetMsg, kKeyExtra + slot, 0);
            return 1;
        }
        if (!isWin && winHeld && plain && what != kNotOurs) { // win + t and win + b too: windows' would put the keyboard on its hidden taskbar
            if (down) {
                Mask(); // our own input last, before the post: windows lets us take the keyboard for win + t
                PostMessageW(to, targetMsg, what, 0); // acted on outside the hook: hooks must answer fast
            }
            return 1; // swallowed: explorer's hidden taskbar never hears it
        }
    }
    return CallNextHookEx(nullptr, code, wp, lp);
}

void Loop(std::promise<DWORD> ready) { // asleep in GetMessage until a key or the quit
    MSG m;
    PeekMessageW(&m, nullptr, WM_USER, WM_USER, PM_NOREMOVE); // a queue first, so the quit has somewhere to land
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST); // microseconds a key, and every app waits on them
    winHeld = tap = false; // whatever was held when the last hook went
    HHOOK hook = SetWindowsHookExW(WH_KEYBOARD_LL, OnKey, GetModuleHandleW(nullptr), 0);
    ready.set_value(hook ? GetCurrentThreadId() : 0);
    if (!hook) return;
    while (GetMessageW(&m, nullptr, 0, 0) > 0) DispatchMessageW(&m);
    UnhookWindowsHookEx(hook);
}

}

void Start(HWND to, UINT message) {
    if (worker.joinable()) return;
    targetMsg = message;
    target = to;
    std::promise<DWORD> ready;
    std::future<DWORD> id = ready.get_future();
    worker = std::thread(Loop, std::move(ready));
    workerId = id.get(); // it always answers, hook or no hook
    if (!workerId) worker.join(), target = nullptr; // refused: the next sync tries again
}

void Stop() {
    if (!worker.joinable()) return;
    target = nullptr; // the keys go on to windows from this moment
    PostThreadMessageW(workerId, WM_QUIT, 0, 0);
    if (WaitForSingleObject(worker.native_handle(), kStopWaitMs) == WAIT_OBJECT_0) worker.join();
    else worker.detach(); // stuck behind another app's hook: it passes every key on, and goes when it can
    workerId = 0;
}

void Set(bool winKeys, bool launcher) { takeNumbers = winKeys, takeWin = launcher; }

void SetFull(bool on) { behindFull = on; }

void SetExtra(int slot, DWORD vk) {
    if (slot >= 0 && slot < kExtras) extras[slot] = vk;
}

}
