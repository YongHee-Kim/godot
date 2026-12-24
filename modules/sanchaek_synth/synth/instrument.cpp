/**************************************************************************/
/*  instrument.cpp                                                        */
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

#include "instrument.h"

#include <algorithm>
#include <cstdlib>

namespace sanchaek_synth {

#define SYNTH_INFO(m_name, m_value, m_min, m_max, m_unit, m_help) { #m_name, m_value, m_min, m_max, m_unit, m_help },
static const ParamInfo BOW_TABLE[] = { BOW_PARAMS(SYNTH_INFO) };
static const ParamInfo STRIKE_TABLE[] = { STRIKE_PARAMS(SYNTH_INFO) };
static const ParamInfo WIND_TABLE[] = { WIND_PARAMS(SYNTH_INFO) };
static const ParamInfo ROOM_TABLE[] = { ROOM_PARAMS(SYNTH_INFO) };
#undef SYNTH_INFO

static_assert(sizeof(BOW_TABLE) / sizeof(ParamInfo) == sizeof(BowParams) / sizeof(float), "Table and struct differ");
static_assert(sizeof(STRIKE_TABLE) / sizeof(ParamInfo) == sizeof(StrikeParams) / sizeof(float), "Table and struct differ");
static_assert(sizeof(WIND_TABLE) / sizeof(ParamInfo) == sizeof(WindParams) / sizeof(float), "Table and struct differ");
static_assert(sizeof(ROOM_TABLE) / sizeof(ParamInfo) == sizeof(RoomParams) / sizeof(float), "Table and struct differ");

const std::vector<Family> &families() {
	static const std::vector<Family> list = {
		{ "bow", "A string kept swinging by a bow, on a wooden body", BOW_TABLE, int(sizeof(BOW_TABLE) / sizeof(ParamInfo)) },
		{ "strike", "Anything struck or plucked that then rings: strings, bars, cups, wood", STRIKE_TABLE, int(sizeof(STRIKE_TABLE) / sizeof(ParamInfo)) },
		{ "wind", "Breath or bellows that keep a pipe, lips or reeds sounding", WIND_TABLE, int(sizeof(WIND_TABLE) / sizeof(ParamInfo)) },
		{ "room", "The room the instruments stand in", ROOM_TABLE, int(sizeof(ROOM_TABLE) / sizeof(ParamInfo)) },
	};
	return list;
}

const Family *find_family(const std::string &p_name) {
	for (const Family &f : families()) {
		if (p_name == f.name) {
			return &f;
		}
	}
	return nullptr;
}

Instrument make_instrument(const std::string &p_family) {
	Instrument i;
	const Family *f = find_family(p_family);
	i.family = f ? p_family : "strike";
	f = find_family(i.family);
	for (int k = 0; k < f->count; k++) {
		i.values.push_back(f->params[k].value);
	}
	return i;
}

bool Instrument::set(const std::string &p_name, float p_value) {
	const size_t slash = p_name.find('/');
	const std::string name = slash == std::string::npos ? p_name : p_name.substr(slash + 1);
	const Family *f = find_family(family);
	for (int k = 0; k < f->count; k++) {
		if (name == f->params[k].name) {
			const float v = std::clamp(p_value, f->params[k].min, f->params[k].max);
			if (slash == std::string::npos) {
				values[k] = v;
			} else {
				techniques[p_name.substr(0, slash)].push_back({ k, v });
			}
			return v == p_value;
		}
	}
	return false;
}

Instrument parse_instrument(const std::string &p_id, const std::string &p_text, std::vector<std::string> &r_errors) {
	std::vector<std::pair<std::string, std::string>> pairs;
	bool resource = false;
	size_t i = 0;
	int line = 0;
	while (i < p_text.size()) {
		size_t e = std::min(p_text.find('\n', i), p_text.size());
		std::string l = p_text.substr(i, e - i);
		line++;
		// A list may go on over several lines.
		while (l.find('(') != std::string::npos && l.find(')') == std::string::npos && e < p_text.size()) {
			const size_t n = std::min(p_text.find('\n', e + 1), p_text.size());
			l += p_text.substr(e + 1, n - e - 1);
			e = n;
			line++;
		}
		i = e + 1;
		if (!l.empty() && l.back() == '\r') {
			l.pop_back();
		}
		if (l.empty() || l[0] == ';') {
			continue;
		}
		if (l[0] == '[') {
			resource = l.compare(0, 9, "[resource") == 0;
			continue;
		}
		const size_t eq = l.find('=');
		if (!resource || eq == std::string::npos) {
			continue;
		}
		std::string k = l.substr(0, eq), v = l.substr(eq + 1);
		while (!k.empty() && k.back() == ' ') {
			k.pop_back();
		}
		while (!v.empty() && v.front() == ' ') {
			v.erase(v.begin());
		}
		pairs.push_back({ k, v });
	}
	auto text = [](const std::string &v) { return v.size() >= 2 && v[0] == '"' ? v.substr(1, v.size() - 2) : v; };
	auto list = [](const std::string &v) {
		std::vector<float> r;
		const char *c = v.c_str() + (v.find('(') == std::string::npos ? 0 : v.find('(') + 1);
		while (*c) {
			char *end;
			const float f = strtof(c, &end);
			if (end == c) {
				c++;
			} else {
				r.push_back(f);
				c = end;
			}
		}
		return r;
	};
	std::string family = "strike";
	for (const auto &p : pairs) {
		if (p.first == "family") {
			family = text(p.second);
			if (!find_family(family)) {
				r_errors.push_back(p_id + ": there is no family \"" + family + "\"");
			}
		}
	}
	Instrument r = make_instrument(family);
	r.id = p_id;
	for (const auto &p : pairs) {
		if (p.first == "family" || p.first == "demo" || p.first == "origin" || p.first == "script" || p.first == "metadata/_custom_type_script") {
			continue;
		} else if (p.first == "title") {
			r.title = text(p.second);
		} else if (p.first == "modes") {
			r.modes = list(p.second);
			if (r.modes.size() % 3) {
				r_errors.push_back(p_id + ": modes must come in threes");
				r.modes.resize(r.modes.size() / 3 * 3);
			}
		} else if (p.first == "strings") {
			r.strings = list(p.second);
		} else if (!r.set(p.first, strtof(p.second.c_str(), nullptr))) {
			r_errors.push_back(p_id + ": \"" + p.first + "\" is unknown or out of its range");
		}
	}
	return r;
}

} // namespace sanchaek_synth
