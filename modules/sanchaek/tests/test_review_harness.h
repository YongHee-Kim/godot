/**************************************************************************/
/*  test_review_harness.h                                                 */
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
#include "../review/review_harness.h"
#include "../app/sanchaek_scene_tree.h"

#include "core/object/class_db.h"
#include "scene/3d/camera_3d.h"
#include "scene/main/scene_tree.h"
#include "scene/main/viewport.h"
#include "scene/main/window.h"
#include "tests/test_macros.h"

namespace TestSanChaekReviewHarness {

inline Vector<String> args(std::initializer_list<const char *> p_items) {
	Vector<String> result;
	for (const char *item : p_items) {
		result.push_back(String(item));
	}
	return result;
}

inline bool parses(std::initializer_list<const char *> p_items, ReviewHarnessOptions &r_options) {
	String error;
	const Error err = ReviewHarnessOptions::parse(args(p_items), r_options, error);
	return err == OK && error.is_empty();
}

inline bool rejects(std::initializer_list<const char *> p_items) {
	ReviewHarnessOptions options;
	String error;
	const Error err = ReviewHarnessOptions::parse(args(p_items), options, error);
	return err != OK && !error.is_empty();
}

TEST_CASE("[sanchaek] ReviewHarness and SanChaekSceneTree are registered") {
	CHECK(ClassDB::class_exists("SanChaekSceneTree"));
	CHECK(ClassDB::is_parent_class("SanChaekSceneTree", "SceneTree"));
	CHECK(ClassDB::can_instantiate("SanChaekSceneTree"));
	CHECK(ClassDB::class_exists("ReviewHarness"));
	CHECK(ClassDB::is_parent_class("ReviewHarness", "Node"));
}

TEST_CASE("[sanchaek] ReviewHarnessOptions parses capture, movie and perf arguments") {
	ReviewHarnessOptions options;

	// No harness arguments (or only foreign ones) means a normal run.
	CHECK(parses({}, options));
	CHECK(options.mode == ReviewHarnessOptions::MODE_NONE);
	CHECK(parses({ "--some-other-tool", "value" }, options));
	CHECK(options.mode == ReviewHarnessOptions::MODE_NONE);
	CHECK_FALSE(ReviewHarnessOptions::has_harness_args(args({ "--verbose", "x" })));
	CHECK(ReviewHarnessOptions::has_harness_args(args({ "x", "--sanchaek-mode=perf" })));

	// Capture defaults: both review sizes and a 30-frame warm-up.
	REQUIRE(parses({ "--sanchaek-mode=capture", "--sanchaek-out=C:/out/captures/a" }, options));
	CHECK(options.mode == ReviewHarnessOptions::MODE_CAPTURE);
	CHECK(options.out_path == "C:/out/captures/a");
	REQUIRE(options.sizes.size() == 2);
	CHECK(options.sizes[0] == Size2i(1920, 1080));
	CHECK(options.sizes[1] == Size2i(960, 540));
	CHECK(options.warmup_frames == 30);
	CHECK(options.shots.is_empty());

	REQUIRE(parses({ "--sanchaek-mode=capture", "--sanchaek-out=/tmp/x", "--sanchaek-sizes=1280x720", "--sanchaek-warmup=45",
						   "--sanchaek-shots=shot_front,shot_close", "--sanchaek-root-check=shot_front", "unrelated" },
			options));
	REQUIRE(options.sizes.size() == 1);
	CHECK(options.sizes[0] == Size2i(1280, 720));
	CHECK(options.warmup_frames == 45);
	REQUIRE(options.shots.size() == 2);
	CHECK(options.shots[1] == "shot_close");
	CHECK(options.root_check_shot == "shot_front");

	// The options file applies to every mode; without one the defaults are used.
	CHECK(options.graphics_path.is_empty());
	REQUIRE(parses({ "--sanchaek-mode=capture", "--sanchaek-out=/tmp/x", "--sanchaek-graphics=C:/some folder/off.cfg" }, options));
	CHECK(options.graphics_path == "C:/some folder/off.cfg");
	CHECK(rejects({ "--sanchaek-mode=perf", "--sanchaek-out=/tmp/x", "--sanchaek-graphics=" }));

	// Movie: seconds default to one lap (0 here), 30 fps by default.
	REQUIRE(parses({ "--sanchaek-mode=movie", "--sanchaek-out=/tmp/m", "--sanchaek-camera=ReviewCamera", "--sanchaek-path=ReviewPath" }, options));
	CHECK(options.mode == ReviewHarnessOptions::MODE_MOVIE);
	CHECK(options.seconds == doctest::Approx(0.0));
	CHECK(options.fps == 30);
	CHECK(options.camera_name == "ReviewCamera");
	CHECK(options.path_name == "ReviewPath");
	REQUIRE(parses({ "--sanchaek-mode=movie", "--sanchaek-out=/tmp/m", "--sanchaek-seconds=2.5", "--sanchaek-fps=24" }, options));
	CHECK(options.seconds == doctest::Approx(2.5));
	CHECK(options.fps == 24);

	// Perf: 60 s by default (performance.md); a static view must be asked for explicitly.
	REQUIRE(parses({ "--sanchaek-mode=perf", "--sanchaek-out=/tmp/p.json" }, options));
	CHECK(options.mode == ReviewHarnessOptions::MODE_PERF);
	CHECK(options.seconds == doctest::Approx(60.0));
	CHECK_FALSE(options.allow_static);
	REQUIRE(parses({ "--sanchaek-mode=perf", "--sanchaek-out=/tmp/p.json", "--sanchaek-seconds=5", "--sanchaek-allow-static=1" }, options));
	CHECK(options.seconds == doctest::Approx(5.0));
	CHECK(options.allow_static);
}

TEST_CASE("[sanchaek] ReviewHarnessOptions rejects malformed arguments") {
	CHECK(rejects({ "--sanchaek-out=/tmp/x" })); // Missing mode.
	CHECK(rejects({ "--sanchaek-mode=capture" })); // Missing out.
	CHECK(rejects({ "--sanchaek-mode=screenshot", "--sanchaek-out=/tmp/x" }));
	CHECK(rejects({ "--sanchaek-mode", "capture" })); // Not key=value.
	CHECK(rejects({ "--sanchaek-mode=capture", "--sanchaek-out=/tmp/x", "--sanchaek-colour=red" }));
	CHECK(rejects({ "--sanchaek-mode=capture", "--sanchaek-mode=perf", "--sanchaek-out=/tmp/x" }));
	CHECK(rejects({ "--sanchaek-mode=capture", "--sanchaek-out=" }));

	// Sizes.
	CHECK(rejects({ "--sanchaek-mode=capture", "--sanchaek-out=/tmp/x", "--sanchaek-sizes=1920x" }));
	CHECK(rejects({ "--sanchaek-mode=capture", "--sanchaek-out=/tmp/x", "--sanchaek-sizes=1920*1080" }));
	CHECK(rejects({ "--sanchaek-mode=capture", "--sanchaek-out=/tmp/x", "--sanchaek-sizes=8x8" }));
	CHECK(rejects({ "--sanchaek-mode=capture", "--sanchaek-out=/tmp/x", "--sanchaek-sizes=1920x1080,1920x1080" }));
	CHECK(rejects({ "--sanchaek-mode=capture", "--sanchaek-out=/tmp/x", "--sanchaek-sizes=" }));

	// Warm-up below the rendering.md floor of 30 frames, or not a number.
	CHECK(rejects({ "--sanchaek-mode=capture", "--sanchaek-out=/tmp/x", "--sanchaek-warmup=29" }));
	CHECK(rejects({ "--sanchaek-mode=capture", "--sanchaek-out=/tmp/x", "--sanchaek-warmup=lots" }));

	// Shot names follow shot_<snake_case>; the root check must be one of the selected shots.
	CHECK(rejects({ "--sanchaek-mode=capture", "--sanchaek-out=/tmp/x", "--sanchaek-shots=shot_Front" }));
	CHECK(rejects({ "--sanchaek-mode=capture", "--sanchaek-out=/tmp/x", "--sanchaek-shots=shot_front", "--sanchaek-root-check=shot_side" }));

	// Numbers.
	CHECK(rejects({ "--sanchaek-mode=perf", "--sanchaek-out=/tmp/p.json", "--sanchaek-seconds=0" }));
	CHECK(rejects({ "--sanchaek-mode=perf", "--sanchaek-out=/tmp/p.json", "--sanchaek-seconds=abc" }));
	CHECK(rejects({ "--sanchaek-mode=perf", "--sanchaek-out=/tmp/p.json", "--sanchaek-allow-static=maybe" }));
	CHECK(rejects({ "--sanchaek-mode=movie", "--sanchaek-out=/tmp/m", "--sanchaek-fps=0" }));

	// Options that do not apply to the mode are mistakes, not silently ignored.
	CHECK(rejects({ "--sanchaek-mode=capture", "--sanchaek-out=/tmp/x", "--sanchaek-seconds=3" }));
	CHECK(rejects({ "--sanchaek-mode=movie", "--sanchaek-out=/tmp/m", "--sanchaek-sizes=1920x1080" }));
	CHECK(rejects({ "--sanchaek-mode=perf", "--sanchaek-out=/tmp/p.json", "--sanchaek-fps=30" }));
}

TEST_CASE("[sanchaek] ReviewHarnessOptions parses and rejects --sanchaek-window") {
	ReviewHarnessOptions options;
	REQUIRE(parses({ "--sanchaek-mode=capture", "--sanchaek-out=/tmp/x" }, options));
	CHECK(options.window_size == Size2i()); // Unguarded unless asked for.

	REQUIRE(parses({ "--sanchaek-mode=capture", "--sanchaek-out=/tmp/x", "--sanchaek-root-check=shot_front", "--sanchaek-window=960x540" }, options));
	CHECK(options.window_size == Size2i(960, 540));
	REQUIRE(parses({ "--sanchaek-mode=movie", "--sanchaek-out=/tmp/m", "--sanchaek-window=1920x1080" }, options));
	CHECK(options.window_size == Size2i(1920, 1080));
	REQUIRE(parses({ "--sanchaek-mode=perf", "--sanchaek-out=/tmp/p.json", "--sanchaek-window=1280x720" }, options));
	CHECK(options.window_size == Size2i(1280, 720));

	CHECK(rejects({ "--sanchaek-mode=perf", "--sanchaek-out=/tmp/p.json", "--sanchaek-window=" }));
	CHECK(rejects({ "--sanchaek-mode=perf", "--sanchaek-out=/tmp/p.json", "--sanchaek-window=1920" }));
	CHECK(rejects({ "--sanchaek-mode=perf", "--sanchaek-out=/tmp/p.json", "--sanchaek-window=8x8" }));
	CHECK(rejects({ "--sanchaek-mode=perf", "--sanchaek-out=/tmp/p.json", "--sanchaek-window=9000x540" }));
	CHECK(rejects({ "--sanchaek-mode=perf", "--sanchaek-out=/tmp/p.json", "--sanchaek-window=wide" }));
	CHECK(rejects({ "--sanchaek-mode=perf", "--sanchaek-out=/tmp/p.json", "--sanchaek-window=960x540", "--sanchaek-window=960x540" }));
}

TEST_CASE("[sanchaek] ReviewHarness window guard corrects before recording and fails while recording") {
	CHECK(int(ReviewHarness::EXIT_CODE_WINDOW) == 6);
	CHECK(ReviewHarness::MAX_WINDOW_CORRECTIONS == 3);
	const Size2i want(960, 540);

	// Unguarded, or the right size: nothing to do, whatever the phase.
	CHECK(ReviewHarness::check_window(Size2i(), Size2i(681, 372), false, 0) == ReviewHarness::WINDOW_OK);
	CHECK(ReviewHarness::check_window(Size2i(), Size2i(681, 372), true, 99) == ReviewHarness::WINDOW_OK);
	CHECK(ReviewHarness::check_window(want, want, false, 0) == ReviewHarness::WINDOW_OK);
	CHECK(ReviewHarness::check_window(want, want, true, 3) == ReviewHarness::WINDOW_OK);

	// The sizes seen in G01-F01-T04/T05: corrected before recording while corrections remain.
	CHECK(ReviewHarness::check_window(want, Size2i(681, 372), false, 0) == ReviewHarness::WINDOW_CORRECT);
	CHECK(ReviewHarness::check_window(want, Size2i(1354, 782), false, 2) == ReviewHarness::WINDOW_CORRECT);
	CHECK(ReviewHarness::check_window(Size2i(1920, 1080), Size2i(1919, 1080), false, 1) == ReviewHarness::WINDOW_CORRECT);

	// No corrections left, or already recording: fail (never accept a wrong size).
	CHECK(ReviewHarness::check_window(want, Size2i(681, 372), false, 3) == ReviewHarness::WINDOW_FAIL);
	CHECK(ReviewHarness::check_window(want, Size2i(681, 372), true, 0) == ReviewHarness::WINDOW_FAIL);
	CHECK(ReviewHarness::check_window(Size2i(1920, 1080), Size2i(1919, 1080), true, 0) == ReviewHarness::WINDOW_FAIL);
	CHECK(ReviewHarness::check_window(want, Size2i(681, 372), false, 0, 0) == ReviewHarness::WINDOW_FAIL);
}

TEST_CASE("[sanchaek] ReviewHarness renderer guard only accepts Compatibility on OpenGL") {
	String error;
	CHECK(ReviewHarness::check_renderer("gl_compatibility", "opengl3", error));
	CHECK(ReviewHarness::check_renderer("gl_compatibility", "opengl3_angle", error));
	CHECK(ReviewHarness::check_renderer("gl_compatibility", "opengl3_es", error));

	error = String();
	CHECK_FALSE(ReviewHarness::check_renderer("forward_plus", "d3d12", error));
	CHECK(error.contains("forward_plus"));
	error = String();
	CHECK_FALSE(ReviewHarness::check_renderer("forward_plus", "vulkan", error));
	CHECK_FALSE(error.is_empty());
	error = String();
	CHECK_FALSE(ReviewHarness::check_renderer("mobile", "vulkan", error));
	CHECK(error.contains("mobile"));
	error = String();
	CHECK_FALSE(ReviewHarness::check_renderer("gl_compatibility", "dummy", error));
	CHECK(error.contains("dummy"));
	error = String();
	CHECK_FALSE(ReviewHarness::check_renderer("", "", error));
	CHECK_FALSE(error.is_empty());

	CHECK(ReviewHarness::capture_file_name("shot_front", Size2i(1920, 1080)) == "shot_front_1920x1080.png");
	Size2i size;
	CHECK(ReviewHarnessOptions::parse_size("960x540", size));
	CHECK(size == Size2i(960, 540));
	CHECK_FALSE(ReviewHarnessOptions::parse_size("960x540x2", size));
	CHECK_FALSE(ReviewHarnessOptions::parse_size("x540", size));
	CHECK_FALSE(ReviewHarnessOptions::parse_size("9000x540", size));
}

TEST_CASE("[SceneTree][sanchaek] ReviewHarness collects shot cameras and builds capture viewports") {
	Node3D *scene = memnew(Node3D);
	scene->set_name("Scene");
	Camera3D *front = memnew(Camera3D);
	front->set_name("shot_front");
	scene->add_child(front);
	Node3D *rig = memnew(Node3D);
	rig->set_name("Rig");
	scene->add_child(rig);
	Camera3D *side = memnew(Camera3D);
	side->set_name("shot_side");
	rig->add_child(side);
	Camera3D *other = memnew(Camera3D);
	other->set_name("EditorCamera");
	scene->add_child(other);
	Node3D *not_a_camera = memnew(Node3D);
	not_a_camera->set_name("shot_marker");
	scene->add_child(not_a_camera);
	ReviewCamera3D *review = memnew(ReviewCamera3D);
	review->set_name("ReviewCamera");
	rig->add_child(review);
	SceneTree::get_singleton()->get_root()->add_child(scene);

	rig->set_position(Vector3(1, 2, 3));
	side->set_position(Vector3(0, 0, 2));
	side->set_fov(35.0);
	side->set_near(0.02);

	Vector<Camera3D *> shots;
	String error;
	REQUIRE(ReviewHarness::collect_shot_cameras(scene, shots, error) == OK);
	REQUIRE(shots.size() == 2);
	CHECK(shots[0] == front); // Tree order.
	CHECK(shots[1] == side);

	CHECK(ReviewHarness::find_review_camera(scene, "") == review);
	CHECK(ReviewHarness::find_review_camera(scene, "ReviewCamera") == review);
	CHECK(ReviewHarness::find_review_camera(scene, "Nope") == nullptr);

	// The capture viewport renders through a copy of the shot at the requested size.
	SubViewport *viewport = ReviewHarness::create_capture_viewport(SceneTree::get_singleton()->get_root(), side, Size2i(320, 180));
	REQUIRE(viewport != nullptr);
	CHECK(viewport->get_size() == Size2i(320, 180));
	CHECK(viewport->get_update_mode() == SubViewport::UPDATE_ALWAYS);
	CHECK_FALSE(viewport->is_using_taa());
	scene->add_child(viewport);
	Camera3D *copy = viewport->get_camera_3d();
	REQUIRE(copy != nullptr);
	CHECK(copy != side);
	CHECK(copy->get_global_transform().is_equal_approx(side->get_global_transform()));
	CHECK(copy->get_global_transform().origin.is_equal_approx(Vector3(1, 2, 5)));
	CHECK(copy->get_fov() == doctest::Approx(35.0));
	CHECK(copy->get_near() == doctest::Approx(0.02));
	CHECK(viewport->find_world_3d() == SceneTree::get_singleton()->get_root()->find_world_3d());
	scene->remove_child(viewport);
	memdelete(viewport);

	// Invalid and duplicate shot names are rejected.
	Camera3D *bad = memnew(Camera3D);
	bad->set_name("shot_Bad");
	scene->add_child(bad);
	CHECK(ReviewHarness::collect_shot_cameras(scene, shots, error) != OK);
	CHECK(error.contains("shot_Bad"));
	scene->remove_child(bad);
	memdelete(bad);

	Node3D *other_rig = memnew(Node3D);
	other_rig->set_name("OtherRig");
	scene->add_child(other_rig);
	Camera3D *duplicate = memnew(Camera3D);
	duplicate->set_name("shot_front");
	other_rig->add_child(duplicate);
	error = String();
	CHECK(ReviewHarness::collect_shot_cameras(scene, shots, error) != OK);
	CHECK(error.contains("shot_front"));

	SceneTree::get_singleton()->get_root()->remove_child(scene);
	memdelete(scene);
}

} // namespace TestSanChaekReviewHarness
