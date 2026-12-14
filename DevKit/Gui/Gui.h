#pragma once

#include <Windows.h>

//The NKHook5 DevKit graphical frontend. Runs the same features as the CLI,
//but with buttons, a mod picker and a log pane instead of command line
//arguments.
namespace DevKit::Gui {
	//Shows the GUI and runs its message loop until the window is closed.
	//Returns the process exit code.
	int Run(HINSTANCE instance);
}