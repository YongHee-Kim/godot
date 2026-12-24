/**************************************************************************/
/*  graphics_options.h                                                    */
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

#include "core/string/ustring.h"

// The player's graphics options, kept in a text file until there is an options screen (G01-F14).
//
// A normal run reads `user://graphics.cfg` when it starts and again when its window gets the focus after the file
// was changed; the file is created with its explanations if it doesn't exist, and a section it lacks is added. Captures, movies and performance
// runs never read it: they use the defaults, or the file given with `--sanchaek-graphics=<path>`.
struct GraphicsOptions {
	static constexpr const char *USER_PATH = "user://graphics.cfg";
	static constexpr float MIN_MIRROR_RESOLUTION = 0.25;
	static constexpr float MAX_WINDOW_STRENGTH = 4.0;
	static constexpr float MAX_WINDOW_EXACT_DISTANCE = 20.0;
	static constexpr float MAX_METAL_STRENGTH = 2.0;

	bool mirror_reflections = true;
	float mirror_resolution = 1.0; // Pixels of a reflection per pixel of the screen, along each side.

	bool window_reflections = true;
	float window_strength = 1.0; // 1 is real double glazing, about 14 % seen straight on.
	float window_exact_distance = 2.5; // Metres within which a window reflects exactly, as a mirror does. 0: never.

	bool metal_reflections = true;
	float metal_strength = 1.0; // 1 is the look we chose: about half paint, half reflection.

	// The options in use.
	static GraphicsOptions current;

	// Reads a file. What is missing keeps its default. A mistake keeps the default too, and is named in `r_problems`.
	static Error load(const String &p_path, GraphicsOptions &r_options, Vector<String> &r_problems);
	// The file with the defaults and a line of explanation for each option.
	static String default_file();
	// The sections of the default file that `p_text`, an older file, doesn't have yet.
	static String missing_sections(const String &p_text);

	// Makes the user's file the options in use, and creates it if there is none.
	static void use_user_file();
	// Reads the user's file again if it was changed since.
	static void refresh_user_file();
};
