#pragma once
#include <windows.h>

// The keys taken before windows acts on them: win alone, win + 1..9, win + t and win + b, and the volume keys. One low-level hook for the whole
// process, on a thread of its own. All of it is called from the ui thread; the keys come back as posted messages.
namespace keyhook {

constexpr WPARAM kKeyNext = 100, kKeyBack = 101, kKeyTray = 102, kKeyStart = 103; // the message's wparam past the numbers' spots, from 0: win + t, shift + win + t, win + b, win alone
constexpr WPARAM kKeyExtra = 200; // plus the slot: a key from SetExtra
constexpr int kExtras = 4;

void Start(HWND to, UINT message); // nothing if it already runs
void Stop(); // returns once the thread is gone: nothing is posted after it
void Set(bool winKeys, bool launcher); // win + a number, t and b; win alone
void SetFull(bool on); // behind a fullscreen app win alone stays windows'
void SetExtra(int slot, DWORD vk); // a key taken whole, whatever is held with it, its repeats posted too; 0 gives it back to windows. it needs the hook running

}
