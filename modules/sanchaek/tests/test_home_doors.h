/**************************************************************************/
/*  test_home_doors.h                                                   */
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

#include "../homes/home_doors_3d.h"
#include "../player/review_camera_3d.h"
#include "../rendering/zone_visibility_3d.h"
#include "input_actions.h"

#include "core/input/input.h"
#include "core/io/resource_saver.h"
#include "core/os/os.h"
#include "scene/3d/light_3d.h"
#include "scene/3d/mesh_instance_3d.h"
#include "scene/3d/world_environment.h"
#include "scene/main/scene_tree.h"
#include "scene/main/window.h"
#include "scene/resources/3d/primitive_meshes.h"
#include "scene/resources/packed_scene.h"
#include "tests/test_macros.h"
#include "tests/test_utils.h"

namespace TestSanChaekHomeDoors {

inline MeshInstance3D *add_box(Node *p_parent, const Vector3 &p_low, const Vector3 &p_high) {
	Ref<BoxMesh> mesh;
	mesh.instantiate();
	mesh->set_size(p_high - p_low);
	MeshInstance3D *instance = memnew(MeshInstance3D);
	instance->set_mesh(mesh);
	instance->set_position((p_low + p_high) / 2.0);
	p_parent->add_child(instance);
	return instance;
}

// A corridor of 4 x 8 m along Z, with a door in the middle of each long wall. Behind a door is a room of 4 x 4 m.
struct Corridor {
	TestSanChaek::InputActions actions;
	Node3D *root = nullptr;
	HomeDoors3D *doors = nullptr;
	ZoneVisibility3D *visibility = nullptr;
	ReviewCamera3D *camera = nullptr;
	OmniLight3D *light = nullptr;

	// A home whose entrance is `p_away` metres from its scene's origin.
	static String save_home(const String &p_name, real_t p_away) {
		Node3D *home = memnew(Node3D);
		home->set_name(p_name);
		add_box(home, Vector3(p_away, -0.1, -2), Vector3(p_away + 4, 0, 2));
		add_box(home, Vector3(p_away, 2.7, -2), Vector3(p_away + 4, 2.8, 2));
		add_box(home, Vector3(p_away + 4, 0, -2), Vector3(p_away + 4.1, 2.7, 2));
		add_box(home, Vector3(p_away, 0, -2.1), Vector3(p_away + 4, 2.7, -2));
		add_box(home, Vector3(p_away, 0, 2), Vector3(p_away + 4, 2.7, 2.1));
		add_box(home, Vector3(p_away + 1, 0, -2), Vector3(p_away + 1.1, 2.7, 2))->set_visible(false); // A stand-in.
		ReviewCamera3D *own_camera = memnew(ReviewCamera3D); // Must not take over.
		own_camera->set_current(true);
		home->add_child(own_camera);
		home->add_child(memnew(WorldEnvironment));
		for (int i = 0; i < home->get_child_count(); i++) {
			home->get_child(i)->set_owner(home);
		}
		Ref<PackedScene> scene;
		scene.instantiate();
		REQUIRE(scene->pack(home) == OK);
		const String path = TestUtils::get_temp_path(p_name + ".tscn");
		REQUIRE(ResourceSaver::save(scene, path) == OK);
		memdelete(home);
		return path;
	}

	Node3D *add_leaf(const String &p_name, const Transform3D &p_hinge) {
		Node3D *leaf = memnew(Node3D);
		leaf->set_name(p_name);
		leaf->set_transform(p_hinge);
		add_box(leaf, Vector3(0, 0, -0.02), Vector3(1.2, 2.4, 0.02));
		root->add_child(leaf);
		return leaf;
	}

	Corridor(const StringName &p_open = StringName(), int p_homes = 3, int p_seed = 5) {
		actions.add_key("player_interact", Key::SPACE);
		root = memnew(Node3D);
		add_box(root, Vector3(-2.1, -0.1, -4), Vector3(2.1, 0, 4));
		for (const real_t side : { -1.0, 1.0 }) {
			const real_t a = MIN(side * 2.0, side * 2.1);
			add_box(root, Vector3(a, 0, -4), Vector3(a + 0.1, 2.7, -0.6));
			add_box(root, Vector3(a, 0, 0.6), Vector3(a + 0.1, 2.7, 4));
			add_box(root, Vector3(-2, 0, side * 4 - 0.05), Vector3(2, 2.7, side * 4 + 0.05));
		}
		add_leaf("RightLeaf", Transform3D(Basis(Vector3(0, 1, 0), -Math::PI / 2), Vector3(2, 0, -0.6)));
		add_leaf("LeftLeaf", Transform3D(Basis(Vector3(0, 1, 0), Math::PI / 2), Vector3(-2, 0, 0.6)));
		light = memnew(OmniLight3D);
		light->set_name("RightLight");
		light->set_param(Light3D::PARAM_ENERGY, 0.8);
		root->add_child(light);

		visibility = memnew(ZoneVisibility3D);
		visibility->set_name("Visibility");
		Dictionary corridor_only;
		Dictionary zone;
		zone["box"] = AABB(Vector3(-2, 0, -4), Vector3(4, 2.7, 8));
		corridor_only["corridor"] = zone;
		visibility->set_zones(corridor_only);
		root->add_child(visibility);

		doors = memnew(HomeDoors3D);
		PackedStringArray names;
		Dictionary homes;
		for (int i = 0; i < p_homes; i++) {
			const String name = "home_" + itos(i);
			names.push_back(name);
			Dictionary home;
			home["scene"] = save_home(name, i * 10);
			home["transform"] = Transform3D(Basis(), Vector3(-i * 10, 0, 0));
			home["rooms"] = Array{ AABB(Vector3(i * 10 + 0.1, 0, -2), Vector3(3.9, 2.7, 4)) };
			homes[name] = home;
		}
		Dictionary right;
		right["leaf"] = NodePath("../RightLeaf");
		right["transform"] = Transform3D(Basis(), Vector3(2, 0, 0));
		right["opening"] = AABB(Vector3(1.9, 0, -0.6), Vector3(0.3, 2.4, 1.2));
		right["homes"] = names;
		right["light"] = NodePath("../RightLight");
		Dictionary left;
		left["leaf"] = NodePath("../LeftLeaf");
		left["transform"] = Transform3D(Basis(Vector3(0, 1, 0), Math::PI), Vector3(-2, 0, 0));
		left["opening"] = AABB(Vector3(-2.2, 0, -0.6), Vector3(0.3, 2.4, 1.2));
		left["homes"] = names;
		Dictionary both;
		both["right"] = right;
		both["left"] = left;
		doors->set_doors(both);
		doors->set_homes(homes);
		Dictionary open_zones;
		open_zones["behind_right"] = zone;
		Dictionary of_right;
		for (const String &name : names) {
			of_right[name] = open_zones;
		}
		Dictionary zones;
		zones["right"] = of_right;
		doors->set_zones(zones);
		doors->set_zone_visibility(NodePath("../Visibility"));
		doors->set_seed(p_seed);
		doors->set_open_at_start(p_open);
		root->add_child(doors);

		camera = memnew(ReviewCamera3D);
		camera->set_position(Vector3(0, 1.6, 0));
		camera->set_move_mode(ReviewCamera3D::MOVE_WALK);
		root->add_child(camera);
		SceneTree::get_singleton()->get_root()->add_child(root);
		camera->make_current();
		HomeDoors3D::set_waits_for_homes(true);
	}

	~Corridor() {
		HomeDoors3D::set_waits_for_homes(false);
		SceneTree::get_singleton()->get_root()->remove_child(root);
		memdelete(root);
	}

	void run(double p_seconds) {
		for (int i = 0; i < Math::round(p_seconds * 60.0); i++) {
			SceneTree::get_singleton()->process(1.0 / 60.0);
		}
	}

	// Walks this way until it is reached or something is in the way.
	void walk(const Vector3 &p_way, double p_seconds) {
		face(p_way);
		Ref<InputEventKey> key;
		key.instantiate();
		key->set_physical_keycode(Key::W);
		key->set_pressed(true);
		Input::get_singleton()->parse_input_event(key);
		Input::get_singleton()->flush_buffered_events();
		run(p_seconds);
		key = key->duplicate();
		key->set_pressed(false);
		Input::get_singleton()->parse_input_event(key);
		Input::get_singleton()->flush_buffered_events();
	}

	void face(const Vector3 &p_way) {
		const double yaw = Math::atan2(-p_way.x, -p_way.z);
		const double turn = yaw - camera->get_global_basis().get_euler(EulerOrder::YXZ).y;
		camera->look(Vector2(-Math::rad_to_deg(turn) / camera->get_mouse_sensitivity(), 0));
	}

	void interact() {
		Ref<InputEventKey> key;
		key.instantiate();
		key->set_physical_keycode(Key::SPACE);
		key->set_pressed(true);
		SceneTree::get_singleton()->get_root()->push_input(key);
	}

	String state(const String &p_door) const { return Dictionary(doors->get_status()[p_door])["state"]; }
	String home(const String &p_door) const { return Dictionary(doors->get_status()[p_door])["home"]; }

	// What is solid on the way, or infinity.
	real_t get_free_way(const Vector3 &p_from, const Vector3 &p_to) const {
		PS3DT::RayParameters ray;
		ray.from = p_from;
		ray.to = p_to;
		ray.collision_mask = SpaceCollision::LAYER_WORLD;
		PS3DT::RayResult hit;
		if (!root->get_world_3d()->get_direct_space_state()->intersect_ray(ray, hit)) {
			return INFINITY;
		}
		return p_from.distance_to(hit.position);
	}
};

const Vector3 RIGHT(1, 0, 0);
const Vector3 LEFT(-1, 0, 0);

TEST_CASE("[SceneTree][sanchaek] A door opens into the home, closes, and is solid in every position") {
	Corridor c;
	c.run(0.1);
	CHECK(c.state("right") == "shut");
	CHECK_FALSE(c.light->is_visible());
	const Node3D *leaf = Object::cast_to<Node3D>(c.root->get_node(NodePath("RightLeaf")));
	const Vector3 above(0, 1, 0);
	c.walk(RIGHT, 0.2); // 0.3 m.
	CHECK(c.get_free_way(Vector3(0, 1, 0), Vector3(3.5, 1, 0)) == doctest::Approx(1.98).epsilon(0.01));

	c.face(Vector3(0, 0, -1));
	c.interact(); // Looks along the corridor.
	c.run(0.1);
	CHECK(c.state("right") == "shut");

	c.face(RIGHT);
	CHECK(c.doors->find_door_in_view() == StringName("right"));
	c.interact();
	bool solid = true;
	int moving = 0;
	for (int i = 0; i < 70; i++) {
		c.run(1.0 / 60.0);
		moving += c.state("right") == "opening";
		// Straight through the middle of the leaf, wherever it is.
		const Vector3 middle = leaf->get_global_transform().xform(Vector3(0.6, 1, 0));
		const Vector3 across = leaf->get_global_basis().get_column(2) * 0.3;
		solid = solid && c.get_free_way(middle + across, middle - across) < 0.3;
	}
	CHECK(solid);
	CHECK(moving == doctest::Approx(54).epsilon(0.05)); // 0.9 s.
	CHECK(c.state("right") == "open");
	const Vector3 end = leaf->get_global_transform().xform(Vector3(1.2, 0, 0));
	CHECK(end.x == doctest::Approx(2.0 + 1.2 * Math::sin(Math::deg_to_rad(86.0))).epsilon(0.001)); // Inside.
	CHECK(c.light->is_visible());
	CHECK(c.light->get_param(Light3D::PARAM_ENERGY) == doctest::Approx(0.8));
	CHECK(c.visibility->get_zones().has("behind_right"));
	CHECK(SceneTree::get_singleton()->get_root()->get_camera_3d() == c.camera);

	c.face(Vector3(0, 0, 1));
	CHECK(c.doors->find_door_in_view() == StringName());
	c.face(RIGHT); // Through the opening, past the leaf.
	c.interact();
	c.run(1.0);
	CHECK(c.state("right") == "shut");
	CHECK(leaf->get_transform().is_equal_approx(Transform3D(Basis(above, -Math::PI / 2), Vector3(2, 0, -0.6))));
	CHECK_FALSE(c.light->is_visible());
	CHECK(c.visibility->get_zones().has("corridor"));
	CHECK(c.doors->get_shown_home() == nullptr);
}

TEST_CASE("[SceneTree][sanchaek] A player in the way of a door stops it, and isn't moved") {
	Corridor c;
	c.doors->use_door("right");
	c.run(1.2);
	c.walk(RIGHT, 1.4); // Into the opening, 2.1 m.
	const Vector3 place = c.camera->get_global_position();
	CHECK(place.x == doctest::Approx(2.1).epsilon(0.03));
	c.doors->use_door("right");
	c.run(3.0);
	CHECK(c.state("right") == "closing");
	CHECK(c.camera->get_global_position().distance_to(place) < 0.001);

	c.walk(LEFT, 1.0); // Out of the way, so it shuts.
	CHECK(c.camera->get_global_position().x < 0.8);
	c.run(1.0);
	CHECK(c.state("right") == "shut");

	// The same from behind: the leaf turns towards someone inside.
	c.doors->use_door("right");
	c.run(1.2);
	c.walk(RIGHT, 2.2);
	c.walk(Vector3(0, 0, -1), 0.4);
	c.doors->use_door("right");
	c.run(1.2);
	REQUIRE(c.state("right") == "shut");
	c.walk(LEFT, 3.0); // Up to the shut door, in the way of the leaf.
	c.walk(Vector3(0, 0, 1), 0.3);
	c.walk(LEFT, 1.0);
	const Vector3 behind = c.camera->get_global_position();
	c.doors->use_door("right");
	c.run(2.0);
	CHECK(c.state("right") == "opening");
	CHECK(c.camera->get_global_position().distance_to(behind) < 0.001);
	c.walk(RIGHT, 2.0); // Steps back, and it goes on.
	CHECK(c.state("right") == "open");
}

TEST_CASE("[SceneTree][sanchaek] A home is swapped only when its door is shut and nobody is inside") {
	Vector<String> orders[3];
	for (int run = 0; run < 3; run++) {
		Corridor c(StringName(), 3, run == 2 ? 6 : 5);
		bool twice = false;
		for (int i = 0; i < 12; i++) {
			const String home = c.home("right");
			orders[run].push_back(home);
			c.doors->use_door("right");
			c.run(1.0);
			twice = twice || c.home("right") != home; // Not while it is open.
			c.doors->use_door("right");
			c.run(0.5);
			twice = twice || c.home("right") != home;
			c.run(0.6);
			twice = twice || c.home("right") == home;
		}
		CHECK_FALSE(twice);
	}
	CHECK(orders[0] == orders[1]);
	CHECK(orders[0] != orders[2]);

	Corridor c;
	const String home = c.home("right");
	c.doors->use_door("right");
	c.run(1.0);
	c.walk(RIGHT, 2.6);
	c.doors->use_door("right");
	c.run(1.5);
	CHECK(c.state("right") == "shut");
	CHECK(c.home("right") == home);
	CHECK(c.doors->get_shown_home() != nullptr);
	CHECK(c.doors->get_shown_home()->is_visible());
	c.walk(LEFT, 1.0); // To the door, which opens from inside with a key as well.
	c.camera->set_global_position(Vector3(3.6, 1.6, 0));
	c.face(LEFT);
	c.interact();
	c.run(1.2);
	CHECK(c.state("right") == "open");
	c.walk(LEFT, 2.5);
	c.doors->use_door("right");
	c.run(1.2);
	CHECK(c.home("right") != home);
}

TEST_CASE("[SceneTree][sanchaek] A second door shuts the first, and does nothing while the player is inside") {
	Corridor c;
	c.doors->use_door("right");
	c.run(1.0);
	c.doors->use_door("left");
	c.run(0.5);
	CHECK(c.state("right") == "closing");
	CHECK(c.state("left") == "shut");
	c.run(1.6);
	CHECK(c.state("right") == "shut");
	CHECK(c.state("left") == "open");
	const Node3D *leaf = Object::cast_to<Node3D>(c.root->get_node(NodePath("LeftLeaf")));
	CHECK(leaf->get_global_transform().xform(Vector3(1.2, 0, 0)).x < -3.0); // It turns into its home too.

	c.walk(LEFT, 2.6);
	c.doors->use_door("right");
	c.run(2.0);
	CHECK(c.state("left") == "open");
	CHECK(c.state("right") == "shut");
}

TEST_CASE("[SceneTree][sanchaek] A home that has arrived is solid, and nothing of it is left after it has gone") {
	Corridor c;
	const Vector3 from(2.5, 1, 1);
	const Vector3 to(7, 1, 1);
	c.run(0.5);
	CHECK(c.get_free_way(from, to) == INFINITY); // Hidden homes aren't solid.
	c.doors->use_door("right");
	c.run(1.0);
	CHECK(c.get_free_way(from, to) == doctest::Approx(3.5).epsilon(0.01)); // The stand-in isn't there.
	c.walk(RIGHT, 6.0);
	CHECK(c.camera->get_global_position().x == doctest::Approx(6.0 - ReviewCamera3D::BODY_RADIUS).epsilon(0.01));
	CHECK(c.camera->get_global_position().y == doctest::Approx(1.6).epsilon(0.02));

	const ObjectID home = c.doors->get_shown_home()->get_instance_id();
	c.walk(LEFT, 5.0);
	c.doors->use_door("right");
	c.run(1.5);
	CHECK(c.get_free_way(from, to) == INFINITY);
	CHECK(ObjectDB::get_instance(home) == nullptr);
}

TEST_CASE("[SceneTree][sanchaek] Homes load in the background, and three at most are in memory") {
	Corridor c;
	HomeDoors3D::set_waits_for_homes(false);
	int most = 0;
	int opened = 0;
	for (int i = 0; i < 12; i++) {
		const String door = i % 2 == 0 ? "left" : "right";
		c.doors->use_door(door);
		// It may wait for its home, but opens in the end, and only once the home is there.
		for (int frame = 0; frame < 3000 && c.state(door) != "open"; frame++) {
			c.run(1.0 / 60.0);
			most = MAX(most, c.doors->get_home_count());
			CHECK_FALSE((c.state(door) != "shut" && c.doors->get_shown_home() == nullptr));
			OS::get_singleton()->delay_usec(200);
		}
		opened += c.state(door) == "open";
	}
	CHECK(opened == 12);
	CHECK(most >= 2);
	CHECK(most <= HomeStock::MAX_HOMES);
}

TEST_CASE("[SceneTree][sanchaek] The homes behind two doors across from each other are both ready") {
	Corridor c;
	HomeDoors3D::set_waits_for_homes(false);
	const auto is_ready = [&c](const String &p_door) { return bool(Dictionary(c.doors->get_status()[p_door])["ready"]); };
	for (int frame = 0; frame < 3000 && !(is_ready("left") && is_ready("right")); frame++) {
		c.run(1.0 / 60.0);
		OS::get_singleton()->delay_usec(200);
	}
	CHECK(is_ready("left"));
	CHECK(is_ready("right"));
}

TEST_CASE("[SceneTree][sanchaek] A door can stand open from the start, and only one home may fit") {
	{
		Corridor c("right");
		CHECK(c.state("right") == "open");
		REQUIRE(c.doors->get_shown_home() != nullptr);
		CHECK(c.doors->get_shown_home()->is_visible());
		HomeDoors3D::freeze_all(c.root);
		c.run(0.5);
		CHECK(c.state("right") == "open");
	}
	Corridor c(StringName(), 1);
	for (int i = 0; i < 2; i++) {
		c.doors->use_door("right");
		c.run(1.0);
		CHECK(c.state("right") == "open");
		c.doors->use_door("right");
		c.run(1.2);
		CHECK(c.home("right") == "home_0");
	}
}

} // namespace TestSanChaekHomeDoors
