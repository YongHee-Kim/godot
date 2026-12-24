/**************************************************************************/
/*  test_review_camera_3d.h                                               */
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

#include "core/math/math_funcs.h"
#include "core/object/class_db.h"
#include "scene/3d/path_3d.h"
#include "scene/main/scene_tree.h"
#include "scene/main/window.h"
#include "scene/resources/curve.h"
#include "tests/test_macros.h"

namespace TestSanChaekReviewCamera {

constexpr real_t CIRCLE_RADIUS = 2.0;
constexpr real_t CIRCLE_HEIGHT = 1.0;
constexpr double POSITION_TOLERANCE_M = 0.01;

// A closed Bezier circle of CIRCLE_RADIUS at CIRCLE_HEIGHT around the origin, travelling
// +X -> -Z -> -X -> +Z (anticlockwise seen from above).
inline Ref<Curve3D> make_circle_curve() {
	const real_t k = CIRCLE_RADIUS * 0.5522847;
	Ref<Curve3D> curve;
	curve.instantiate();
	curve->add_point(Vector3(CIRCLE_RADIUS, 0, 0), Vector3(0, 0, k), Vector3(0, 0, -k));
	curve->add_point(Vector3(0, 0, -CIRCLE_RADIUS), Vector3(k, 0, 0), Vector3(-k, 0, 0));
	curve->add_point(Vector3(-CIRCLE_RADIUS, 0, 0), Vector3(0, 0, -k), Vector3(0, 0, k));
	curve->add_point(Vector3(0, 0, CIRCLE_RADIUS), Vector3(-k, 0, 0), Vector3(k, 0, 0));
	curve->set_closed(true);
	return curve;
}

struct Stage {
	Node3D *root = nullptr;
	Path3D *path = nullptr;
	Node3D *target = nullptr;
	ReviewCamera3D *camera = nullptr;

	Stage() {
		root = memnew(Node3D);
		root->set_name("Stage");

		path = memnew(Path3D);
		path->set_name("ReviewPath");
		path->set_curve(make_circle_curve());
		path->set_position(Vector3(0, CIRCLE_HEIGHT, 0));
		root->add_child(path);

		target = memnew(Node3D);
		target->set_name("Target");
		root->add_child(target);

		camera = memnew(ReviewCamera3D);
		camera->set_name("ReviewCamera");
		root->add_child(camera);
		camera->set_review_path(NodePath("../ReviewPath"));
		camera->set_look_target(NodePath("../Target"));

		SceneTree::get_singleton()->get_root()->add_child(root);
	}

	~Stage() {
		SceneTree::get_singleton()->get_root()->remove_child(root);
		memdelete(root);
	}
};

inline Vector3 forward_of(const Transform3D &p_xform) {
	return -p_xform.basis.get_column(2).normalized();
}

TEST_CASE("[sanchaek] ReviewCamera3D ClassDB registration and defaults") {
	CHECK(ClassDB::class_exists("ReviewCamera3D"));
	CHECK(ClassDB::is_parent_class("ReviewCamera3D", "Camera3D"));
	CHECK(ClassDB::can_instantiate("ReviewCamera3D"));

	ReviewCamera3D *camera = memnew(ReviewCamera3D);
	CHECK(camera->get_look_mode() == ReviewCamera3D::LOOK_PATH_TANGENT);
	CHECK(camera->get_playback_duration() == doctest::Approx(12.0));
	CHECK(camera->get_playback_speed() == doctest::Approx(0.5));
	CHECK(camera->has_loop());
	CHECK(camera->is_free_fly_enabled());
	CHECK_FALSE(camera->is_playing());
	CHECK_FALSE(camera->get_configuration_error().is_empty());
	CHECK_FALSE(camera->has_valid_review_path());

	// Reflection: the scene format can set every property.
	camera->set("look_mode", ReviewCamera3D::LOOK_AT_TARGET);
	camera->set("playback_duration", 8.0);
	CHECK(camera->get_look_mode() == ReviewCamera3D::LOOK_AT_TARGET);
	CHECK(double(camera->get("playback_duration")) == doctest::Approx(8.0));
	memdelete(camera);
}

TEST_CASE("[SceneTree][sanchaek] ReviewCamera3D samples a closed path deterministically") {
	Stage stage;
	ReviewCamera3D *camera = stage.camera;
	camera->set_playback_duration(8.0);

	REQUIRE_MESSAGE(camera->get_configuration_error().is_empty(), camera->get_configuration_error());
	const double length = camera->get_path_length();
	CHECK(length == doctest::Approx(Math::TAU * CIRCLE_RADIUS).epsilon(0.01));
	CHECK(camera->get_lap_duration() == doctest::Approx(8.0));

	const Transform3D at_start = camera->sample_transform(0.0);
	CHECK((at_start.origin - Vector3(CIRCLE_RADIUS, CIRCLE_HEIGHT, 0)).length() < POSITION_TOLERANCE_M);
	const Transform3D at_quarter = camera->sample_transform(2.0);
	CHECK((at_quarter.origin - Vector3(0, CIRCLE_HEIGHT, -CIRCLE_RADIUS)).length() < POSITION_TOLERANCE_M);
	const Transform3D at_half = camera->sample_transform(4.0);
	CHECK((at_half.origin - Vector3(-CIRCLE_RADIUS, CIRCLE_HEIGHT, 0)).length() < POSITION_TOLERANCE_M);

	// Deterministic: the same time always gives the same pose, and looping wraps exactly a lap.
	CHECK(camera->sample_transform(1.234) == camera->sample_transform(1.234));
	CHECK(camera->sample_transform(1.234).is_equal_approx(camera->sample_transform(1.234 + 8.0)));
	CHECK(camera->sample_transform(-1.0).is_equal_approx(camera->sample_transform(7.0)));

	// Tangent mode faces along the path (towards -Z at the start) and keeps the horizon level.
	CHECK(forward_of(at_start).dot(Vector3(0, 0, -1)) > 0.999);
	CHECK(forward_of(at_quarter).dot(Vector3(-1, 0, 0)) > 0.999);
	CHECK(Math::abs(at_start.basis.get_column(0).y) < 1e-5);
	CHECK(Math::abs(at_quarter.basis.get_column(0).y) < 1e-5);
}

TEST_CASE("[SceneTree][sanchaek] ReviewCamera3D look-at-target mode and lap timing") {
	Stage stage;
	ReviewCamera3D *camera = stage.camera;
	camera->set_look_mode(ReviewCamera3D::LOOK_AT_TARGET);
	camera->set_look_target_offset(Vector3(0, 0.25, 0));
	REQUIRE_MESSAGE(camera->get_configuration_error().is_empty(), camera->get_configuration_error());

	for (double t : { 0.0, 1.5, 3.0, 7.25 }) {
		const Transform3D xform = camera->sample_transform(t);
		const Vector3 to_target = (Vector3(0, 0.25, 0) - xform.origin).normalized();
		CHECK(forward_of(xform).dot(to_target) > 0.9999);
		CHECK(Math::abs(xform.basis.get_column(0).y) < 1e-5);
	}

	// Speed sets the lap time when no duration is given.
	camera->set_playback_duration(0.0);
	camera->set_playback_speed(0.5);
	CHECK(camera->get_lap_duration() == doctest::Approx(camera->get_path_length() / 0.5));
	camera->set_playback_speed(0.0);
	CHECK(camera->get_lap_duration() == doctest::Approx(0.0));
	CHECK_FALSE(camera->get_configuration_error().is_empty());

	// A missing target is a configuration error, not a silent fallback.
	camera->set_playback_duration(8.0);
	camera->set_look_target(NodePath("../Missing"));
	CHECK_FALSE(camera->get_configuration_error().is_empty());
}

TEST_CASE("[SceneTree][sanchaek] ReviewCamera3D playback follows sample_transform frame by frame") {
	Stage stage;
	ReviewCamera3D *camera = stage.camera;
	camera->set_playback_duration(8.0);

	camera->start_playback(0.0);
	CHECK(camera->is_playing());
	CHECK(camera->get_global_transform().is_equal_approx(camera->sample_transform(0.0)));

	// Fixed 30 fps steps: frame n shows time n / 30.
	const double step = 1.0 / 30.0;
	for (int frame = 0; frame < 45; frame++) {
		camera->advance(step);
		CHECK(camera->get_global_transform().is_equal_approx(camera->sample_transform(frame * step)));
	}
	CHECK(camera->get_playback_time() == doctest::Approx(45 * step));

	camera->stop_playback();
	CHECK_FALSE(camera->is_playing());
	const Transform3D stopped = camera->get_global_transform();
	camera->advance(step);
	CHECK(camera->get_global_transform() == stopped);

	// Without looping, playback stops at the end of the lap.
	camera->set_loop(false);
	camera->set_playback_duration(1.0);
	camera->start_playback(0.0);
	camera->advance(0.6);
	camera->advance(0.6);
	CHECK(camera->is_playing());
	camera->advance(0.1);
	CHECK_FALSE(camera->is_playing());
	CHECK(camera->get_global_transform().origin.is_equal_approx(camera->sample_transform(1.0).origin));

	// Seeking poses the camera without starting playback.
	camera->seek(0.5);
	CHECK_FALSE(camera->is_playing());
	CHECK(camera->get_global_transform().is_equal_approx(camera->sample_transform(0.5)));
}

TEST_CASE("[SceneTree][sanchaek] ReviewCamera3D free-fly motion and mouse look") {
	ReviewCamera3D *camera = memnew(ReviewCamera3D);
	SceneTree::get_singleton()->get_root()->add_child(camera);
	camera->set_global_transform(Transform3D());
	camera->set_fly_speed(1.5);
	camera->set_fast_multiplier(4.0);

	camera->fly(Vector3(0, 0, -1), 1.0, false);
	CHECK(camera->get_global_transform().origin.is_equal_approx(Vector3(0, 0, -1.5)));
	camera->fly(Vector3(0, 0, -1), 1.0, true);
	CHECK(camera->get_global_transform().origin.is_equal_approx(Vector3(0, 0, -7.5)));
	camera->fly(Vector3(1, 0, 0), 2.0, false);
	CHECK(camera->get_global_transform().origin.is_equal_approx(Vector3(3, 0, -7.5)));
	// Diagonal input is normalised, so moving diagonally is not faster.
	camera->set_global_transform(Transform3D());
	camera->fly(Vector3(1, 0, -1), 1.0, false);
	CHECK(camera->get_global_transform().origin.length() == doctest::Approx(1.5));

	// Mouse right turns right; mouse down looks down; pitch is clamped short of vertical.
	camera->set_global_transform(Transform3D());
	camera->set_mouse_sensitivity(0.1);
	camera->look(Vector2(100, 0));
	Vector3 forward = forward_of(camera->get_global_transform());
	CHECK(forward.x == doctest::Approx(Math::sin(Math::deg_to_rad(10.0))));
	CHECK(forward.y == doctest::Approx(0.0));
	camera->look(Vector2(0, 100000));
	forward = forward_of(camera->get_global_transform());
	CHECK(forward.y == doctest::Approx(-Math::sin(Math::deg_to_rad(ReviewCamera3D::MAX_PITCH_DEGREES))));

	// Vertical flight follows world up even when pitched.
	const Vector3 before = camera->get_global_transform().origin;
	camera->fly(Vector3(0, 1, 0), 1.0, false);
	CHECK((camera->get_global_transform().origin - before).is_equal_approx(Vector3(0, 1.5, 0)));

	SceneTree::get_singleton()->get_root()->remove_child(camera);
	memdelete(camera);
}

} // namespace TestSanChaekReviewCamera
