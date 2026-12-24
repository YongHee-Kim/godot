/**************************************************************************/
/*  test_play_steps.h                                                     */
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

#include "../review/play_steps.h"
#include "../review/review_harness.h"

#include "core/io/json.h"
#include "tests/test_macros.h"

namespace TestSanChaekPlaySteps {

inline String error_of(const char *p_json) {
	Vector<PlayStep> steps;
	String error;
	const Error err = PlayStep::parse_all(JSON::parse_string(p_json), steps, error);
	CHECK((err == OK) == error.is_empty());
	CHECK((err == OK) == !steps.is_empty());
	return error;
}

// Runs the steps at 60 frames per second and collects everything they send.
struct Played {
	Vector<Ref<InputEvent>> events;
	Vector<int> frames; // The frame each event was sent in.
	Vector<String> shots;
	int frame_count = 0;

	Played(const char *p_json, bool p_captured = false) {
		Vector<PlayStep> steps;
		String error;
		REQUIRE(PlayStep::parse_all(JSON::parse_string(p_json), steps, error) == OK);
		PlayRunner runner;
		runner.start(steps);
		while (!runner.is_done() && frame_count < 10000) {
			String shot;
			runner.advance(1.0 / 60.0, p_captured, events, shot);
			while (frames.size() < events.size()) {
				frames.push_back(frame_count);
			}
			if (!shot.is_empty()) {
				shots.push_back(shot);
			}
			frame_count++;
		}
	}
};

TEST_CASE("[sanchaek] Play steps are read from JSON, and wrong ones are refused with a reason") {
	CHECK(error_of(R"([{"do": "wait", "seconds": 1}])").is_empty());
	CHECK(error_of(R"([{"do": "click", "button": "left"}])").is_empty());
	CHECK(error_of(R"([{"do": "click", "button": "left", "at": [10, 20]}, {"do": "shot", "name": "hall_2"}])").is_empty());

	CHECK(error_of("null").contains("steps"));
	CHECK(error_of("[]").contains("steps"));
	CHECK(error_of("[1]").contains("Step 1"));
	CHECK(error_of(R"([{"do": "wait", "seconds": 1}, {"do": "jump"}])").contains("Step 2: Unknown step \"jump\""));
	CHECK(error_of(R"([{"do": "wait"}])").contains("needs \"seconds\""));
	CHECK(error_of(R"([{"do": "wait", "seconds": 0}])").contains("seconds"));
	CHECK(error_of(R"([{"do": "wait", "seconds": "2"}])").contains("seconds"));
	CHECK(error_of(R"([{"do": "wait", "seconds": 601}])").contains("seconds"));
	CHECK(error_of(R"([{"do": "wait", "seconds": 1, "keys": ["W"]}])").contains("does not take \"keys\""));
	CHECK(error_of(R"([{"do": "press", "keys": "W"}])").contains("list"));
	CHECK(error_of(R"([{"do": "press", "keys": ["Wombat"]}])").contains("Unknown key"));
	CHECK(error_of(R"([{"do": "press", "keys": ["Ctrl+1"]}])").contains("Unknown key"));
	CHECK(error_of(R"([{"do": "press", "keys": ["W", "W"]}])").contains("twice"));
	CHECK(error_of(R"([{"do": "click", "button": "fourth"}])").contains("mouse button"));
	CHECK(error_of(R"([{"do": "move", "to": [1]}])").contains("[x, y]"));
	CHECK(error_of(R"([{"do": "drag", "button": "right", "by": 5}])").contains("[x, y]"));
	CHECK(error_of(R"([{"do": "scroll", "by": 0}])").contains("notches"));
	CHECK(error_of(R"([{"do": "shot", "name": "../hall"}])").contains("file name"));
}

TEST_CASE("[sanchaek] A held key is down for exactly the time asked for") {
	const Played played(R"([{"do": "hold", "keys": ["W", "Shift"], "seconds": 1.5}])");
	REQUIRE(played.events.size() == 4);
	const Ref<InputEventKey> down = played.events[0];
	const Ref<InputEventKey> shift = played.events[1];
	const Ref<InputEventKey> up = played.events[3];
	REQUIRE((down.is_valid() && shift.is_valid() && up.is_valid()));
	CHECK((down->is_pressed() && down->get_keycode() == Key::W && down->get_physical_keycode() == Key::W));
	CHECK(down->get_unicode() == 'w');
	CHECK((shift->is_pressed() && shift->get_keycode() == Key::SHIFT));
	CHECK((!up->is_pressed() && up->get_keycode() == Key::W)); // Let go in reverse order.
	CHECK(played.frames[3] - played.frames[0] == 90);
}

TEST_CASE("[sanchaek] A key combination carries its modifiers") {
	const Played played(R"([{"do": "press", "keys": ["Ctrl", "1"]}])");
	REQUIRE(played.events.size() == 4);
	const Ref<InputEventKey> digit = played.events[1];
	REQUIRE(digit.is_valid());
	CHECK((digit->get_keycode() == Key::KEY_1 && digit->is_pressed() && digit->is_ctrl_pressed()));
	CHECK(digit->get_unicode() == 0); // Ctrl and a digit type nothing.
}

TEST_CASE("[sanchaek] A click happens where it was aimed") {
	const Played played(R"([{"do": "click", "button": "left", "at": [480, 270]}, {"do": "scroll", "by": -2}])");
	REQUIRE(played.events.size() == 7); // Move, down, up, and two notches of down and up.
	const Ref<InputEventMouseMotion> move = played.events[0];
	const Ref<InputEventMouseButton> down = played.events[1];
	const Ref<InputEventMouseButton> up = played.events[2];
	const Ref<InputEventMouseButton> notch = played.events[3];
	REQUIRE((move.is_valid() && down.is_valid() && up.is_valid() && notch.is_valid()));
	CHECK(move->get_position() == Vector2(480, 270));
	CHECK((down->is_pressed() && down->get_button_index() == MouseButton::LEFT && down->get_position() == Vector2(480, 270)));
	CHECK(down->get_button_mask().has_flag(MouseButtonMask::LEFT));
	CHECK((!up->is_pressed() && !up->get_button_mask().has_flag(MouseButtonMask::LEFT)));
	CHECK((notch->is_pressed() && notch->get_button_index() == MouseButton::WHEEL_DOWN));
}

TEST_CASE("[sanchaek] A drag adds up to the distance asked for, with the button down") {
	const char *json = R"([{"do": "move", "to": [100, 100]}, {"do": "drag", "button": "right", "by": [200, -30]}])";
	for (const bool captured : { false, true }) {
		const Played played(json, captured);
		Vector2 total;
		Vector2 last;
		for (int i = 1; i < played.events.size(); i++) { // Past the first move.
			const Ref<InputEventMouseMotion> motion = played.events[i];
			if (motion.is_valid()) {
				CHECK(motion->get_button_mask().has_flag(MouseButtonMask::RIGHT));
				total += motion->get_relative();
				last = motion->get_position();
			}
		}
		CHECK(total.is_equal_approx(Vector2(200, -30)));
		CHECK(last.is_equal_approx(captured ? Vector2(100, 100) : Vector2(300, 70)));
		const Ref<InputEventMouseButton> up = played.events[played.events.size() - 1];
		REQUIRE(up.is_valid());
		CHECK((!up->is_pressed() && up->get_button_index() == MouseButton::RIGHT));
	}
}

TEST_CASE("[sanchaek] A picture waits until the last input can be seen") {
	const Played played(R"([{"do": "press", "keys": ["P"]}, {"do": "shot", "name": "after"}])");
	REQUIRE(played.shots.size() == 1);
	CHECK(played.shots[0] == "after");
	CHECK(played.frame_count - 1 - played.frames[1] >= 3); // Sent, processed, drawn, read.
}

TEST_CASE("[sanchaek] ReviewHarnessOptions takes play mode") {
	ReviewHarnessOptions options;
	String error;
	CHECK(ReviewHarnessOptions::parse({ "--sanchaek-mode=play", "--sanchaek-out=C:/s", "--sanchaek-idle=5", "--sanchaek-window=960x540" }, options, error) == OK);
	CHECK(options.mode == ReviewHarnessOptions::MODE_PLAY);
	CHECK(options.idle_seconds == doctest::Approx(5.0));
	CHECK(options.window_size == Size2i(960, 540));
	CHECK(ReviewHarnessOptions::parse({ "--sanchaek-mode=play", "--sanchaek-out=C:/s", "--sanchaek-idle=0" }, options, error) != OK);
	CHECK(ReviewHarnessOptions::parse({ "--sanchaek-mode=perf", "--sanchaek-out=C:/s", "--sanchaek-idle=5" }, options, error) != OK);
}

} // namespace TestSanChaekPlaySteps
