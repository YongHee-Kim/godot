/**************************************************************************/
/*  review_camera_3d.cpp                                                  */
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

#include "review_camera_3d.h"

#include "core/config/engine.h"
#include "core/input/input.h"
#include "core/input/input_event.h"
#include "core/math/math_funcs.h"
#include "core/object/class_db.h"
#include "scene/3d/path_3d.h"
#include "scene/main/viewport.h"
#include "scene/resources/curve.h"

namespace {

constexpr double MIN_FLY_SPEED = 0.05;
constexpr double MAX_FLY_SPEED = 50.0;
constexpr double WHEEL_SPEED_STEP = 1.25;

Basis _level_basis_facing(const Vector3 &p_forward) {
	Vector3 forward = p_forward;
	if (forward.length_squared() < CMP_EPSILON2) {
		forward = Vector3(0, 0, -1);
	}
	forward.normalize();
	// Keep the horizon level; only fall back to another up axis when looking straight up/down.
	Vector3 up = Vector3(0, 1, 0);
	if (Math::abs(forward.dot(up)) > 0.999) {
		up = Vector3(0, 0, forward.y > 0.0 ? 1 : -1);
	}
	return Basis::looking_at(forward, up);
}

} // namespace

ReviewCamera3D::ReviewCamera3D() {
}

// --- Properties ------------------------------------------------------------------------------

void ReviewCamera3D::set_review_path(const NodePath &p_path) {
	review_path = p_path;
	update_configuration_warnings();
}

NodePath ReviewCamera3D::get_review_path() const {
	return review_path;
}

void ReviewCamera3D::set_look_mode(LookMode p_mode) {
	look_mode = p_mode;
	update_configuration_warnings();
}

ReviewCamera3D::LookMode ReviewCamera3D::get_look_mode() const {
	return look_mode;
}

void ReviewCamera3D::set_look_target(const NodePath &p_target) {
	look_target = p_target;
	update_configuration_warnings();
}

NodePath ReviewCamera3D::get_look_target() const {
	return look_target;
}

void ReviewCamera3D::set_look_target_offset(const Vector3 &p_offset) {
	look_target_offset = p_offset;
}

Vector3 ReviewCamera3D::get_look_target_offset() const {
	return look_target_offset;
}

void ReviewCamera3D::set_playback_duration(double p_seconds) {
	playback_duration = p_seconds;
	update_configuration_warnings();
}

double ReviewCamera3D::get_playback_duration() const {
	return playback_duration;
}

void ReviewCamera3D::set_playback_speed(double p_metres_per_second) {
	playback_speed = p_metres_per_second;
	update_configuration_warnings();
}

double ReviewCamera3D::get_playback_speed() const {
	return playback_speed;
}

void ReviewCamera3D::set_loop(bool p_loop) {
	loop = p_loop;
}

bool ReviewCamera3D::has_loop() const {
	return loop;
}

void ReviewCamera3D::set_free_fly_enabled(bool p_enabled) {
	free_fly_enabled = p_enabled;
	if (!free_fly_enabled) {
		_set_looking(false);
	}
}

bool ReviewCamera3D::is_free_fly_enabled() const {
	return free_fly_enabled;
}

void ReviewCamera3D::set_fly_speed(double p_metres_per_second) {
	fly_speed = CLAMP(p_metres_per_second, MIN_FLY_SPEED, MAX_FLY_SPEED);
}

double ReviewCamera3D::get_fly_speed() const {
	return fly_speed;
}

void ReviewCamera3D::set_fast_multiplier(double p_multiplier) {
	fast_multiplier = MAX(p_multiplier, 1.0);
}

double ReviewCamera3D::get_fast_multiplier() const {
	return fast_multiplier;
}

void ReviewCamera3D::set_mouse_sensitivity(double p_degrees_per_pixel) {
	mouse_sensitivity = MAX(p_degrees_per_pixel, 0.0);
}

double ReviewCamera3D::get_mouse_sensitivity() const {
	return mouse_sensitivity;
}

// --- Path queries ----------------------------------------------------------------------------

Path3D *ReviewCamera3D::get_review_path_node() const {
	if (review_path.is_empty() || !is_inside_tree()) {
		return nullptr;
	}
	return Object::cast_to<Path3D>(get_node_or_null(review_path));
}

Node3D *ReviewCamera3D::get_look_target_node() const {
	if (look_target.is_empty() || !is_inside_tree()) {
		return nullptr;
	}
	return Object::cast_to<Node3D>(get_node_or_null(look_target));
}

double ReviewCamera3D::get_path_length() const {
	Path3D *path = get_review_path_node();
	if (path == nullptr || path->get_curve().is_null()) {
		return 0.0;
	}
	return path->get_curve()->get_baked_length();
}

double ReviewCamera3D::get_lap_duration() const {
	if (playback_duration > 0.0) {
		return playback_duration;
	}
	const double length = get_path_length();
	if (playback_speed > 0.0 && length > 0.0) {
		return length / playback_speed;
	}
	return 0.0;
}

String ReviewCamera3D::get_configuration_error() const {
	if (review_path.is_empty()) {
		return "review_path is not set.";
	}
	if (!is_inside_tree()) {
		return "ReviewCamera3D is not inside the scene tree.";
	}
	Path3D *path = get_review_path_node();
	if (path == nullptr) {
		return vformat("review_path \"%s\" does not point to a Path3D.", String(review_path));
	}
	Ref<Curve3D> curve = path->get_curve();
	if (curve.is_null() || curve->get_point_count() < 2 || curve->get_baked_length() <= 0.0) {
		return vformat("Path3D \"%s\" needs a Curve3D with at least 2 points and a length > 0.", path->get_name());
	}
	if (get_lap_duration() <= 0.0) {
		return "playback_duration and playback_speed are both <= 0, so the lap time is undefined.";
	}
	if (look_mode == LOOK_AT_TARGET && get_look_target_node() == nullptr) {
		return vformat("look_mode is LOOK_AT_TARGET but look_target \"%s\" does not point to a Node3D.", String(look_target));
	}
	return String();
}

bool ReviewCamera3D::has_valid_review_path() const {
	return get_configuration_error().is_empty();
}

Transform3D ReviewCamera3D::sample_transform(double p_time) const {
	const String error = get_configuration_error();
	ERR_FAIL_COND_V_MSG(!error.is_empty(), get_global_transform(), "ReviewCamera3D cannot sample its review path: " + error);

	Path3D *path = get_review_path_node();
	const Ref<Curve3D> curve = path->get_curve();
	const double length = curve->get_baked_length();
	const double lap = get_lap_duration();

	const double ratio = loop ? Math::fposmod(p_time, lap) / lap : CLAMP(p_time / lap, 0.0, 1.0);
	const double offset = ratio * length;

	const Transform3D path_xform = path->get_global_transform();
	const Vector3 position = path_xform.xform(curve->sample_baked(offset, true));

	Vector3 forward;
	if (look_mode == LOOK_AT_TARGET) {
		Node3D *target = get_look_target_node();
		forward = (target->get_global_transform().origin + look_target_offset) - position;
	} else {
		// Central difference along the baked curve; wraps around on closed curves.
		const double eps = MIN(0.05, length * 0.01);
		double before = offset - eps;
		double after = offset + eps;
		if (curve->is_closed()) {
			before = Math::fposmod(before, length);
			after = Math::fposmod(after, length);
		} else {
			before = MAX(before, 0.0);
			after = MIN(after, length);
		}
		forward = path_xform.basis.xform(curve->sample_baked(after, true) - curve->sample_baked(before, true));
	}

	return Transform3D(_level_basis_facing(forward), position);
}

// --- Playback --------------------------------------------------------------------------------

void ReviewCamera3D::start_playback(double p_from_time) {
	const String error = get_configuration_error();
	ERR_FAIL_COND_MSG(!error.is_empty(), "ReviewCamera3D cannot start playback: " + error);

	_set_looking(false);
	playing = true;
	playback_time = p_from_time;
	set_global_transform(sample_transform(playback_time));
	emit_signal(SNAME("playback_started"));
}

void ReviewCamera3D::stop_playback() {
	if (!playing) {
		return;
	}
	playing = false;
	_sync_fly_angles_from_transform();
	emit_signal(SNAME("playback_finished"));
}

bool ReviewCamera3D::is_playing() const {
	return playing;
}

void ReviewCamera3D::seek(double p_time) {
	playback_time = p_time;
	if (has_valid_review_path()) {
		set_global_transform(sample_transform(playback_time));
		_sync_fly_angles_from_transform();
	}
}

double ReviewCamera3D::get_playback_time() const {
	return playback_time;
}

void ReviewCamera3D::advance(double p_delta) {
	if (!playing) {
		return;
	}
	set_global_transform(sample_transform(playback_time));
	if (!loop && playback_time >= get_lap_duration()) {
		stop_playback();
		return;
	}
	playback_time += p_delta;
}

// --- Free fly --------------------------------------------------------------------------------

void ReviewCamera3D::fly(const Vector3 &p_local_direction, double p_delta, bool p_fast) {
	Vector3 direction = p_local_direction;
	if (direction.length_squared() > 1.0) {
		direction.normalize();
	}
	const double speed = fly_speed * (p_fast ? fast_multiplier : 1.0);
	Transform3D xform = is_inside_tree() ? get_global_transform() : get_transform();
	// Forward/right follow the camera's view (including pitch); up/down is always world Y.
	const Vector3 planar = xform.basis.xform(Vector3(direction.x, 0.0, direction.z));
	const Vector3 motion = (planar + Vector3(0.0, direction.y, 0.0)) * (speed * p_delta);
	xform.origin += motion;
	if (is_inside_tree()) {
		set_global_transform(xform);
	} else {
		set_transform(xform);
	}
}

void ReviewCamera3D::look(const Vector2 &p_mouse_relative) {
	const double max_pitch = Math::deg_to_rad(MAX_PITCH_DEGREES);
	yaw -= Math::deg_to_rad(double(p_mouse_relative.x) * mouse_sensitivity);
	pitch -= Math::deg_to_rad(double(p_mouse_relative.y) * mouse_sensitivity);
	pitch = CLAMP(pitch, -max_pitch, max_pitch);

	Transform3D xform = is_inside_tree() ? get_global_transform() : get_transform();
	xform.basis = Basis::from_euler(Vector3(pitch, yaw, 0.0), EulerOrder::YXZ);
	if (is_inside_tree()) {
		set_global_transform(xform);
	} else {
		set_transform(xform);
	}
}

void ReviewCamera3D::_sync_fly_angles_from_transform() {
	const Basis basis = is_inside_tree() ? get_global_basis() : get_transform().basis;
	const Vector3 euler = basis.get_euler(EulerOrder::YXZ);
	pitch = euler.x;
	yaw = euler.y;
}

bool ReviewCamera3D::_is_free_fly_active() const {
	return free_fly_enabled && !playing && is_inside_tree() && is_current() && !Engine::get_singleton()->is_editor_hint();
}

void ReviewCamera3D::_set_looking(bool p_looking) {
	if (looking == p_looking) {
		return;
	}
	looking = p_looking;
	Input *input = Input::get_singleton();
	if (input != nullptr) {
		input->set_mouse_mode(looking ? Input::MouseMode::MOUSE_MODE_CAPTURED : Input::MouseMode::MOUSE_MODE_VISIBLE);
	}
}

void ReviewCamera3D::_process_free_fly(double p_delta) {
	Input *input = Input::get_singleton();
	if (input == nullptr) {
		return;
	}
	Vector3 direction;
	if (input->is_physical_key_pressed(Key::W)) {
		direction.z -= 1.0;
	}
	if (input->is_physical_key_pressed(Key::S)) {
		direction.z += 1.0;
	}
	if (input->is_physical_key_pressed(Key::A)) {
		direction.x -= 1.0;
	}
	if (input->is_physical_key_pressed(Key::D)) {
		direction.x += 1.0;
	}
	if (input->is_physical_key_pressed(Key::E)) {
		direction.y += 1.0;
	}
	if (input->is_physical_key_pressed(Key::Q)) {
		direction.y -= 1.0;
	}
	if (direction == Vector3()) {
		return;
	}
	fly(direction, p_delta, input->is_physical_key_pressed(Key::SHIFT));
}

void ReviewCamera3D::unhandled_input(const Ref<InputEvent> &p_event) {
	if (Engine::get_singleton()->is_editor_hint() || !free_fly_enabled || !is_current()) {
		return;
	}

	const Ref<InputEventKey> key = p_event;
	if (key.is_valid() && key->is_pressed() && !key->is_echo() && key->get_physical_keycode() == Key::P) {
		if (playing) {
			stop_playback();
		} else if (has_valid_review_path()) {
			start_playback(0.0);
		}
		get_viewport()->set_input_as_handled();
		return;
	}

	if (playing) {
		return;
	}

	const Ref<InputEventMouseButton> button = p_event;
	if (button.is_valid()) {
		if (button->get_button_index() == MouseButton::RIGHT) {
			if (button->is_pressed()) {
				_sync_fly_angles_from_transform();
			}
			_set_looking(button->is_pressed());
			get_viewport()->set_input_as_handled();
		} else if (button->is_pressed() && button->get_button_index() == MouseButton::WHEEL_UP) {
			set_fly_speed(fly_speed * WHEEL_SPEED_STEP);
			get_viewport()->set_input_as_handled();
		} else if (button->is_pressed() && button->get_button_index() == MouseButton::WHEEL_DOWN) {
			set_fly_speed(fly_speed / WHEEL_SPEED_STEP);
			get_viewport()->set_input_as_handled();
		}
		return;
	}

	const Ref<InputEventMouseMotion> motion = p_event;
	if (motion.is_valid() && looking) {
		look(motion->get_relative());
		get_viewport()->set_input_as_handled();
	}
}

// --- Notifications ---------------------------------------------------------------------------

void ReviewCamera3D::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_READY: {
			_sync_fly_angles_from_transform();
			if (!Engine::get_singleton()->is_editor_hint()) {
				set_process_internal(true);
				set_process_unhandled_input(true);
			}
		} break;
		case NOTIFICATION_INTERNAL_PROCESS: {
			const double delta = get_process_delta_time();
			if (playing) {
				advance(delta);
			} else if (_is_free_fly_active()) {
				_process_free_fly(delta);
			}
		} break;
		case NOTIFICATION_EXIT_TREE: {
			_set_looking(false);
		} break;
	}
}

PackedStringArray ReviewCamera3D::get_configuration_warnings() const {
	PackedStringArray warnings = Camera3D::get_configuration_warnings();
	if (!review_path.is_empty()) {
		const String error = get_configuration_error();
		if (!error.is_empty()) {
			warnings.push_back(error);
		}
	}
	return warnings;
}

void ReviewCamera3D::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_review_path", "path"), &ReviewCamera3D::set_review_path);
	ClassDB::bind_method(D_METHOD("get_review_path"), &ReviewCamera3D::get_review_path);
	ClassDB::bind_method(D_METHOD("set_look_mode", "mode"), &ReviewCamera3D::set_look_mode);
	ClassDB::bind_method(D_METHOD("get_look_mode"), &ReviewCamera3D::get_look_mode);
	ClassDB::bind_method(D_METHOD("set_look_target", "target"), &ReviewCamera3D::set_look_target);
	ClassDB::bind_method(D_METHOD("get_look_target"), &ReviewCamera3D::get_look_target);
	ClassDB::bind_method(D_METHOD("set_look_target_offset", "offset"), &ReviewCamera3D::set_look_target_offset);
	ClassDB::bind_method(D_METHOD("get_look_target_offset"), &ReviewCamera3D::get_look_target_offset);
	ClassDB::bind_method(D_METHOD("set_playback_duration", "seconds"), &ReviewCamera3D::set_playback_duration);
	ClassDB::bind_method(D_METHOD("get_playback_duration"), &ReviewCamera3D::get_playback_duration);
	ClassDB::bind_method(D_METHOD("set_playback_speed", "metres_per_second"), &ReviewCamera3D::set_playback_speed);
	ClassDB::bind_method(D_METHOD("get_playback_speed"), &ReviewCamera3D::get_playback_speed);
	ClassDB::bind_method(D_METHOD("set_loop", "loop"), &ReviewCamera3D::set_loop);
	ClassDB::bind_method(D_METHOD("has_loop"), &ReviewCamera3D::has_loop);
	ClassDB::bind_method(D_METHOD("set_free_fly_enabled", "enabled"), &ReviewCamera3D::set_free_fly_enabled);
	ClassDB::bind_method(D_METHOD("is_free_fly_enabled"), &ReviewCamera3D::is_free_fly_enabled);
	ClassDB::bind_method(D_METHOD("set_fly_speed", "metres_per_second"), &ReviewCamera3D::set_fly_speed);
	ClassDB::bind_method(D_METHOD("get_fly_speed"), &ReviewCamera3D::get_fly_speed);
	ClassDB::bind_method(D_METHOD("set_fast_multiplier", "multiplier"), &ReviewCamera3D::set_fast_multiplier);
	ClassDB::bind_method(D_METHOD("get_fast_multiplier"), &ReviewCamera3D::get_fast_multiplier);
	ClassDB::bind_method(D_METHOD("set_mouse_sensitivity", "degrees_per_pixel"), &ReviewCamera3D::set_mouse_sensitivity);
	ClassDB::bind_method(D_METHOD("get_mouse_sensitivity"), &ReviewCamera3D::get_mouse_sensitivity);

	ClassDB::bind_method(D_METHOD("get_path_length"), &ReviewCamera3D::get_path_length);
	ClassDB::bind_method(D_METHOD("get_lap_duration"), &ReviewCamera3D::get_lap_duration);
	ClassDB::bind_method(D_METHOD("get_configuration_error"), &ReviewCamera3D::get_configuration_error);
	ClassDB::bind_method(D_METHOD("has_valid_review_path"), &ReviewCamera3D::has_valid_review_path);
	ClassDB::bind_method(D_METHOD("sample_transform", "time"), &ReviewCamera3D::sample_transform);
	ClassDB::bind_method(D_METHOD("start_playback", "from_time"), &ReviewCamera3D::start_playback, DEFVAL(0.0));
	ClassDB::bind_method(D_METHOD("stop_playback"), &ReviewCamera3D::stop_playback);
	ClassDB::bind_method(D_METHOD("is_playing"), &ReviewCamera3D::is_playing);
	ClassDB::bind_method(D_METHOD("seek", "time"), &ReviewCamera3D::seek);
	ClassDB::bind_method(D_METHOD("get_playback_time"), &ReviewCamera3D::get_playback_time);
	ClassDB::bind_method(D_METHOD("advance", "delta"), &ReviewCamera3D::advance);
	ClassDB::bind_method(D_METHOD("fly", "local_direction", "delta", "fast"), &ReviewCamera3D::fly);
	ClassDB::bind_method(D_METHOD("look", "mouse_relative"), &ReviewCamera3D::look);

	ADD_GROUP("Review Path", "");
	ADD_PROPERTY(PropertyInfo(Variant::NODE_PATH, "review_path", PROPERTY_HINT_NODE_PATH_VALID_TYPES, "Path3D"), "set_review_path", "get_review_path");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "look_mode", PROPERTY_HINT_ENUM, "Path Tangent,At Target"), "set_look_mode", "get_look_mode");
	ADD_PROPERTY(PropertyInfo(Variant::NODE_PATH, "look_target", PROPERTY_HINT_NODE_PATH_VALID_TYPES, "Node3D"), "set_look_target", "get_look_target");
	ADD_PROPERTY(PropertyInfo(Variant::VECTOR3, "look_target_offset", PROPERTY_HINT_NONE, "suffix:m"), "set_look_target_offset", "get_look_target_offset");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "playback_duration", PROPERTY_HINT_RANGE, "0,600,0.01,or_greater,suffix:s"), "set_playback_duration", "get_playback_duration");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "playback_speed", PROPERTY_HINT_RANGE, "0,20,0.01,or_greater,suffix:m/s"), "set_playback_speed", "get_playback_speed");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "loop"), "set_loop", "has_loop");

	ADD_GROUP("Free Fly", "");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "free_fly_enabled"), "set_free_fly_enabled", "is_free_fly_enabled");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "fly_speed", PROPERTY_HINT_RANGE, "0.05,50,0.01,suffix:m/s"), "set_fly_speed", "get_fly_speed");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "fast_multiplier", PROPERTY_HINT_RANGE, "1,20,0.1"), "set_fast_multiplier", "get_fast_multiplier");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "mouse_sensitivity", PROPERTY_HINT_RANGE, "0,2,0.001,suffix:°/px"), "set_mouse_sensitivity", "get_mouse_sensitivity");

	ADD_SIGNAL(MethodInfo("playback_started"));
	ADD_SIGNAL(MethodInfo("playback_finished"));

	BIND_ENUM_CONSTANT(LOOK_PATH_TANGENT);
	BIND_ENUM_CONSTANT(LOOK_AT_TARGET);
}
