/**************************************************************************/
/*  test_player_input.h                                                 */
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

#include "../player/review_camera_3d.h"
#include "input_actions.h"
#include "test_walking.h"

#include "core/config/project_settings.h"
#include "core/error/error_macros.h"
#include "tests/test_macros.h"

namespace TestSanChaekPlayerInput {

using TestSanChaekWalking::is_at;
using TestSanChaekWalking::Room;

struct Warnings {
	Vector<String> texts;
	ErrorHandlerList handler;

	static void _catch(void *p_self, const char *, const char *, int, const char *p_error, const char *p_message, bool, ErrorHandlerType p_type) {
		if (p_type == ERR_HANDLER_WARNING) {
			static_cast<Warnings *>(p_self)->texts.push_back(String::utf8(p_message && p_message[0] ? p_message : p_error));
		}
	}

	int count(const String &p_part) const {
		int found = 0;
		for (const String &text : texts) {
			found += text.contains(p_part) ? 1 : 0;
		}
		return found;
	}

	Warnings() {
		handler.errfunc = _catch;
		handler.userdata = this;
		add_error_handler(&handler);
	}
	~Warnings() { remove_error_handler(&handler); }
};

TEST_CASE("[SceneTree][sanchaek] An action moved to another key works there, and not on the old one") {
	Room room;
	InputMap::get_singleton()->action_erase_events("player_forward");
	room.actions.add_key("player_forward", Key::I);
	CHECK(is_at(room.hold({ Key::W }, 1.0), Vector3(0, 1.6, 0)));
	CHECK(is_at(room.hold({ Key::I }, 1.0), Vector3(0, 1.6, -1.5)));

	InputMap::get_singleton()->action_erase_events("player_toggle_fly");
	room.actions.add_button("player_toggle_fly", MouseButton::MIDDLE);
	room.press(Key::F);
	CHECK(room.camera->is_walking());
	Ref<InputEventMouseButton> button;
	button.instantiate();
	button->set_button_index(MouseButton::MIDDLE);
	button->set_pressed(true);
	SceneTree::get_singleton()->get_root()->push_input(button);
	CHECK_FALSE(room.camera->is_walking());
}

TEST_CASE("[SceneTree][sanchaek] A missing action gives one warning, and the others still work") {
	const TestSanChaek::InputActions actions;
	InputMap::get_singleton()->erase_action("player_back");
	Warnings warnings;
	Node3D *root = memnew(Node3D);
	ReviewCamera3D *camera = memnew(ReviewCamera3D);
	camera->set_move_mode(ReviewCamera3D::MOVE_FLY);
	root->add_child(camera);
	SceneTree::get_singleton()->get_root()->add_child(root);
	camera->make_current();

	for (Key held : { Key::S, Key::W }) {
		Room::key(held, true);
		for (int i = 0; i < 60; i++) {
			SceneTree::get_singleton()->process(1.0 / 60.0);
		}
		Room::key(held, false);
	}
	CHECK(is_at(camera->get_global_position(), Vector3(0, 0, -1.5)));
	CHECK(warnings.count("\"player_back\"") == 1);
	CHECK(warnings.count("input action") == 1);

	SceneTree::get_singleton()->get_root()->remove_child(root);
	memdelete(root);
}

TEST_CASE("[sanchaek] The speed settings are the defaults of a new camera, and a camera's own value wins") {
	ProjectSettings *settings = ProjectSettings::get_singleton();
	const Variant before = settings->get_setting("sanchaek/player/walk_speed");
	CHECK(double(before) == doctest::Approx(1.5));
	settings->set_setting("sanchaek/player/walk_speed", 2.25);

	ReviewCamera3D *camera = memnew(ReviewCamera3D);
	CHECK(camera->get_walk_speed() == doctest::Approx(2.25));
	camera->set("walk_speed", 3.0); // As loading a scene does.
	CHECK(camera->get_walk_speed() == doctest::Approx(3.0));
	memdelete(camera);
	settings->set_setting("sanchaek/player/walk_speed", before);
}

} // namespace TestSanChaekPlayerInput
