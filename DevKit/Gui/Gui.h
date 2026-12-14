#pragma once

//Windows.h brings min/max macros (and a pile of declarations the DevKit
//does not need) that break later includes such as CLI11 and rapidxml
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <Windows.h>

//The NKHook5 DevKit graphical frontend. Runs the same features as the CLI,
//but with buttons, a mod picker and a log pane instead of command line
//arguments.
namespace DevKit::Gui {
	//Shows the GUI and runs its message loop until the window is closed.
	//Returns the process exit code.
	int Run(HINSTANCE instance);
}