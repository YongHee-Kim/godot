/**************************************************************************/
/*  test_zone_visibility_3d.h                                             */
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

#include "../rendering/zone_visibility_3d.h"

#include "core/object/class_db.h"
#include "scene/3d/camera_3d.h"
#include "scene/3d/light_3d.h"
#include "scene/3d/mesh_instance_3d.h"
#include "scene/main/scene_tree.h"
#include "scene/main/window.h"
#include "scene/resources/3d/primitive_meshes.h"
#include "tests/test_macros.h"

namespace TestSanChaekZoneVisibility {

// Three rooms in a row along X, 4 m each with 0.2 m walls. A sees B, B sees both, C sees B.
inline Dictionary make_zones() {
	const char *names[] = { "a", "b", "c" };
	const char *seen[] = { "a,b", "a,b,c", "b,c" };
	Dictionary zones;
	for (int i = 0; i < 3; i++) {
		Dictionary zone;
		zone["box"] = AABB(Vector3(4.2 * i, 0, 0), Vector3(4, 3, 4));
		zone["visible"] = String(seen[i]).split(",");
		zones[names[i]] = zone;
	}
	return zones;
}

struct Rooms {
	Node3D *root = memnew(Node3D);
	Camera3D *camera = memnew(Camera3D);
	ZoneVisibility3D *visibility = memnew(ZoneVisibility3D);
	MeshInstance3D *things[3];
	MeshInstance3D *wall = nullptr; // Between A and B.
	MeshInstance3D *sky = nullptr; // In no room.
	OmniLight3D *lamp = memnew(OmniLight3D);

	MeshInstance3D *box(const Vector3 &p_position, const Vector3 &p_size) {
		Ref<BoxMesh> mesh;
		mesh.instantiate();
		mesh->set_size(p_size);
		MeshInstance3D *instance = memnew(MeshInstance3D);
		instance->set_mesh(mesh);
		instance->set_position(p_position);
		root->add_child(instance);
		return instance;
	}

	Rooms() {
		root->add_child(camera);
		for (int i = 0; i < 3; i++) {
			things[i] = box(Vector3(4.2 * i + 2, 0.5, 2), Vector3(1, 1, 1));
		}
		wall = box(Vector3(4.1, 1.5, 2), Vector3(0.2, 3, 4));
		sky = box(Vector3(0, 40, 0), Vector3(1, 1, 1));
		lamp->set_position(Vector3(10.4, 2, 2)); // In C.
		root->add_child(lamp);
		visibility->set_zones(make_zones());
		root->add_child(visibility);
		SceneTree::get_singleton()->get_root()->add_child(root);
		camera->make_current();
	}

	void look_from(const Vector3 &p_position) {
		camera->set_position(p_position);
		visibility->notification(Node::NOTIFICATION_INTERNAL_PROCESS);
	}

	~Rooms() {
		SceneTree::get_singleton()->get_root()->remove_child(root);
		memdelete(root);
	}
};

TEST_CASE("[sanchaek] ZoneVisibility3D lists the zones seen from a position") {
	CHECK(ClassDB::can_instantiate("ZoneVisibility3D"));
	ZoneVisibility3D *visibility = memnew(ZoneVisibility3D);
	visibility->set("zones", make_zones());

	CHECK(String(",").join(visibility->get_visible_zones(Vector3(2, 1.6, 2))) == "a,b");
	CHECK(String(",").join(visibility->get_visible_zones(Vector3(10, 1.6, 2))) == "b,c");
	// In the doorway between A and B, both lists count.
	CHECK(String(",").join(visibility->get_visible_zones(Vector3(4.1, 1.6, 2))) == "a,b,c");
	CHECK(visibility->get_visible_zones(Vector3(2, 1.6, 50)).is_empty());
	CHECK(visibility->get_configuration_warnings().is_empty());

	Dictionary wrong = make_zones();
	Dictionary zone = wrong["a"];
	zone["visible"] = String("a,cellar").split(",");
	visibility->set_zones(wrong);
	CHECK(visibility->get_configuration_warnings().size() == 1);
	memdelete(visibility);
}

TEST_CASE("[SceneTree][sanchaek] ZoneVisibility3D hides geometry out of sight and nothing else") {
	Rooms rooms;
	ZoneVisibility3D *visibility = rooms.visibility;
	CHECK(visibility->is_processing_internal());

	rooms.look_from(Vector3(2, 1.6, 2));
	CHECK(visibility->get_geometry_count() == 5);
	CHECK(visibility->get_hidden_count() == 1);
	CHECK(visibility->is_geometry_hidden(rooms.things[2]));
	CHECK(rooms.things[2]->is_visible()); // The scene's own setting is not touched.
	CHECK(rooms.lamp->is_visible_in_tree());

	rooms.look_from(Vector3(10, 1.6, 2)); // In C. The wall belongs to A and B, so it stays.
	CHECK(visibility->get_hidden_count() == 1);
	CHECK(visibility->is_geometry_hidden(rooms.things[0]));
	CHECK_FALSE(visibility->is_geometry_hidden(rooms.wall));
	CHECK_FALSE(visibility->is_geometry_hidden(rooms.sky));

	rooms.look_from(Vector3(2, 1.6, 50)); // Outside: nothing is known, so everything is shown.
	CHECK(visibility->get_hidden_count() == 0);

	rooms.look_from(Vector3(2, 1.6, 2));
	CHECK(visibility->get_hidden_count() == 1);
	ZoneVisibility3D::disable_all(rooms.root);
	CHECK(visibility->get_hidden_count() == 0);
	CHECK_FALSE(visibility->is_processing_internal());
}

TEST_CASE("[SceneTree][sanchaek] ZoneVisibility3D follows removed geometry and refresh") {
	Rooms rooms;
	rooms.look_from(Vector3(2, 1.6, 2));
	memdelete(rooms.things[2]); // Deleted while hidden.
	rooms.look_from(Vector3(10, 1.6, 2));
	CHECK(rooms.visibility->is_geometry_hidden(rooms.things[0]));

	MeshInstance3D *added = rooms.box(Vector3(2, 0.5, 1), Vector3(1, 1, 1));
	rooms.visibility->refresh();
	rooms.look_from(Vector3(10, 1.6, 2));
	CHECK(rooms.visibility->is_geometry_hidden(added));
	CHECK(rooms.visibility->get_hidden_count() == 2);
}

} // namespace TestSanChaekZoneVisibility
