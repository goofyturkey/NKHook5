#pragma once

#include <functional>
#include <string>

//Interactive question helpers shared by the DevKit features. By default
//questions are asked on the console; the GUI swaps in its own handlers
//that show dialogs instead.
namespace DevKit::Prompt {
	using AskStrHandler = std::function<std::string(const std::string&)>;
	using AskYNHandler = std::function<bool(const std::string&)>;

	void SetHandlers(AskStrHandler askStr, AskYNHandler askYN);
	void ResetHandlers();

	//Asks a free-form question (never returns an empty string in console mode;
	//a GUI handler may return an empty string when the user cancels)
	std::string AskStr(const std::string& question);
	//Asks a yes/no question
	bool AskYN(const std::string& question);
	//Asks for an integer inside [minValue, maxValue], repeating until the input
	//is valid. Returns -1 when the question was cancelled with an empty answer.
	int AskChoice(const std::string& question, int minValue, int maxValue);
}