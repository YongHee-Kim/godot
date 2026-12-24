/**************************************************************************/
/*  graphics_options.cpp                                                  */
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

#include "graphics_options.h"

#include "core/config/project_settings.h"
#include "core/io/config_file.h"
#include "core/io/file_access.h"
#include "core/string/print_string.h"

GraphicsOptions GraphicsOptions::current;

static uint64_t user_file_time = 0;

static const char *const HEADER =
		"; Graphics options. A change counts when the game starts, or when you switch back to its window.\n"
		"; Delete this file to get the defaults back.\n";

static const char *const SECTIONS[][2] = {
	{ "[mirrors]",
			"; true: mirrors reflect the room. false: they show plain glass, which costs nothing.\n"
			"reflections=true\n"
			"\n"
			"; Sharpness of exact reflections, in mirrors and in windows close by, from 0.25 to 1.0. Less saves memory.\n"
			"resolution=1.0\n" },
	{ "[windows]",
			"; true: window panes reflect a little of the room. false: they are perfectly clear, which costs nothing.\n"
			"reflections=true\n"
			"\n"
			"; How strong the reflections are, from 0.0 to 4.0. 1.0 is like real glass, 0.5 is half of that.\n"
			"strength=1.0\n"
			"\n"
			"; A window closer than this many metres reflects exactly, as a mirror does. Further away it shows a cheap,\n"
			"; slightly inaccurate picture of the room. From 0.0 (never exact, cheapest) to 20.0.\n"
			"exact_distance=2.5\n" },
	{ "[metal]",
			"; true: metal takes in the blurred colours of the room around it. false: it is plain paint, the cheapest.\n"
			"reflections=true\n"
			"\n"
			"; How much, from 0.0 to 2.0. More shows more of the room and less of the metal's own lit colour.\n"
			"strength=1.0\n" },
};

static void _read_switch(const String &p_name, const Variant &p_value, bool &r_option, Vector<String> &r_problems) {
	if (p_value.get_type() == Variant::BOOL) {
		r_option = p_value;
	} else {
		r_problems.push_back(vformat("%s must be true or false", p_name));
	}
}

static void _read_number(const String &p_name, const Variant &p_value, double p_min, double p_max, float &r_option, Vector<String> &r_problems) {
	const bool number = p_value.get_type() == Variant::FLOAT || p_value.get_type() == Variant::INT;
	if (number && double(p_value) >= p_min && double(p_value) <= p_max) {
		r_option = p_value;
	} else {
		r_problems.push_back(vformat("%s must be a number from %.2f to %.1f", p_name, p_min, p_max));
	}
}

Error GraphicsOptions::load(const String &p_path, GraphicsOptions &r_options, Vector<String> &r_problems) {
	GraphicsOptions options;
	Ref<ConfigFile> file;
	file.instantiate();
	const Error err = file->load(p_path);
	if (err != OK) {
		r_problems.push_back(vformat("cannot be read (error %d)", int(err)));
		return err;
	}

	for (const String &section : file->get_sections()) {
		for (const String &key : file->get_section_keys(section)) {
			const String name = section + "/" + key;
			const Variant value = file->get_value(section, key);
			if (name == "mirrors/reflections") {
				_read_switch(name, value, options.mirror_reflections, r_problems);
			} else if (name == "mirrors/resolution") {
				_read_number(name, value, MIN_MIRROR_RESOLUTION, 1.0, options.mirror_resolution, r_problems);
			} else if (name == "windows/reflections") {
				_read_switch(name, value, options.window_reflections, r_problems);
			} else if (name == "windows/strength") {
				_read_number(name, value, 0.0, MAX_WINDOW_STRENGTH, options.window_strength, r_problems);
			} else if (name == "windows/exact_distance") {
				_read_number(name, value, 0.0, MAX_WINDOW_EXACT_DISTANCE, options.window_exact_distance, r_problems);
			} else if (name == "metal/reflections") {
				_read_switch(name, value, options.metal_reflections, r_problems);
			} else if (name == "metal/strength") {
				_read_number(name, value, 0.0, MAX_METAL_STRENGTH, options.metal_strength, r_problems);
			} else {
				r_problems.push_back(vformat("%s is not an option", name));
			}
		}
	}
	r_options = options;
	return OK;
}

String GraphicsOptions::default_file() {
	return HEADER + missing_sections(String());
}

String GraphicsOptions::missing_sections(const String &p_text) {
	const Vector<String> lines = p_text.split("\n");
	String missing;
	for (const char *const *section : SECTIONS) {
		bool found = false;
		for (const String &line : lines) {
			found = found || line.strip_edges() == section[0];
		}
		if (!found) {
			missing += vformat("\n%s\n\n%s", section[0], section[1]);
		}
	}
	return missing;
}

// Options that are newer than the player's file, with their explanations. What the player wrote stays as it is.
static void _add_missing_sections() {
	const String missing = GraphicsOptions::missing_sections(FileAccess::get_file_as_string(GraphicsOptions::USER_PATH));
	if (missing.is_empty()) {
		return;
	}
	Ref<FileAccess> file = FileAccess::open(GraphicsOptions::USER_PATH, FileAccess::READ_WRITE);
	if (file.is_valid()) {
		file->seek_end();
		file->store_string(missing);
	}
}

static void _load_user_file() {
	user_file_time = FileAccess::get_modified_time(GraphicsOptions::USER_PATH);
	Vector<String> problems;
	GraphicsOptions options;
	GraphicsOptions::load(GraphicsOptions::USER_PATH, options, problems);
	GraphicsOptions::current = options;

	const String path = ProjectSettings::get_singleton()->globalize_path(GraphicsOptions::USER_PATH);
	print_line(vformat("Graphics options: mirrors %s, resolution %.2f; windows %s, strength %.2f, exact within %.1f m; metal %s, strength %.2f (%s)", options.mirror_reflections ? "on" : "off", options.mirror_resolution, options.window_reflections ? "on" : "off", options.window_strength, options.window_exact_distance, options.metal_reflections ? "on" : "off", options.metal_strength, path));
	for (const String &problem : problems) {
		WARN_PRINT(vformat("%s: %s. The default is used.", path, problem));
	}
}

void GraphicsOptions::use_user_file() {
	if (!FileAccess::exists(USER_PATH)) {
		Ref<FileAccess> file = FileAccess::open(USER_PATH, FileAccess::WRITE);
		if (file.is_null()) {
			WARN_PRINT(vformat("Cannot create %s. The default graphics options are used.", USER_PATH));
			current = GraphicsOptions();
			return;
		}
		file->store_string(default_file());
	}
	_add_missing_sections();
	_load_user_file();
}

void GraphicsOptions::refresh_user_file() {
	if (FileAccess::exists(USER_PATH) && FileAccess::get_modified_time(USER_PATH) != user_file_time) {
		_load_user_file();
	}
}
