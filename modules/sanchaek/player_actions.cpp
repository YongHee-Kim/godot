/**************************************************************************/
/*  player_actions.cpp                                                  */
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

#include "player_actions.h"

#include "core/input/input.h"
#include "core/input/input_event.h"
#include "core/input/input_map.h"
#include "core/string/print_string.h"

namespace PlayerActions {

static bool _exists(const StringName &p_action) {
	return InputMap::get_singleton()->has_action(p_action);
}

void warn_missing(const char *p_who, std::initializer_list<const char *> p_actions) {
	for (const char *action : p_actions) {
		if (!_exists(action)) {
			WARN_PRINT(vformat("%s: the project has no input action \"%s\".", p_who, action));
		}
	}
}

bool is_held(const StringName &p_action) {
	return _exists(p_action) && Input::get_singleton()->is_action_pressed(p_action);
}

bool is_press(const Ref<InputEvent> &p_event, const StringName &p_action) {
	if (p_event.is_null() || !_exists(p_action) || !p_event->is_action_pressed(p_action)) {
		return false;
	}
	// A stick or trigger stays "pressed" with every movement past its dead zone.
	const Ref<InputEventJoypadMotion> axis = p_event;
	return axis.is_null() || Input::get_singleton()->is_action_just_pressed_by_event(p_action, p_event);
}

bool is_release(const Ref<InputEvent> &p_event, const StringName &p_action) {
	return p_event.is_valid() && _exists(p_action) && p_event->is_action_released(p_action);
}

} // namespace PlayerActions
