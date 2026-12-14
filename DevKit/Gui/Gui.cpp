#include "Gui.h"

#include <Logging/Logger.h>
#include "../FeatureMgr.h"
#include "../Features/RunMod.h"
#include "../Util/Prompt.h"
#include <Util/Macro.h>

#include <algorithm>
#include <cstring>
#include <exception>
#include <filesystem>
#include <string>
#include <thread>
#include <utility>
#include <vector>

using namespace DevKit;
using namespace DevKit::Features;
namespace Log = Common::Logging::Logger;
namespace fs = std::filesystem;

namespace {
	//Control IDs
	constexpr int IDC_MOD_COMBO = 1001;
	constexpr int IDC_REFRESH = 1002;
	constexpr int IDC_OUTPUT = 1003;
	constexpr int IDC_STATUS = 1004;
	constexpr int IDC_ACTION_FIRST = 1100;
	constexpr int IDC_ACTION_LAST = 1131;

	//Window messages
	constexpr UINT WM_APP_LOG = WM_APP + 1;
	constexpr UINT WM_APP_DONE = WM_APP + 2;

	//Window classes
	constexpr wchar_t MAIN_CLASS[] = L"NKHook5DevKitGui";
	constexpr wchar_t PROMPT_CLASS[] = L"NKHook5DevKitPrompt";

	//Layout (client size of the main window)
	constexpr int CLIENT_W = 780;
	constexpr int CLIENT_H = 560;
	constexpr int ACTION_COLS = 4;
	constexpr int ACTION_W = 184;
	constexpr int ACTION_H = 28;
	constexpr int ACTION_GAP_X = 8;
	constexpr int ACTION_GAP_Y = 8;

	//How much log text to keep around (characters)
	constexpr int LOG_MAX_CHARS = 300000;
	constexpr int LOG_TRIM_TO = 200000;

	//Window state
	HINSTANCE g_instance = nullptr;
	HWND g_mainWnd = nullptr;
	HWND g_combo = nullptr;
	HWND g_refreshBtn = nullptr;
	HWND g_output = nullptr;
	HWND g_status = nullptr;
	std::vector<HWND> g_actionButtons;
	bool g_busy = false;
	fs::path g_root;

	//Fonts
	HFONT g_uiFont = nullptr;
	HFONT g_monoFont = nullptr;

	//"run_mod" (Launch Game) is not registered with the CLI, so the GUI keeps
	//its own instance around.
	Features::RunMod g_runMod;

	//------------------------------------------------------------------
	//Small helpers
	//------------------------------------------------------------------
	std::wstring Widen(const std::string& str)
	{
		if (str.empty()) {
			return {};
		}
		const int needed = MultiByteToWideChar(CP_ACP, 0, str.c_str(), (int)str.length(), nullptr, 0);
		std::wstring wide(needed, L'\0');
		MultiByteToWideChar(CP_ACP, 0, str.c_str(), (int)str.length(), wide.data(), needed);
		return wide;
	}

	std::string Narrow(const std::wstring& wide)
	{
		if (wide.empty()) {
			return {};
		}
		const int needed = WideCharToMultiByte(CP_ACP, 0, wide.c_str(), (int)wide.length(), nullptr, 0, nullptr, nullptr);
		std::string str(needed, '\0');
		WideCharToMultiByte(CP_ACP, 0, wide.c_str(), (int)wide.length(), str.data(), needed, nullptr, nullptr);
		return str;
	}

	HFONT MakeFont(const wchar_t* face, int pointSize)
	{
		HDC dc = GetDC(nullptr);
		const int height = -MulDiv(pointSize, GetDeviceCaps(dc, LOGPIXELSY), 96);
		ReleaseDC(nullptr, dc);
		return CreateFontW(height, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
			DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
			CLEARTYPE_QUALITY, FIXED_PITCH | FF_DONTCARE, face);
	}

	void SetStatus(const std::wstring& text)
	{
		if (g_status) {
			SetWindowTextW(g_status, text.c_str());
		}
	}

	//------------------------------------------------------------------
	//The action buttons
	//------------------------------------------------------------------
	enum class ArgKind {
		None,       //no arguments
		Mod,        //the selected mod
		NewMod,     //asks for a new mod name
		ModAndFile, //the selected mod + a file relative to <mod>/Mod
	};

	struct Action {
		const wchar_t* label;
		const char* feature; //nullptr = handled by the GUI itself
		ArgKind kind;
	};

	constexpr Action kActions[] = {
		{ L"Setup...",      "setup",        ArgKind::None },
		{ L"Create Mod...", "create_mod",   ArgKind::NewMod },
		{ L"Update Mod",    "update_mod",   ArgKind::Mod },
		{ L"Test Merge...", "run_merge",    ArgKind::ModAndFile },
		{ L"Package...",    "package",      ArgKind::Mod },
		{ L"Split Sprites", "split_sprite", ArgKind::Mod },
		{ L"Launch Game",   "run_mod",      ArgKind::Mod },
		{ L"Clear Log",     nullptr,        ArgKind::None },
	};

	Feature* ResolveFeature(const char* name)
	{
		if (Feature* feature = FeatureMgr::FindByName(name)) {
			return feature;
		}
		//Features that only exist inside the GUI
		if (std::strcmp(name, "run_mod") == 0) {
			return &g_runMod;
		}
		return nullptr;
	}

	//------------------------------------------------------------------
	//Log pane
	//------------------------------------------------------------------
	void AppendLog(std::wstring text)
	{
		if (!g_output) {
			return;
		}
		//Normalize newlines to CRLF so the edit control wraps lines correctly
		std::wstring normalized;
		normalized.reserve(text.length() + 4);
		for (size_t i = 0; i < text.length(); i++) {
			if (text[i] == L'\r') {
				normalized += (i + 1 < text.length() && text[i + 1] == L'\n') ? L"\r\n" : L"\n";
				if (i + 1 < text.length() && text[i + 1] == L'\n') {
					i++;
				}
			}
			else if (text[i] == L'\n') {
				normalized += L"\r\n";
			}
			else {
				normalized += text[i];
			}
		}

		const int length = GetWindowTextLengthW(g_output);
		SendMessageW(g_output, EM_SETSEL, (WPARAM)length, (LPARAM)length);
		SendMessageW(g_output, EM_REPLACESEL, FALSE, (LPARAM)normalized.c_str());

		//Trim the log when it grows too big
		const int newLength = GetWindowTextLengthW(g_output);
		if (newLength > LOG_MAX_CHARS) {
			SendMessageW(g_output, EM_SETSEL, 0, (LPARAM)(newLength - LOG_TRIM_TO));
			SendMessageW(g_output, EM_REPLACESEL, FALSE, (LPARAM)L"... (log trimmed)\r\n");
		}
		SendMessageW(g_output, EM_SCROLLCARET, 0, 0);
	}

	Log::LogSink MakeLogSink()
	{
		return [](Log::LogLevel level, const std::string& message) {
			std::string line;
			switch (level) {
			case Log::LogLevel::ERR: {
				line = "ERROR: " + message;
				break;
			}
			case Log::LogLevel::WARNING: {
				line = "WARNING: " + message;
				break;
			}
			case Log::LogLevel::DEBUG: {
				line = "DEBUG: " + message;
				break;
			}
			default: {
				line = message;
				break;
			}
			}
			//Hand the line over to the GUI thread. The payload is freed by
			//the window procedure (or right here if the post fails).
			auto* payload = new std::string(std::move(line));
			if (!PostMessageW(g_mainWnd, WM_APP_LOG, 0, (LPARAM)payload)) {
				delete payload;
			}
		};
	}

	//------------------------------------------------------------------
	//Prompt dialogs (used for the GUI's AskStr/AskYN handlers and for
	//gathering extra arguments before a feature starts)
	//------------------------------------------------------------------
	struct PromptData {
		HWND edit = nullptr;
		bool accepted = false;
		std::wstring text;
	};

	LRESULT CALLBACK PromptWndProc(HWND wnd, UINT msg, WPARAM wp, LPARAM lp)
	{
		auto* data = reinterpret_cast<PromptData*>(GetWindowLongPtrW(wnd, GWLP_USERDATA));
		switch (msg) {
		case WM_CREATE: {
			auto* create = reinterpret_cast<CREATESTRUCTW*>(lp);
			SetWindowLongPtrW(wnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(create->lpCreateParams));
			return 0;
		}
		case WM_COMMAND: {
			if (!data) {
				break;
			}
			if (LOWORD(wp) == IDOK) {
				const int length = GetWindowTextLengthW(data->edit);
				std::wstring text(length + 1, L'\0');
				GetWindowTextW(data->edit, text.data(), length + 1);
				text.resize(length);
				data->text = std::move(text);
				data->accepted = true;
				DestroyWindow(wnd);
				return 0;
			}
			if (LOWORD(wp) == IDCANCEL) {
				data->accepted = false;
				DestroyWindow(wnd);
				return 0;
			}
			break;
		}
		case WM_CLOSE: {
			if (data) {
				data->accepted = false;
			}
			DestroyWindow(wnd);
			return 0;
		}
		}
		return DefWindowProcW(wnd, msg, wp, lp);
	}

	//Shows a modal text prompt on top of the owner window. Returns an empty
	//string when the user cancels. May be called from a feature thread.
	std::wstring PromptDialog(HWND owner, const wchar_t* question, const wchar_t* initial)
	{
		constexpr int clientW = 470;
		constexpr int clientH = 140;

		RECT outer = { 0, 0, clientW, clientH };
		const DWORD style = WS_POPUP | WS_CAPTION | WS_SYSMENU;
		const DWORD exStyle = WS_EX_DLGMODALFRAME | WS_EX_CONTROLPARENT;
		AdjustWindowRectEx(&outer, style, FALSE, exStyle);
		const int outerW = outer.right - outer.left;
		const int outerH = outer.bottom - outer.top;

		int x = CW_USEDEFAULT;
		int y = CW_USEDEFAULT;
		RECT ownerRect{};
		if (owner && GetWindowRect(owner, &ownerRect)) {
			x = ownerRect.left + ((ownerRect.right - ownerRect.left) - outerW) / 2;
			y = ownerRect.top + ((ownerRect.bottom - ownerRect.top) - outerH) / 2;
		}

		PromptData data;
		HWND wnd = CreateWindowExW(exStyle, PROMPT_CLASS, L"NKHook5 DevKit",
			style, x, y, outerW, outerH, owner, nullptr, g_instance, &data);
		if (!wnd) {
			return L"";
		}

		HWND label = CreateWindowExW(0, L"STATIC", question,
			WS_CHILD | WS_VISIBLE | SS_LEFT,
			12, 12, clientW - 24, 48, wnd, nullptr, g_instance, nullptr);
		HWND edit = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", initial ? initial : L"",
			WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
			12, 66, clientW - 24, 24, wnd, reinterpret_cast<HMENU>(1), g_instance, nullptr);
		HWND okBtn = CreateWindowExW(0, L"BUTTON", L"OK",
			WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON,
			clientW - 12 - 72, 102, 72, 26, wnd, reinterpret_cast<HMENU>(IDOK), g_instance, nullptr);
		HWND cancelBtn = CreateWindowExW(0, L"BUTTON", L"Cancel",
			WS_CHILD | WS_VISIBLE | WS_TABSTOP,
			clientW - 164, 102, 72, 26, wnd, reinterpret_cast<HMENU>(IDCANCEL), g_instance, nullptr);

		data.edit = edit;
		for (HWND child : { label, edit, okBtn, cancelBtn }) {
			SendMessageW(child, WM_SETFONT, (WPARAM)g_uiFont, TRUE);
		}

		//Disable the owner and run a nested message loop until the prompt is
		//closed (the prompt lives on whichever thread asked the question)
		if (owner) {
			EnableWindow(owner, FALSE);
		}
		SetForegroundWindow(wnd);
		SetFocus(edit);
		SendMessageW(edit, EM_SETSEL, 0, -1);

		MSG msg{};
		while (IsWindow(wnd)) {
			const BOOL result = GetMessageW(&msg, nullptr, 0, 0);
			if (result <= 0) {
				if (result == 0) {
					//WM_QUIT: keep it alive for the outer loop
					PostQuitMessage((int)msg.wParam);
				}
				data.accepted = false;
				break;
			}
			if (IsDialogMessageW(wnd, &msg)) {
				continue;
			}
			if (msg.message == WM_KEYDOWN || msg.message == WM_SYSKEYDOWN) {
				if (msg.wParam == VK_RETURN) {
					SendMessageW(wnd, WM_COMMAND, IDOK, 0);
					continue;
				}
				if (msg.wParam == VK_ESCAPE) {
					SendMessageW(wnd, WM_COMMAND, IDCANCEL, 0);
					continue;
				}
			}
			TranslateMessage(&msg);
			DispatchMessageW(&msg);
		}

		if (owner && IsWindow(owner)) {
			EnableWindow(owner, TRUE);
			SetForegroundWindow(owner);
		}
		return data.accepted ? data.text : L"";
	}

	//Prompt handlers installed into DevKit::Prompt for feature threads
	std::string GuiAskStr(const std::string& question)
	{
		return Narrow(PromptDialog(g_mainWnd, Widen(question).c_str(), L""));
	}

	bool GuiAskYN(const std::string& question)
	{
		const int answer = MessageBoxW(g_mainWnd, Widen(question).c_str(),
			L"NKHook5 DevKit", MB_YESNO | MB_ICONQUESTION | MB_APPLMODAL);
		return answer == IDYES;
	}

	//------------------------------------------------------------------
	//Mod picker
	//------------------------------------------------------------------
	std::string SelectedMod()
	{
		if (!g_combo) {
			return {};
		}
		const int selection = (int)SendMessageW(g_combo, CB_GETCURSEL, 0, 0);
		if (selection == CB_ERR) {
			return {};
		}
		const int length = (int)SendMessageW(g_combo, CB_GETLBTEXTLEN, (WPARAM)selection, 0);
		if (length <= 0) {
			return {};
		}
		std::wstring text(length + 1, L'\0');
		SendMessageW(g_combo, CB_GETLBTEXT, (WPARAM)selection, (LPARAM)text.data());
		text.resize(length);
		return Narrow(text);
	}

	void RefreshMods()
	{
		if (!g_combo) {
			return;
		}
		const std::string previous = SelectedMod();

		SendMessageW(g_combo, CB_RESETCONTENT, 0, 0);
		std::error_code ec;
		std::vector<std::string> mods;
		for (const auto& entry : fs::directory_iterator(g_root, ec)) {
			std::error_code entryEc;
			if (!entry.is_directory(entryEc)) {
				continue;
			}
			if (!fs::exists(entry.path() / "modinfo.json", entryEc)) {
				continue;
			}
			mods.push_back(entry.path().filename().string());
		}
		std::sort(mods.begin(), mods.end());
		for (const std::string& mod : mods) {
			SendMessageW(g_combo, CB_ADDSTRING, 0, (LPARAM)Widen(mod).c_str());
		}

		int select = mods.empty() ? CB_ERR : 0;
		if (!previous.empty()) {
			for (size_t i = 0; i < mods.size(); i++) {
				if (mods[i] == previous) {
					select = (int)i;
					break;
				}
			}
		}
		if (select != CB_ERR) {
			SendMessageW(g_combo, CB_SETCURSEL, (WPARAM)select, 0);
		}
	}

	//------------------------------------------------------------------
	//Running features
	//------------------------------------------------------------------
	void SetBusy(bool busy)
	{
		g_busy = busy;
		if (g_combo) {
			EnableWindow(g_combo, !busy);
		}
		if (g_refreshBtn) {
			EnableWindow(g_refreshBtn, !busy);
		}
		for (HWND button : g_actionButtons) {
			EnableWindow(button, !busy);
		}
	}

	void StartAction(int index)
	{
		if (g_busy) {
			MessageBeep(MB_ICONWARNING);
			return;
		}
		const Action& action = kActions[index];

		//Actions the GUI handles itself
		if (action.feature == nullptr) {
			SetWindowTextW(g_output, L"");
			return;
		}

		Feature* feature = ResolveFeature(action.feature);
		if (!feature) {
			SetStatus(L"This feature is not available in this build");
			return;
		}

		std::vector<std::string> args;
		switch (action.kind) {
		case ArgKind::None: {
			break;
		}
		case ArgKind::Mod: {
			const std::string mod = SelectedMod();
			if (mod.empty()) {
				SetStatus(L"Create or select a mod first");
				MessageBeep(MB_ICONWARNING);
				return;
			}
			args.push_back(mod);
			break;
		}
		case ArgKind::NewMod: {
			const std::wstring name = PromptDialog(g_mainWnd, L"Name for the new mod:", L"");
			if (name.empty()) {
				return;
			}
			args.push_back(Narrow(name));
			break;
		}
		case ArgKind::ModAndFile: {
			const std::string mod = SelectedMod();
			if (mod.empty()) {
				SetStatus(L"Create or select a mod first");
				MessageBeep(MB_ICONWARNING);
				return;
			}
			const std::wstring file = PromptDialog(g_mainWnd,
				L"File to merge, relative to the mod's Mod folder\n"
				L"(e.g. JSON/Towers/dartmonkey.json):", L"");
			if (file.empty()) {
				return;
			}
			args.push_back(mod);
			args.push_back(Narrow(file));
			break;
		}
		}

		SetBusy(true);
		SetStatus(std::wstring(L"Running: ") + action.label);

		//Features may ask their own questions through DevKit::Prompt while
		//running, so they get their own thread and report back when done.
		std::thread([feature, args = std::move(args)]() {
			try {
				feature->Run(args);
			}
			catch (const std::exception& ex) {
				Log::Print(Log::LogLevel::ERR, "Feature failed: %s", ex.what());
			}
			catch (...) {
				Log::Print(Log::LogLevel::ERR, "Feature failed with an unknown error");
			}
			PostMessageW(g_mainWnd, WM_APP_DONE, 0, 0);
		}).detach();
	}

	//------------------------------------------------------------------
	//Main window
	//------------------------------------------------------------------
	LRESULT CALLBACK MainWndProc(HWND wnd, UINT msg, WPARAM wp, LPARAM lp)
	{
		switch (msg) {
		case WM_COMMAND: {
			const int id = LOWORD(wp);
			const int notification = HIWORD(wp);
			if (id == IDC_REFRESH && notification == BN_CLICKED) {
				RefreshMods();
				SetStatus(L"Mod list refreshed");
				return 0;
			}
			if (id >= IDC_ACTION_FIRST && id <= IDC_ACTION_LAST && notification == BN_CLICKED) {
				StartAction(id - IDC_ACTION_FIRST);
				return 0;
			}
			break;
		}
		case WM_APP_LOG: {
			//A log line posted by the sink; the payload is ours to free
			auto* line = reinterpret_cast<std::string*>(lp);
			if (line) {
				AppendLog(Widen(*line));
				delete line;
			}
			return 0;
		}
		case WM_APP_DONE: {
			//A feature thread finished
			SetBusy(false);
			RefreshMods();
			SetStatus(L"Ready");
			return 0;
		}
		case WM_CLOSE: {
			if (g_busy) {
				MessageBeep(MB_ICONWARNING);
				SetStatus(L"Please wait for the current action to finish");
				return 0;
			}
			DestroyWindow(wnd);
			return 0;
		}
		case WM_DESTROY: {
			PostQuitMessage(0);
			return 0;
		}
		}
		return DefWindowProcW(wnd, msg, wp, lp);
	}

	HWND CreateControl(const wchar_t* cls, const wchar_t* text, DWORD style,
		int x, int y, int width, int height, int id)
	{
		HWND control = CreateWindowExW(0, cls, text,
			WS_CHILD | WS_VISIBLE | WS_TABSTOP | style,
			x, y, width, height, g_mainWnd,
			reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), g_instance, nullptr);
		SendMessageW(control, WM_SETFONT, (WPARAM)g_uiFont, TRUE);
		return control;
	}

	bool CreateMainWindow()
	{
		RECT outer = { 0, 0, CLIENT_W, CLIENT_H };
		const DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
		AdjustWindowRectEx(&outer, style, FALSE, 0);
		const int outerW = outer.right - outer.left;
		const int outerH = outer.bottom - outer.top;

		RECT workArea{};
		SystemParametersInfoW(SPI_GETWORKAREA, 0, &workArea, 0);
		const int x = workArea.left + ((workArea.right - workArea.left) - outerW) / 2;
		const int y = workArea.top + ((workArea.bottom - workArea.top) - outerH) / 2;

		g_mainWnd = CreateWindowExW(0, MAIN_CLASS,
			L"NKHook5 DevKit " STRING(NKHOOK_BUILD_TAG),
			style, x, y, outerW, outerH,
			nullptr, nullptr, g_instance, nullptr);
		if (!g_mainWnd) {
			return false;
		}

		//Row 1: mod picker
		CreateControl(L"STATIC", L"Mod:", SS_LEFT,
			12, 16, 34, 18, 0);
		g_combo = CreateWindowExW(0, L"COMBOBOX", L"",
			WS_CHILD | WS_VISIBLE | WS_TABSTOP | CBS_DROPDOWNLIST | WS_VSCROLL,
			50, 12, 268, 200, g_mainWnd,
			reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_MOD_COMBO)), g_instance, nullptr);
		SendMessageW(g_combo, WM_SETFONT, (WPARAM)g_uiFont, TRUE);
		g_refreshBtn = CreateControl(L"BUTTON", L"Refresh", BS_PUSHBUTTON,
			326, 10, 92, 26, IDC_REFRESH);

		//Rows 2+3: action buttons
		for (size_t i = 0; i < sizeof(kActions) / sizeof(kActions[0]); i++) {
			const int col = (int)(i % ACTION_COLS);
			const int row = (int)(i / ACTION_COLS);
			const int bx = 12 + col * (ACTION_W + ACTION_GAP_X);
			const int by = 48 + row * (ACTION_H + ACTION_GAP_Y);
			g_actionButtons.push_back(CreateControl(L"BUTTON", kActions[i].label,
				BS_PUSHBUTTON, bx, by, ACTION_W, ACTION_H,
				IDC_ACTION_FIRST + (int)i));
		}

		//Log pane
		g_output = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
			WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | WS_HSCROLL |
			ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL | ES_AUTOHSCROLL,
			12, 122, CLIENT_W - 24, 396, g_mainWnd,
			reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_OUTPUT)), g_instance, nullptr);
		SendMessageW(g_output, WM_SETFONT, (WPARAM)g_monoFont, TRUE);

		//Status line
		g_status = CreateControl(L"STATIC", L"", SS_LEFT,
			12, 526, CLIENT_W - 24, 20, IDC_STATUS);

		return true;
	}
}

int Gui::Run(HINSTANCE instance)
{
	g_instance = instance;
	//Do this before any window exists so sizes are correct on scaled displays
	SetProcessDPIAware();
	//Detaching from the console keeps `DevKit.exe --gui` from holding a
	//console window open next to the GUI
	FreeConsole();

	//Register window classes
	WNDCLASSW mainClass{};
	mainClass.lpfnWndProc = MainWndProc;
	mainClass.hInstance = g_instance;
	mainClass.hCursor = LoadCursor(nullptr, IDC_ARROW);
	mainClass.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
	mainClass.lpszClassName = MAIN_CLASS;
	if (!RegisterClassW(&mainClass)) {
		return 1;
	}

	WNDCLASSW promptClass{};
	promptClass.lpfnWndProc = PromptWndProc;
	promptClass.hInstance = g_instance;
	promptClass.hCursor = LoadCursor(nullptr, IDC_ARROW);
	promptClass.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
	promptClass.lpszClassName = PROMPT_CLASS;
	if (!RegisterClassW(&promptClass)) {
		return 1;
	}

	//Fonts
	g_uiFont = reinterpret_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT));
	g_monoFont = MakeFont(L"Consolas", 10);

	if (!CreateMainWindow()) {
		return 1;
	}

	//Route all feature logging into the log pane and swap the interactive
	//console prompts for dialogs
	Log::SetSink(MakeLogSink());
	Prompt::SetHandlers(GuiAskStr, GuiAskYN);

	RefreshMods();
	AppendLog(L"NKHook5 DevKit ready. Select a mod, then pick an action.");
	SetStatus(L"Ready");

	ShowWindow(g_mainWnd, SW_SHOW);
	UpdateWindow(g_mainWnd);

	//Message loop
	MSG msg{};
	BOOL result;
	while ((result = GetMessageW(&msg, nullptr, 0, 0)) > 0) {
		if (IsDialogMessageW(g_mainWnd, &msg)) {
			continue;
		}
		TranslateMessage(&msg);
		DispatchMessageW(&msg);
	}

	//Tear everything down
	Log::ClearSink();
	Prompt::ResetHandlers();
	if (g_monoFont) {
		DeleteObject(g_monoFont);
		g_monoFont = nullptr;
	}
	g_mainWnd = nullptr;
	g_combo = nullptr;
	g_refreshBtn = nullptr;
	g_output = nullptr;
	g_status = nullptr;
	g_actionButtons.clear();
	return (result == 0) ? (int)msg.wParam : 1;
}
