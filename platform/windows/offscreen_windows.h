/**************************************************************************/
/*  offscreen_windows.h                                                   */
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

#pragma once

// `--offscreen` (SanChaek): run the game with the real renderer, but without any effect on the user's screen.
//
// Windows can hold several desktops, of which only one is shown and gets the user's input. The process started with
// `--offscreen` makes a hidden desktop, starts itself again on it, and passes on its exit code. A whole process is
// moved, not a thread, so that every window lands there, whichever thread opens it (file dialogs, message boxes).
class OffscreenWindows {
public:
	// Is `--offscreen` among the engine's own arguments, that is before `--` or `++`?
	static bool is_requested(int p_argc, const wchar_t *const *p_argv);

	// Is this process on a hidden desktop made by `start_if_requested()`?
	static bool is_active();

	// Returns false if this process should go on as usual. Returns true if it only started the real one, which has
	// finished since; `r_exit_code` is then the exit code. If it cannot start, it fails; it never uses the visible desktop.
	static bool start_if_requested(int p_argc, const wchar_t *const *p_argv, int &r_exit_code);
};
