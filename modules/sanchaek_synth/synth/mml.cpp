/**************************************************************************/
/*  mml.cpp                                                               */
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

#include "score.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <map>

namespace sanchaek_synth {

static const ControlInfo CONTROLS[CTL_MAX] = {
	{ "loud", 0, 15, "Loudness; the same as V" },
	{ "vib", 0, 200, "Vibrato width in cents, each way" },
	{ "rate", 0.1f, 14, "Vibrato speed in Hz" },
	{ "tone", -1, 1, "Dark to bright" },
	{ "air", 0, 4, "Bow, breath or key noise compared with normal" },
	{ "bend", -2400, 2400, "Pitch offset in cents" },
	{ "ped", 0, 1, "Sustain pedal" },
	{ "bite", 0, 2, "Softness or hardness of attacks" },
	{ "late", -500, 500, "Milliseconds behind the beat" },
	{ "len", 5, 200, "Percent of the written length that sounds" },
	{ "roll", -500, 500, "Milliseconds between the notes of a chord" },
};

const ControlInfo &control_info(int p_control) {
	return CONTROLS[p_control];
}

float Curve::eval(double p_at, float p_default) const {
	if (points.empty() || p_at < points.front().at) {
		return p_default;
	}
	size_t lo = 0, hi = points.size();
	while (hi - lo > 1) {
		const size_t mid = (lo + hi) / 2;
		(points[mid].at <= p_at ? lo : hi) = mid;
	}
	const float from = std::isnan(points[lo].value) ? p_default : points[lo].value;
	if (hi == points.size() || !points[hi].glide) {
		return from;
	}
	const float to = std::isnan(points[hi].value) ? p_default : points[hi].value;
	const double span = points[hi].at - points[lo].at;
	return span <= 0 ? to : from + (to - from) * float((p_at - points[lo].at) / span);
}

void Curve::add(double p_at, float p_value, bool p_glide) {
	points.push_back({ p_at, p_value, p_glide });
}

const GroupOption *Group::find_option(const char *p_name) const {
	for (const GroupOption &o : options) {
		if (o.name == p_name) {
			return &o;
		}
	}
	return nullptr;
}

float Group::option(const char *p_name, float p_default) const {
	const GroupOption *o = find_option(p_name);
	return o ? float(atof(o->value.c_str())) : p_default;
}

std::string Group::option_text(const char *p_name, const char *p_default) const {
	const GroupOption *o = find_option(p_name);
	return o ? o->value : p_default;
}

double Score::seconds_at(double p_beat) const {
	const TempoPoint *before = nullptr, *after = nullptr;
	for (const TempoPoint &t : tempo) {
		if (t.beat <= p_beat) {
			before = &t;
		} else {
			after = &t;
			break;
		}
	}
	if (!before) {
		return p_beat * 0.5;
	}
	const double d = p_beat - before->beat;
	if (after && after->glide && after->bpm != before->bpm) {
		// The speed changes evenly from beat to beat.
		const double k = (after->bpm - before->bpm) / (after->beat - before->beat);
		return before->seconds + 60.0 / k * std::log((before->bpm + k * d) / before->bpm);
	}
	return before->seconds + d * 60.0 / before->bpm;
}

int Score::find_group(const char *p_label) const {
	for (size_t i = 0; i < groups.size(); i++) {
		if (groups[i].label == p_label) {
			return int(i);
		}
	}
	return -1;
}

namespace {

// What a label may set. The engine reads loop and vary, the renderer the others.
const char *const OPTIONS[] = { "instrument", "gain", "pan", "send", "room", "room_db", "meter", "loop", "vary" };

// Loops in loops soon ask for billions of notes. Ten minutes of dense music need about a tenth of this.
const int MOST_SIGNS = 500000;

struct Reader {
	const std::string &src;
	Score &score;
	std::map<std::string, std::pair<size_t, size_t>> macros; // Where the music of each begins and ends in the sheet.
	double longest = 0; // Beats in the longest part
	double meter = 0; // Beats in a bar; 0 switches the bar check off.

	struct State {
		double beat = 0;
		int octave = 4;
		double length = 1; // Beats.
		bool pending_and = false; // An & waits for the next note.
		bool pending_slide = false;
		float slide_ms = -1;
		int technique = 0;
		double bar_start = 0;
		int bar = 1;
		int last_first = -1; // First note of the last note or chord.
		std::vector<Note> grace;
		struct Shape {
			int control;
			std::vector<float> values;
		};
		std::vector<Shape> shapes; // Curves that the next note will carry.
		int depth = 0;
		int signs = 0; // Read so far, again in each pass of a loop.
		bool too_long = false;
	};

	void message(const std::string &p_text, size_t p_at, const std::string &p_what) {
		if (score.messages.size() < 200) {
			const Place at = place(p_text, p_at);
			score.messages.push_back({ at.line, at.column, p_what });
		}
	}

	static Place place(const std::string &p_text, size_t p_at) {
		const size_t nl = p_at ? p_text.rfind('\n', p_at - 1) : std::string::npos;
		return { 1 + int(std::count(p_text.begin(), p_text.begin() + p_at, '\n')), int(p_at - (nl == std::string::npos ? 0 : nl + 1)) + 1 };
	}

	static bool digit(char c) { return c >= '0' && c <= '9'; }
	static char lower(char c) { return c >= 'A' && c <= 'Z' ? char(c + 32) : c; }
	static bool letter(char c) { return lower(c) >= 'a' && lower(c) <= 'z'; }

	static bool number(const std::string &t, size_t &i, size_t end, double &r) {
		size_t j = i;
		if (j < end && (t[j] == '-' || t[j] == '+')) {
			j++;
		}
		const size_t first = j;
		while (j < end && (digit(t[j]) || (t[j] == '.' && j + 1 < end && digit(t[j + 1])))) {
			j++;
		}
		if (j == first) {
			return false;
		}
		r = atof(t.substr(i, j - i).c_str());
		i = j;
		return true;
	}

	static std::string word(const std::string &t, size_t &i, size_t end) {
		std::string w;
		while (i < end && (letter(t[i]) || digit(t[i]) || t[i] == '_')) {
			w += lower(t[i++]);
		}
		return w;
	}

	// An optional length such as 8, 4. or 2^8 (a half and an eighth). One beat is a quarter note.
	static double length(const std::string &t, size_t &i, size_t end, double p_default) {
		double beats = one_length(t, i, end, p_default);
		while (i < end && t[i] == '^') {
			i++;
			beats += one_length(t, i, end, p_default);
		}
		return beats;
	}

	static double one_length(const std::string &t, size_t &i, size_t end, double p_default) {
		double beats = p_default, n;
		if (i < end && digit(t[i])) {
			size_t j = i;
			while (j < end && digit(t[j])) {
				j++;
			}
			n = atof(t.substr(i, j - i).c_str());
			i = j;
			if (n > 0) {
				beats = 4.0 / n;
			}
		}
		if (i < end && t[i] == '.') {
			beats *= 1.5;
			while (i < end && t[i] == '.') {
				i++;
			}
		}
		return beats;
	}

	bool pitch(const std::string &t, size_t &i, size_t end, State &s, float &r) {
		static const int STEP[7] = { 9, 11, 0, 2, 4, 5, 7 };
		const char c = lower(t[i]);
		if (c < 'a' || c > 'g') {
			return false;
		}
		int p = 12 * (s.octave + 1) + STEP[c - 'a'];
		i++;
		while (i < end && (t[i] == '+' || t[i] == '#' || t[i] == '-')) {
			p += t[i++] == '-' ? -1 : 1;
		}
		r = float(p);
		return true;
	}

	uint32_t marks(const std::string &t, size_t &i, size_t end) {
		uint32_t f = 0;
		for (; i < end; i++) {
			if (t[i] == '!') {
				f |= NOTE_ACCENT;
			} else if (t[i] == '\'') {
				f |= NOTE_STACCATO;
			} else if (t[i] == '_') {
				f |= NOTE_TENUTO;
			} else {
				break;
			}
		}
		return f;
	}

	// A list such as (3 9 6): the values are spread evenly over the next note.
	bool shape(const std::string &t, size_t &i, size_t end, State &s, int p_control) {
		const size_t at = i, z = closing(t, i, end, '(', ')');
		State::Shape shape{ p_control, {} };
		for (i++; z != std::string::npos && i < z;) {
			double v;
			if (number(t, i, z, v)) {
				shape.values.push_back(float(std::clamp(v, double(CONTROLS[p_control].min), double(CONTROLS[p_control].max))));
			} else {
				i++;
			}
		}
		i = z == std::string::npos ? end : z + 1;
		if (shape.values.empty()) {
			message(t, at, "A curve needs numbers between ( and )");
			return false;
		}
		s.shapes.push_back(shape);
		return true;
	}

	void add_notes(Part &p, State &s, const std::vector<float> &pitches, double beats, uint32_t flags) {
		for (const State::Shape &c : s.shapes) {
			const size_t n = c.values.size();
			for (size_t k = 0; k < n; k++) {
				p.controls[c.control].add(s.beat + (n > 1 ? beats * k / (n - 1) : 0), c.values[k], k > 0);
			}
		}
		s.shapes.clear();
		// A tie: the same pitches again after &.
		if (s.pending_and && !s.pending_slide && s.last_first >= 0 && p.notes.size() - s.last_first == pitches.size() && s.grace.empty()) {
			bool same = true;
			for (size_t k = 0; k < pitches.size(); k++) {
				same = same && p.notes[s.last_first + k].pitch == pitches[k];
			}
			if (same) {
				for (size_t k = 0; k < pitches.size(); k++) {
					p.notes[s.last_first + k].beats += beats;
					p.notes[s.last_first + k].flags |= flags & (NOTE_STACCATO | NOTE_TENUTO);
				}
				s.beat += beats;
				s.pending_and = false;
				return;
			}
		}
		if (s.pending_and) {
			flags |= NOTE_SLUR;
		}
		if (s.pending_slide) {
			flags |= NOTE_SLIDE;
		}
		for (Note &g : s.grace) {
			g.beat = s.beat;
			g.technique = s.technique;
			p.notes.push_back(g);
			flags |= NOTE_SLUR;
		}
		s.grace.clear();
		s.last_first = int(p.notes.size());
		for (size_t k = 0; k < pitches.size(); k++) {
			Note n;
			n.beat = s.beat;
			n.beats = beats;
			n.pitch = pitches[k];
			n.flags = flags;
			n.slide_seconds = s.pending_slide && s.slide_ms >= 0 ? s.slide_ms * 0.001f : -1;
			n.chord_index = int(k);
			n.chord_size = int(pitches.size());
			n.technique = s.technique;
			p.notes.push_back(n);
		}
		s.beat += beats;
		s.pending_and = s.pending_slide = false;
		s.slide_ms = -1;
	}

	static size_t closing(const std::string &t, size_t i, size_t end, char open, char close) {
		int depth = 0;
		for (; i < end; i++) {
			if (t[i] == open) {
				depth++;
			} else if (t[i] == close && --depth == 0) {
				return i;
			}
		}
		return std::string::npos;
	}

	void part(const std::string &t, size_t i, size_t end, Part &p, State &s) {
		if (++s.depth > 12) {
			message(t, i, "Loops or macros are nested too deeply");
			s.depth--;
			return;
		}
		s.signs++;
		while (i < end) {
			const size_t at = i;
			if (++s.signs > MOST_SIGNS) {
				if (!s.too_long) {
					message(t, at, "The part is too long. It ends here");
				}
				s.too_long = true;
				break;
			}
			const char c = lower(t[i]);
			double v;
			if (c == ' ' || c == '\t' || c == '\n' || c == '\r') {
				i++;
			} else if (c >= 'a' && c <= 'g') {
				float pi;
				pitch(t, i, end, s, pi);
				const double b = length(t, i, end, s.length);
				add_notes(p, s, { pi }, b, marks(t, i, end));
			} else if (c == 'n') {
				i++;
				size_t j = i;
				while (j < end && digit(t[j])) {
					j++;
				}
				const float pi = float(atof(t.substr(i, j - i).c_str()));
				i = j;
				add_notes(p, s, { pi }, s.length, marks(t, i, end));
			} else if (c == 'r') {
				i++;
				s.beat += length(t, i, end, s.length);
				s.pending_and = s.pending_slide = false;
			} else if (c == 'l') {
				i++;
				s.length = length(t, i, end, s.length);
			} else if (c == 'o') {
				i++;
				if (number(t, i, end, v)) {
					s.octave = std::clamp(int(v), 0, 9);
				}
			} else if (c == '>') {
				i++;
				s.octave = std::min(s.octave + 1, 9);
			} else if (c == '<') {
				i++;
				s.octave = std::max(s.octave - 1, 0);
			} else if (c == 'v' || c == 't') {
				i++;
				if (c == 'v' && i < end && t[i] == '(') {
					shape(t, i, end, s, CTL_LOUD);
					continue;
				}
				const bool glide = i < end && t[i] == '~';
				if (glide) {
					i++;
				}
				if (!number(t, i, end, v)) {
					message(t, at, std::string("A number is missing after ") + char(c - 32));
				} else if (c == 'v') {
					p.controls[CTL_LOUD].add(s.beat, float(std::clamp(v, 0.0, 15.0)), glide);
				} else {
					score.tempo.push_back({ s.beat, std::clamp(v, 10.0, 400.0), glide, 0 });
				}
			} else if (c == '&') {
				i++;
				s.pending_and = true;
			} else if (c == '~') {
				i++;
				s.pending_slide = true;
				size_t j = i;
				while (j < end && digit(t[j])) {
					j++;
				}
				if (j > i) {
					s.slide_ms = float(atof(t.substr(i, j - i).c_str()));
				}
				i = j;
			} else if (c == '*') { // The pedal is lifted with the new harmony and pressed again before its first note is let go.
				i++;
				p.controls[CTL_PEDAL].add(s.beat, 0, false);
				p.controls[CTL_PEDAL].add(s.beat + 0.2, 1, false);
			} else if (c == '|') {
				i++;
				if (meter > 0) {
					const double got = s.beat - s.bar_start;
					if (std::fabs(got - meter) > 1e-4 && got > 1e-4) {
						char text[96];
						snprintf(text, sizeof(text), "Bar %d has %g beats instead of %g", s.bar, got, meter);
						message(t, at, text);
					}
					if (got > 1e-4) {
						s.bar++;
					}
					s.bar_start = s.beat;
				}
			} else if (c == '{') { // Chord
				const size_t z = closing(t, i, end, '{', '}');
				if (z == std::string::npos) {
					message(t, at, "A chord is missing its }");
					break;
				}
				std::vector<float> ps;
				const int octave = s.octave;
				for (i++; i < z;) {
					float pi;
					if (pitch(t, i, z, s, pi)) {
						ps.push_back(pi);
					} else {
						s.octave += t[i] == '>' ? 1 : (t[i] == '<' ? -1 : 0);
						i++;
					}
				}
				s.octave = octave;
				i = z + 1;
				const double b = length(t, i, end, s.length);
				const uint32_t f = marks(t, i, end);
				if (!ps.empty()) {
					add_notes(p, s, ps, b, f);
				}
			} else if (c == '(') { // Grace notes
				const size_t z = closing(t, i, end, '(', ')');
				if (z == std::string::npos) {
					message(t, at, "Grace notes are missing their )");
					break;
				}
				const int octave = s.octave;
				for (i++; i < z;) {
					float pi;
					if (pitch(t, i, z, s, pi)) {
						Note g;
						g.pitch = pi;
						g.flags = NOTE_GRACE | (s.grace.empty() ? 0 : NOTE_SLUR);
						s.grace.push_back(g);
					} else {
						s.octave += t[i] == '>' ? 1 : (t[i] == '<' ? -1 : 0);
						i++;
					}
				}
				s.octave = octave;
				i = z + 1;
			} else if (c == '[') { // Loop
				const size_t z = closing(t, i, end, '[', ']');
				if (z == std::string::npos) {
					message(t, at, "A loop is missing its ]");
					break;
				}
				size_t j = z + 1;
				int times = 2;
				if (j < end && digit(t[j])) {
					times = 0;
					while (j < end && digit(t[j])) {
						times = std::min(times * 10 + (t[j++] - '0'), 999);
					}
				}
				for (int k = 0; k < times; k++) {
					part(t, i + 1, z, p, s);
				}
				i = j;
			} else if (c == '$') { // Macro
				i++;
				const std::string name = word(t, i, end);
				size_t j = i;
				while (j < end && (t[j] == ' ' || t[j] == '\n' || t[j] == '\r' || t[j] == '\t')) {
					j++;
				}
				if (j < end && t[j] == '=') {
					j = t.find('{', j);
					const size_t z = j == std::string::npos ? j : closing(t, j, end, '{', '}');
					if (z == std::string::npos) {
						message(t, at, "Macro $" + name + " is missing its { }");
						break;
					}
					macros[name] = { j + 1, z };
					i = z + 1;
				} else if (macros.count(name)) {
					const std::pair<size_t, size_t> body = macros[name];
					part(t, body.first, body.second, p, s);
				} else {
					message(t, at, "There is no macro $" + name);
				}
			} else if (c == '@') {
				i++;
				const std::string name = word(t, i, end);
				const bool set = i < end && t[i] == '=', glide = i < end && t[i] == '~';
				int k = 0;
				while (k < CTL_MAX && name != CONTROLS[k].name) {
					k++;
				}
				if (k < CTL_MAX && i < end && t[i] == '(') {
					shape(t, i, end, s, k);
				} else if (set || glide) {
					i++;
					if (i + 3 < end + 1 && t.compare(i, 4, "auto") == 0) {
						i += 4;
						v = NAN;
					} else if (!number(t, i, end, v)) {
						message(t, at, "@" + name + " needs a number or auto");
						continue;
					}
					if (k == CTL_MAX) {
						message(t, at, "There is no control @" + name);
						continue;
					}
					if (!std::isnan(v) && (v < CONTROLS[k].min || v > CONTROLS[k].max)) {
						message(t, at, "@" + name + " is out of its range");
						v = std::clamp(v, double(CONTROLS[k].min), double(CONTROLS[k].max));
					}
					p.controls[k].add(s.beat, float(v), glide);
				} else { // A technique from the instrument's file. @plain goes back to normal.
					const std::string tech = name == "plain" ? "" : name;
					auto it = std::find(p.techniques.begin(), p.techniques.end(), tech);
					s.technique = int(it - p.techniques.begin());
					if (it == p.techniques.end()) {
						p.techniques.push_back(tech);
						p.technique_places.push_back(place(t, at));
					}
				}
			} else {
				message(t, at, std::string("Unknown sign '") + t[i] + "'");
				i++;
			}
		}
		s.depth--;
	}

	static std::string trim(const std::string &p) {
		const size_t a = p.find_first_not_of(" \t\r\n"), b = p.find_last_not_of(" \t\r\n");
		return a == std::string::npos ? "" : p.substr(a, b - a + 1);
	}

	void read() {
		// Comments become spaces, so that lines and columns stay right.
		std::string &t = const_cast<std::string &>(src);
		for (size_t i = 0; i + 1 < t.size(); i++) {
			if (t[i] == '/' && t[i + 1] == '/') {
				while (i < t.size() && t[i] != '\n') {
					t[i++] = ' ';
				}
			} else if (t[i] == '/' && t[i + 1] == '*') {
				const size_t z = t.find("*/", i + 2);
				const size_t e = z == std::string::npos ? t.size() : z + 2;
				for (; i < e; i++) {
					t[i] = t[i] == '\n' ? '\n' : ' ';
				}
				i--;
			}
		}
		size_t i = 0;
		bool labelled = false;
		while (i < t.size()) {
			const char c = t[i];
			if (c == '[') { // [Label: name=value ...]
				const size_t z = t.find(']', i);
				if (z == std::string::npos) {
					message(t, i, "A label is missing its ]");
					return;
				}
				Group g;
				const std::string head = t.substr(i + 1, z - i - 1);
				const size_t colon = head.find(':');
				g.label = trim(head.substr(0, colon));
				g.place = place(t, i);
				size_t j = colon == std::string::npos ? head.size() : colon + 1;
				while (j < head.size()) {
					while (j < head.size() && (head[j] == ' ' || head[j] == '\n' || head[j] == '\t' || head[j] == '\r')) {
						j++;
					}
					const size_t a = j;
					while (j < head.size() && head[j] != ' ' && head[j] != '\n' && head[j] != '\t' && head[j] != '\r') {
						j++;
					}
					const std::string kv = head.substr(a, j - a);
					const size_t eq = kv.find('=');
					if (!kv.empty() && std::find(std::begin(OPTIONS), std::end(OPTIONS), kv.substr(0, eq)) == std::end(OPTIONS)) {
						message(t, i + 1 + a, "There is no option \"" + kv.substr(0, eq) + "\"");
					} else if (!kv.empty() && eq == std::string::npos) {
						message(t, i + 1 + a, "The option \"" + kv + "\" needs a value, such as " + kv + "=1");
					}
					if (eq != std::string::npos) {
						g.options.push_back({ kv.substr(0, eq), kv.substr(eq + 1), place(t, i + 1 + a) });
						if (kv.compare(0, eq, "meter") == 0) {
							const double a_ = atof(kv.c_str() + eq + 1);
							const size_t sl = kv.find('/', eq);
							const double b_ = sl == std::string::npos ? 4 : atof(kv.c_str() + sl + 1);
							meter = b_ > 0 ? a_ * 4 / b_ : 0;
						}
					}
				}
				score.groups.push_back(g);
				labelled = true;
				i = z + 1;
			} else if ((c == 'M' || c == 'm') && i + 3 < t.size() && t[i + 3] == '@') {
				if (!labelled) {
					Group g;
					g.place = place(t, i);
					score.groups.push_back(g);
				}
				const size_t z = std::min(t.find(';', i), t.size());
				size_t a = i + 4;
				while (a <= z) {
					size_t b = std::min(t.find(',', a), z);
					Part p;
					p.group = int(score.groups.size()) - 1;
					State s;
					part(t, a, b, p, s);
					if (s.pending_and || !s.grace.empty()) {
						message(t, b ? b - 1 : 0, "The part ends in the middle of a slur or a grace note");
					}
					longest = std::max(longest, s.beat);
					score.parts.push_back(std::move(p));
					a = b + 1;
				}
				i = z + 1;
				labelled = false;
			} else if (c == ' ' || c == '\t' || c == '\n' || c == '\r') {
				i++;
			} else {
				message(t, i, "Music must stand between MML@ and ;");
				const size_t nl = t.find('\n', i);
				i = nl == std::string::npos ? t.size() : nl;
			}
		}
	}
};

} // namespace

Score parse_mml(const std::string &p_text) {
	Score score;
	std::string text = p_text;
	Reader reader{ text, score };
	reader.read();

	std::stable_sort(score.tempo.begin(), score.tempo.end(), [](const TempoPoint &a, const TempoPoint &b) { return a.beat < b.beat; });
	if (score.tempo.empty() || score.tempo.front().beat > 0) {
		score.tempo.insert(score.tempo.begin(), TempoPoint());
	}
	for (size_t i = 1; i < score.tempo.size(); i++) {
		TempoPoint &b = score.tempo[i];
		const TempoPoint &a = score.tempo[i - 1];
		const double d = b.beat - a.beat;
		b.seconds = a.seconds + (b.glide && b.bpm != a.bpm && d > 0 ? 60.0 * d / (b.bpm - a.bpm) * std::log(b.bpm / a.bpm) : d * 60.0 / a.bpm);
	}

	score.written = score.seconds_at(reader.longest);
	for (Part &p : score.parts) {
		for (size_t i = 0; i < p.notes.size(); i++) {
			Note &n = p.notes[i];
			const float late = p.controls[CTL_LATE].eval(n.beat, 0) * 0.001f;
			const float roll = p.controls[CTL_ROLL].eval(n.beat, 0) * 0.001f;
			n.start = score.seconds_at(n.beat) + late + (roll >= 0 ? n.chord_index * roll : (n.chord_size - 1 - n.chord_index) * -roll);
			n.start = std::max(n.start, 0.0);
			const double written_end = score.seconds_at(n.beat + n.beats);
			double share = p.controls[CTL_LEN].eval(n.beat, 100) * 0.01;
			if (n.flags & NOTE_STACCATO) {
				share *= 0.5;
			}
			n.end = n.start + std::max(0.02, (written_end - score.seconds_at(n.beat)) * share);
			score.length = std::max(score.length, n.end);
		}
		// Grace notes come before the beat and lead into their note.
		for (size_t i = p.notes.size(); i-- > 0;) {
			if (p.notes[i].flags & NOTE_GRACE) {
				p.notes[i].end = p.notes[i + 1].start;
				p.notes[i].start = std::max(0.0, p.notes[i].end - 0.075);
			}
		}
		// Joined notes meet exactly, whatever @late says.
		for (size_t i = 0; i + 1 < p.notes.size(); i++) {
			Note &a = p.notes[i];
			const Note &b = p.notes[i + 1];
			if (a.chord_size == 1 && b.chord_size == 1 && (std::fabs(b.beat - (a.beat + a.beats)) < 1e-6 || (b.flags & NOTE_GRACE)) && !(a.flags & NOTE_STACCATO) && std::fabs(a.end - b.start) < 0.6 && p.controls[CTL_LEN].eval(a.beat, 100) >= 100) {
				a.end = std::max(b.start, a.start + 0.01);
			}
		}
		for (Curve &c : p.controls) {
			std::stable_sort(c.points.begin(), c.points.end(), [](const CurvePoint &a, const CurvePoint &b) { return a.at < b.at; });
			for (CurvePoint &q : c.points) {
				q.at = score.seconds_at(q.at);
			}
		}
	}
	return score;
}

} // namespace sanchaek_synth
