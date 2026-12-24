/**************************************************************************/
/*  home_doors_3d.cpp                                                   */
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

#include "home_doors_3d.h"

#include "../player/player_actions.h"
#include "../player/review_camera_3d.h"
#include "../player/space_collision.h"
#include "../rendering/zone_visibility_3d.h"

#include "core/config/engine.h"
#include "core/input/input_event.h"
#include "core/object/class_db.h"
#include "scene/3d/light_3d.h"
#include "scene/3d/mesh_instance_3d.h"
#include "scene/3d/physics/collision_shape_3d.h"
#include "scene/3d/physics/static_body_3d.h"
#include "scene/main/viewport.h"
#include "scene/resources/3d/box_shape_3d.h"
#include "scene/resources/3d/world_3d.h"
#include "servers/physics_3d/physics_server_3d.h"

bool HomeDoors3D::waits_for_homes = false;

// The box around all meshes at or below a node, in the space that `p_to_space` leads to.
static void _add_boxes(const Node *p_node, const Transform3D &p_to_space, AABB &r_box, bool &r_found) {
	const MeshInstance3D *mesh = Object::cast_to<MeshInstance3D>(p_node);
	if (mesh != nullptr && mesh->get_mesh().is_valid()) {
		const AABB box = (p_to_space * mesh->get_global_transform()).xform(mesh->get_aabb());
		r_box = r_found ? r_box.merge(box) : box;
		r_found = true;
	}
	for (int i = 0; i < p_node->get_child_count(); i++) {
		_add_boxes(p_node->get_child(i), p_to_space, r_box, r_found);
	}
}

// --- Setting up ------------------------------------------------------------------------------

bool HomeDoors3D::_parse_door(const StringName &p_name, const Dictionary &p_entry, Door &r_door) {
	const NodePath leaf_path = p_entry.get("leaf", NodePath());
	r_door.name = p_name;
	r_door.leaf = Object::cast_to<Node3D>(get_node_or_null(leaf_path));
	ERR_FAIL_NULL_V_MSG(r_door.leaf, false, vformat("HomeDoors3D: the leaf of the door \"%s\" isn't a Node3D: %s.", p_name, String(leaf_path)));
	ERR_FAIL_COND_V_MSG(!r_door.leaf->get_global_basis().orthonormalized().is_equal_approx(r_door.leaf->get_global_basis()), false, vformat("HomeDoors3D: the leaf of the door \"%s\" is scaled.", p_name));
	bool found = false;
	_add_boxes(r_door.leaf, r_door.leaf->get_global_transform().affine_inverse(), r_door.box, found);
	ERR_FAIL_COND_V_MSG(!found, false, vformat("HomeDoors3D: the leaf of the door \"%s\" has no mesh.", p_name));
	for (const int axis : { Vector3::AXIS_X, Vector3::AXIS_Z }) {
		if (r_door.box.size[axis] < LEAF_THICKNESS) {
			r_door.box.position[axis] -= (LEAF_THICKNESS - r_door.box.size[axis]) / 2.0;
			r_door.box.size[axis] = LEAF_THICKNESS;
		}
	}
	r_door.shut = r_door.leaf->get_transform();
	r_door.place = p_entry.get("transform", Transform3D());
	r_door.opening = p_entry.get("opening", AABB());

	if (p_entry.has("light")) {
		r_door.light = Object::cast_to<Light3D>(get_node_or_null(p_entry["light"]));
		ERR_FAIL_NULL_V_MSG(r_door.light, false, vformat("HomeDoors3D: the light of the door \"%s\" isn't a Light3D.", p_name));
		r_door.light_energy = r_door.light->get_param(Light3D::PARAM_ENERGY);
		r_door.light->set_visible(false);
	}

	r_door.home = source->choose(p_name, StringName());
	ERR_FAIL_COND_V_MSG(r_door.home == StringName(), false, vformat("HomeDoors3D: no home fits behind the door \"%s\".", p_name));

	// The home lies on the side of the leaf where its nearest room is.
	const Transform3D to_leaf = r_door.leaf->get_global_transform().affine_inverse() * get_global_transform() * _get_home_place(r_door);
	const Vector3 middle = r_door.box.get_center();
	real_t least = INFINITY;
	real_t side = 0.0;
	for (const AABB &room : source->get_rooms(r_door.home)) {
		const AABB box = to_leaf.xform(room);
		const real_t distance = middle.clamp(box.position, box.get_end()).distance_squared_to(middle);
		if (distance < least) {
			least = distance;
			// Turning by a positive angle moves the leaf's middle this way.
			side = Vector3(0, 1, 0).cross(Vector3(middle.x, 0, middle.z)).dot(box.get_center() - middle);
		}
	}
	ERR_FAIL_COND_V_MSG(side == 0.0, false, vformat("HomeDoors3D: the home \"%s\" has no rooms, or the leaf of the door \"%s\" has its hinge in the middle.", r_door.home, p_name));
	r_door.direction = side > 0.0 ? 1.0 : -1.0;
	return true;
}

void HomeDoors3D::_start() {
	source = memnew(SceneHomeSource(homes, doors, seed));
	stock = memnew(HomeStock(source, this));
	for (const KeyValue<Variant, Variant> &E : doors) {
		Door door;
		if (!_parse_door(E.key, E.value, door)) {
			continue;
		}
		Ref<BoxShape3D> shape;
		shape.instantiate();
		shape->set_size(door.box.size);
		CollisionShape3D *collision = memnew(CollisionShape3D);
		collision->set_shape(shape);
		collision->set_position(door.box.get_center());
		door.body = memnew(StaticBody3D);
		door.body->set_collision_layer(SpaceCollision::LAYER_WORLD);
		door.body->set_collision_mask(0);
		door.body->add_child(collision);
		door.leaf->add_child(door.body, false, INTERNAL_MODE_BACK);
		door.leaf->add_to_group(SpaceCollision::OWN_BODIES);
		door.body_id = door.body->get_instance_id();
		parsed.push_back(door);
	}
	const ZoneVisibility3D *visibility = Object::cast_to<ZoneVisibility3D>(get_node_or_null(zone_visibility));
	if (visibility != nullptr) {
		shut_zones = visibility->get_zones();
	} else if (!zone_visibility.is_empty()) {
		ERR_PRINT(vformat("HomeDoors3D: there is no ZoneVisibility3D at %s.", String(zone_visibility)));
	}
	PlayerActions::warn_missing("HomeDoors3D", { "player_interact" });
	set_process_internal(true);
	set_process_unhandled_input(true);

	if (open_at_start == StringName()) {
		return;
	}
	for (int i = 0; i < int(parsed.size()); i++) {
		if (parsed[i].name == open_at_start) {
			pending = i;
		}
	}
	ERR_FAIL_COND_MSG(pending < 0, vformat("HomeDoors3D: open_at_start names the unknown door \"%s\".", open_at_start));
	LocalVector<HomeStock::Wish> wishes;
	_get_wishes(wishes);
	stock->finish(wishes, open_at_start, _get_player().props);
	if (stock->get_ready(open_at_start) != nullptr) {
		const int door = pending;
		_open(door);
		_turn(parsed[door], 1.0);
		parsed[door].state = DOOR_OPEN;
	}
}

void HomeDoors3D::_stop() {
	set_process_internal(false);
	set_process_unhandled_input(false);
	if (stock != nullptr) {
		memdelete(stock);
		memdelete(source);
		stock = nullptr;
		source = nullptr;
	}
	for (Door &door : parsed) {
		StaticBody3D *body = ObjectDB::get_instance<StaticBody3D>(door.body_id);
		if (body != nullptr) { // The leaf is still there: only this node goes.
			_turn(door, 0.0);
			body->queue_free();
		}
	}
	parsed.clear();
	active = pending = last_used = nearest = second_nearest = -1;
}

// --- Where the player is ---------------------------------------------------------------------

HomeDoors3D::Player HomeDoors3D::_get_player() const {
	Player player;
	Camera3D *camera = get_viewport()->get_camera_3d();
	if (camera == nullptr) {
		return player;
	}
	player.present = true;
	player.eye = camera->get_global_position();
	ReviewCamera3D *walker = Object::cast_to<ReviewCamera3D>(camera);
	player.walking = walker != nullptr && walker->is_walking();
	player.props = walker != nullptr && walker->is_colliding_with_props();
	return player;
}

Transform3D HomeDoors3D::_get_home_place(const Door &p_door) const {
	return p_door.place * source->get_transform(p_door.home);
}

bool HomeDoors3D::_is_inside(const Door &p_door, const Vector3 &p_eye) const {
	const Vector3 here = get_global_transform().affine_inverse().xform(p_eye);
	if (p_door.state != DOOR_SHUT && p_door.opening.has_point(here)) {
		return true;
	}
	const Vector3 at_home = _get_home_place(p_door).affine_inverse().xform(here);
	for (const AABB &room : source->get_rooms(p_door.home)) {
		if (room.grow(ROOM_MARGIN).has_point(at_home)) {
			return true;
		}
	}
	return false;
}

void HomeDoors3D::_find_nearest(const Player &p_player) {
	if (!p_player.present) {
		return;
	}
	const Vector3 here = get_global_transform().affine_inverse().xform(p_player.eye);
	int best[2] = { -1, -1 };
	real_t least[2] = { INFINITY, INFINITY };
	for (int i = 0; i < int(parsed.size()); i++) {
		if (i == active) {
			continue;
		}
		const real_t distance = parsed[i].opening.get_center().distance_to(here) - (i == nearest || i == second_nearest ? NEARER : 0.0);
		if (distance < least[0]) {
			least[1] = least[0];
			best[1] = best[0];
			least[0] = distance;
			best[0] = i;
		} else if (distance < least[1]) {
			least[1] = distance;
			best[1] = i;
		}
	}
	nearest = best[0];
	second_nearest = best[1];
}

StringName HomeDoors3D::find_door_in_view() const {
	ERR_FAIL_COND_V(!is_inside_tree(), StringName());
	Camera3D *camera = get_viewport()->get_camera_3d();
	if (camera == nullptr) {
		return StringName();
	}
	uint32_t solid = SpaceCollision::LAYER_WORLD;
	ReviewCamera3D *walker = Object::cast_to<ReviewCamera3D>(camera);
	if (walker != nullptr) {
		walker->make_collision(); // A door must not be opened through a wall.
		solid |= walker->is_colliding_with_props() ? SpaceCollision::LAYER_PROPS : 0;
	}
	PS3DT::RayParameters ray;
	ray.from = camera->get_global_position();
	ray.to = ray.from - camera->get_global_basis().get_column(2).normalized() * reach;
	ray.collision_mask = solid;
	ray.hit_back_faces = true;
	PS3DT::RayResult hit;
	if (get_world_3d()->get_direct_space_state()->intersect_ray(ray, hit)) {
		for (const Door &door : parsed) {
			if (hit.collider_id == door.body_id) {
				return door.name;
			}
		}
		ray.to = hit.position;
	}
	// An open leaf stands aside, so looking through its opening counts too, but not for somebody who stands in it.
	if (active >= 0 && parsed[active].state != DOOR_SHUT) {
		const Transform3D to_local = get_global_transform().affine_inverse();
		const Vector3 from = to_local.xform(ray.from);
		const AABB &opening = parsed[active].opening;
		if (!opening.has_point(from) && opening.intersects_segment(from, to_local.xform(ray.to))) {
			return parsed[active].name;
		}
	}
	return StringName();
}

// --- The leaf --------------------------------------------------------------------------------

double HomeDoors3D::_get_angle(const Door &p_door, double p_turned) const {
	return Math::deg_to_rad(open_angle) * Math::smoothstep(0.0, 1.0, p_turned) * p_door.direction;
}

// From the middle of the player to the leaf, level. Infinite if they are above or below it.
double HomeDoors3D::_get_distance(const Door &p_door, double p_turned, const Vector3 &p_eye) const {
	const Transform3D leaf = p_door.leaf->get_parent_node_3d() != nullptr ? p_door.leaf->get_parent_node_3d()->get_global_transform() : Transform3D();
	const Transform3D turned = leaf * p_door.shut * Transform3D(Basis(Vector3(0, 1, 0), _get_angle(p_door, p_turned)), Vector3());
	const Vector3 eye = turned.affine_inverse().xform(p_eye);
	const Vector3 end = p_door.box.get_end();
	if (eye.y < p_door.box.position.y || eye.y > end.y + 0.5) {
		return INFINITY;
	}
	return Vector2(eye.x - CLAMP(eye.x, p_door.box.position.x, end.x), eye.z - CLAMP(eye.z, p_door.box.position.z, end.z)).length();
}

void HomeDoors3D::_turn(Door &r_door, double p_turned) {
	r_door.turned = p_turned;
	r_door.leaf->set_transform(r_door.shut * Transform3D(Basis(Vector3(0, 1, 0), _get_angle(r_door, p_turned)), Vector3()));
	if (r_door.light != nullptr) {
		r_door.light->set_visible(p_turned > 0.0);
		r_door.light->set_param(Light3D::PARAM_ENERGY, r_door.light_energy * Math::smoothstep(0.0, 1.0, p_turned));
	}
}

void HomeDoors3D::_move(Door &r_door, double p_delta, const Player &p_player) {
	if (r_door.state != DOOR_OPENING && r_door.state != DOOR_CLOSING) {
		return;
	}
	const double goal = r_door.state == DOOR_OPENING ? 1.0 : 0.0;
	const double full = Math::move_toward(r_door.turned, goal, open_seconds > 0.0 ? p_delta / open_seconds : 1.0);
	const int steps = MAX(1, int(Math::ceil(Math::abs(full - r_door.turned) * 1.5 * open_angle / STEP_DEGREES))); // It is 1.5 times as fast in the middle.
	const double from = r_door.turned;
	double turned = from;
	for (int i = 1; i <= steps; i++) {
		const double next = i == steps ? full : Math::lerp(from, full, double(i) / steps);
		if (p_player.walking) {
			const double distance = _get_distance(r_door, next, p_player.eye);
			if (distance < ReviewCamera3D::BODY_RADIUS + PLAYER_GAP && distance < _get_distance(r_door, turned, p_player.eye)) {
				break; // In its way. It goes on when they have stepped aside.
			}
		}
		turned = next;
	}
	if (turned != from) {
		_turn(r_door, turned);
	}
	if (turned == goal) {
		r_door.state = r_door.state == DOOR_OPENING ? DOOR_OPEN : DOOR_SHUT;
	}
}

// --- Opening, closing and swapping -----------------------------------------------------------

void HomeDoors3D::_set_zones(const Dictionary &p_zones) {
	ZoneVisibility3D *visibility = Object::cast_to<ZoneVisibility3D>(get_node_or_null(zone_visibility));
	if (visibility != nullptr) {
		visibility->set_zones(p_zones);
	}
}

void HomeDoors3D::_open(int p_door) {
	Door &door = parsed[p_door];
	Node3D *home = stock->get_ready(door.name);
	ERR_FAIL_NULL(home);
	active = last_used = p_door;
	pending = -1;
	home->set_visible(true);
	home->set_process_mode(PROCESS_MODE_INHERIT);
	const Dictionary of_door = zones.get(door.name, Dictionary());
	_set_zones(of_door.get(door.home, shut_zones));
	door.state = DOOR_OPENING;
}

// The door is shut and nobody is inside, so its home goes and another one comes.
void HomeDoors3D::_swap(int p_door) {
	Door &door = parsed[p_door];
	Node3D *home = stock->get_ready(door.name);
	if (home != nullptr) {
		home->set_visible(false);
		home->set_process_mode(PROCESS_MODE_DISABLED);
	}
	_set_zones(shut_zones);
	active = -1;
	const StringName next = source->choose(door.name, door.home);
	if (next != StringName()) { // Otherwise only one home fits, and it stays.
		door.home = next;
	}
}

void HomeDoors3D::use_door(const StringName &p_door) {
	int used = -1;
	for (int i = 0; i < int(parsed.size()); i++) {
		if (parsed[i].name == p_door) {
			used = i;
		}
	}
	ERR_FAIL_COND_MSG(used < 0, vformat("HomeDoors3D: there is no door \"%s\".", p_door));
	if (active < 0 || active == used) {
		if (active < 0) {
			pending = pending == used ? -1 : used;
			return;
		}
		Door &door = parsed[used];
		door.state = door.state == DOOR_OPENING || door.state == DOOR_OPEN ? DOOR_CLOSING : DOOR_OPENING;
		pending = -1;
		return;
	}
	const Player player = _get_player();
	if (player.present && _is_inside(parsed[active], player.eye)) {
		return;
	}
	pending = pending == used ? -1 : used;
	if (parsed[active].state != DOOR_SHUT) {
		parsed[active].state = DOOR_CLOSING;
	}
}

void HomeDoors3D::_get_wishes(LocalVector<HomeStock::Wish> &r_wishes) const {
	for (const int door : { active, pending, last_used, nearest, second_nearest }) {
		if (door < 0 || r_wishes.size() >= HomeStock::MAX_HOMES) {
			continue;
		}
		const HomeStock::Wish wish = { parsed[door].name, parsed[door].home, _get_home_place(parsed[door]) };
		if (!r_wishes.has(wish)) {
			r_wishes.push_back(wish);
		}
	}
}

void HomeDoors3D::_update(double p_delta) {
	const Player player = _get_player();
	if (active >= 0) {
		Door &door = parsed[active];
		_move(door, p_delta, player);
		if (door.state == DOOR_SHUT) {
			if (player.present && _is_inside(door, player.eye)) {
				pending = -1;
			} else {
				_swap(active);
			}
		}
	}
	_find_nearest(player);

	LocalVector<HomeStock::Wish> wishes;
	_get_wishes(wishes);
	if (active < 0 && pending >= 0 && waits_for_homes) {
		stock->finish(wishes, parsed[pending].name, player.props);
	} else {
		stock->update(wishes, player.props);
	}
	for (int i = 0; i < int(parsed.size()); i++) {
		if (i != active && stock->has_failed(parsed[i].name)) { // The error has been printed.
			const StringName next = source->choose(parsed[i].name, parsed[i].home);
			if (next != StringName()) {
				parsed[i].home = next;
			} else if (pending == i) {
				pending = -1;
			}
		}
	}
	if (active < 0 && pending >= 0 && stock->get_ready(parsed[pending].name) != nullptr) {
		_open(pending);
	}
}

void HomeDoors3D::unhandled_input(const Ref<InputEvent> &p_event) {
	if (stock == nullptr || !PlayerActions::is_press(p_event, SNAME("player_interact"))) {
		return;
	}
	const ReviewCamera3D *walker = Object::cast_to<ReviewCamera3D>(get_viewport()->get_camera_3d());
	if (walker != nullptr && (walker->is_playing() || !walker->is_free_fly_enabled())) {
		return;
	}
	const StringName door = find_door_in_view();
	if (door != StringName()) {
		use_door(door);
		get_viewport()->set_input_as_handled();
	}
}

void HomeDoors3D::_notification(int p_what) {
	if (Engine::get_singleton()->is_editor_hint()) {
		return;
	}
	switch (p_what) {
		case NOTIFICATION_READY: {
			_start();
		} break;
		case NOTIFICATION_INTERNAL_PROCESS: {
			_update(get_process_delta_time());
		} break;
		case NOTIFICATION_EXIT_TREE: {
			_stop();
		} break;
	}
}

// --- For the harness and the tests -----------------------------------------------------------

Dictionary HomeDoors3D::get_status() const {
	static const char *const STATES[] = { "shut", "opening", "open", "closing" };
	Dictionary status;
	for (const Door &door : parsed) {
		Dictionary entry;
		entry["state"] = STATES[door.state];
		entry["home"] = String(door.home);
		entry["ready"] = stock->get_ready(door.name) != nullptr;
		status[String(door.name)] = entry;
	}
	return status;
}

int HomeDoors3D::get_home_count() const {
	return stock != nullptr ? stock->get_count() : 0;
}

Node3D *HomeDoors3D::get_shown_home() const {
	return active >= 0 ? stock->get_ready(parsed[active].name) : nullptr;
}

void HomeDoors3D::set_waits_for_homes(bool p_wait) {
	waits_for_homes = p_wait;
}

void HomeDoors3D::freeze_all(Node *p_scene) {
	HomeDoors3D *home_doors = Object::cast_to<HomeDoors3D>(p_scene);
	if (home_doors != nullptr) {
		home_doors->set_process_internal(false);
		home_doors->set_process_unhandled_input(false);
	}
	for (int i = 0; i < p_scene->get_child_count(); i++) {
		freeze_all(p_scene->get_child(i));
	}
}

void HomeDoors3D::collect_status(Node *p_scene, Dictionary &r_status) {
	const HomeDoors3D *home_doors = Object::cast_to<HomeDoors3D>(p_scene);
	if (home_doors != nullptr) {
		r_status.merge(home_doors->get_status());
	}
	for (int i = 0; i < p_scene->get_child_count(); i++) {
		collect_status(p_scene->get_child(i), r_status);
	}
}

// --- Properties ------------------------------------------------------------------------------

void HomeDoors3D::set_doors(const Dictionary &p_doors) {
	doors = p_doors;
}

Dictionary HomeDoors3D::get_doors() const {
	return doors;
}

void HomeDoors3D::set_homes(const Dictionary &p_homes) {
	homes = p_homes;
}

Dictionary HomeDoors3D::get_homes() const {
	return homes;
}

void HomeDoors3D::set_zones(const Dictionary &p_zones) {
	zones = p_zones;
}

Dictionary HomeDoors3D::get_zones() const {
	return zones;
}

void HomeDoors3D::set_zone_visibility(const NodePath &p_path) {
	zone_visibility = p_path;
}

NodePath HomeDoors3D::get_zone_visibility() const {
	return zone_visibility;
}

void HomeDoors3D::set_seed(int64_t p_seed) {
	seed = p_seed;
}

int64_t HomeDoors3D::get_seed() const {
	return seed;
}

void HomeDoors3D::set_open_angle(double p_degrees) {
	open_angle = CLAMP(p_degrees, 1.0, 180.0);
}

double HomeDoors3D::get_open_angle() const {
	return open_angle;
}

void HomeDoors3D::set_open_seconds(double p_seconds) {
	open_seconds = MAX(p_seconds, 0.0);
}

double HomeDoors3D::get_open_seconds() const {
	return open_seconds;
}

void HomeDoors3D::set_reach(double p_metres) {
	reach = MAX(p_metres, 0.0);
}

double HomeDoors3D::get_reach() const {
	return reach;
}

void HomeDoors3D::set_open_at_start(const StringName &p_door) {
	open_at_start = p_door;
}

StringName HomeDoors3D::get_open_at_start() const {
	return open_at_start;
}

void HomeDoors3D::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_doors", "doors"), &HomeDoors3D::set_doors);
	ClassDB::bind_method(D_METHOD("get_doors"), &HomeDoors3D::get_doors);
	ClassDB::bind_method(D_METHOD("set_homes", "homes"), &HomeDoors3D::set_homes);
	ClassDB::bind_method(D_METHOD("get_homes"), &HomeDoors3D::get_homes);
	ClassDB::bind_method(D_METHOD("set_zones", "zones"), &HomeDoors3D::set_zones);
	ClassDB::bind_method(D_METHOD("get_zones"), &HomeDoors3D::get_zones);
	ClassDB::bind_method(D_METHOD("set_zone_visibility", "path"), &HomeDoors3D::set_zone_visibility);
	ClassDB::bind_method(D_METHOD("get_zone_visibility"), &HomeDoors3D::get_zone_visibility);
	ClassDB::bind_method(D_METHOD("set_seed", "seed"), &HomeDoors3D::set_seed);
	ClassDB::bind_method(D_METHOD("get_seed"), &HomeDoors3D::get_seed);
	ClassDB::bind_method(D_METHOD("set_open_angle", "degrees"), &HomeDoors3D::set_open_angle);
	ClassDB::bind_method(D_METHOD("get_open_angle"), &HomeDoors3D::get_open_angle);
	ClassDB::bind_method(D_METHOD("set_open_seconds", "seconds"), &HomeDoors3D::set_open_seconds);
	ClassDB::bind_method(D_METHOD("get_open_seconds"), &HomeDoors3D::get_open_seconds);
	ClassDB::bind_method(D_METHOD("set_reach", "metres"), &HomeDoors3D::set_reach);
	ClassDB::bind_method(D_METHOD("get_reach"), &HomeDoors3D::get_reach);
	ClassDB::bind_method(D_METHOD("set_open_at_start", "door"), &HomeDoors3D::set_open_at_start);
	ClassDB::bind_method(D_METHOD("get_open_at_start"), &HomeDoors3D::get_open_at_start);
	ClassDB::bind_method(D_METHOD("find_door_in_view"), &HomeDoors3D::find_door_in_view);
	ClassDB::bind_method(D_METHOD("use_door", "door"), &HomeDoors3D::use_door);
	ClassDB::bind_method(D_METHOD("get_status"), &HomeDoors3D::get_status);
	ClassDB::bind_method(D_METHOD("get_home_count"), &HomeDoors3D::get_home_count);
	ClassDB::bind_method(D_METHOD("get_shown_home"), &HomeDoors3D::get_shown_home);

	ADD_PROPERTY(PropertyInfo(Variant::DICTIONARY, "doors"), "set_doors", "get_doors");
	ADD_PROPERTY(PropertyInfo(Variant::DICTIONARY, "homes"), "set_homes", "get_homes");
	ADD_PROPERTY(PropertyInfo(Variant::DICTIONARY, "zones"), "set_zones", "get_zones");
	ADD_PROPERTY(PropertyInfo(Variant::NODE_PATH, "zone_visibility", PROPERTY_HINT_NODE_PATH_VALID_TYPES, "ZoneVisibility3D"), "set_zone_visibility", "get_zone_visibility");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "seed"), "set_seed", "get_seed");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "open_angle", PROPERTY_HINT_RANGE, "1,180,0.5,suffix:°"), "set_open_angle", "get_open_angle");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "open_seconds", PROPERTY_HINT_RANGE, "0,5,0.05,suffix:s"), "set_open_seconds", "get_open_seconds");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "reach", PROPERTY_HINT_RANGE, "0,10,0.1,suffix:m"), "set_reach", "get_reach");
	ADD_PROPERTY(PropertyInfo(Variant::STRING_NAME, "open_at_start"), "set_open_at_start", "get_open_at_start");
}

HomeDoors3D::~HomeDoors3D() {
	_stop();
}
