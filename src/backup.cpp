#include "backup.h"

#include <shlobj.h>
#include <shobjidl.h>
#include <wrl/client.h>

#include <algorithm>
#include <climits>
#include <cstring>
#include <cwchar>
#include <string>
#include <vector>

#include "prefs.h"

using Microsoft::WRL::ComPtr;

namespace backup {

namespace {

constexpr wchar_t kSection[] = L"[HaloBar]"; // not astraeus' [Settings]: its file must not pass for ours
constexpr wchar_t kEnd[] = L"[End]"; // the last line: without it the file was cut short, and what's missing would read as defaults
constexpr wchar_t kIcons[] = L"Software\\HaloBar\\Icons"; // the pictures picked for apps: paths on this pc, never exported
constexpr wchar_t kSealed[] = L".key"; // a widget's api key, sealed for this windows user: useless anywhere else, and a secret
constexpr const wchar_t* kState[] = { // not settings: never exported, never imported, and a reset keeps them
    L"TaskbarTaken", L"TaskbarState", L"TaskbarMulti", // without these a crash would leave windows' taskbar gone, or not as the user had it
    L"PinsDirty", L"CrashAt", L"ScreensAt", L"UpdatedTo", L"ToastWas", L"WindowsBar", L"DockReach", L"NotifCleared", L"MeetSaid", L"HandOver", // what halobar keeps for itself
    L"WxPlace", L"WxCityPlace", L"Wg.sky.place", // where you are
    L"WaterDay", L"WaterCount", L"Wg.water.day", L"Wg.water.count", L"Wg.notes", L"Wg.habits", // what you drank, wrote and kept up
    L"DebugLog", L"DebugTray"};
constexpr const wchar_t* kPrivate[] = {L"WxCity", L"Wg.gmail.id"}; // settings, but a city and an address have no place in a file that may be shared
constexpr size_t kNameMax = 64, kTextMax = 4096; // longer ones aren't settings
constexpr LONGLONG kFileMax = 256 << 10;

struct Value {
    std::wstring name;
    DWORD type = REG_NONE;
    std::vector<BYTE> data;
};

Value Number(const std::wstring& name, int n) {
    const BYTE* p = reinterpret_cast<const BYTE*>(&n);
    return {name, REG_DWORD, std::vector<BYTE>(p, p + sizeof(n))};
}

Value Text(const std::wstring& name, const std::wstring& s) {
    const BYTE* p = reinterpret_cast<const BYTE*>(s.c_str());
    return {name, REG_SZ, std::vector<BYTE>(p, p + (s.size() + 1) * sizeof(wchar_t))};
}

// ---- which values ----
template <size_t N>
bool OneOf(const wchar_t* const (&list)[N], const std::wstring& name) {
    return std::any_of(list, list + N, [&](const wchar_t* s) { return !_wcsicmp(s, name.c_str()); });
}

bool IsState(const std::wstring& name) { return OneOf(kState, name); }

bool IsPrivate(const std::wstring& name) {
    constexpr size_t kLen = ARRAYSIZE(kSealed) - 1;
    return OneOf(kPrivate, name) || (name.size() >= kLen && !_wcsicmp(name.c_str() + name.size() - kLen, kSealed));
}

bool PlainName(const std::wstring& name) { // the names halobar writes: letters and digits, and a dot in the widgets'
    if (name.empty() || name.size() > kNameMax) return false;
    return std::all_of(name.begin(), name.end(), [](wchar_t c) { return (c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z') || (c >= L'0' && c <= L'9') || c == L'.'; });
}

bool Has(const std::vector<Value>& list, const std::wstring& name) {
    return std::any_of(list.begin(), list.end(), [&](const Value& v) { return !_wcsicmp(v.name.c_str(), name.c_str()); });
}

// ---- the registry ----
std::vector<Value> ReadKey() {
    std::vector<Value> out;
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, prefs::kBarKeyPath, 0, KEY_QUERY_VALUE, &key) != ERROR_SUCCESS) return out;
    std::vector<BYTE> data((kTextMax + 1) * sizeof(wchar_t));
    for (DWORD i = 0;; ++i) {
        wchar_t name[256];
        DWORD len = ARRAYSIZE(name), type = 0, size = (DWORD)data.size();
        LSTATUS st = RegEnumValueW(key, i, name, &len, nullptr, &type, data.data(), &size);
        if (st == ERROR_MORE_DATA) continue; // too long for one of ours: left alone
        if (st != ERROR_SUCCESS) break;
        out.push_back({name, type, std::vector<BYTE>(data.begin(), data.begin() + size)});
    }
    RegCloseKey(key);
    return out;
}

bool Put(const Value& v) { return RegSetKeyValueW(HKEY_CURRENT_USER, prefs::kBarKeyPath, v.name.c_str(), v.type, v.data.data(), (DWORD)v.data.size()) == ERROR_SUCCESS; }

bool Drop(const std::wstring& name) {
    LSTATUS st = RegDeleteKeyValueW(HKEY_CURRENT_USER, prefs::kBarKeyPath, name.c_str());
    return st == ERROR_SUCCESS || st == ERROR_FILE_NOT_FOUND;
}

// the settings become exactly these: one that isn't among them was at its default, so it goes back to it. value by value, never the whole
// key: the subkey with each app's own banner switch has to outlive this, and halobar's own state must not be gone for even a moment
bool Replace(const std::vector<Value>& want, bool secretsToo) {
    const std::vector<Value> was = ReadKey();
    bool ok = std::all_of(want.begin(), want.end(), Put);
    for (const Value& v : was)
        if (ok && !IsState(v.name) && (secretsToo || !IsPrivate(v.name)) && !Has(want, v.name)) ok = Drop(v.name);
    if (ok) return true;
    for (const Value& v : want) // half done is worse than not at all: everything as it was
        if (!Has(was, v.name)) Drop(v.name);
    for (const Value& v : was)
        if (!IsState(v.name)) Put(v);
    return false;
}

// ---- the file ----
std::string Utf8(const std::wstring& s) {
    int n = WideCharToMultiByte(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0, nullptr, nullptr);
    std::string o(n > 0 ? n : 0, '\0');
    if (n > 0) WideCharToMultiByte(CP_UTF8, 0, s.data(), (int)s.size(), o.data(), n, nullptr, nullptr);
    return o;
}

bool ReadAll(const std::wstring& path, std::wstring& out) {
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER size{};
    std::string bytes;
    bool ok = GetFileSizeEx(f, &size) && size.QuadPart > 0 && size.QuadPart < kFileMax;
    if (ok) {
        bytes.resize((size_t)size.QuadPart);
        DWORD got = 0;
        ok = ReadFile(f, bytes.data(), (DWORD)bytes.size(), &got, nullptr) && got == bytes.size();
    }
    CloseHandle(f);
    if (!ok) return false;
    if (bytes.compare(0, 3, "\xEF\xBB\xBF") == 0) bytes.erase(0, 3); // a bom from notepad
    int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, bytes.data(), (int)bytes.size(), nullptr, 0);
    if (n <= 0) return false; // not text
    out.resize(n);
    return MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, bytes.data(), (int)bytes.size(), out.data(), n) == n;
}

bool WriteAll(const std::wstring& path, const std::wstring& text) {
    std::string bytes = Utf8(text);
    std::wstring tmp = path + L".tmp";
    HANDLE f = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    DWORD written = 0;
    bool ok = WriteFile(f, bytes.data(), (DWORD)bytes.size(), &written, nullptr) && written == bytes.size();
    CloseHandle(f);
    if (ok) ok = MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING) != FALSE; // whole or not at all
    if (!ok) DeleteFileW(tmp.c_str());
    return ok;
}

std::wstring Trim(const std::wstring& s) {
    size_t a = s.find_first_not_of(L" \t\r\n"), b = s.find_last_not_of(L" \t\r\n");
    return a == std::wstring::npos ? L"" : s.substr(a, b - a + 1);
}

std::wstring Escape(const std::wstring& s) { // a value keeps to its line
    std::wstring o;
    for (wchar_t c : s) {
        if (c == L'\\') o += L"\\\\";
        else if (c == L'\n') o += L"\\n";
        else if (c == L'\r') o += L"\\r";
        else o += c;
    }
    return o;
}

bool Unescape(const std::wstring& s, std::wstring& out) {
    out.clear();
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] != L'\\') {
            out += s[i];
            continue;
        }
        wchar_t c = ++i < s.size() ? s[i] : L'\0';
        if (c != L'\\' && c != L'n' && c != L'r') return false;
        out += c == L'n' ? L'\n' : c == L'r' ? L'\r' : c;
    }
    return out.size() <= kTextMax;
}

bool ParseLine(const std::wstring& line, Value& out) { // name = 12, or name = "text"
    size_t eq = line.find(L'=');
    if (eq == std::wstring::npos) return false;
    std::wstring name = Trim(line.substr(0, eq)), val = Trim(line.substr(eq + 1));
    if (!PlainName(name)) return false;
    if (val.size() >= 2 && val.front() == L'"' && val.back() == L'"') {
        std::wstring s;
        if (!Unescape(val.substr(1, val.size() - 2), s)) return false;
        out = Text(name, s);
        return true;
    }
    wchar_t* stop = nullptr;
    long long n = wcstoll(val.c_str(), &stop, 10);
    if (stop == val.c_str() || *stop || n < INT_MIN || n > INT_MAX) return false; // a whole number and nothing else
    out = Number(name, (int)n);
    return true;
}

bool Parse(const std::wstring& all, std::vector<Value>& out) { // every line, before anything is changed: one that makes no sense and the file is refused
    bool inside = false;
    for (size_t at = 0; at < all.size();) {
        size_t end = (std::min)(all.find(L'\n', at), all.size());
        std::wstring line = Trim(all.substr(at, end - at));
        at = end + 1;
        if (line.empty() || line[0] == L'#' || line[0] == L';') continue;
        if (line == kEnd) return inside && !out.empty();
        if (line == kSection && !inside) {
            inside = true;
            continue;
        }
        Value v;
        if (!inside || !ParseLine(line, v)) return false;
        if (!IsState(v.name) && !IsPrivate(v.name)) out.push_back(std::move(v)); // never written by an export: added by hand, and still not taken
    }
    return false; // cut short
}

std::wstring Compose() {
    std::wstring text = L"# HaloBar settings. Import them from HaloBar's settings, or keep them as a backup.\r\n\r\n";
    text += std::wstring(kSection) + L"\r\n";
    for (const Value& v : ReadKey()) {
        if (!PlainName(v.name) || IsState(v.name) || IsPrivate(v.name)) continue;
        if (v.type == REG_DWORD && v.data.size() == sizeof(int)) {
            int n = 0;
            memcpy(&n, v.data.data(), sizeof(n));
            text += v.name + L" = " + std::to_wstring(n) + L"\r\n";
        } else if (v.type == REG_SZ) {
            std::wstring s(v.data.size() / sizeof(wchar_t), L'\0');
            memcpy(s.data(), v.data.data(), s.size() * sizeof(wchar_t));
            s.resize(wcsnlen(s.c_str(), s.size())); // up to its terminator, if it has one
            text += v.name + L" = \"" + Escape(s) + L"\"\r\n"; // quoted: it stays text
        }
    }
    return text + kEnd + L"\r\n";
}

std::wstring Pick(HWND owner, bool save) { // windows' own file dialog, .ini only
    ComPtr<IFileDialog> dlg;
    if (FAILED(CoCreateInstance(save ? CLSID_FileSaveDialog : CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dlg)))) return L"";
    COMDLG_FILTERSPEC types[] = {{L"HaloBar settings", L"*.ini"}};
    dlg->SetFileTypes(1, types);
    dlg->SetDefaultExtension(L"ini");
    dlg->SetTitle(save ? L"Export HaloBar settings" : L"Import HaloBar settings");
    if (save) dlg->SetFileName(L"HaloBar settings.ini");
    DWORD opts = 0;
    dlg->GetOptions(&opts);
    dlg->SetOptions(opts | FOS_FORCEFILESYSTEM | (save ? FOS_OVERWRITEPROMPT : FOS_FILEMUSTEXIST));
    ComPtr<IShellItem> item;
    PWSTR path = nullptr;
    std::wstring out;
    if (SUCCEEDED(dlg->Show(owner)) && SUCCEEDED(dlg->GetResult(&item)) && SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) out = path;
    CoTaskMemFree(path);
    return out;
}

}

Result Export(HWND owner) {
    std::wstring file = Pick(owner, true);
    if (file.empty()) return Result::Cancelled;
    return WriteAll(file, Compose()) ? Result::Done : Result::Failed;
}

Result Import(HWND owner) {
    std::wstring file = Pick(owner, false), all;
    if (file.empty()) return Result::Cancelled;
    std::vector<Value> want;
    if (!ReadAll(file, all) || !Parse(all, want)) return Result::NotOurs;
    return Replace(want, false) ? Result::Done : Result::Failed;
}

Result Reset() {
    if (!Replace({}, true)) return Result::Failed;
    RegDeleteTreeW(HKEY_CURRENT_USER, kIcons); // missing when none was ever picked
    return Result::Done;
}

}
