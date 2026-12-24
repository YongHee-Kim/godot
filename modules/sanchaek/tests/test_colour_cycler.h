/**************************************************************************/
/*  test_colour_cycler.h                                                  */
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

#include "../review/colour_cycler.h"
#include "input_actions.h"

#include "core/input/input_event.h"
#include "scene/3d/mesh_instance_3d.h"
#include "scene/main/scene_tree.h"
#include "scene/main/window.h"
#include "tests/test_macros.h"

namespace TestSanChaekColourCycler {

inline void press(Key p_key, bool p_ctrl = true, bool p_echo = false) {
	Ref<InputEventKey> key;
	key.instantiate();
	key->set_physical_keycode(p_key);
	key->set_ctrl_pressed(p_ctrl);
	key->set_pressed(true);
	key->set_echo(p_echo);
	SceneTree::get_singleton()->get_root()->push_input(key);
}

inline Vector4 numbers(const Variant &p_paint) {
	return (Vector4(p_paint) * 255.0).round();
}

TEST_CASE("[SceneTree][sanchaek] Ctrl and a digit step the colours of every object, zone by zone") {
	const TestSanChaek::InputActions actions;
	Node3D *scene = memnew(Node3D);
	// A chair with two zones, and a lamp of two meshes with one.
	MeshInstance3D *chair = memnew(MeshInstance3D);
	chair->set_name("Chair");
	scene->add_child(chair);
	Node3D *lamp = memnew(Node3D);
	lamp->set_name("Lamp");
	scene->add_child(lamp);
	MeshInstance3D *body = memnew(MeshInstance3D);
	lamp->add_child(body);
	MeshInstance3D *shade = memnew(MeshInstance3D);
	lamp->add_child(shade);
	ColourCycler *cycler = memnew(ColourCycler);
	Dictionary objects;
	objects[NodePath("../Chair")] = PackedInt32Array({ 1, 3, 1, 33, 2, 0 });
	objects[NodePath("../Lamp")] = PackedInt32Array({ 65, 4, 0 });
	cycler->set_objects(objects);
	scene->add_child(cycler);
	SceneTree::get_singleton()->get_root()->add_child(scene);

	const StringName paint = "paint";
	const auto of = [&](MeshInstance3D *p_mesh) { return numbers(p_mesh->get_instance_shader_parameter(paint)); };

	SUBCASE("One zone goes round its range, and ends at the object's own colour") {
		press(Key::KEY_1);
		CHECK(of(chair) == Vector4(3, 0, 0, 0));
		CHECK(of(body) == Vector4(66, 0, 0, 0));
		CHECK(of(shade) == Vector4(66, 0, 0, 0));
		press(Key::KEY_1);
		CHECK(of(chair) == Vector4(1, 0, 0, 0));
		press(Key::KP_1);
		CHECK(of(chair) == Vector4());
		CHECK(of(body) == Vector4(68, 0, 0, 0));
	}

	SUBCASE("Zones step on their own, and Ctrl+0 steps them all") {
		press(Key::KEY_2);
		CHECK(of(chair) == Vector4(0, 34, 0, 0));
		CHECK(of(body) == Vector4());
		press(Key::KEY_0);
		CHECK(of(chair) == Vector4(3, 0, 0, 0));
		CHECK(of(body) == Vector4(66, 0, 0, 0));
		press(Key::KEY_4); // No object has a fourth zone.
		CHECK(of(chair) == Vector4(3, 0, 0, 0));
	}

	SUBCASE("Other keys, and a key that is held down, do nothing") {
		press(Key::KEY_1, false);
		press(Key::KEY_1, true, true);
		press(Key::KEY_5);
		press(Key::W);
		CHECK(chair->get_instance_shader_parameter(paint).get_type() == Variant::NIL);
	}

	SceneTree::get_singleton()->get_root()->remove_child(scene);
	memdelete(scene);
}

} // namespace TestSanChaekColourCycler
