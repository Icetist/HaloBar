#pragma once
#include <string>
#include <vector>

#include "gfx.h"
#include "theme.h"

// What the faces keep between frames and restarts: the timer and stopwatch, the world's cities, water and habits, the keyboard and the theme.
namespace faces::state {

std::vector<std::wstring> Zones(size_t most); // the picked cities
SYSTEMTIME ZoneNow(const std::wstring& city);
std::wstring Offset(const std::wstring& city); // "+6h" against here

double TimerLeft(); // seconds
double TimerLength();
void TimerLengthChanged(); // its setting was typed: read again
bool TimerRunning();
double TimerEndsAt(); // uptime seconds, 0 while it isn't running
double TimerHeld(); // the seconds it's paused at, -1 while it isn't
void TimerRestore(double left, bool running); // as it was before the app restarted
void TimerToggle();
void TimerStart(int minutes = 0); // afresh, whatever it was doing; with minutes, that's its length from now on
void TimerReset();
bool TimerCheck(); // true once, as it runs out: the host rings and says so

double WatchSeconds();
bool WatchRunning();
void WatchToggle();
void WatchReset();
void WatchLap();
const std::vector<double>& WatchLaps();

int Today(); // yyyymmdd
int Water();
int WaterGoal();
void WaterAdd(int by);

struct Habit {
    std::wstring name;
    int last = 0, streak = 0;
};
std::vector<Habit> Habits();
void HabitAdd(const std::wstring& name);
void HabitFlip(size_t at);
void HabitDrop(size_t at);

std::wstring Language();
void NextLanguage();
bool LightTheme();
void SetLightTheme(bool light);

void DrawPhoto(Canvas& c, const Theme& t, const D2D1_RECT_F& r);
void NextPhoto();
void ForgetPhoto(); // its device is going: the gpu copy goes, the pixels stay

}
