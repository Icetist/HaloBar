#include "settings_search.h"

#include <windows.h>

#include <algorithm>
#include <cwctype>

namespace setsearch {

namespace {

const Card kCards[] = { // in the order the page shows them: a card that changes its words changes them here
    {L"Accent color", L"Astraeus|Wallpaper|Windows|Custom|Hex code|Color ring|Highlight", Spot::Accent, false},
    {L"Different theme when not on desktop", L"Desktop|Not on desktop|Second theme|Maximized windows", Spot::Tabs, false},
    {L"Theme", L"Dark|Light|Glass|Clear|Custom|Chrome|Astraeus|Blur|Opacity|Dark tint|White tint|Tint color|Background|Transparency|Look", Spot::Theme, false},
    {L"Customize dock", L"Size and length|Floating or stuck|Widgets|Clock and date|24-hour|Start button|Opens the launcher|Song|Weather city|Status icons|Workspaces|Virtual desktops|Tray|Volume|Network|Bluetooth|Notifications bell|Show desktop|Compact|Fit", Spot::Customize, false},
    {L"Position", L"Bottom edge|Left edge|Right edge|Side", Spot::Position, false},
    {L"Screens", L"One screen|Every screen|All|Monitor|Display", Spot::Screens, false},
    {L"Dock", L"Show|Auto-hide|Slips away under windows|Always shown|Maximized windows", Spot::Room, false},
    {L"Alerts", L"Alert pills|Keep them on HaloBar|Windows' own banners|Notifications|Meeting reminders|Mic and camera in use|Microphone|Finished downloads|Volume and brightness pill|Volume keys|Windows' own volume popup", Spot::Alerts, false},
    {L"Alerts", L"Charging and low battery|Low battery level|Plugged in", Spot::Battery, false},
    {L"Dock", L"Win + number opens apps|Full width over maximized|Tray apps in the dock|Keyboard shortcuts", Spot::Keys, true},
    {L"Player", L"Open the player on hover|Album art background|Lyrics in the dock|Lyrics in the player|Visualizer opacity|Visualizer sensitivity|Music", Spot::Player, true},
    {L"Clipboard", L"Clean tracking from links|Clear clips on restart|Fetch link titles online|History|Copy", Spot::Clips, true},
    {L"Accessibility", L"High contrast|Reduce motion|Animations|Follow Windows text size|Text size|Bigger|Keyboard navigation|Screen reader support|Narrator|NVDA|JAWS", Spot::Access, true},
    {L"Report a problem", L"Copy report|Open GitHub|Bug|Feedback|Crash|Log", Spot::Report, true},
    {L"HaloBar", L"Check for updates|Update automatically|Go back to Windows taskbar|Export settings|Import settings|Reset settings|Version|Backup|Restore", Spot::App, false},
    {L"Tour", L"Take the tour|Show it when HaloBar starts|Help|Guide", Spot::Tour, false},
};
constexpr int kCount = (int)(sizeof(kCards) / sizeof(kCards[0]));
constexpr size_t kMost = 12; // a screenful: past this, more letters say it better
constexpr int kTitleStart = 120, kTitleWord = 90, kTitleIn = 60, kWordStart = 40, kWordIn = 15, kOrderStep = 2; // what kind of match counts for how much

std::wstring Lower(const wchar_t* s) {
    std::wstring out(s);
    if (!out.empty()) CharLowerBuffW(out.data(), (DWORD)out.size());
    return out;
}

bool WordStart(const std::wstring& s, size_t at) { return at == 0 || !iswalnum(s[at - 1]); }

size_t Seek(const std::wstring& in, const std::wstring& token, bool& start) { // the first match, preferring one at a word's start
    size_t first = std::wstring::npos;
    for (size_t at = in.find(token); at != std::wstring::npos; at = in.find(token, at + 1)) {
        if (WordStart(in, at)) {
            start = true;
            return at;
        }
        if (first == std::wstring::npos) first = at;
    }
    start = false;
    return first;
}

std::vector<std::wstring> Tokens(const std::wstring& query) { // '|' splits the phrases here, so it splits what's typed too
    constexpr wchar_t kSplit[] = L" \t|";
    std::wstring q = Lower(query.c_str());
    std::vector<std::wstring> out;
    for (size_t a = q.find_first_not_of(kSplit); a != std::wstring::npos;) {
        size_t e = q.find_first_of(kSplit, a);
        out.push_back(q.substr(a, e == std::wstring::npos ? e : e - a));
        a = e == std::wstring::npos ? e : q.find_first_not_of(kSplit, e);
    }
    return out;
}

bool Match(const Card& c, const std::vector<std::wstring>& tokens, Hit& h) { // every word typed is on the card somewhere
    std::wstring title = Lower(c.title), low = Lower(c.words), words = c.words;
    size_t lineAt = std::wstring::npos, titleAt = std::wstring::npos, titleLen = 0;
    for (const std::wstring& tk : tokens) {
        bool start = false;
        if (size_t t = Seek(title, tk, start); t != std::wstring::npos) {
            h.score += t == 0 ? kTitleStart : start ? kTitleWord : kTitleIn;
            if (titleAt == std::wstring::npos) titleAt = t, titleLen = tk.size();
            continue;
        }
        size_t w = Seek(low, tk, start);
        if (w == std::wstring::npos) return false;
        h.score += start ? kWordStart : kWordIn;
        if (lineAt == std::wstring::npos) lineAt = w, h.len = tk.size();
    }
    if (lineAt != std::wstring::npos) { // the phrase holding the match, with where it sits in it
        size_t s = words.rfind(L'|', lineAt), e = words.find(L'|', lineAt);
        s = s == std::wstring::npos ? 0 : s + 1;
        h.line = words.substr(s, e == std::wstring::npos ? e : e - s);
        h.at = lineAt - s;
        return true;
    }
    size_t e = words.find(L'|'), e2 = e == std::wstring::npos ? e : words.find(L'|', e + 1); // the title matched: the card's first phrases say what's in it
    h.line = words.substr(0, e);
    if (e != std::wstring::npos) h.line += L"  ·  " + words.substr(e + 1, e2 == std::wstring::npos ? e2 : e2 - e - 1);
    h.inTitle = true, h.at = titleAt, h.len = titleLen;
    return true;
}

}

const Card& At(int i) { return kCards[(std::clamp)(i, 0, kCount - 1)]; }

void Find(const std::wstring& query, unsigned hidden, std::vector<Hit>& out) {
    out.clear();
    std::vector<std::wstring> tokens = Tokens(query);
    if (tokens.empty()) return;
    for (int i = 0; i < kCount; ++i) {
        Hit h;
        if ((hidden & Bit(kCards[i].spot)) || !Match(kCards[i], tokens, h)) continue;
        h.card = i;
        h.score -= i / kOrderStep; // a tie keeps the page's order
        out.push_back(std::move(h));
    }
    std::stable_sort(out.begin(), out.end(), [](const Hit& a, const Hit& b) { return a.score > b.score; });
    if (out.size() > kMost) out.resize(kMost);
}

}
