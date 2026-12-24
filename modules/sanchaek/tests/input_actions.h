/**************************************************************************/
/*  input_actions.h                                                     */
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
#include "core/input/input_map.h"
#include "core/templates/local_vector.h"

namespace TestSanChaek {

// The controls of game/project.godot, for as long as this object lives.
struct InputActions {
	LocalVector<StringName> added;

	void add(const StringName &p_action, const Ref<InputEvent> &p_event) {
		InputMap *map = InputMap::get_singleton();
		if (!map->has_action(p_action)) {
			map->add_action(p_action);
			added.push_back(p_action);
		}
		map->action_add_event(p_action, p_event);
	}

	void add_key(const StringName &p_action, Key p_key, bool p_ctrl = false) {
		Ref<InputEventKey> event;
		event.instantiate();
		event->set_physical_keycode(p_key);
		if (p_ctrl) {
			event->set_command_or_control_autoremap(true);
		}
		add(p_action, event);
	}

	void add_button(const StringName &p_action, MouseButton p_button) {
		Ref<InputEventMouseButton> event;
		event.instantiate();
		event->set_button_index(p_button);
		add(p_action, event);
	}

	InputActions() {
		add_key("player_forward", Key::W);
		add_key("player_back", Key::S);
		add_key("player_left", Key::A);
		add_key("player_right", Key::D);
		add_key("player_sprint", Key::SHIFT);
		add_key("player_up", Key::E);
		add_key("player_down", Key::Q);
		add_button("player_look", MouseButton::RIGHT);
		add_key("player_toggle_fly", Key::F);
		add_button("player_fly_faster", MouseButton::WHEEL_UP);
		add_button("player_fly_slower", MouseButton::WHEEL_DOWN);
		add_key("review_toggle_ride", Key::P);
		for (int i = 0; i <= 4; i++) {
			const StringName action = i == 0 ? String("review_colour_all") : "review_colour_" + itos(i);
			add_key(action, Key(int(Key::KEY_0) + i), true);
			add_key(action, Key(int(Key::KP_0) + i), true);
		}
		add_key("speed_test_restart", Key::R);
		add_key("speed_test_quit", Key::ESCAPE);
	}

	~InputActions() {
		for (const StringName &action : added) {
			if (InputMap::get_singleton()->has_action(action)) { // A test may have taken it away.
				InputMap::get_singleton()->erase_action(action);
			}
		}
	}
};

} // namespace TestSanChaek
