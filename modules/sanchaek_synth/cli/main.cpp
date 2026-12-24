/**************************************************************************/
/*  main.cpp                                                              */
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

// mmlsynth: turns a sheet into a WAV file without the engine. For tuning instruments and for tests.
#include "../synth/dsp.h"
#include "../synth/renderer.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <map>
#include <sstream>

using namespace sanchaek_synth;

static bool read_file(const std::string &p_path, std::string &r_text) {
	std::ifstream f(p_path, std::ios::binary);
	if (!f) {
		return false;
	}
	std::stringstream s;
	s << f.rdbuf();
	r_text = s.str();
	return true;
}

int main(int argc, char **argv) {
	std::string sheet, out, only, bank = "instruments";
	double from = 0, seconds = 1e9;
	std::vector<std::pair<std::string, float>> sets;
	for (int i = 1; i < argc; i++) {
		const std::string a = argv[i];
		if (a == "-o" && i + 1 < argc) {
			out = argv[++i];
		} else if (a == "--only" && i + 1 < argc) {
			only = argv[++i];
		} else if (a == "--bank" && i + 1 < argc) {
			bank = argv[++i];
		} else if (a == "--seconds" && i + 1 < argc) {
			seconds = atof(argv[++i]);
		} else if (a == "--from" && i + 1 < argc) {
			from = atof(argv[++i]);
		} else if (a == "--set" && i + 1 < argc) { // cello/noise=0.1
			const std::string kv = argv[++i];
			const size_t eq = kv.find('=');
			sets.push_back({ kv.substr(0, eq), float(atof(kv.c_str() + eq + 1)) });
		} else {
			sheet = a;
		}
	}
	if (sheet.empty()) {
		std::cerr << "mmlsynth <sheet.mml> [-o out.wav] [--bank folder] [--only Label] [--from s] [--seconds s] [--set instrument/value=x]\n";
		return 2;
	}
	std::string text;
	if (!read_file(sheet, text)) {
		std::cerr << "Cannot read " << sheet << "\n";
		return 2;
	}
	std::map<std::string, Instrument> loaded;
	std::vector<std::string> errors;
	auto find = [&](const std::string &p_name) -> const Instrument * {
		auto it = loaded.find(p_name);
		if (it == loaded.end()) {
			std::string t;
			if (!read_file(bank + "/" + p_name + ".tres", t)) {
				return nullptr;
			}
			Instrument in = parse_instrument(p_name, t, errors);
			for (auto &s : sets) {
				if (s.first.compare(0, p_name.size() + 1, p_name + "/") == 0) {
					const std::string name = s.first.substr(p_name.size() + 1);
					if (name.compare(0, 6, "modes.") == 0) { // cello/modes.0=3 sets the level of the first one.
						const size_t k = size_t(atoi(name.c_str() + 6)) * 3 + 2;
						if (k < in.modes.size()) {
							in.modes[k] = s.second;
						}
					} else {
						in.set(name, s.second);
					}
				}
			}
			it = loaded.emplace(p_name, in).first;
		}
		return &it->second;
	};
	Renderer r(parse_mml(text), find, 48000, 1, only, from);
	for (const std::string &e : errors) {
		std::cerr << "instrument: " << e << "\n";
	}
	for (const Message &m : r.get_score().messages) {
		std::cerr << sheet << ":" << m.line << ":" << m.column << ": " << m.text << "\n";
	}
	std::vector<float> pcm, l(480), q(480);
	const auto start = std::chrono::steady_clock::now();
	double worst = 0;
	int notes = 0;
	while (!r.is_finished() && r.get_seconds() < from + seconds) {
		const auto a = std::chrono::steady_clock::now();
		r.render(l.data(), q.data(), 480);
		worst = std::max(worst, std::chrono::duration<double>(std::chrono::steady_clock::now() - a).count());
		notes = std::max(notes, r.get_active_notes());
		for (int i = 0; i < 480; i++) {
			pcm.push_back(l[i]);
			pcm.push_back(q[i]);
		}
	}
	const double took = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
	std::printf("%.1f s of sound in %.2f s: %.2f%% of one core, worst 10 ms block %.2f ms, up to %d notes, %zu messages\n",
			r.get_seconds() - from, took, 100 * took / std::max(0.001, r.get_seconds() - from), worst * 1000, notes, r.get_score().messages.size() + errors.size());
	if (!out.empty()) {
		std::ofstream f(out, std::ios::binary);
		const uint32_t bytes = uint32_t(pcm.size() * 4), rate = 48000, byte_rate = rate * 8, fmt = 16, riff = 36 + bytes;
		const uint16_t kind = 3, channels = 2, align = 8, bits = 32;
		f.write("RIFF", 4).write((char *)&riff, 4).write("WAVEfmt ", 8).write((char *)&fmt, 4).write((char *)&kind, 2).write((char *)&channels, 2);
		f.write((char *)&rate, 4).write((char *)&byte_rate, 4).write((char *)&align, 2).write((char *)&bits, 2).write("data", 4).write((char *)&bytes, 4);
		f.write((char *)pcm.data(), bytes);
	}
	return errors.empty() ? 0 : 1;
}
