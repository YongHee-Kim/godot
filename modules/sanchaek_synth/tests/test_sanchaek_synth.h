/**************************************************************************/
/*  test_sanchaek_synth.h                                                 */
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

#include "../audio_stream_mml.h"

#include "core/config/project_settings.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/resource_saver.h"
#include "servers/audio/audio_server.h"
#include "tests/test_macros.h"
#include "tests/test_utils.h"

namespace TestSanChaekSynth {

using namespace sanchaek_synth;

inline std::vector<Note> notes_of(const char *p_music) {
	const Score s = parse_mml(std::string("MML@ ") + p_music + ";");
	for (const Message &m : s.messages) {
		FAIL_CHECK(m.text.c_str());
	}
	return s.parts.empty() ? std::vector<Note>() : s.parts[0].notes;
}

// How strong one frequency is in a sound.
inline float strength_at(const std::vector<float> &p_sound, float p_hertz, float p_rate) {
	double re = 0, im = 0;
	for (size_t i = 0; i < p_sound.size(); i++) {
		const double w = 0.5 - 0.5 * Math::cos(Math::TAU * i / p_sound.size());
		re += w * p_sound[i] * Math::cos(Math::TAU * p_hertz * i / p_rate);
		im += w * p_sound[i] * Math::sin(Math::TAU * p_hertz * i / p_rate);
	}
	return Math::sqrt(re * re + im * im) / p_sound.size();
}

struct Played {
	std::vector<float> sound; // Left ear
	float peak = 0;
	bool clean = true;
	double seconds = 0;
	std::vector<Message> messages;
};

inline Played play(const std::string &p_sheet, const Instrument &p_instrument, uint32_t p_seed = 1, int p_block = 480, double p_most = 30) {
	Renderer r(parse_mml(p_sheet), [&](const std::string &) { return &p_instrument; }, 48000, p_seed);
	Played o;
	std::vector<float> l(p_block), q(p_block);
	while (!r.is_finished() && r.get_seconds() < p_most) {
		r.render(l.data(), q.data(), p_block);
		for (int i = 0; i < p_block; i++) {
			o.clean = o.clean && std::isfinite(l[i]) && std::isfinite(q[i]);
			o.peak = MAX(o.peak, MAX(Math::abs(l[i]), Math::abs(q[i])));
			o.sound.push_back(l[i]);
		}
	}
	o.seconds = r.get_seconds();
	o.messages = r.get_score().messages;
	return o;
}

TEST_CASE("[sanchaek][Synth] A plain MML melody has the written pitches and times") {
	const std::vector<Note> n = notes_of("T120 L4 O4 c e8 g8. >c2 < r a+ n60");
	REQUIRE(n.size() == 6);
	const float pitch[6] = { 60, 64, 67, 72, 70, 60 };
	const double start[6] = { 0, 0.5, 0.75, 1.125, 2.625, 3.125 };
	for (int i = 0; i < 6; i++) {
		CHECK(n[i].pitch == pitch[i]);
		CHECK(n[i].start == doctest::Approx(start[i]));
	}
}

TEST_CASE("[sanchaek][Synth] Ties, slurs, slides, grace notes, chords, loops and macros") {
	std::vector<Note> n = notes_of("T60 L4 c&c d&e &~200g");
	REQUIRE(n.size() == 4);
	CHECK(n[0].end - n[0].start == doctest::Approx(2.0)); // The same pitch again is a tie.
	CHECK((n[2].flags & NOTE_SLUR) != 0);
	CHECK((n[3].flags & NOTE_SLIDE) != 0);
	CHECK(n[3].slide_seconds == doctest::Approx(0.2));

	n = notes_of("T60 L4 c (ef)g");
	REQUIRE(n.size() == 4);
	CHECK(n[3].start == doctest::Approx(1.0)); // Grace notes come before the beat.
	CHECK(n[1].start < n[2].start);
	CHECK(n[2].end == doctest::Approx(n[3].start));

	n = notes_of("T60 @roll=30 {ceg>c<}2 d");
	REQUIRE(n.size() == 5);
	CHECK(n[3].pitch == 72);
	CHECK(n[3].start == doctest::Approx(0.09));
	CHECK(n[4].start == doctest::Approx(2.0)); // @roll belongs to chords; one note has nothing to roll.

	n = notes_of("$turn={ c8 d8 } [$turn]3 e2^8");
	REQUIRE(n.size() == 7);
	CHECK(n[6].beat == doctest::Approx(3.0));
	CHECK(n[6].beats == doctest::Approx(2.5));
}

TEST_CASE("[sanchaek][Synth] Controls jump, glide and follow a curve") {
	const Score s = parse_mml("MML@ T60 V4 c1 V~12 c1 V(2 10 6)c1 @vib=30 c @vib=auto c;");
	REQUIRE(s.messages.empty());
	const sanchaek_synth::Curve &v = s.parts[0].controls[CTL_LOUD];
	CHECK(v.eval(s.seconds_at(0), 8) == doctest::Approx(4));
	CHECK(v.eval(s.seconds_at(2), 8) == doctest::Approx(8));
	CHECK(v.eval(s.seconds_at(10), 8) == doctest::Approx(10));
	const sanchaek_synth::Curve &w = s.parts[0].controls[CTL_VIB];
	CHECK(w.eval(s.seconds_at(11), 14) == doctest::Approx(14)); // Before it is set: the instrument's own.
	CHECK(w.eval(s.seconds_at(12.5), 14) == doctest::Approx(30));
	CHECK(w.eval(s.seconds_at(13.5), 14) == doctest::Approx(14));

	const Score u = parse_mml("MML@ T60 * c4 d4 * e4;");
	const sanchaek_synth::Curve &pedal = u.parts[0].controls[CTL_PEDAL];
	CHECK(pedal.eval(0.1, 0) == 0);
	CHECK(pedal.eval(1.9, 0) == 1);
	CHECK(pedal.eval(2.1, 0) == 0); // Lifted at the new harmony,
	CHECK(pedal.eval(2.3, 0) == 1); // and down again.

	const Score t = parse_mml("MML@ T60 r1 T~120 r1;");
	CHECK(t.seconds_at(4) == doctest::Approx(60.0 * 4 / 60 * Math::log(2.0)));
}

TEST_CASE("[sanchaek][Synth] Mistakes have a line and a column, and the rest still plays") {
	const Score s = parse_mml("[Score: meter=3/4]\n[Piano]\nMML@ c d | e f g | // short bar\n@vib=9000 a ? b;");
	REQUIRE(s.messages.size() == 3);
	CHECK(s.messages[0].line == 3);
	CHECK(s.messages[0].column == 10);
	CHECK(s.messages[1].line == 4);
	CHECK(s.messages[1].column == 1);
	CHECK(s.messages[2].text == "Unknown sign '?'");
	CHECK(s.parts[0].notes.size() == 7);

	struct Case {
		const char *sheet;
		int line, column;
		const char *text;
	};
	const Case cases[] = {
		{ "MML@\n$a={c\n  ?d} $a;", 3, 3, "Unknown sign '?'" }, // Inside a macro
		{ "[Piano: gian=3]\nMML@ c;", 1, 9, "There is no option \"gian\"" },
		{ "[Piano: pan]\nMML@ c;", 1, 9, "The option \"pan\" needs a value, such as pan=1" },
		{ "\n [Tuba] MML@ c;", 2, 2, "There is no instrument \"tuba\"" },
		{ "[X: gain=1 instrument=tuba] MML@ c;", 1, 12, "There is no instrument \"tuba\"" },
		{ "[Piano:\n room=attic] MML@ c;", 2, 2, "There is no room \"attic\"" },
		{ "[Piano: room=none] MML@ c\n @growl d @plain e;", 2, 2, "\"piano\" has no technique @growl" },
	};
	const Instrument piano = make_instrument("strike");
	for (const Case &c : cases) {
		const Renderer r(parse_mml(c.sheet), [&](const std::string &p_name) { return p_name == "piano" || p_name == "x" ? &piano : nullptr; }, 48000);
		const Message *found = nullptr;
		for (const Message &m : r.get_score().messages) {
			found = m.text == c.text ? &m : found;
		}
		REQUIRE_MESSAGE(found, c.sheet);
		CHECK_MESSAGE(found->line == c.line, c.sheet);
		CHECK_MESSAGE(found->column == c.column, c.sheet);
	}
}

TEST_CASE("[sanchaek][Synth] Loops in loops end, and say so") {
	const Score s = parse_mml("MML@ [[[c]999]999]999, e;");
	REQUIRE(s.messages.size() == 1);
	CHECK(s.messages[0].text == "The part is too long. It ends here");
	REQUIRE(s.parts.size() == 2);
	CHECK(s.parts[0].notes.size() > 100000);
	CHECK(s.parts[1].notes.size() == 1); // The other parts still play.
	CHECK(parse_mml("MML@ [[[[]999]999]999]999;").messages.size() == 1);
}

TEST_CASE("[sanchaek][Synth] Broken sheets never crash") {
	const char *broken[] = { "", ";", "MML@", "MML@;", "MML@ [", "MML@ {ce", "MML@ (", "MML@ $", "MML@ $a={", "MML@ $a={$a}$a;", "MML@ V", "MML@ T0c;", "MML@ @", "MML@ @vib=", "MML@ c0;",
		"[", "[a:b", "[:]MML@c;", "MML@ &;", "MML@ (c);", "MML@ ~;", "/*", "//", "MML@ c999999999;", "MML@ [[[[c]999]999]0]0;", "MML@ n;", "MML@ n999 o99c <<<<<<<<<<<<c;", "MML@ @late=-500 c @len=5 c;", "\xff\xfe" };
	for (const char *b : broken) {
		const Played o = play(b, make_instrument("strike"), 1, 480, 2);
		CHECK_MESSAGE(o.clean, b);
	}
}

TEST_CASE("[sanchaek][Synth] Every family plays in tune, without clipping, and becomes silent") {
	for (const char *family : { "strike", "bow", "wind" }) {
		const Played o = play("[x: room=none] MML@ T60 V10 @vib=0 O4 a2 ;", make_instrument(family));
		CHECK(o.clean);
		CHECK(o.peak > 0.005);
		CHECK(o.peak <= 1.0);
		CHECK(o.seconds > 2.0);
		CHECK(o.seconds < 12.0);
		const std::vector<float> middle(o.sound.begin() + 48000, o.sound.begin() + 86400);
		CHECK(strength_at(middle, 440, 48000) > 20 * strength_at(middle, 466.2, 48000));
	}
}

TEST_CASE("[sanchaek][Synth] The same sheet and seed give the same sound") {
	const std::string sheet = "[x: room=none] MML@ T90 O3 V8 c&~e d' {eg}8;";
	const Instrument bow = make_instrument("bow");
	CHECK(play(sheet, bow, 5).sound == play(sheet, bow, 5).sound);
	CHECK(play(sheet, bow, 5).sound != play(sheet, bow, 6).sound);
	// Whatever the size of the sound card's buffer
	std::vector<float> a = play(sheet, bow, 5, 480).sound, b = play(sheet, bow, 5, 128).sound;
	a.resize(MIN(a.size(), b.size()));
	b.resize(a.size());
	CHECK(a == b);
}

TEST_CASE("[sanchaek][Synth] Starting in the middle joins the same performance") {
	const Instrument strike = make_instrument("strike");
	const Score score = parse_mml("[x: room=none] MML@ T60 L4 O4 c d e f g a b >c d e;");
	Renderer whole(score, [&](const std::string &) { return &strike; }, 48000, 1);
	Renderer late(score, [&](const std::string &) { return &strike; }, 48000, 1, "", 6.5);
	CHECK(late.get_seconds() == doctest::Approx(6.5));
	std::vector<float> l(48000), r(48000);
	for (int i = 0; i < 6; i++) {
		whole.render(l.data(), r.data(), 48000);
	}
	whole.render(l.data(), r.data(), 24000);
	whole.render(l.data(), r.data(), 48000);
	const float a = strength_at(l, 523.25, 48000);
	late.render(l.data(), r.data(), 48000);
	CHECK(strength_at(l, 523.25, 48000) == doctest::Approx(a).epsilon(0.15));
}

TEST_CASE("[sanchaek][Synth] Loudness steps are equal and V0 is silent") {
	const Instrument strike = make_instrument("strike");
	auto peak = [&](const char *p_v) { return play(std::string("[x: room=none] MML@ ") + p_v + " O4 c1;", strike).peak; };
	const float low = peak("V5"), middle = peak("V8"), high = peak("V11");
	CHECK(peak("V0") < 1e-6);
	CHECK(low < middle);
	CHECK(middle < high);
}

TEST_CASE("[sanchaek][Synth] An instrument file holds only what differs, and both readers agree") {
	Ref<SynthInstrument> i;
	i.instantiate();
	i->set_family("bow");
	i->set_title("Test viol");
	i->set("vibrato_cents", 22.0);
	i->set("vibrato_db", 0.0); // The default of another family: must still be saved.
	i->set("pizz/release_seconds", 1.5);
	i->set_modes({ 100, 10, 3, 200, 12, -2, 9 });
	CHECK(i->get_modes().size() == 6); // Threes only
	CHECK(i->get_techniques() == PackedStringArray({ "pizz" }));
	i->set("noise", 500.0);
	CHECK(double(i->get("noise")) == 1.0); // Kept within its range

	const String path = TestUtils::get_temp_path("test_viol.tres");
	REQUIRE(ResourceSaver::save(i, path) == OK);
	const String text = FileAccess::get_file_as_string(path);
	CHECK(text.contains("vibrato_cents = 22.0"));
	CHECK(text.contains("vibrato_db = 0.0"));
	CHECK_FALSE(text.contains("bright_hz"));

	Ref<SynthInstrument> back = ResourceLoader::load(path, "SynthInstrument", ResourceFormatLoader::CACHE_MODE_IGNORE);
	REQUIRE(back.is_valid());
	std::vector<std::string> errors;
	const Instrument plain = parse_instrument("test_viol", text.utf8().get_data(), errors);
	CHECK(errors.empty());
	for (const Instrument *other : { &back->get_data(), &plain }) {
		CHECK(other->family == "bow");
		CHECK(other->values == i->get_data().values);
		CHECK(other->modes == i->get_data().modes);
		CHECK(other->params<BowParams>("pizz").release_seconds == 1.5f);
	}
}

TEST_CASE("[Audio][sanchaek][Synth] A sheet file loads as a stream, plays, ends and loops") {
	const String folder = TestUtils::get_temp_path("instruments");
	DirAccess::make_dir_recursive_absolute(folder);
	Ref<SynthInstrument> cup;
	cup.instantiate();
	cup->set_family("strike");
	cup->set("decay_seconds", 0.3);
	REQUIRE(ResourceSaver::save(cup, folder.path_join("cup.tres")) == OK);
	const Variant before = ProjectSettings::get_singleton()->get_setting(AudioStreamMML::FOLDER_SETTING);
	ProjectSettings::get_singleton()->set_setting(AudioStreamMML::FOLDER_SETTING, folder);

	const String path = TestUtils::get_temp_path("clink.mml");
	Ref<FileAccess> f = FileAccess::open(path, FileAccess::WRITE);
	f->store_string("[Cup: room=none vary=on] MML@ T240 V12 O6 c4 r4 ;");
	f.unref();
	Ref<AudioStreamMML> s = ResourceLoader::load(path);
	REQUIRE(s.is_valid());
	CHECK(s->get_mistakes().is_empty());
	CHECK(s->get_variation() == 0);
	CHECK(s->get_note_count() == 1);

	auto run = [&](int p_blocks, float &r_peak) {
		Ref<AudioStreamPlayback> p = s->instantiate_playback();
		p->start(0);
		r_peak = 0;
		int blocks = 0;
		while (p->is_playing() && blocks < p_blocks) {
			for (const AudioFrame &a : p->mix_audio(1.0, 512)) {
				r_peak = MAX(r_peak, Math::abs(a.left));
			}
			AudioServer::get_singleton()->update(); // As the main loop does.
			blocks++;
		}
		return p;
	};
	float peak = 0;
	Ref<AudioStreamPlayback> p = run(2000, peak);
	CHECK_FALSE(p->is_playing());
	CHECK(peak > 0.001);
	s->set_loop(true);
	p = run(400, peak);
	CHECK(p->is_playing());
	CHECK(p->get_loop_count() > 3);
	p->stop();
	CHECK_FALSE(p->is_playing());

	s->set_sheet("[Nobody] MML@ c;");
	ERR_PRINT_OFF;
	CHECK(s->get_mistakes().size() == 2); // Neither the instrument nor the room "hall" is in this folder.
	ERR_PRINT_ON;
	ProjectSettings::get_singleton()->set_setting(AudioStreamMML::FOLDER_SETTING, before);
}

} // namespace TestSanChaekSynth
