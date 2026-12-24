/**************************************************************************/
/*  space_collision.cpp                                                   */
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

#include "space_collision.h"

#include "core/templates/hash_map.h"
#include "scene/3d/mesh_instance_3d.h"
#include "scene/3d/physics/collision_shape_3d.h"
#include "scene/3d/physics/static_body_3d.h"
#include "scene/resources/3d/concave_polygon_shape_3d.h"
#include "scene/resources/mesh.h"

namespace {

const char *const PROP_FOLDERS[] = { "res://assets/props/", "res://assets/plants/", "res://assets/characters/" };
const char *const ARCHITECTURE_FOLDER = "res://assets/architecture/";

typedef HashMap<Ref<Mesh>, Ref<ConcavePolygonShape3D>> ShapeCache;

Ref<ConcavePolygonShape3D> _make_shape(const Ref<Mesh> &p_mesh, const Basis &p_basis) {
	Ref<ConcavePolygonShape3D> shape = p_mesh->create_trimesh_shape();
	if (shape.is_null()) {
		return shape; // The mesh has no triangles.
	}
	if (p_basis != Basis()) {
		Vector<Vector3> faces = shape->get_faces();
		Vector3 *corners = faces.ptrw();
		for (int i = 0; i < faces.size(); i++) {
			corners[i] = p_basis.xform(corners[i]);
		}
		shape->set_faces(faces);
	}
	shape->set_backface_collision_enabled(true); // Floors, ceilings and rooms have one side only.
	return shape;
}

int _add_bodies(Node *p_node, SpaceCollision::Kind p_kind, Node *p_holder, ShapeCache &r_shapes) {
	int count = 0;
	const MeshInstance3D *instance = Object::cast_to<MeshInstance3D>(p_node);
	if (instance != nullptr && instance->get_mesh().is_valid() && instance->is_visible_in_tree() && SpaceCollision::get_kind(p_node) == p_kind) {
		Transform3D place = instance->get_global_transform();
		Ref<ConcavePolygonShape3D> shape;
		if (place.basis.is_rotation()) {
			Ref<ConcavePolygonShape3D> &shared = r_shapes[instance->get_mesh()];
			if (shared.is_null()) {
				shared = _make_shape(instance->get_mesh(), Basis());
			}
			shape = shared;
		} else { // Bodies can't be scaled or mirrored, so the shape is.
			shape = _make_shape(instance->get_mesh(), place.basis);
			place.basis = Basis();
		}
		if (shape.is_valid()) {
			CollisionShape3D *collision = memnew(CollisionShape3D);
			collision->set_shape(shape);
			StaticBody3D *body = memnew(StaticBody3D);
			body->set_collision_layer(p_kind == SpaceCollision::KIND_WORLD ? SpaceCollision::LAYER_WORLD : SpaceCollision::LAYER_PROPS);
			body->set_collision_mask(0);
			body->set_transform(place);
			body->add_child(collision);
			p_holder->add_child(body);
			count++;
		}
	}
	for (int i = 0; i < p_node->get_child_count(false); i++) {
		count += _add_bodies(p_node->get_child(i, false), p_kind, p_holder, r_shapes);
	}
	return count;
}

} // namespace

SpaceCollision::Kind SpaceCollision::get_kind(const Node *p_mesh) {
	const Node *source = p_mesh;
	while (source != nullptr && source->get_scene_file_path().is_empty()) {
		source = source->get_parent();
	}
	if (source != nullptr) {
		for (const char *folder : PROP_FOLDERS) {
			if (source->get_scene_file_path().begins_with(folder)) {
				return KIND_PROP;
			}
		}
	}
	return KIND_WORLD;
}

bool SpaceCollision::has_architecture(const Node *p_root) {
	if (p_root->get_scene_file_path().begins_with(ARCHITECTURE_FOLDER)) {
		return true;
	}
	for (int i = 0; i < p_root->get_child_count(false); i++) {
		if (has_architecture(p_root->get_child(i, false))) {
			return true;
		}
	}
	return false;
}

int SpaceCollision::add_bodies(Node *p_root, Kind p_kind, Node *p_holder) {
	ShapeCache shapes;
	return _add_bodies(p_root, p_kind, p_holder, shapes);
}
