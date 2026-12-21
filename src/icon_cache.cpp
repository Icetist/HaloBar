#include "icon_cache.h"

#include <appmodel.h>
#include <shlobj.h>
#include <shobjidl.h>

#include <algorithm>
#include <cstring>
#include <cwchar>
#include <mutex>
#include <utility>

namespace {

constexpr uint32_t kMagic = 0x31494248; // "HBI1"
constexpr uint32_t kVersion = 1; // raise it whenever icons.cpp's AskPx, Read or Fit make other pixels than before
constexpr size_t kMaxEntries = 64; // more than any dock holds
constexpr uint32_t kMinPx = 8, kMaxPx = 192; // a dock icon at 300% and then some: larger ones are read again
constexpr uint32_t kMaxAsk = 4 * kMaxPx; // far beyond what's ever asked for: a broken file
constexpr uint32_t kMaxChars = 4096; // a key or a stamp is never that long
constexpr LONGLONG kMaxFile = 16 << 20; // every entry at its largest still fits
constexpr size_t kBytesPx = 4;
constexpr wchar_t kThemeKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize";

std::mutex fileLock; // each screen's dock has its own reader: one at a time merges into the file

std::wstring CachePath() { // %LOCALAPPDATA%\HaloBar\icons.dat
    wchar_t base[MAX_PATH];
    DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", base, MAX_PATH);
    if (!n || n >= MAX_PATH) return L""; // unset or too long: the icons just aren't kept
    std::wstring dir = std::wstring(base) + L"\\HaloBar";
    CreateDirectoryW(dir.c_str(), nullptr); // fails harmlessly when it's already there
    return dir + L"\\icons.dat";
}

uint64_t Hash(const uint8_t* p, size_t n) { // fnv-1a: tells a damaged file from a whole one
    uint64_t h = 1469598103934665603ull;
    for (size_t i = 0; i < n; ++i) h = (h ^ p[i]) * 1099511628211ull;
    return h;
}

std::vector<uint8_t> ReadAll(const std::wstring& path) { // empty when it can't be read whole
    HANDLE f = path.empty() ? INVALID_HANDLE_VALUE
                            : CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    if (f == INVALID_HANDLE_VALUE) return {};
    std::vector<uint8_t> buf;
    LARGE_INTEGER size{};
    if (GetFileSizeEx(f, &size) && size.QuadPart > 0 && size.QuadPart <= kMaxFile) {
        buf.resize((size_t)size.QuadPart);
        DWORD got = 0;
        if (!ReadFile(f, buf.data(), (DWORD)buf.size(), &got, nullptr) || got != buf.size()) buf.clear();
    }
    CloseHandle(f);
    return buf;
}

struct Out { // raw little-endian fields, read back by In in the same order
    std::vector<uint8_t> buf;
    void Raw(const void* p, size_t n) { buf.insert(buf.end(), static_cast<const uint8_t*>(p), static_cast<const uint8_t*>(p) + n); }
    template <class T> void Put(const T& v) { Raw(&v, sizeof(v)); }
    void Str(const std::wstring& s) { Put((uint32_t)s.size()), Raw(s.data(), s.size() * sizeof(wchar_t)); } // length first, no terminator
};

struct In {
    const uint8_t* p;
    const uint8_t* end;
    bool ok = true; // sticks at false: one short read spoils the rest
    void Raw(void* out, size_t n) {
        if (!ok || (size_t)(end - p) < n) { ok = false; return; }
        if (n) memcpy(out, p, n), p += n;
    }
    template <class T> T Get() { T v{}; Raw(&v, sizeof(v)); return v; }
    std::wstring Str() {
        uint32_t n = Get<uint32_t>();
        if (!ok || n > kMaxChars) { ok = false; return {}; }
        std::wstring s(n, L'\0');
        Raw(s.data(), n * sizeof(wchar_t));
        return s;
    }
};

std::wstring FileStamp(const std::wstring& path) { // its path, last write and size; empty when it's missing: what the shell shows then is a stand-in
    WIN32_FILE_ATTRIBUTE_DATA d{};
    if (path.empty() || !GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &d) || (d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) return {};
    if (!d.nFileSizeLow && !d.nFileSizeHigh) return {}; // an app alias: no bytes of its own, so nothing to see change
    wchar_t t[64];
    swprintf_s(t, L"|%08lx%08lx-%lx%08lx", d.ftLastWriteTime.dwHighDateTime, d.ftLastWriteTime.dwLowDateTime, d.nFileSizeHigh, d.nFileSizeLow);
    return path + t;
}

std::wstring PackageStamp(const std::wstring& aumid) { // "family!app": the installed package's full name holds its version
    std::wstring family = aumid.substr(0, aumid.find(L'!'));
    UINT32 count = 0, len = 0;
    if (family.empty() || GetPackagesByPackageFamily(family.c_str(), &count, nullptr, &len, nullptr) != ERROR_INSUFFICIENT_BUFFER || !count || !len) return {};
    std::vector<PWSTR> names(count);
    std::wstring buf(len, L'\0');
    if (GetPackagesByPackageFamily(family.c_str(), &count, names.data(), &len, buf.data()) != ERROR_SUCCESS || !count) return {};
    std::wstring out = aumid;
    for (UINT32 i = 0; i < count && i < names.size(); ++i) out += L'|', out += names[i]; // two for a moment while an update goes in
    return out;
}

bool Ends(const std::wstring& s, const wchar_t* ext) {
    size_t n = wcslen(ext);
    return s.size() > n && !_wcsicmp(s.c_str() + s.size() - n, ext);
}

std::wstring LinkStamp(const std::wstring& path) { // a shortcut, and the file its picture comes from: an app's update leaves the shortcut as it was
    std::wstring own = FileStamp(path);
    ComPtr<IShellLinkW> link;
    ComPtr<IPersistFile> file;
    if (own.empty() || FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&link))) || FAILED(link.As(&file)) ||
        FAILED(file->Load(path.c_str(), STGM_READ))) // read only, never resolved: that may search the disk
        return {};
    wchar_t raw[MAX_PATH] = {}, icon[MAX_PATH] = {}, target[MAX_PATH] = {};
    int index = 0;
    std::wstring from;
    if (SUCCEEDED(link->GetIconLocation(raw, MAX_PATH, &index)) && raw[0]) { // it names its icon
        DWORD n = ExpandEnvironmentStringsW(raw, icon, MAX_PATH);
        if (!n || n > MAX_PATH) return {};
        from = FileStamp(icon);
    } else if (SUCCEEDED(link->GetPath(target, MAX_PATH, nullptr, 0)) && Ends(target, L".exe")) { // else its program's own; a document's comes from elsewhere, so it isn't kept
        from = FileStamp(target);
    }
    return from.empty() ? std::wstring() : own + L"|" + from;
}

std::wstring PinStamp(const std::vector<BYTE>& pidl) {
    auto id = reinterpret_cast<PCIDLIST_ABSOLUTE>(pidl.data());
    PWSTR s = nullptr;
    std::wstring path, parse;
    if (SUCCEEDED(SHGetNameFromIDList(id, SIGDN_FILESYSPATH, &s)) && s) path = s;
    CoTaskMemFree(s);
    if (!path.empty()) return Ends(path, L".lnk") ? LinkStamp(path) : Ends(path, L".exe") ? FileStamp(path) : std::wstring();
    s = nullptr;
    if (SUCCEEDED(SHGetNameFromIDList(id, SIGDN_DESKTOPABSOLUTEPARSING, &s)) && s) parse = s; // a store app: its app id is the last part
    CoTaskMemFree(s);
    size_t slash = parse.find_last_of(L'\\');
    std::wstring aumid = slash == std::wstring::npos ? std::wstring() : parse.substr(slash + 1);
    return aumid.find(L'!') == std::wstring::npos ? std::wstring() : PackageStamp(aumid);
}

DWORD Personal(const wchar_t* name) { // windows' light or dark, 1 light
    DWORD v = 1, size = sizeof(v);
    RegGetValueW(HKEY_CURRENT_USER, kThemeKey, name, RRF_RT_REG_DWORD, nullptr, &v, &size);
    return v ? 1 : 0;
}

std::wstring LookStamp() { // store apps ship a picture for each of these
    HIGHCONTRASTW hc = {sizeof(hc)};
    bool contrast = SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof(hc), &hc, 0) && (hc.dwFlags & HCF_HIGHCONTRASTON);
    return std::wstring(L"|s") + (Personal(L"SystemUsesLightTheme") ? L'1' : L'0') + L'a' + (Personal(L"AppsUseLightTheme") ? L'1' : L'0') + L'c' + (contrast ? L'1' : L'0');
}

size_t BitsOf(uint32_t px) { return (size_t)px * px * kBytesPx; }

}

IconCache::IconCache() {
    std::lock_guard<std::mutex> g(fileLock);
    list = Load();
}

std::wstring IconCache::Stamp(const Source& s) {
    std::wstring own;
    if (s.pidl.size() >= sizeof(USHORT)) own = PinStamp(s.pidl); // an empty id list is two zero bytes
    else if (s.aumid.find(L'!') != std::wstring::npos) own = PackageStamp(s.aumid);
    else if (own = FileStamp(s.exe); !own.empty() && !s.aumid.empty()) own = s.aumid + L"|" + own; // a desktop app with an id of its own: read from its start menu entry, updated with its program
    return own.empty() ? own : own + LookStamp();
}

IconCache::Entry* IconCache::At(std::vector<Entry>& in, const std::wstring& key, UINT px) {
    auto it = std::find_if(in.begin(), in.end(), [&](const Entry& e) { return e.px == px && e.key == key; });
    return it == in.end() ? nullptr : &*it;
}

ComPtr<IWICBitmapSource> IconCache::Find(const std::wstring& key, const std::wstring& stamp, UINT px, UINT ask) {
    Entry* e = stamp.empty() || key.empty() ? nullptr : At(list, key, px);
    if (!e || e->stamp != stamp || e->ask < ask) return nullptr;
    ComPtr<IWICBitmap> bmp; // its own copy: the entry goes with the burst
    if (FAILED(gfx::Wic()->CreateBitmapFromMemory(px, px, GUID_WICPixelFormat32bppPBGRA, px * (UINT)kBytesPx, (UINT)e->bits.size(), e->bits.data(), &bmp))) return nullptr;
    e->used = true;
    return bmp;
}

void IconCache::Add(const std::wstring& key, const std::wstring& stamp, UINT px, UINT ask, IWICBitmapSource* pixels) {
    if (!pixels || key.empty() || stamp.empty() || key.size() > kMaxChars || stamp.size() > kMaxChars) return;
    if (px < kMinPx || px > kMaxPx || ask > kMaxAsk) return;
    UINT w = 0, h = 0;
    WICPixelFormatGUID fmt{};
    if (FAILED(pixels->GetSize(&w, &h)) || w != px || h != px || FAILED(pixels->GetPixelFormat(&fmt)) || fmt != GUID_WICPixelFormat32bppPBGRA) return; // a failed scale hands back the raw one
    Entry n;
    n.bits.resize(BitsOf(px));
    if (FAILED(pixels->CopyPixels(nullptr, px * (UINT)kBytesPx, (UINT)n.bits.size(), n.bits.data()))) return;
    n.key = key, n.stamp = stamp, n.px = px, n.ask = ask, n.used = n.fresh = true;
    if (Entry* old = At(list, key, px)) *old = std::move(n);
    else list.push_back(std::move(n));
}

std::vector<IconCache::Entry> IconCache::Load() {
    const std::vector<uint8_t> buf = ReadAll(CachePath());
    uint64_t sum = 0;
    if (buf.size() <= sizeof(sum)) return {};
    const size_t body = buf.size() - sizeof(sum);
    memcpy(&sum, buf.data() + body, sizeof(sum));
    if (sum != Hash(buf.data(), body)) return {}; // cut short or damaged: all of it is read again
    In r{buf.data(), buf.data() + body};
    if (r.Get<uint32_t>() != kMagic || r.Get<uint32_t>() != kVersion) return {};
    const uint32_t count = r.Get<uint32_t>();
    if (!r.ok || count > kMaxEntries) return {};
    std::vector<Entry> out;
    out.reserve(count);
    for (uint32_t i = 0; i < count; ++i) {
        Entry e;
        e.key = r.Str(), e.stamp = r.Str();
        e.px = r.Get<uint32_t>(), e.ask = r.Get<uint32_t>();
        if (!r.ok || e.px < kMinPx || e.px > kMaxPx || e.ask > kMaxAsk || (size_t)(r.end - r.p) < BitsOf(e.px)) return {}; // checked before the pixels are allocated
        e.bits.resize(BitsOf(e.px));
        r.Raw(e.bits.data(), e.bits.size());
        out.push_back(std::move(e));
    }
    return out;
}

void IconCache::Save() {
    if (std::none_of(list.begin(), list.end(), [](const Entry& e) { return e.fresh; })) return;
    const std::wstring path = CachePath();
    if (path.empty()) return;
    std::lock_guard<std::mutex> g(fileLock);
    std::vector<Entry> disk = Load(); // another screen's dock may have added to it meanwhile
    std::vector<const Entry*> keep; // what was just wanted first: past the limit the rest falls off the end
    for (const Entry& e : list)
        if (e.fresh) keep.push_back(&e);
    for (const Entry& e : list)
        if (e.used && !e.fresh) keep.push_back(&e);
    for (const Entry& e : disk)
        if (const Entry* mine = At(list, e.key, e.px); !mine || !mine->used) keep.push_back(&e);
    if (keep.size() > kMaxEntries) keep.resize(kMaxEntries);

    Out w;
    size_t total = 0;
    for (const Entry* e : keep) total += e->bits.size() + (e->key.size() + e->stamp.size()) * sizeof(wchar_t) + 4 * sizeof(uint32_t);
    w.buf.reserve(total + 3 * sizeof(uint32_t) + sizeof(uint64_t)); // grown by doubling it would peak at three times this
    w.Put(kMagic), w.Put(kVersion), w.Put((uint32_t)keep.size());
    for (const Entry* e : keep) {
        w.Str(e->key), w.Str(e->stamp);
        w.Put(e->px), w.Put(e->ask);
        w.Raw(e->bits.data(), e->bits.size());
    }
    w.Put(Hash(w.buf.data(), w.buf.size()));

    const std::wstring tmp = path + L".tmp";
    HANDLE f = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return;
    DWORD done = 0;
    bool ok = WriteFile(f, w.buf.data(), (DWORD)w.buf.size(), &done, nullptr) && done == w.buf.size();
    CloseHandle(f);
    if (!ok || !MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING)) DeleteFileW(tmp.c_str()); // whole or not at all
}
