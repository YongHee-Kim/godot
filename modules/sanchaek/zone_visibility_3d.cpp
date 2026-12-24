/**************************************************************************/
/*  zone_visibility_3d.cpp                                                */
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

#include "zone_visibility_3d.h"

#include "mirror_3d.h"
#include "window_probe_3d.h"

#include "core/config/engine.h"
#include "core/object/class_db.h"
#include "scene/3d/camera_3d.h"
#include "scene/3d/visual_instance_3d.h"
#include "scene/main/viewport.h"
#include "servers/rendering/rendering_server.h"

void ZoneVisibility3D::_parse_zones() {
	parsed.clear();
	const Array names = zones.keys();
	for (int i = 0; i < names.size(); i++) {
		const Dictionary entry = zones[names[i]];
		Zone zone;
		zone.name = names[i];
		zone.box = entry.get("box", AABB());
		const PackedStringArray visible = entry.get("visible", PackedStringArray());
		for (int j = 0; j < names.size(); j++) {
			if (i == j || visible.has(String(names[j]))) {
				zone.visible.push_back(j); // A zone always sees itself.
			}
		}
		parsed.push_back(zone);
	}
}

void ZoneVisibility3D::_collect(Node *p_node, const Transform3D &p_to_local) {
	GeometryInstance3D *geometry = Object::cast_to<GeometryInstance3D>(p_node);
	if (geometry != nullptr) {
		Item item;
		item.id = geometry->get_instance_id();
		item.mirror = Object::cast_to<Mirror3D>(p_node) != nullptr;
		const AABB box = (p_to_local * geometry->get_global_transform()).xform(geometry->get_aabb()).grow(TOUCH_MARGIN);
		for (uint32_t i = 0; i < parsed.size(); i++) {
			if (parsed[i].box.intersects(box)) {
				item.zones.push_back(i);
			}
		}
		items.push_back(item);
	} else if (Object::cast_to<WindowProbe3D>(p_node) != nullptr) {
		probes.push_back(p_node->get_instance_id());
	}
	for (int i = 0; i < p_node->get_child_count(); i++) {
		_collect(p_node->get_child(i), p_to_local);
	}
}

void ZoneVisibility3D::_find_zones(const Vector3 &p_position, LocalVector<int> &r_zones) const {
	r_zones.clear();
	for (uint32_t i = 0; i < parsed.size(); i++) {
		if (parsed[i].box.grow(DOORWAY_MARGIN).has_point(p_position)) {
			r_zones.push_back(i);
		}
	}
}

void ZoneVisibility3D::_show_from(const LocalVector<int> &p_zones, LocalVector<bool> &r_shown) const {
	for (int zone : p_zones) {
		for (int seen : parsed[zone].visible) {
			r_shown[seen] = true;
		}
	}
}

void ZoneVisibility3D::_hide(Item &r_item, bool p_hide) {
	if (p_hide == r_item.hidden) {
		return;
	}
	GeometryInstance3D *geometry = ObjectDB::get_instance<GeometryInstance3D>(r_item.id);
	if (geometry != nullptr && geometry->is_inside_tree()) {
		RenderingServer::get_singleton()->instance_set_visible(geometry->get_instance(), !p_hide && geometry->is_visible_in_tree());
	}
	if (geometry != nullptr && r_item.mirror) {
		Object::cast_to<Mirror3D>(geometry)->set_out_of_sight(p_hide);
	}
	r_item.hidden = p_hide;
}

void ZoneVisibility3D::_show_all() {
	for (Item &item : items) {
		_hide(item, false);
	}
	shown.clear();
}

void ZoneVisibility3D::_update() {
	const Camera3D *camera = get_viewport()->get_camera_3d();
	if (camera == nullptr) {
		return;
	}
	if (!collected) {
		Node *space = get_parent();
		ERR_FAIL_NULL(space);
		_parse_zones();
		items.clear();
		probes.clear();
		_collect(space, get_global_transform().affine_inverse());
		collected = true;
	}

	LocalVector<int> now;
	_find_zones(get_global_transform().affine_inverse().xform(camera->get_global_position()), now);
	if (now.is_empty()) {
		if (!shown.is_empty()) {
			_show_all();
		}
		return;
	}

	LocalVector<bool> direct;
	direct.resize(parsed.size());
	for (bool &value : direct) {
		value = false;
	}
	_show_from(now, direct);
	LocalVector<bool> all(direct);
	for (const Item &item : items) {
		if (!item.mirror) {
			continue;
		}
		bool may_be_seen = false;
		for (int zone : item.zones) {
			may_be_seen = may_be_seen || direct[zone];
		}
		const Mirror3D *mirror = may_be_seen ? ObjectDB::get_instance<Mirror3D>(item.id) : nullptr;
		if (mirror != nullptr && mirror->can_be_seen()) {
			_show_from(item.zones, all);
		}
	}
	for (const ObjectID &id : probes) {
		const WindowProbe3D *probe = ObjectDB::get_instance<WindowProbe3D>(id);
		if (probe != nullptr && probe->is_taking_picture()) {
			LocalVector<int> around;
			_find_zones(get_global_transform().affine_inverse().xform(probe->get_global_position()), around);
			_show_from(around, all);
		}
	}
	bool same = all.size() == shown.size();
	for (uint32_t i = 0; same && i < all.size(); i++) {
		same = all[i] == shown[i];
	}
	if (same) {
		return;
	}
	shown = all;
	for (Item &item : items) {
		bool hide = !item.zones.is_empty();
		for (int zone : item.zones) {
			hide = hide && !shown[zone];
		}
		_hide(item, hide);
	}
}

void ZoneVisibility3D::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_ENTER_TREE: {
			set_process_internal(enabled && !Engine::get_singleton()->is_editor_hint());
		} break;
		case NOTIFICATION_INTERNAL_PROCESS: {
			_update();
		} break;
		case NOTIFICATION_EXIT_TREE: {
			_show_all();
			items.clear();
			probes.clear();
			collected = false;
		} break;
	}
}

void ZoneVisibility3D::set_zones(const Dictionary &p_zones) {
	zones = p_zones;
	_parse_zones();
	refresh();
	update_configuration_warnings();
}

Dictionary ZoneVisibility3D::get_zones() const {
	return zones;
}

void ZoneVisibility3D::set_enabled(bool p_enabled) {
	enabled = p_enabled;
	if (!enabled) {
		_show_all();
	}
	if (is_inside_tree()) {
		set_process_internal(enabled && !Engine::get_singleton()->is_editor_hint());
	}
}

bool ZoneVisibility3D::is_enabled() const {
	return enabled;
}

PackedStringArray ZoneVisibility3D::get_visible_zones(const Vector3 &p_position) const {
	LocalVector<int> found;
	_find_zones(p_position, found);
	HashSet<int> visible;
	for (int zone : found) {
		for (int seen : parsed[zone].visible) {
			visible.insert(seen);
		}
	}
	PackedStringArray names;
	for (uint32_t i = 0; i < parsed.size(); i++) {
		if (visible.has(i)) {
			names.push_back(parsed[i].name);
		}
	}
	return names;
}

void ZoneVisibility3D::refresh() {
	_show_all();
	collected = false;
}

int ZoneVisibility3D::get_geometry_count() const {
	return items.size();
}

int ZoneVisibility3D::get_hidden_count() const {
	int count = 0;
	for (const Item &item : items) {
		count += item.hidden;
	}
	return count;
}

bool ZoneVisibility3D::is_geometry_hidden(const Node *p_geometry) const {
	ERR_FAIL_NULL_V(p_geometry, false);
	for (const Item &item : items) {
		if (item.id == p_geometry->get_instance_id()) {
			return item.hidden;
		}
	}
	return false;
}

void ZoneVisibility3D::disable_all(Node *p_scene) {
	ZoneVisibility3D *zone_visibility = Object::cast_to<ZoneVisibility3D>(p_scene);
	if (zone_visibility != nullptr) {
		zone_visibility->set_enabled(false);
	}
	for (int i = 0; i < p_scene->get_child_count(); i++) {
		disable_all(p_scene->get_child(i));
	}
}

PackedStringArray ZoneVisibility3D::get_configuration_warnings() const {
	PackedStringArray warnings = Node3D::get_configuration_warnings();
	const Array names = zones.keys();
	for (const Variant &name : names) {
		const Dictionary entry = zones[name];
		for (const String &seen : PackedStringArray(entry.get("visible", PackedStringArray()))) {
			if (!zones.has(seen) && !zones.has(StringName(seen))) {
				warnings.push_back(vformat("Zone \"%s\" lists the unknown zone \"%s\".", name, seen));
			}
		}
	}
	return warnings;
}

void ZoneVisibility3D::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_zones", "zones"), &ZoneVisibility3D::set_zones);
	ClassDB::bind_method(D_METHOD("get_zones"), &ZoneVisibility3D::get_zones);
	ClassDB::bind_method(D_METHOD("set_enabled", "enabled"), &ZoneVisibility3D::set_enabled);
	ClassDB::bind_method(D_METHOD("is_enabled"), &ZoneVisibility3D::is_enabled);
	ClassDB::bind_method(D_METHOD("get_visible_zones", "position"), &ZoneVisibility3D::get_visible_zones);
	ClassDB::bind_method(D_METHOD("refresh"), &ZoneVisibility3D::refresh);
	ClassDB::bind_method(D_METHOD("get_geometry_count"), &ZoneVisibility3D::get_geometry_count);
	ClassDB::bind_method(D_METHOD("get_hidden_count"), &ZoneVisibility3D::get_hidden_count);

	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "enabled"), "set_enabled", "is_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::DICTIONARY, "zones"), "set_zones", "get_zones");
}

ZoneVisibility3D::ZoneVisibility3D() {
	set_process_priority(1000); // After the cameras have moved.
}
