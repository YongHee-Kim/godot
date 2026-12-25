/**************************************************************************/
/*  test_walking.h                                                        */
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
#include "../player/space_collision.h"
#include "input_actions.h"

#include "core/input/input.h"
#include "core/input/input_event.h"
#include "scene/3d/mesh_instance_3d.h"
#include "scene/3d/physics/static_body_3d.h"
#include "scene/main/scene_tree.h"
#include "scene/main/window.h"
#include "scene/resources/3d/primitive_meshes.h"
#include "tests/test_macros.h"

namespace TestSanChaekWalking {

constexpr double TOLERANCE_M = 0.01;

// A room of 8 x 8 m and 2.7 m high around the origin, with a table at x = 2 and the camera in the middle, looking along -Z.
struct Room {
	TestSanChaek::InputActions actions;
	Node3D *root = nullptr;
	MeshInstance3D *table = nullptr;
	ReviewCamera3D *camera = nullptr;

	MeshInstance3D *box(const Vector3 &p_low, const Vector3 &p_high, const String &p_file) {
		Ref<BoxMesh> mesh;
		mesh.instantiate();
		mesh->set_size(p_high - p_low);
		MeshInstance3D *instance = memnew(MeshInstance3D);
		instance->set_mesh(mesh);
		instance->set_position((p_low + p_high) / 2.0);
		instance->set_scene_file_path(p_file);
		root->add_child(instance);
		return instance;
	}

	Room(const String &p_kit = "res://assets/architecture/nocturne/piece/piece.tscn") {
		root = memnew(Node3D);
		box(Vector3(-4, -0.1, -4), Vector3(4, 0, 4), p_kit);
		box(Vector3(-4, 2.7, -4), Vector3(4, 2.8, 4), p_kit);
		box(Vector3(-4.1, 0, -4), Vector3(-4, 2.7, 4), p_kit);
		box(Vector3(4, 0, -4), Vector3(4.1, 2.7, 4), p_kit);
		box(Vector3(-4, 0, -4.1), Vector3(4, 2.7, -4), p_kit);
		box(Vector3(-4, 0, 4), Vector3(4, 2.7, 4.1), p_kit);
		table = box(Vector3(1.5, 0, -0.5), Vector3(2.5, 0.8, 0.5), "res://assets/props/table/table.tscn");
		camera = memnew(ReviewCamera3D);
		camera->set_position(Vector3(0, 1.6, 0));
		root->add_child(camera);
		SceneTree::get_singleton()->get_root()->add_child(root);
		camera->make_current();
	}

	~Room() {
		SceneTree::get_singleton()->get_root()->remove_child(root);
		memdelete(root);
	}

	static void key(Key p_key, bool p_pressed) {
		Ref<InputEventKey> event;
		event.instantiate();
		event->set_physical_keycode(p_key);
		event->set_keycode(p_key);
		event->set_pressed(p_pressed);
		Input::get_singleton()->parse_input_event(event);
		Input::get_singleton()->flush_buffered_events();
	}

	static void press(Key p_key) {
		Ref<InputEventKey> event;
		event.instantiate();
		event->set_physical_keycode(p_key);
		event->set_pressed(true);
		SceneTree::get_singleton()->get_root()->push_input(event);
	}

	// Holds the keys for this time and returns where the camera is then.
	Vector3 hold(std::initializer_list<Key> p_keys, double p_seconds) {
		for (Key held : p_keys) {
			key(held, true);
		}
		for (int i = 0; i < Math::round(p_seconds * 60.0); i++) {
			SceneTree::get_singleton()->process(1.0 / 60.0);
		}
		for (Key held : p_keys) {
			key(held, false);
		}
		return camera->get_global_position();
	}
};

inline bool is_at(const Vector3 &p_place, const Vector3 &p_expected) {
	return p_place.distance_to(p_expected) < TOLERANCE_M;
}

TEST_CASE("[SceneTree][sanchaek] Walking and sprinting are level and have their own speeds") {
	Room room;
	CHECK(room.camera->is_walking());
	CHECK(is_at(room.hold({ Key::W }, 1.0), Vector3(0, 1.6, -1.5)));
	CHECK(is_at(room.hold({ Key::S, Key::SHIFT }, 0.5), Vector3(0, 1.6, 0.75)));
	CHECK(is_at(room.hold({}, 1.0), Vector3(0, 1.6, 0.75)));

	// Looking down changes neither the way nor the speed.
	room.camera->look(Vector2(0, 400));
	CHECK(is_at(room.hold({ Key::W }, 1.0), Vector3(0, 1.6, -0.75)));
	// Diagonally is not faster.
	const Vector3 before = room.camera->get_global_position();
	CHECK(before.distance_to(room.hold({ Key::W, Key::A }, 1.0)) == doctest::Approx(1.5).epsilon(0.01));
}

TEST_CASE("[SceneTree][sanchaek] Walls, floor and ceiling stop the player") {
	Room room;
	const double reach = 4.0 - ReviewCamera3D::BODY_RADIUS;
	CHECK(is_at(room.hold({ Key::W, Key::SHIFT }, 3.0), Vector3(0, 1.6, -reach)));
	CHECK(is_at(room.hold({ Key::A, Key::SHIFT }, 3.0), Vector3(-reach, 1.6, -reach)));
	// Along a wall one slides, and a corner holds.
	CHECK(is_at(room.hold({ Key::S, Key::A, Key::SHIFT }, 4.0), Vector3(-reach, 1.6, reach)));

	const Vector3 high = room.hold({ Key::E }, 3.0);
	CHECK(high.y > 2.5);
	CHECK(high.y < 2.7 - ReviewCamera3D::HEAD_ROOM + TOLERANCE_M);
	const Vector3 low = room.hold({ Key::Q }, 3.0);
	CHECK(low.y == doctest::Approx(ReviewCamera3D::MIN_EYE_HEIGHT).epsilon(0.02));
}

TEST_CASE("[SceneTree][sanchaek] Props are solid only when asked for") {
	Room room;
	CHECK(is_at(room.hold({ Key::D }, 2.0), Vector3(3, 1.6, 0)));
	room.camera->set_global_position(Vector3(0, 1.6, 0));
	room.camera->set_collide_with_props(true);
	CHECK(is_at(room.hold({ Key::D }, 2.0), Vector3(1.5 - ReviewCamera3D::BODY_RADIUS, 1.6, 0)));
	room.camera->set_collide_with_props(false);
	CHECK(room.hold({ Key::D }, 1.0).x > 2.0);
}

TEST_CASE("[SceneTree][sanchaek] F switches between walking and flying") {
	Room room;
	room.press(Key::F);
	CHECK_FALSE(room.camera->is_walking());
	CHECK(is_at(room.hold({ Key::W }, 4.0), Vector3(0, 1.6, -6))); // Through the wall.
	room.press(Key::F);
	CHECK_FALSE(room.camera->is_walking()); // There is nothing to stand on out there.
	(void)room.hold({ Key::S }, 2.0);
	(void)room.hold({ Key::E }, 0.5);
	room.press(Key::F);
	CHECK(room.camera->is_walking());
	CHECK(is_at(room.camera->get_global_position(), Vector3(0, 1.6, -3)));
}

TEST_CASE("[SceneTree][sanchaek] The camera flies where there is no architecture, and stays put until it moves") {
	{
		Room stage("");
		CHECK_FALSE(stage.camera->is_walking());
		CHECK(is_at(stage.hold({ Key::W }, 4.0), Vector3(0, 1.6, -6)));
	}
	Room room;
	room.camera->set_global_position(Vector3(0, 0.9, 0));
	CHECK(is_at(room.hold({}, 0.5), Vector3(0, 0.9, 0)));
	CHECK(room.camera->get_child_count(true) == 0); // No collision yet.
	const Vector3 walked = room.hold({ Key::W }, 1.0);
	CHECK_MESSAGE(is_at(walked, Vector3(0, 1.6, -1.5)), String(walked));
}

TEST_CASE("[SceneTree][sanchaek] SpaceCollision tells the world from the props") {
	Room room;
	CHECK(SpaceCollision::get_kind(room.table) == SpaceCollision::KIND_PROP);
	MeshInstance3D *part = memnew(MeshInstance3D); // A mesh inside an instanced model.
	room.table->add_child(part);
	CHECK(SpaceCollision::get_kind(part) == SpaceCollision::KIND_PROP);

	Node *holder = memnew(Node);
	room.root->add_child(holder);
	CHECK(SpaceCollision::add_bodies(room.root, SpaceCollision::KIND_PROP, holder) == 1);
	CHECK(SpaceCollision::add_bodies(room.root, SpaceCollision::KIND_WORLD, holder) == 6);
	room.box(Vector3(0, 0, 0), Vector3(1, 1, 1), "")->set_visible(false); // As the bake's stand-ins are.
	CHECK(SpaceCollision::add_bodies(room.root, SpaceCollision::KIND_WORLD, holder) == 6);

	// A stretched mesh keeps its size, on a body that isn't stretched.
	room.table->set_scale(Vector3(2, 1, 1));
	SpaceCollision::add_bodies(room.root, SpaceCollision::KIND_PROP, holder);
	const StaticBody3D *body = Object::cast_to<StaticBody3D>(holder->get_child(-1));
	REQUIRE(body != nullptr);
	CHECK(body->get_global_basis() == Basis());
	room.camera->set_collide_with_props(true);
	CHECK(is_at(room.hold({ Key::D }, 2.0), Vector3(1.0 - ReviewCamera3D::BODY_RADIUS, 1.6, 0)));
}

} // namespace TestSanChaekWalking
