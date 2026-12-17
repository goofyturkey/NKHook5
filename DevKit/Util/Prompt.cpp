#include "Prompt.h"

#include <Logging/Logger.h>
#include <iostream>

namespace {
	DevKit::Prompt::AskStrHandler g_askStr;
	DevKit::Prompt::AskYNHandler g_askYN;

	std::string ConsoleAskStr(const std::string& question)
	{
		std::string choice;
		do {
			std::cout << question << std::endl;
			std::getline(std::cin, choice);
		} while (!std::cin.fail() && choice.length() == 0);
		return choice;
	}

	bool ConsoleAskYN(const std::string& question)
	{
		char choice = 'n';
		do {
			std::cout << question << " (y/n)" << std::endl;
			std::cin >> choice;
		} while (!std::cin.fail() && choice != 'y' && choice != 'Y' && choice != 'n' && choice != 'N');
		return choice == 'y' || choice == 'Y';
	}
}

void DevKit::Prompt::SetHandlers(AskStrHandler askStr, AskYNHandler askYN)
{
	g_askStr = std::move(askStr);
	g_askYN = std::move(askYN);
}

void DevKit::Prompt::ResetHandlers()
{
	g_askStr = nullptr;
	g_askYN = nullptr;
}

std::string DevKit::Prompt::AskStr(const std::string& question)
{
	return (g_askStr ? g_askStr : ConsoleAskStr)(question);
}

bool DevKit::Prompt::AskYN(const std::string& question)
{
	return (g_askYN ? g_askYN : ConsoleAskYN)(question);
}

int DevKit::Prompt::AskChoice(const std::string& question, int minValue, int maxValue)
{
	for (;;) {
		const std::string input = AskStr(question);
		if (input.empty()) {
			//Cancelled (GUI) or an aborted console stream
			return -1;
		}
		try {
			size_t consumed = 0;
			const int value = std::stoi(input, &consumed);
			if (consumed == input.length() && value >= minValue && value <= maxValue) {
				return value;
			}
		}
		catch (...) {
			//Fall through to the error message below
		}
		Common::Logging::Logger::Print(Common::Logging::Logger::LogLevel::ERR,
			"'%s' is not a valid choice (must be between %d and %d)",
			input.c_str(), minValue, maxValue);
	}
}