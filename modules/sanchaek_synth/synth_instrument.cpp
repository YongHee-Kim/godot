/**************************************************************************/
/*  synth_instrument.cpp                                                  */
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

#include "synth_instrument.h"

#include "core/object/class_db.h"

using namespace sanchaek_synth;

static std::string to_std(const String &p_text) {
	const CharString u = p_text.utf8();
	return std::string(u.get_data(), u.length());
}

static int param_index(const Family *p_family, const std::string &p_name) {
	for (int i = 0; i < p_family->count; i++) {
		if (p_name == p_family->params[i].name) {
			return i;
		}
	}
	return -1;
}

const ParamInfo *SynthInstrument::find_param(const String &p_family, const String &p_name) {
	const Family *f = find_family(to_std(p_family));
	const int i = f ? param_index(f, to_std(p_name)) : -1;
	return i < 0 ? nullptr : &f->params[i];
}

void SynthInstrument::set_family(const String &p_family) {
	const std::string key = to_std(p_family);
	if (key.empty()) {
		return;
	}
	ERR_FAIL_NULL_MSG(find_family(key), vformat("There is no instrument family \"%s\".", p_family));
	if (has_family && key == data.family) {
		return;
	}
	has_family = true;
	Instrument n = make_instrument(key);
	n.title = data.title;
	n.modes = data.modes;
	n.strings = data.strings;
	data = n;
	notify_property_list_changed();
	emit_changed();
}

String SynthInstrument::get_family() const {
	return has_family ? String::utf8(data.family.c_str()) : String();
}

void SynthInstrument::set_title(const String &p_title) {
	data.title = to_std(p_title);
	emit_changed();
}

String SynthInstrument::get_title() const {
	return String::utf8(data.title.c_str());
}

void SynthInstrument::set_demo(const String &p_mml) {
	demo = p_mml;
}

String SynthInstrument::get_demo() const {
	return demo;
}

static std::vector<float> to_vector(const PackedFloat32Array &p_array) {
	return std::vector<float>(p_array.ptr(), p_array.ptr() + p_array.size());
}

static PackedFloat32Array to_array(const std::vector<float> &p_vector) {
	PackedFloat32Array a;
	a.resize(p_vector.size());
	for (size_t i = 0; i < p_vector.size(); i++) {
		a.write[i] = p_vector[i];
	}
	return a;
}

void SynthInstrument::set_modes(const PackedFloat32Array &p_modes) {
	data.modes = to_vector(p_modes);
	data.modes.resize(data.modes.size() / 3 * 3);
	emit_changed();
}

PackedFloat32Array SynthInstrument::get_modes() const {
	return to_array(data.modes);
}

void SynthInstrument::set_strings(const PackedFloat32Array &p_strings) {
	data.strings = to_vector(p_strings);
	emit_changed();
}

PackedFloat32Array SynthInstrument::get_strings() const {
	return to_array(data.strings);
}

PackedStringArray SynthInstrument::get_techniques() const {
	PackedStringArray r;
	for (const auto &t : data.techniques) {
		r.push_back(String::utf8(t.first.c_str()));
	}
	return r;
}

bool SynthInstrument::_set(const StringName &p_name, const Variant &p_value) {
	if (!has_family) {
		return false;
	}
	const std::string key = to_std(p_name);
	const size_t slash = key.find('/');
	const Family *f = find_family(data.family);
	const int i = param_index(f, slash == std::string::npos ? key : key.substr(slash + 1));
	if (i < 0) {
		return false;
	}
	const float v = CLAMP(float(p_value), f->params[i].min, f->params[i].max);
	if (slash == std::string::npos) {
		data.values[i] = v;
	} else {
		std::vector<std::pair<int, float>> &list = data.techniques[key.substr(0, slash)];
		bool found = false;
		for (std::pair<int, float> &o : list) {
			if (o.first == i) {
				o.second = v;
				found = true;
			}
		}
		if (!found) {
			list.push_back({ i, v });
		}
	}
	emit_changed();
	return true;
}

bool SynthInstrument::_get(const StringName &p_name, Variant &r_ret) const {
	if (!has_family) {
		return false;
	}
	const std::string key = to_std(p_name);
	const size_t slash = key.find('/');
	const int i = param_index(find_family(data.family), slash == std::string::npos ? key : key.substr(slash + 1));
	if (i < 0) {
		return false;
	}
	if (slash == std::string::npos) {
		r_ret = data.values[i];
		return true;
	}
	const auto t = data.techniques.find(key.substr(0, slash));
	if (t != data.techniques.end()) {
		for (const std::pair<int, float> &o : t->second) {
			if (o.first == i) {
				r_ret = o.second;
				return true;
			}
		}
	}
	return false;
}

static PropertyInfo describe(const ParamInfo &p, const String &p_name, bool p_store) {
	// A slider that is as fine as the range is narrow. Hertz and long times need more room at the low end.
	const float span = p.max - p.min;
	const float step = span >= 1000 ? 1 : (span >= 20 ? 0.1f : (span >= 2 ? 0.01f : (span >= 0.2f ? 0.001f : 0.0001f)));
	String hint = vformat("%s,%s,%s", p.min, p.max, step);
	if (p.min > 0 && p.max / p.min >= 30) {
		hint += ",exp";
	}
	if (p.unit[0]) {
		hint += String(",suffix:") + p.unit;
	}
	return PropertyInfo(Variant::FLOAT, p_name, PROPERTY_HINT_RANGE, hint, p_store ? PROPERTY_USAGE_DEFAULT : PROPERTY_USAGE_EDITOR);
}

void SynthInstrument::_get_property_list(List<PropertyInfo> *p_list) const {
	if (!has_family) {
		return;
	}
	const Family *f = find_family(data.family);
	for (int i = 0; i < f->count; i++) {
		// Values at their default aren't written to the file.
		p_list->push_back(describe(f->params[i], f->params[i].name, data.values[i] != f->params[i].value));
	}
	for (const auto &t : data.techniques) {
		for (const std::pair<int, float> &o : t.second) {
			p_list->push_back(describe(f->params[o.first], String::utf8(t.first.c_str()) + "/" + f->params[o.first].name, true));
		}
	}
}

bool SynthInstrument::_property_can_revert(const StringName &p_name) const {
	Variant now, before;
	return _get(p_name, now) && _property_get_revert(p_name, before) && now != before;
}

bool SynthInstrument::_property_get_revert(const StringName &p_name, Variant &r_property) const {
	if (!has_family) {
		return false;
	}
	const std::string key = to_std(p_name);
	const size_t slash = key.find('/');
	const Family *f = find_family(data.family);
	const int i = param_index(f, slash == std::string::npos ? key : key.substr(slash + 1));
	if (i < 0) {
		return false;
	}
	r_property = slash == std::string::npos ? f->params[i].value : data.values[i];
	return true;
}

void SynthInstrument::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_family", "family"), &SynthInstrument::set_family);
	ClassDB::bind_method(D_METHOD("get_family"), &SynthInstrument::get_family);
	ClassDB::bind_method(D_METHOD("set_title", "title"), &SynthInstrument::set_title);
	ClassDB::bind_method(D_METHOD("get_title"), &SynthInstrument::get_title);
	ClassDB::bind_method(D_METHOD("set_demo", "mml"), &SynthInstrument::set_demo);
	ClassDB::bind_method(D_METHOD("get_demo"), &SynthInstrument::get_demo);
	ClassDB::bind_method(D_METHOD("set_origin", "origin"), &SynthInstrument::set_origin);
	ClassDB::bind_method(D_METHOD("get_origin"), &SynthInstrument::get_origin);
	ClassDB::bind_method(D_METHOD("set_modes", "modes"), &SynthInstrument::set_modes);
	ClassDB::bind_method(D_METHOD("get_modes"), &SynthInstrument::get_modes);
	ClassDB::bind_method(D_METHOD("set_strings", "strings"), &SynthInstrument::set_strings);
	ClassDB::bind_method(D_METHOD("get_strings"), &SynthInstrument::get_strings);
	ClassDB::bind_method(D_METHOD("get_techniques"), &SynthInstrument::get_techniques);

	String names;
	for (const Family &f : families()) {
		names += (names.is_empty() ? "" : ",") + String(f.name);
	}
	// The family comes first: it decides which other values a file may hold.
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "family", PROPERTY_HINT_ENUM, names), "set_family", "get_family");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "title"), "set_title", "get_title");
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "origin", PROPERTY_HINT_MULTILINE_TEXT), "set_origin", "get_origin");
	// The Inspector shows it as the line above the Play button.
	ADD_PROPERTY(PropertyInfo(Variant::STRING, "demo", PROPERTY_HINT_NONE, "", PROPERTY_USAGE_NO_EDITOR), "set_demo", "get_demo");
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_FLOAT32_ARRAY, "modes"), "set_modes", "get_modes");
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_FLOAT32_ARRAY, "strings"), "set_strings", "get_strings");
}
