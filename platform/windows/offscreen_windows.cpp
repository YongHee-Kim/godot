/**************************************************************************/
/*  offscreen_windows.cpp                                                 */
/**************************************************************************/
/*                         This file is part of:                          */
/*                             GODOT ENGINE                               */
/*                        https://godotengine.org                         */
/**************************************************************************/
/* Copyright (c) 2014-present Godot Engine contributors (see AUTHORS.md). */
/* Copyright (c) 2007-2014 Juan Linietsky, Ariel Manzur.                  */
/*                                                                        */
/* Permission is hereby granted, free of charge, to any person obtaining  */
/* a copy of this software and associated documentation files (the        */
/* "Software"), to deal in the Software without restriction, including    */
/* without limitation the rights to use, copy, modify, merge, publish,    */
/* distribute, sublicense, and/or sell copies of the Software, and to     */
/* permit persons to whom the Software is furnished to do so, subject to  */
/* the following conditions:                                              */
/*                                                                        */
/* The above copyright notice and this permission notice shall be         */
/* included in all copies or substantial portions of the Software.        */
/*                                                                        */
/* THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,        */
/* EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF     */
/* MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. */
/* IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY   */
/* CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT,   */
/* TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE      */
/* SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.                 */
/**************************************************************************/

#include "offscreen_windows.h"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <cstdio>
#include <cwchar>
#include <vector>

static const wchar_t *DESKTOP_PREFIX = L"godot_offscreen_";

static int _fail(const wchar_t *p_step) {
	fwprintf(stderr, L"ERROR: --offscreen: %ls failed, error %lu.\n", p_step, GetLastError());
	fflush(stderr);
	return EXIT_FAILURE;
}

bool OffscreenWindows::is_requested(int p_argc, const wchar_t *const *p_argv) {
	for (int i = 1; i < p_argc; i++) {
		if (wcscmp(p_argv[i], L"--") == 0 || wcscmp(p_argv[i], L"++") == 0) {
			return false;
		}
		if (wcscmp(p_argv[i], L"--offscreen") == 0) {
			return true;
		}
	}
	return false;
}

bool OffscreenWindows::is_active() {
	static const bool active = [] {
		wchar_t name[256] = {};
		HDESK desktop = GetThreadDesktop(GetCurrentThreadId());
		return desktop && GetUserObjectInformationW(desktop, UOI_NAME, name, sizeof(name) - sizeof(wchar_t), nullptr) &&
				wcsncmp(name, DESKTOP_PREFIX, wcslen(DESKTOP_PREFIX)) == 0;
	}();
	return active;
}

bool OffscreenWindows::start_if_requested(int p_argc, const wchar_t *const *p_argv, int &r_exit_code) {
	if (is_active()) {
		// Windows slows down programs that nobody can see. This one should run as it would on the screen.
		PROCESS_POWER_THROTTLING_STATE throttling = {};
		throttling.Version = PROCESS_POWER_THROTTLING_CURRENT_VERSION;
		throttling.ControlMask = PROCESS_POWER_THROTTLING_EXECUTION_SPEED | PROCESS_POWER_THROTTLING_IGNORE_TIMER_RESOLUTION;
		SetProcessInformation(GetCurrentProcess(), ProcessPowerThrottling, &throttling, sizeof(throttling));
		return false;
	}
	if (!is_requested(p_argc, p_argv)) {
		return false;
	}

	wchar_t desktop_name[64];
	swprintf(desktop_name, 64, L"%ls%lu", DESKTOP_PREFIX, GetCurrentProcessId());
	HDESK desktop = CreateDesktopW(desktop_name, nullptr, nullptr, 0, GENERIC_ALL, nullptr); // Lives as long as its last process.
	if (!desktop) {
		r_exit_code = _fail(L"CreateDesktop");
		return true;
	}

	// The game must not outlive this process: stopping it has to stop the game.
	HANDLE job = CreateJobObjectW(nullptr, nullptr);
	JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits = {};
	limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE | JOB_OBJECT_LIMIT_BREAKAWAY_OK;
	if (!job || !SetInformationJobObject(job, JobObjectExtendedLimitInformation, &limits, sizeof(limits))) {
		r_exit_code = _fail(L"CreateJobObject");
		return true;
	}

	STARTUPINFOW startup = {};
	startup.cb = sizeof(startup);
	startup.lpDesktop = desktop_name;
	startup.dwFlags = STARTF_USESTDHANDLES;
	startup.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
	startup.hStdOutput = GetStdHandle(STD_OUTPUT_HANDLE);
	startup.hStdError = GetStdHandle(STD_ERROR_HANDLE);
	AttachConsole(ATTACH_PARENT_PROCESS); // The game looks for the console of its parent, which is this process.

	std::vector<wchar_t> executable(32768);
	GetModuleFileNameW(nullptr, executable.data(), DWORD(executable.size()));
	const wchar_t *given = GetCommandLineW();
	std::vector<wchar_t> command_line(given, given + wcslen(given) + 1); // CreateProcess may write to it.

	PROCESS_INFORMATION process = {};
	if (!CreateProcessW(executable.data(), command_line.data(), nullptr, nullptr, TRUE, CREATE_SUSPENDED, nullptr, nullptr, &startup, &process)) {
		r_exit_code = _fail(L"CreateProcess");
		return true;
	}
	if (!AssignProcessToJobObject(job, process.hProcess)) {
		r_exit_code = _fail(L"AssignProcessToJobObject");
		TerminateProcess(process.hProcess, EXIT_FAILURE);
		return true;
	}
	ResumeThread(process.hThread);
	WaitForSingleObject(process.hProcess, INFINITE);

	DWORD exit_code = EXIT_FAILURE;
	GetExitCodeProcess(process.hProcess, &exit_code);
	r_exit_code = int(exit_code);
	CloseHandle(process.hThread);
	CloseHandle(process.hProcess);
	CloseHandle(job);
	CloseDesktop(desktop);
	return true;
}
