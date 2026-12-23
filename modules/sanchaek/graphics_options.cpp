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
				if (value.get_type() == Variant::BOOL) {
					options.mirror_reflections = value;
				} else {
					r_problems.push_back(vformat("%s must be true or false", name));
				}
			} else if (name == "mirrors/resolution") {
				const bool number = value.get_type() == Variant::FLOAT || value.get_type() == Variant::INT;
				if (number && double(value) >= MIN_MIRROR_RESOLUTION && double(value) <= 1.0) {
					options.mirror_resolution = value;
				} else {
					r_problems.push_back(vformat("%s must be a number from %.2f to 1.0", name, MIN_MIRROR_RESOLUTION));
				}
			} else {
				r_problems.push_back(vformat("%s is not an option", name));
			}
		}
	}
	r_options = options;
	return OK;
}

String GraphicsOptions::default_file() {
	return "; Graphics options. A change counts when the game starts, or when you switch back to its window.\n"
		   "; Delete this file to get the defaults back.\n"
		   "\n"
		   "[mirrors]\n"
		   "\n"
		   "; true: mirrors reflect the room. false: they show plain glass, which costs nothing.\n"
		   "reflections=true\n"
		   "\n"
		   "; Sharpness of the reflections, from 0.25 to 1.0. Less is cheaper.\n"
		   "resolution=1.0\n";
}

static void _load_user_file() {
	user_file_time = FileAccess::get_modified_time(GraphicsOptions::USER_PATH);
	Vector<String> problems;
	GraphicsOptions options;
	GraphicsOptions::load(GraphicsOptions::USER_PATH, options, problems);
	GraphicsOptions::current = options;

	const String path = ProjectSettings::get_singleton()->globalize_path(GraphicsOptions::USER_PATH);
	print_line(vformat("Graphics options: mirror reflections %s, resolution %.2f (%s)", options.mirror_reflections ? "on" : "off", options.mirror_resolution, path));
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
	_load_user_file();
}

void GraphicsOptions::refresh_user_file() {
	if (FileAccess::exists(USER_PATH) && FileAccess::get_modified_time(USER_PATH) != user_file_time) {
		_load_user_file();
	}
}
