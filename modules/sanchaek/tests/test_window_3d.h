/**************************************************************************/
/*  test_window_3d.h                                                      */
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

#include "../rendering/graphics_options.h"
#include "../rendering/window_glass_3d.h"
#include "../rendering/room_probe_3d.h"
#include "../rendering/zone_visibility_3d.h"

#include "scene/3d/camera_3d.h"
#include "scene/3d/light_3d.h"
#include "scene/main/scene_tree.h"
#include "scene/main/window.h"
#include "scene/resources/3d/primitive_meshes.h"
#include "scene/resources/shader.h"
#include "tests/test_macros.h"

namespace TestSanChaekWindow {

inline WindowGlass3D *make_pane() {
	Ref<Shader> shader;
	shader.instantiate();
	shader->set_code("shader_type spatial;");
	Ref<ShaderMaterial> material;
	material.instantiate();
	material->set_shader(shader);
	Ref<QuadMesh> mesh;
	mesh.instantiate();
	mesh->set_size(Vector2(1.2, 1.2));
	mesh->set_material(material);
	WindowGlass3D *pane = memnew(WindowGlass3D);
	pane->set_mesh(mesh);
	return pane;
}

TEST_CASE("[sanchaek] WindowGlass3D fades from the probe to the exact reflection on the way to the glass") {
	CHECK(WindowGlass3D::share_at(2.5, 2.5) == 0);
	CHECK(WindowGlass3D::share_at(9.0, 2.5) == 0);
	CHECK(WindowGlass3D::share_at(1.7, 2.5) == 1);
	CHECK(WindowGlass3D::share_at(0.0, 0.0) == 0); // Never exact.
	float before = 0;
	for (int i = 0; i <= 50; i++) {
		const float share = WindowGlass3D::share_at(2.6 - 0.02 * i, 2.5);
		CHECK(share >= before);
		CHECK(share - before < 0.05); // No jump.
		before = share;
	}
	CHECK(before == 1);
}

TEST_CASE("[SceneTree][sanchaek] WindowGlass3D reflects exactly only close by, as the options say") {
	Node3D *root = memnew(Node3D);
	Camera3D *camera = memnew(Camera3D);
	WindowGlass3D *pane = make_pane();
	root->add_child(camera);
	root->add_child(pane);
	SceneTree::get_singleton()->get_root()->add_child(root);
	camera->make_current();
	CHECK((pane->get_layer_mask() & WindowGlass3D::LAYER) != 0);
	const auto exact_from = [&](const Vector3 &p_from) {
		camera->look_at_from_position(p_from, Vector3());
		pane->notification(Node::NOTIFICATION_INTERNAL_PROCESS);
		return pane->is_reflecting();
	};

	CHECK(exact_from(Vector3(0.3, 0, 1.5)));
	CHECK_FALSE(exact_from(Vector3(0.3, 0, 3.0)));
	CHECK(exact_from(Vector3(2.5, 0, 1.0))); // The nearest point of the glass counts, not its middle.
	GraphicsOptions::current.window_exact_distance = 4.0;
	CHECK(exact_from(Vector3(0.3, 0, 3.0)));
	GraphicsOptions::current.window_exact_distance = 0.0;
	CHECK_FALSE(exact_from(Vector3(0.3, 0, 1.5)));
	GraphicsOptions::current = GraphicsOptions();
	GraphicsOptions::current.window_strength = 0.0;
	CHECK_FALSE(exact_from(Vector3(0.3, 0, 1.5)));
	GraphicsOptions::current = GraphicsOptions();
	GraphicsOptions::current.window_reflections = false;
	CHECK_FALSE(exact_from(Vector3(0.3, 0, 1.5)));
	GraphicsOptions::current = GraphicsOptions();
	GraphicsOptions::current.mirror_reflections = false; // Mirrors have their own switch.
	CHECK(exact_from(Vector3(0.3, 0, 1.5)));
	GraphicsOptions::current = GraphicsOptions();

	SceneTree::get_singleton()->get_root()->remove_child(root);
	memdelete(root);
}

TEST_CASE("[SceneTree][sanchaek] RoomProbe3D takes a new picture after the light has changed and settled") {
	Node3D *root = memnew(Node3D);
	Camera3D *camera = memnew(Camera3D);
	RoomProbe3D *probe = memnew(RoomProbe3D);
	probe->set_size(Vector3(4, 3, 4));
	OmniLight3D *lamp = memnew(OmniLight3D);
	lamp->set_param(Light3D::PARAM_RANGE, 3);
	OmniLight3D *far_lamp = memnew(OmniLight3D);
	far_lamp->set_param(Light3D::PARAM_RANGE, 3);
	far_lamp->set_position(Vector3(20, 0, 0));
	root->add_child(camera);
	root->add_child(probe);
	root->add_child(lamp);
	root->add_child(far_lamp);
	SceneTree::get_singleton()->get_root()->add_child(root);
	camera->make_current();
	camera->look_at_from_position(Vector3(0, 0, 8), Vector3());
	// The number of frames in which a picture is taken, over half a second.
	const auto frames_taking = [&]() {
		int count = 0;
		for (int i = 0; i < 30; i++) {
			SceneTree::get_singleton()->process(1.0 / 60);
			count += probe->is_taking_picture();
		}
		return count;
	};
	const int one = RoomProbe3D::PICTURE_FRAMES;

	CHECK(frames_taking() == one); // The first one.
	CHECK(frames_taking() == 0);
	lamp->hide();
	CHECK(frames_taking() == one);
	lamp->show();
	CHECK(frames_taking() == one);
	lamp->set_color(Color(1, 0.5, 0.2));
	CHECK(frames_taking() == one);
	lamp->set_param(Light3D::PARAM_ENERGY, 1.01); // Nobody would notice.
	CHECK(frames_taking() == 0);
	far_lamp->hide(); // Doesn't reach the room.
	CHECK(frames_taking() == 0);

	DirectionalLight3D *sun = memnew(DirectionalLight3D);
	root->add_child(sun);
	CHECK(frames_taking() == one);
	sun->set_rotation(Vector3(-0.5, 0.3, 0));
	CHECK(frames_taking() == one);
	sun->set_position(Vector3(5, 5, 5)); // Means nothing for a sun.
	CHECK(frames_taking() == 0);
	memdelete(sun);
	CHECK(frames_taking() == one);

	// A moving light is followed when it stops.
	int while_moving = 0;
	for (int i = 0; i < 60; i++) {
		lamp->set_position(Vector3(0.06 * i - 1.8, 0, 0));
		SceneTree::get_singleton()->process(1.0 / 60);
		while_moving += probe->is_taking_picture();
	}
	CHECK(while_moving == 0);
	CHECK(frames_taking() == one);

	// Out of view it waits.
	camera->look_at_from_position(Vector3(0, 0, 8), Vector3(0, 0, 20));
	lamp->hide();
	CHECK(frames_taking() == 0);
	camera->look_at_from_position(Vector3(0, 0, 8), Vector3());
	CHECK(frames_taking() == one);
	GraphicsOptions::current.window_reflections = false; // Metal still needs the picture.
	GraphicsOptions::current.metal_reflections = false;
	lamp->show();
	CHECK(frames_taking() == 0);
	GraphicsOptions::current = GraphicsOptions();
	CHECK(frames_taking() == one);

	SceneTree::get_singleton()->get_root()->remove_child(root);
	memdelete(root);
}

TEST_CASE("[SceneTree][sanchaek] RoomProbe3D shows its picture to panes and metal, as the options say") {
	const auto painted = [](const Variant &p_metal) {
		Ref<Shader> shader;
		shader.instantiate();
		shader->set_code("shader_type spatial;");
		Ref<ShaderMaterial> material;
		material.instantiate();
		material->set_shader(shader);
		material->set_shader_parameter("metal", p_metal);
		Ref<BoxMesh> mesh;
		mesh.instantiate();
		mesh->set_material(material);
		MeshInstance3D *object = memnew(MeshInstance3D);
		object->set_mesh(mesh);
		return object;
	};
	Node3D *root = memnew(Node3D);
	RoomProbe3D *probe = memnew(RoomProbe3D);
	MeshInstance3D *brass = painted(1.0);
	MeshInstance3D *joined = painted(PackedFloat32Array({ 0.0, 1.0 }));
	MeshInstance3D *wall = painted(0.0);
	MeshInstance3D *other = painted(Variant());
	for (Node3D *node : { (Node3D *)probe, (Node3D *)brass, (Node3D *)joined, (Node3D *)wall, (Node3D *)other }) {
		root->add_child(node);
	}
	CHECK(RoomProbe3D::get_metal_share() == 0);
	SceneTree::get_singleton()->get_root()->add_child(root);
	const auto frame = []() { SceneTree::get_singleton()->process(1.0 / 60); };
	frame();
	CHECK(brass->get_layer_mask() == (1 | RoomProbe3D::METAL_LAYER));
	CHECK(joined->get_layer_mask() == (1 | RoomProbe3D::METAL_LAYER));
	CHECK(wall->get_layer_mask() == 1);
	CHECK(other->get_layer_mask() == 1);
	CHECK(RoomProbe3D::get_metal_share() == doctest::Approx(RoomProbe3D::METAL_SHARE));
	CHECK(probe->get_reflection_mask() == (WindowGlass3D::LAYER | RoomProbe3D::METAL_LAYER));

	MeshInstance3D *late = painted(1.0);
	root->add_child(late);
	frame();
	CHECK((late->get_layer_mask() & RoomProbe3D::METAL_LAYER) != 0);

	GraphicsOptions::current.window_reflections = false;
	GraphicsOptions::current.metal_strength = 2.0;
	frame();
	CHECK(probe->get_reflection_mask() == RoomProbe3D::METAL_LAYER);
	CHECK(RoomProbe3D::get_metal_share() == doctest::Approx(2 * RoomProbe3D::METAL_SHARE));
	GraphicsOptions::current = GraphicsOptions();
	GraphicsOptions::current.metal_reflections = false;
	frame();
	CHECK(probe->get_reflection_mask() == WindowGlass3D::LAYER);
	CHECK(RoomProbe3D::get_metal_share() == 0);
	GraphicsOptions::current = GraphicsOptions();
	frame();
	CHECK(RoomProbe3D::get_metal_share() > 0);

	SceneTree::get_singleton()->get_root()->remove_child(root);
	CHECK(RoomProbe3D::get_metal_share() == 0); // Without a probe there is nothing to reflect.
	memdelete(root);
}

TEST_CASE("[SceneTree][sanchaek] ZoneVisibility3D hides nothing around a probe that takes its picture") {
	// A sees B and B sees C. The probe is in B, the viewer in A, and the thing in C.
	Dictionary zones;
	const char *names[] = { "a", "b", "c" };
	const char *seen[] = { "a,b", "a,b,c", "b,c" };
	for (int i = 0; i < 3; i++) {
		Dictionary zone;
		zone["box"] = AABB(Vector3(4.2 * i, 0, 0), Vector3(4, 3, 4));
		zone["visible"] = String(seen[i]).split(",");
		zones[names[i]] = zone;
	}
	Node3D *root = memnew(Node3D);
	Camera3D *camera = memnew(Camera3D);
	root->add_child(camera);
	Ref<BoxMesh> box;
	box.instantiate();
	MeshInstance3D *thing = memnew(MeshInstance3D);
	thing->set_mesh(box);
	thing->set_position(Vector3(10.4, 1, 2));
	root->add_child(thing);
	RoomProbe3D *probe = memnew(RoomProbe3D);
	probe->set_size(Vector3(4, 3, 4));
	probe->set_position(Vector3(6.2, 1.5, 2));
	root->add_child(probe);
	ZoneVisibility3D *visibility = memnew(ZoneVisibility3D);
	visibility->set_zones(zones);
	root->add_child(visibility);
	SceneTree::get_singleton()->get_root()->add_child(root);
	camera->make_current();
	camera->look_at_from_position(Vector3(2, 1.5, 2), Vector3(8, 1.5, 2));

	for (int i = 0; i < 40; i++) {
		if (i == 20) {
			probe->renew();
		}
		SceneTree::get_singleton()->process(1.0 / 60);
		CHECK(visibility->is_geometry_hidden(thing) != probe->is_taking_picture());
	}
	CHECK_FALSE(probe->is_taking_picture());

	SceneTree::get_singleton()->get_root()->remove_child(root);
	memdelete(root);
}

} // namespace TestSanChaekWindow
