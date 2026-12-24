/**************************************************************************/
/*  test_graphics_options.h                                               */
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

#include "../rendering/graphics_options.h"

#include "core/io/file_access.h"
#include "tests/test_macros.h"
#include "tests/test_utils.h"

namespace TestSanChaekGraphicsOptions {

inline Error read(const String &p_text, GraphicsOptions &r_options, Vector<String> &r_problems) {
	const String path = TestUtils::get_temp_path("graphics_options.cfg");
	Ref<FileAccess> file = FileAccess::open(path, FileAccess::WRITE);
	file->store_string(p_text);
	file.unref();
	r_problems.clear();
	return GraphicsOptions::load(path, r_options, r_problems);
}

TEST_CASE("[sanchaek] GraphicsOptions reads the file it writes") {
	GraphicsOptions options;
	options.mirror_reflections = false;
	Vector<String> problems;
	CHECK(read(GraphicsOptions::default_file(), options, problems) == OK);
	CHECK(problems.is_empty());
	CHECK(options.mirror_reflections);
	CHECK(options.mirror_resolution == doctest::Approx(1.0));

	CHECK(read("[mirrors]\nreflections=false\nresolution=0.5\n", options, problems) == OK);
	CHECK(problems.is_empty());
	CHECK_FALSE(options.mirror_reflections);
	CHECK(options.mirror_resolution == doctest::Approx(0.5));
	CHECK(options.window_reflections);
	CHECK(options.window_strength == doctest::Approx(1.0));

	CHECK(read("[windows]\nreflections=false\nstrength=0.5\nexact_distance=0\n", options, problems) == OK);
	CHECK(problems.is_empty());
	CHECK_FALSE(options.window_reflections);
	CHECK(options.window_strength == doctest::Approx(0.5));
	CHECK(options.window_exact_distance == 0);
	CHECK(options.mirror_reflections);
	CHECK(options.metal_reflections);

	CHECK(read("[metal]\nreflections=false\nstrength=2\n", options, problems) == OK);
	CHECK(problems.is_empty());
	CHECK_FALSE(options.metal_reflections);
	CHECK(options.metal_strength == doctest::Approx(2.0));
	CHECK(options.window_reflections);
}

TEST_CASE("[sanchaek] GraphicsOptions adds only the sections that an older file lacks") {
	CHECK(GraphicsOptions::missing_sections(GraphicsOptions::default_file()).is_empty());
	const String older = "; Mine.\n[mirrors]\r\nresolution=0.5\r\n";
	const String missing = GraphicsOptions::missing_sections(older);
	CHECK_FALSE(missing.contains("[mirrors]"));
	CHECK(missing.contains("[windows]"));
	CHECK(missing.contains("[metal]"));

	GraphicsOptions options;
	Vector<String> problems;
	CHECK(read(older + missing, options, problems) == OK);
	CHECK(problems.is_empty());
	CHECK(options.mirror_resolution == doctest::Approx(0.5));
	CHECK(options.window_exact_distance == doctest::Approx(2.5));
	CHECK(GraphicsOptions::missing_sections(older + missing).is_empty());
}

TEST_CASE("[sanchaek] GraphicsOptions keeps the default where the file has a mistake, and names it") {
	GraphicsOptions options;
	Vector<String> problems;
	CHECK(read("[mirrors]\nreflections=\"no\"\nresolution=0\nblur=2\n", options, problems) == OK);
	CHECK(options.mirror_reflections);
	CHECK(options.mirror_resolution == doctest::Approx(1.0));
	REQUIRE(problems.size() == 3);
	CHECK(problems[0].contains("mirrors/reflections"));
	CHECK(problems[1].contains("mirrors/resolution"));
	CHECK(problems[2].contains("mirrors/blur"));
	CHECK(read("[windows]\nstrength=9\nexact_distance=\"near\"\n", options, problems) == OK);
	CHECK(problems.size() == 2);
	CHECK(options.window_strength == doctest::Approx(1.0));
	CHECK(read("[metal]\nreflections=1\nstrength=2.5\n", options, problems) == OK);
	CHECK(problems.size() == 2);
	CHECK(options.metal_reflections);
	CHECK(options.metal_strength == doctest::Approx(1.0));

	ERR_PRINT_OFF;
	CHECK(read("[mirrors]\nreflections=maybe\n", options, problems) != OK);
	CHECK(GraphicsOptions::load("res://no_such_file.cfg", options, problems) != OK);
	ERR_PRINT_ON;
	CHECK(options.mirror_reflections);
	CHECK_FALSE(problems.is_empty());
}

} // namespace TestSanChaekGraphicsOptions
