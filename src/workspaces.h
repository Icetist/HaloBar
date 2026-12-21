#pragma once
#include <windows.h>

#include <memory>
#include <string>
#include <vector>

// Workspaces from whichever tiling manager runs, else windows' own virtual desktops. Holds nothing until Start; a worker waits on events, and looks every 10 s whether a manager started.
namespace sys {

struct Workspace {
    std::wstring name;
    bool busy = false; // has windows on it
};

struct WsState {
    enum Source { kNone, kDesktops, kTiling, kTilingWs }; // windows' virtual desktops, a tiling manager over a pipe or a socket
    int source = kNone;
    std::vector<Workspace> list;
    int current = -1;
};

class Workspaces {
public:
    Workspaces();
    ~Workspaces();
    Workspaces(const Workspaces&) = delete;
    Workspaces& operator=(const Workspaces&) = delete;
    void Start(HWND notify, UINT msg); // msg is posted whenever the list or the current one changes
    void Stop(); // returns at once: the worker is told and goes by itself
    bool On() const;
    WsState Snap() const;
    void Focus(int index); // switch to that workspace

private:
    struct Impl;
    std::shared_ptr<Impl> impl;
};

}
