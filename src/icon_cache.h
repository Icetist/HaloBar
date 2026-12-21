#pragma once
#include <windows.h>

#include <cstdint>
#include <string>
#include <vector>

#include "gfx.h"

// The dock's finished icons from the last run, on disk: asking the shell for a store app's icon loads windows' whole xaml stack.
// Lives on an icon reader's thread, for one burst of reads only: nothing of it stays in memory at rest.
class IconCache {
public:
    struct Source { // where an app's icon comes from, in the order they're asked
        const std::vector<BYTE>& pidl;
        const std::wstring& aumid;
        const std::wstring& exe;
    };
    IconCache(); // reads the file; one that's missing, cut short or damaged is an empty cache
    static std::wstring Stamp(const Source& s); // changes whenever the first source's icon may have; empty: can't tell, so it isn't kept. files and registry: never on the ui thread
    ComPtr<IWICBitmapSource> Find(const std::wstring& key, const std::wstring& stamp, UINT px, UINT ask); // null: ask the shell. ask: the size it would be asked for
    void Add(const std::wstring& key, const std::wstring& stamp, UINT px, UINT ask, IWICBitmapSource* pixels); // pixels: px square, pbgra
    void Save(); // once a burst is over; does nothing when nothing was added

private:
    struct Entry {
        std::wstring key, stamp;
        uint32_t px = 0, ask = 0; // ask: a picture made from a smaller one is made again when there's memory for better
        std::vector<uint8_t> bits; // px * px * 4, premultiplied bgra
        bool used = false, fresh = false; // wanted in this burst; read from the shell in it
    };
    static std::vector<Entry> Load();
    static Entry* At(std::vector<Entry>& list, const std::wstring& key, UINT px);
    std::vector<Entry> list;
};
