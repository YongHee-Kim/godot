/**************************************************************************/
/*  room_probe_3d.cpp                                                     */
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

#include "room_probe_3d.h"

#include "graphics_options.h"
#include "window_glass_3d.h"

#include "core/config/engine.h"
#include "core/config/project_settings.h"
#include "core/object/callable_mp.h"
#include "core/object/class_db.h"
#include "scene/3d/camera_3d.h"
#include "scene/3d/light_3d.h"
#include "scene/3d/mesh_instance_3d.h"
#include "scene/main/scene_tree.h"
#include "scene/main/viewport.h"
#include "scene/main/window.h"
#include "scene/resources/material.h"
#include "servers/rendering/rendering_server.h"

int RoomProbe3D::count = 0;
float RoomProbe3D::metal_share = 0;

void RoomProbe3D::_set_metal_share(float p_share) {
	if (p_share == metal_share) {
		return;
	}
	metal_share = p_share;
	if (ProjectSettings::get_singleton()->has_setting("shader_globals/metal_share")) {
		RenderingServer::get_singleton()->global_shader_parameter_set("metal_share", metal_share);
	}
}

bool RoomProbe3D::has_metal(const GeometryInstance3D *p_object) {
	const auto is_metal = [](const Ref<Material> &p_material) {
		const Ref<ShaderMaterial> material = p_material;
		// A number, or one for each kind of part of a joined surface.
		return material.is_valid() && material->get_shader_parameter("metal").booleanize();
	};
	if (is_metal(p_object->get_material_override())) {
		return true;
	}
	const MeshInstance3D *object = Object::cast_to<MeshInstance3D>(p_object);
	if (object == nullptr || object->get_mesh().is_null() || p_object->get_material_override().is_valid()) {
		return false;
	}
	for (int i = 0; i < object->get_mesh()->get_surface_count(); i++) {
		if (is_metal(object->get_active_material(i))) {
			return true;
		}
	}
	return false;
}

void RoomProbe3D::_collect(Node *p_node) {
	if (Object::cast_to<Light3D>(p_node) != nullptr) {
		lights.push_back(p_node->get_instance_id());
	} else if (GeometryInstance3D *object = Object::cast_to<GeometryInstance3D>(p_node)) {
		if (!(object->get_layer_mask() & METAL_LAYER) && has_metal(object)) {
			object->set_layer_mask(object->get_layer_mask() | METAL_LAYER);
		}
	}
	for (int i = 0; i < p_node->get_child_count(); i++) {
		_collect(p_node->get_child(i));
	}
}

void RoomProbe3D::_node_changed(Node *p_node) {
	if (Object::cast_to<Light3D>(p_node) != nullptr || Object::cast_to<GeometryInstance3D>(p_node) != nullptr) {
		nodes_known = false;
	}
}

uint32_t RoomProbe3D::get_light_signature() {
	if (!nodes_known) {
		lights.clear();
		_collect(get_tree()->get_root());
		nodes_known = true;
	}
	const auto steps = [](real_t p_value, real_t p_step) {
		return uint32_t(int32_t(Math::round(p_value / p_step)));
	};
	const AABB box = get_global_transform().xform(get_aabb());
	uint32_t hash = HASH_MURMUR3_SEED;
	for (const ObjectID &id : lights) {
		const Light3D *light = ObjectDB::get_instance<Light3D>(id);
		if (light == nullptr || !light->is_inside_tree() || !light->is_visible_in_tree() || light->is_editor_only()) {
			continue;
		}
		const Transform3D place = light->get_global_transform();
		const bool sun = Object::cast_to<DirectionalLight3D>(light) != nullptr;
		if (!sun && !place.xform(light->get_aabb()).intersects(box)) {
			continue;
		}
		hash = hash_murmur3_one_64(uint64_t(id), hash);
		const Color colour = light->get_color() * light->get_param(Light3D::PARAM_ENERGY);
		for (int i = 0; i < 3; i++) {
			// Brightness in steps of 5 %, because eyes see ratios. Directions in steps of about 1 degree.
			hash = hash_murmur3_one_32(steps(Math::log(MAX(colour[i], 0.001f)), 0.05), hash);
			hash = hash_murmur3_one_32(steps(place.basis.get_column(2).normalized()[i], 0.02), hash);
			hash = hash_murmur3_one_32(sun ? 0 : steps(place.origin[i], 0.05), hash);
		}
	}
	return hash;
}

void RoomProbe3D::renew() {
	// The renderer takes a new picture after any change of the probe's settings.
	RenderingServer::get_singleton()->reflection_probe_set_max_distance(get_base(), get_max_distance());
	frames_due = PICTURE_FRAMES;
}

bool RoomProbe3D::is_taking_picture() const {
	return taking;
}

bool RoomProbe3D::_is_in_view() const {
	const Camera3D *camera = get_viewport()->get_camera_3d();
	if (camera == nullptr) {
		return false;
	}
	const AABB box = get_global_transform().xform(get_aabb());
	for (const Plane &plane : camera->get_frustum()) {
		if (plane.is_point_over(box.get_support(-plane.normal))) {
			return false;
		}
	}
	return true;
}

void RoomProbe3D::_update(double p_delta) {
	const GraphicsOptions &options = GraphicsOptions::current;
	const bool windows = options.window_reflections && options.window_strength > 0;
	const bool metal = options.metal_reflections && options.metal_strength > 0;
	_set_metal_share(metal ? MIN(METAL_SHARE * options.metal_strength, 1.0f) : 0.0f);
	const uint32_t show_to = (windows ? WindowGlass3D::LAYER : 0) | (metal ? METAL_LAYER : 0);
	if (show_to != shown_to) {
		// The renderer looks up which objects receive a probe only when the probe appears, so hide it first.
		RenderingServer::get_singleton()->instance_set_visible(get_instance(), false);
		if (show_to != 0) {
			set_reflection_mask(show_to);
			RenderingServer::get_singleton()->instance_set_visible(get_instance(), is_visible_in_tree());
		}
		started = false;
		shown_to = show_to;
	}
	taking = false;
	if (shown_to == 0) {
		return;
	}

	const uint32_t now = get_light_signature();
	if (!started) {
		started = true;
		seen = taken = now;
		still_for = 0;
		renew();
	}
	if (now != seen) {
		seen = now;
		still_for = 0;
	} else if (seen != taken) {
		still_for += p_delta;
		if (still_for >= SETTLE_TIME) {
			taken = seen;
			renew();
		}
	}
	// The renderer waits until the box is in view, so the frames count from then on.
	if (frames_due > 0 && _is_in_view()) {
		taking = true;
		frames_due--;
	}
}

void RoomProbe3D::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_ENTER_TREE: {
			if (Engine::get_singleton()->is_editor_hint()) {
				break;
			}
			nodes_known = false;
			count++;
			started = false;
			get_tree()->connect("node_added", callable_mp(this, &RoomProbe3D::_node_changed));
			set_process_internal(true);
		} break;
		case NOTIFICATION_INTERNAL_PROCESS: {
			_update(get_process_delta_time());
		} break;
		case NOTIFICATION_EXIT_TREE: {
			if (get_tree()->is_connected("node_added", callable_mp(this, &RoomProbe3D::_node_changed))) {
				get_tree()->disconnect("node_added", callable_mp(this, &RoomProbe3D::_node_changed));
			}
			lights.clear();
			taking = false;
			if (!Engine::get_singleton()->is_editor_hint() && --count == 0) {
				_set_metal_share(0);
			}
		} break;
	}
}

void RoomProbe3D::_bind_methods() {
	ClassDB::bind_method(D_METHOD("renew"), &RoomProbe3D::renew);
	ClassDB::bind_method(D_METHOD("is_taking_picture"), &RoomProbe3D::is_taking_picture);
}

RoomProbe3D::RoomProbe3D() {
	set_process_priority(900); // After the cameras have moved, before ZoneVisibility3D hides rooms.
	shown_to = WindowGlass3D::LAYER | METAL_LAYER;
	set_reflection_mask(shown_to);
	set_as_interior(true);
	set_enable_box_projection(true);
	set_enable_shadows(true);
	set_ambient_mode(AMBIENT_DISABLED);
	set_blend_distance(0); // The panes are at the edge of the box, where the default would fade them out.
	set_max_distance(20);
}
