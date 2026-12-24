/**************************************************************************/
/*  play_steps.cpp                                                        */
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

#include "play_steps.h"

#include "core/math/math_funcs.h"
#include "core/os/keyboard.h"
#include "core/variant/array.h"
#include "core/variant/dictionary.h"
#include "servers/display/display_server_enums.h"

namespace {

bool _is_number(const Variant &p_value) {
	return (p_value.get_type() == Variant::INT || p_value.get_type() == Variant::FLOAT) && Math::is_finite(double(p_value));
}

bool _read_pair(const Variant &p_value, Vector2 &r_pair) {
	if (p_value.get_type() != Variant::ARRAY) {
		return false;
	}
	const Array pair = p_value;
	if (pair.size() != 2 || !_is_number(pair[0]) || !_is_number(pair[1])) {
		return false;
	}
	r_pair = Vector2(double(pair[0]), double(pair[1]));
	return true;
}

bool _read_button(const Variant &p_value, MouseButton &r_button) {
	const String name = p_value;
	if (name == "left") {
		r_button = MouseButton::LEFT;
	} else if (name == "right") {
		r_button = MouseButton::RIGHT;
	} else if (name == "middle") {
		r_button = MouseButton::MIDDLE;
	} else {
		return false;
	}
	return true;
}

} // namespace

// --- PlayStep --------------------------------------------------------------------------------

Error PlayStep::parse(const Variant &p_data, PlayStep &r_step, String &r_error) {
	if (p_data.get_type() != Variant::DICTIONARY) {
		r_error = "A step must be an object with a \"do\".";
		return ERR_INVALID_DATA;
	}
	const Dictionary data = p_data;
	const String action = data.get("do", String());

	// Which values each step takes. Those with a "?" may be left out.
	Vector<String> allowed;
	if (action == "wait") {
		allowed = { "seconds" };
	} else if (action == "hold") {
		allowed = { "keys", "seconds" };
	} else if (action == "press") {
		allowed = { "keys" };
	} else if (action == "move") {
		allowed = { "to" };
	} else if (action == "click") {
		allowed = { "button", "at?" };
	} else if (action == "drag") {
		allowed = { "button", "by", "seconds?" };
	} else if (action == "scroll") {
		allowed = { "by" };
	} else if (action == "shot") {
		allowed = { "name" };
	} else {
		r_error = vformat("Unknown step \"%s\" (expected wait, hold, press, move, click, drag, scroll or shot).", action);
		return ERR_INVALID_DATA;
	}
	for (const String &key : allowed) {
		if (!key.ends_with("?") && !data.has(key)) {
			r_error = vformat("\"%s\" needs \"%s\".", action, key);
			return ERR_INVALID_DATA;
		}
	}
	for (const Variant &key : data.get_key_list()) {
		if (String(key) != "do" && !allowed.has(key) && !allowed.has(String(key) + "?")) {
			r_error = vformat("\"%s\" does not take \"%s\".", action, key);
			return ERR_INVALID_DATA;
		}
	}

	PlayStep step;
	if (data.has("seconds")) {
		if (!_is_number(data["seconds"]) || double(data["seconds"]) <= 0.0 || double(data["seconds"]) > MAX_SECONDS) {
			r_error = vformat("\"seconds\" must be more than 0 and at most %d.", int(MAX_SECONDS));
			return ERR_INVALID_DATA;
		}
		step.seconds = data["seconds"];
	} else if (action == "drag") {
		step.seconds = DRAG_SECONDS;
	} else if (action == "press" || action == "click") {
		step.seconds = PRESS_SECONDS;
	}
	if (data.has("keys")) {
		const Array names = data["keys"].get_type() == Variant::ARRAY ? Array(data["keys"]) : Array();
		if (names.is_empty()) {
			r_error = "\"keys\" must be a list of key names.";
			return ERR_INVALID_DATA;
		}
		for (const Variant &name : names) {
			Key key = String(name).contains_char('+') ? Key::NONE : find_keycode(name);
			if (key == Key::CMD_OR_CTRL) {
				key = Key::CTRL;
			}
			if (key == Key::NONE || step.keys.has(key)) {
				r_error = vformat(key == Key::NONE ? "Unknown key \"%s\"." : "Key \"%s\" is listed twice.", name);
				return ERR_INVALID_DATA;
			}
			step.keys.push_back(key);
		}
	}
	if (data.has("button") && !_read_button(data["button"], step.button)) {
		r_error = vformat("Unknown mouse button \"%s\" (expected left, right or middle).", data["button"]);
		return ERR_INVALID_DATA;
	}
	for (const char *key : { "to", "at" }) {
		if (data.has(key)) {
			step.has_position = true;
			if (!_read_pair(data[key], step.position)) {
				r_error = vformat("\"%s\" must be [x, y] in pixels.", key);
				return ERR_INVALID_DATA;
			}
		}
	}
	if (action == "drag" && !_read_pair(data["by"], step.drag)) {
		r_error = "\"by\" must be [x, y] in pixels.";
		return ERR_INVALID_DATA;
	}
	if (action == "scroll") {
		if (!_is_number(data["by"]) || int(data["by"]) == 0 || Math::abs(int(data["by"])) > 100) {
			r_error = "\"by\" must be 1 to 100 notches, or -1 to -100 to scroll down.";
			return ERR_INVALID_DATA;
		}
		step.scroll = data["by"];
	}
	if (action == "shot") {
		step.shot = data["name"];
		if (!step.shot.is_valid_ascii_identifier()) {
			r_error = vformat("\"%s\" can't be a file name; use letters, digits and _.", step.shot);
			return ERR_INVALID_DATA;
		}
	}
	r_step = step;
	return OK;
}

Error PlayStep::parse_all(const Variant &p_data, Vector<PlayStep> &r_steps, String &r_error) {
	const Array items = p_data.get_type() == Variant::ARRAY ? Array(p_data) : Array();
	if (items.is_empty()) {
		r_error = "\"steps\" must be a list with at least one step.";
		return ERR_INVALID_DATA;
	}
	Vector<PlayStep> steps;
	for (int i = 0; i < items.size(); i++) {
		PlayStep step;
		const Error err = parse(items[i], step, r_error);
		if (err != OK) {
			r_error = vformat("Step %d: %s", i + 1, r_error);
			return err;
		}
		steps.push_back(step);
	}
	r_steps = steps;
	return OK;
}

// --- PlayRunner ------------------------------------------------------------------------------

void PlayRunner::start(const Vector<PlayStep> &p_steps) {
	steps = p_steps;
	index = 0;
	begun = false;
}

void PlayRunner::_add_modifiers(const Ref<InputEventWithModifiers> &p_event) const {
	p_event->set_window_id(DisplayServerEnums::MAIN_WINDOW_ID);
	p_event->set_shift_pressed(held.has(Key::SHIFT));
	p_event->set_ctrl_pressed(held.has(Key::CTRL));
	p_event->set_alt_pressed(held.has(Key::ALT));
	p_event->set_meta_pressed(held.has(Key::META));
}

void PlayRunner::_key(Key p_key, bool p_pressed, Vector<Ref<InputEvent>> &r_events) {
	if (p_pressed) {
		held.push_back(p_key);
	} else {
		held.erase(p_key);
	}
	Ref<InputEventKey> event;
	event.instantiate();
	_add_modifiers(event);
	event->set_keycode(p_key);
	event->set_physical_keycode(p_key);
	event->set_key_label(p_key);
	event->set_pressed(p_pressed);
	const char32_t character = char32_t(p_key);
	if (p_pressed && character >= 32 && character < 127 && !event->is_ctrl_pressed() && !event->is_alt_pressed() && !event->is_meta_pressed()) {
		event->set_unicode(event->is_shift_pressed() ? character : String::char_lowercase(character)); // Text typed into a field.
	}
	r_events.push_back(event);
}

void PlayRunner::_button(MouseButton p_button, bool p_pressed, Vector<Ref<InputEvent>> &r_events) {
	const bool wheel = p_button == MouseButton::WHEEL_UP || p_button == MouseButton::WHEEL_DOWN;
	if (!wheel && p_pressed) {
		held_buttons.set_flag(mouse_button_to_mask(p_button));
	} else if (!wheel) {
		held_buttons.clear_flag(mouse_button_to_mask(p_button));
	}
	Ref<InputEventMouseButton> event;
	event.instantiate();
	_add_modifiers(event);
	event->set_button_index(p_button);
	event->set_pressed(p_pressed);
	event->set_factor(1.0);
	event->set_button_mask(held_buttons);
	event->set_position(mouse);
	event->set_global_position(mouse);
	r_events.push_back(event);
}

void PlayRunner::_motion(const Vector2 &p_relative, bool p_captured, Vector<Ref<InputEvent>> &r_events) {
	if (!p_captured) {
		mouse += p_relative;
	}
	Ref<InputEventMouseMotion> event;
	event.instantiate();
	_add_modifiers(event);
	event->set_button_mask(held_buttons);
	event->set_position(mouse);
	event->set_global_position(mouse);
	event->set_relative(p_relative);
	event->set_relative_screen_position(p_relative);
	r_events.push_back(event);
}

void PlayRunner::advance(double p_delta, bool p_captured, Vector<Ref<InputEvent>> &r_events, String &r_shot) {
	if (is_done()) {
		return;
	}
	const PlayStep &step = steps[index];
	if (!begun) {
		begun = true;
		frames = 0;
		elapsed = 0.0;
		dragged = Vector2();
		if (step.has_position) {
			_motion(step.position - mouse, false, r_events);
		}
		for (const Key key : step.keys) {
			_key(key, true, r_events);
		}
		if (step.button != MouseButton::NONE) {
			_button(step.button, true, r_events);
		}
		for (int i = 0; i < Math::abs(step.scroll); i++) {
			const MouseButton wheel = step.scroll > 0 ? MouseButton::WHEEL_UP : MouseButton::WHEEL_DOWN;
			_button(wheel, true, r_events);
			_button(wheel, false, r_events);
		}
		return;
	}

	frames++;
	elapsed += p_delta;
	const bool ends = step.shot.is_empty() ? elapsed >= step.seconds - 0.0001 : frames >= SHOT_SETTLE_FRAMES;
	if (step.drag != Vector2()) {
		const Vector2 due = ends ? step.drag : step.drag * (elapsed / step.seconds);
		_motion(due - dragged, p_captured, r_events);
		dragged = due;
	}
	if (!ends) {
		return;
	}
	if (step.button != MouseButton::NONE) {
		_button(step.button, false, r_events);
	}
	for (int i = step.keys.size() - 1; i >= 0; i--) {
		_key(step.keys[i], false, r_events);
	}
	r_shot = step.shot;
	index++;
	begun = false;
}
