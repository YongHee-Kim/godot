/**************************************************************************/
/*  play_steps.h                                                          */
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

#include "core/input/input_event.h"
#include "core/variant/variant.h"

// One thing to do in play mode (`--sanchaek-mode=play`), read from JSON:
//
//   {"do": "wait", "seconds": 1}
//   {"do": "hold", "keys": ["W", "Shift"], "seconds": 1.5}   hold the keys down together
//   {"do": "press", "keys": ["Ctrl", "1"]}                   press and let go
//   {"do": "move", "to": [480, 270]}                         mouse, in window pixels
//   {"do": "click", "button": "left", "at": [480, 270]}      "at" may be left out
//   {"do": "drag", "button": "right", "by": [200, 0], "seconds": 0.25}
//   {"do": "scroll", "by": -3}                               notches; negative is down
//   {"do": "shot", "name": "hall"}                           save what the window shows
//
// Keys have the names Godot gives them ("W", "Space", "Escape", "Up", "F1", "Ctrl").
struct PlayStep {
	static constexpr double MAX_SECONDS = 600.0;
	static constexpr double PRESS_SECONDS = 0.05;
	static constexpr double DRAG_SECONDS = 0.25;

	Vector<Key> keys;
	MouseButton button = MouseButton::NONE;
	bool has_position = false;
	Vector2 position;
	Vector2 drag;
	int scroll = 0;
	double seconds = 0.0;
	String shot;

	// Both return OK, or an error code with a one-line reason in `r_error`.
	static Error parse(const Variant &p_data, PlayStep &r_step, String &r_error);
	static Error parse_all(const Variant &p_data, Vector<PlayStep> &r_steps, String &r_error);
};

// Turns steps into input events, frame by frame. It sends nothing itself, so it can be tested without a window.
class PlayRunner {
	static constexpr int SHOT_SETTLE_FRAMES = 2; // The last input takes effect in the next frame, and is seen once that is drawn.

	Vector<PlayStep> steps;
	int index = 0;
	bool begun = false;
	int frames = 0;
	double elapsed = 0.0;
	Vector2 dragged;
	Vector2 mouse;
	Vector<Key> held;
	BitField<MouseButtonMask> held_buttons = MouseButtonMask::NONE;

	void _add_modifiers(const Ref<InputEventWithModifiers> &p_event) const;
	void _key(Key p_key, bool p_pressed, Vector<Ref<InputEvent>> &r_events);
	void _button(MouseButton p_button, bool p_pressed, Vector<Ref<InputEvent>> &r_events);
	void _motion(const Vector2 &p_relative, bool p_captured, Vector<Ref<InputEvent>> &r_events);

public:
	void start(const Vector<PlayStep> &p_steps);
	bool is_done() const { return index >= steps.size(); }
	Vector2 get_mouse_position() const { return mouse; }

	// Call once per frame. Adds the input that is due; it takes effect in the next frame. `r_shot` is the name of the
	// picture to save now, or empty. `p_captured`: the game has captured the mouse, so the pointer stays where it is.
	void advance(double p_delta, bool p_captured, Vector<Ref<InputEvent>> &r_events, String &r_shot);
};
