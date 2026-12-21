#pragma once
#include <string>
#include <vector>

// Settings' search: every card's name and the words on it. Results come back best first, with where the match is so it can be lit.
// Nothing is kept between searches: a keystroke is a pass over a couple of dozen short strings.
namespace setsearch {

enum class Spot : int { None = -1, Accent, Tabs, Theme, Customize, Position, Screens, Room, Alerts, Battery, Keys, Player, Clips, Access, Report, App, Tour }; // the places a result can lead to

struct Card {
    const wchar_t* title; // as its card names itself
    const wchar_t* words; // what's on it, phrases split by '|'
    Spot spot;
    bool advanced; // folded under advanced until opened
};

struct Hit {
    int card = 0;
    int score = 0;
    std::wstring line; // what to show under the title: the phrase that matched, or the card's first
    size_t at = 0, len = 0; // the match in line, or in the title when inTitle
    bool inTitle = false;
};

constexpr unsigned Bit(Spot s) { return 1u << (int)s; }
const Card& At(int i);
void Find(const std::wstring& query, unsigned hidden, std::vector<Hit>& out); // best first, at most a screenful; hidden: a bit for each spot this dock doesn't have

}
