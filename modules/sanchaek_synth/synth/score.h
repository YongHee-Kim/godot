/**************************************************************************/
/*  score.h                                                               */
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

// The performance a sheet describes: notes, tempo and control curves. No engine types.
#pragma once

#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace sanchaek_synth {

// Continuous controls a sheet can write as `@name=value` (jump) or `@name~value` (arrive gradually).
enum Control {
	CTL_LOUD, // V, 0 to 15
	CTL_VIB, // Vibrato width in cents, each way
	CTL_RATE, // Vibrato speed in Hz
	CTL_TONE, // Brightness, -1 to 1
	CTL_AIR, // Share of the instrument's own noise, 0 to 4
	CTL_BEND, // Pitch offset in cents
	CTL_PEDAL, // Sustain pedal, 0 to 1
	CTL_BITE, // Hardness of attacks, 0 to 2
	CTL_LATE, // Milliseconds after the beat, per note
	CTL_LEN, // Share of the written length that sounds, per note, in percent
	CTL_ROLL, // Milliseconds between the notes of a chord
	CTL_MAX
};

struct ControlInfo {
	const char *name;
	float min, max;
	const char *help;
};
const ControlInfo &control_info(int p_control);

struct CurvePoint {
	double at = 0; // Beats while parsing, seconds afterwards.
	float value = NAN; // NaN: the instrument's own default.
	bool glide = false; // Reached gradually from the point before.
};

struct Curve {
	std::vector<CurvePoint> points;
	float eval(double p_at, float p_default) const;
	void add(double p_at, float p_value, bool p_glide);
};

enum NoteFlag : uint32_t {
	NOTE_SLUR = 1, // Joined to the note before in one bow or breath.
	NOTE_SLIDE = 2, // The pitch slides in from the note before.
	NOTE_ACCENT = 4,
	NOTE_STACCATO = 8,
	NOTE_TENUTO = 16,
	NOTE_GRACE = 32,
};

struct Note {
	double beat = 0, beats = 0; // As written.
	double start = 0, end = 0; // Seconds, as played.
	float pitch = 60;
	float slide_seconds = -1; // Negative: the instrument's own.
	uint32_t flags = 0;
	int chord_index = 0, chord_size = 1;
	int technique = 0; // Index into Part::techniques.
};

struct Place {
	int line = 0, column = 0; // From 1; 0 if there is none.
};

struct Part {
	int group = 0;
	std::vector<Note> notes;
	Curve controls[CTL_MAX];
	std::vector<std::string> techniques{ "" };
	std::vector<Place> technique_places{ {} }; // Where each is first asked for.
};

struct GroupOption {
	std::string name, value;
	Place place;
};

struct Group {
	std::string label;
	std::vector<GroupOption> options;
	Place place;
	const GroupOption *find_option(const char *p_name) const;
	float option(const char *p_name, float p_default) const;
	std::string option_text(const char *p_name, const char *p_default) const;
};

struct TempoPoint {
	double beat = 0, bpm = 120;
	bool glide = false;
	double seconds = 0;
};

struct Message {
	int line = 0, column = 0;
	std::string text;
};

struct Score {
	std::vector<Group> groups;
	std::vector<Part> parts;
	std::vector<TempoPoint> tempo;
	std::vector<Message> messages;
	double length = 0; // Seconds until the last note ends.
	double written = 0; // Seconds until the end of the longest part, rests included. A loop begins again here.
	double seconds_at(double p_beat) const;
	int find_group(const char *p_label) const;
};

// Reads a sheet. Mistakes become messages with their line and column, and the rest still plays.
Score parse_mml(const std::string &p_text);

} // namespace sanchaek_synth
