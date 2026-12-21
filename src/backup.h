#pragma once
#include <windows.h>

// halobar's settings as one .ini file: the values in its own key, never astraeus'. what halobar keeps for itself (the taskbar it holds,
// the updater's tag), what says where you are, widget keys and things you wrote stay out of it, and an import or a reset leaves them be.
namespace backup {

enum class Result { Cancelled, Done, NotOurs, Failed }; // NotOurs: not a whole backup of halobar's, nothing was touched. Failed: the file or the registry refused, settings as they were

Result Export(HWND owner); // asks where with a save dialog. these open windows' dialogs: from a message, never from a frame
Result Import(HWND owner); // asks which file; on Done the caller restarts into it
Result Reset(); // every setting back to its default, widget keys gone too; on Done the caller restarts

}
