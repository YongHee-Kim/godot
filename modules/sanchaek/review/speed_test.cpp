/**************************************************************************/
/*  speed_test.cpp                                                        */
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

#include "speed_test.h"

#include "../player/player_actions.h"
#include "../player/review_camera_3d.h"

#include "core/config/engine.h"
#include "core/input/input_event.h"
#include "core/input/input_map.h"
#include "core/io/file_access.h"
#include "core/math/math_funcs.h"
#include "core/object/class_db.h"
#include "core/os/os.h"
#include "core/os/time.h"
#include "core/variant/typed_array.h"
#include "main/performance.h"
#include "scene/gui/box_container.h"
#include "scene/gui/grid_container.h"
#include "scene/gui/label.h"
#include "scene/gui/panel_container.h"
#include "scene/main/canvas_layer.h"
#include "scene/main/scene_tree.h"
#include "scene/main/window.h"
#include "scene/resources/packed_scene.h"
#include "scene/resources/style_box_flat.h"
#include "servers/display/display_server.h"
#include "servers/rendering/rendering_server.h"

LocalVector<int> SpeedTest::make_order(int p_scenes, int p_rounds) {
	LocalVector<int> order;
	for (int round = 0; round < p_rounds; round++) {
		for (int i = 0; i < p_scenes; i++) {
			order.push_back(round % 2 == 0 ? i : p_scenes - 1 - i);
		}
	}
	return order;
}

double SpeedTest::percentile(const LocalVector<double> &p_values, double p_percent) {
	if (p_values.is_empty()) {
		return 0.0;
	}
	LocalVector<double> sorted(p_values);
	sorted.sort();
	// Between two values, as in tools/perf.py.
	const double position = (sorted.size() - 1) * CLAMP(p_percent, 0.0, 100.0) / 100.0;
	const uint32_t below = uint32_t(position);
	const uint32_t above = MIN(below + 1, sorted.size() - 1);
	return Math::lerp(sorted[below], sorted[above], position - below);
}

SpeedTest::Summary SpeedTest::summarize(const LocalVector<double> &p_frame_ms) {
	Summary summary;
	double total = 0.0;
	for (double ms : p_frame_ms) {
		total += ms;
	}
	summary.frames = p_frame_ms.size();
	summary.fps = total > 0.0 ? summary.frames * 1000.0 / total : 0.0;
	summary.median_ms = percentile(p_frame_ms, 50.0);
	summary.p95_ms = percentile(p_frame_ms, 95.0);
	return summary;
}

String SpeedTest::_title(int p_scene) const {
	return p_scene < titles.size() ? titles[p_scene] : vformat("Scene %d", p_scene + 1);
}

void SpeedTest::_build_overlay() {
	CanvasLayer *layer = memnew(CanvasLayer);
	add_child(layer, false, INTERNAL_MODE_BACK);

	PanelContainer *background = memnew(PanelContainer);
	Ref<StyleBoxFlat> style;
	style.instantiate();
	style->set_bg_color(Color(0.1, 0.1, 0.12, 0.8));
	style->set_corner_radius_all(6);
	style->set_content_margin_all(12);
	background->add_theme_style_override("panel", style);
	background->set_position(Point2(16, 16));
	layer->add_child(background);

	panel = memnew(VBoxContainer);
	background->add_child(panel);
	counter = memnew(Label);
	counter->add_theme_font_size_override("font_size", 32);
	panel->add_child(counter);
	status = memnew(Label);
	panel->add_child(status);
}

void SpeedTest::_start() {
	order = make_order(scenes.size(), rounds);
	results.clear();
	results.resize(scenes.size());
	if (table != nullptr) {
		table->queue_free();
		table = nullptr;
	}
	step = 0;
	_start_step();
}

void SpeedTest::_start_step() {
	if (current != nullptr) {
		remove_child(current);
		memdelete(current);
		current = nullptr;
	}
	if (step >= order.size()) {
		_finish();
		return;
	}
	const Ref<PackedScene> scene = scenes[order[step]];
	ERR_FAIL_COND_MSG(scene.is_null(), vformat("Speed test: scene %d is not a PackedScene.", order[step] + 1));
	current = scene->instantiate();
	ERR_FAIL_NULL(current);
	add_child(current);
	_start_camera(); // Also while warming up, so everything on the way is loaded.
	measuring = false;
	round_ms.clear();
	phase_start_usec = OS::get_singleton()->get_ticks_usec();
	last_frame_usec = phase_start_usec;
}

void SpeedTest::_start_camera() {
	const TypedArray<Node> cameras = current->find_children("*", "ReviewCamera3D", true, false);
	for (int i = 0; i < cameras.size(); i++) {
		ReviewCamera3D *camera = Object::cast_to<ReviewCamera3D>(cameras[i]);
		if (camera != nullptr && camera->has_valid_review_path()) {
			camera->start_playback(0.0);
			return;
		}
	}
}

void SpeedTest::_process_frame() {
	const uint64_t now = OS::get_singleton()->get_ticks_usec();
	const double frame_ms = double(now - last_frame_usec) / 1000.0;
	last_frame_usec = now;
	_update_counter(now);
	if (current == nullptr) {
		return;
	}
	const double elapsed = double(now - phase_start_usec) / 1000000.0;
	if (!measuring) {
		if (elapsed >= warmup_seconds) {
			measuring = true;
			phase_start_usec = now;
			_start_camera();
		}
		return;
	}

	Result &result = results[order[step]];
	round_ms.push_back(frame_ms);
	result.frame_ms.push_back(frame_ms);
	if (measure_gpu) {
		result.gpu_ms.push_back(RenderingServer::get_singleton()->viewport_get_measured_render_time_gpu(get_viewport()->get_viewport_rid()));
	}
	result.draw_calls = MAX(result.draw_calls, int(Performance::get_singleton()->get_monitor(Performance::RENDER_TOTAL_DRAW_CALLS_IN_FRAME)));
	if (elapsed >= seconds) {
		result.rounds.push_back(summarize(round_ms));
		step++;
		_start_step();
	}
}

void SpeedTest::_update_counter(uint64_t p_now) {
	counter_frames++;
	const double elapsed = double(p_now - counter_start_usec) / 1000000.0;
	if (elapsed < COUNTER_SECONDS) {
		return;
	}
	counter->set_text(vformat("%d FPS   %.1f ms", int(Math::round(counter_frames / elapsed)), elapsed * 1000.0 / counter_frames));
	counter_frames = 0;
	counter_start_usec = p_now;
	if (current != nullptr) {
		const double left = (measuring ? seconds : warmup_seconds) - double(p_now - phase_start_usec) / 1000000.0;
		status->set_text(vformat("Test %d of %d: %s\n%s, %d s left", step + 1, order.size(), _title(order[step]), measuring ? "Measuring" : "Warming up", int(Math::ceil(MAX(left, 0.0)))));
	}
}

Vector<PackedStringArray> SpeedTest::_table() const {
	Vector<PackedStringArray> rows;
	rows.push_back(PackedStringArray{ "Scene", "FPS", "Median ms", "p95 ms", "GPU ms", "Draw calls", "Median vs first", "p95 vs first" });
	const Summary first = summarize(results[0].frame_ms);
	for (uint32_t i = 0; i < results.size(); i++) {
		const Summary summary = summarize(results[i].frame_ms);
		const double gpu = percentile(results[i].gpu_ms, 50.0);
		PackedStringArray row = {
			_title(i),
			vformat("%.0f", summary.fps),
			vformat("%.3f", summary.median_ms),
			vformat("%.3f", summary.p95_ms),
			gpu > 0.0 ? vformat("%.3f", gpu) : String("not known"),
			itos(results[i].draw_calls),
			i == 0 || first.median_ms <= 0.0 ? String("-") : vformat("%+.1f %%", (summary.median_ms / first.median_ms - 1.0) * 100.0),
			i == 0 || first.p95_ms <= 0.0 ? String("-") : vformat("%+.1f %%", (summary.p95_ms / first.p95_ms - 1.0) * 100.0),
		};
		rows.push_back(row);
	}
	return rows;
}

String SpeedTest::_report() const {
	RenderingServer *rs = RenderingServer::get_singleton();
	const Size2i size = get_window()->get_size();
	String text = "Speed test, " + Time::get_singleton()->get_datetime_string_from_system(false, true) + "\n";
	text += vformat("Processor: %s\n", OS::get_singleton()->get_processor_name());
	text += vformat("Graphics: %s, %s, %s, %s\n", rs->get_video_adapter_name(), rs->get_video_adapter_api_version(), rs->get_current_rendering_method(), rs->get_current_rendering_driver_name());
	text += vformat("Program: %s, %s\n", Engine::get_singleton()->get_version_info()["string"], Engine::get_singleton()->get_architecture_name());
	text += vformat("Window: %d x %d, v-sync mode %d (0 is off)\n", size.x, size.y, int(DisplayServer::get_singleton()->window_get_vsync_mode(DisplayServerEnums::MAIN_WINDOW_ID)));
	text += vformat("Each scene: %d x %.0f s\n\n", rounds, seconds);
	for (const PackedStringArray &row : _table()) {
		for (int i = 0; i < row.size(); i++) {
			text += i == 0 ? row[i].rpad(28) : row[i].lpad(17);
		}
		text += "\n";
	}
	text += "\nEach round (median ms / p95 ms / frames):\n";
	for (uint32_t i = 0; i < results.size(); i++) {
		text += _title(i).rpad(28);
		for (const Summary &round : results[i].rounds) {
			text += vformat("   %.3f / %.3f / %d", round.median_ms, round.p95_ms, round.frames);
		}
		text += "\n";
	}
	return text;
}

// The first thing the Input Map has for the action, for the text on screen.
static String _key_of(const StringName &p_action) {
	const List<Ref<InputEvent>> *events = InputMap::get_singleton()->action_get_events(p_action);
	if (events == nullptr || events->is_empty()) {
		return "(no key)";
	}
	return events->front()->get()->as_text().get_slice(" - ", 0).trim_suffix(" (Physical)");
}

void SpeedTest::_finish() {
	const String report = _report();
	print_line(report);

	String path = OS::get_singleton()->get_executable_path().get_base_dir().path_join("speed_test_results.txt");
	Ref<FileAccess> file = FileAccess::open(path, FileAccess::WRITE);
	if (file.is_null()) { // The program may be in a folder that can't be written to.
		path = OS::get_singleton()->get_user_data_dir().path_join("speed_test_results.txt");
		file = FileAccess::open(path, FileAccess::WRITE);
	}
	const bool saved = file.is_valid() && file->store_string(report);
	file.unref();
	if (quit_when_done) {
		get_tree()->quit(saved ? 0 : 1);
	}

	status->set_text((saved ? "Finished. Saved to " + path : String("Finished, but the results could not be saved.")) + "\n" + _key_of("speed_test_quit") + ": close     " + _key_of("speed_test_restart") + ": run again");
	GridContainer *grid = memnew(GridContainer);
	const Vector<PackedStringArray> rows = _table();
	grid->set_columns(rows[0].size());
	grid->add_theme_constant_override("h_separation", 24);
	for (const PackedStringArray &row : rows) {
		for (int i = 0; i < row.size(); i++) {
			Label *cell = memnew(Label);
			cell->set_text(row[i]);
			cell->set_horizontal_alignment(i == 0 ? HORIZONTAL_ALIGNMENT_LEFT : HORIZONTAL_ALIGNMENT_RIGHT);
			grid->add_child(cell);
		}
	}
	panel->add_child(grid);
	table = grid;
}

void SpeedTest::unhandled_input(const Ref<InputEvent> &p_event) {
	if (PlayerActions::is_press(p_event, SNAME("speed_test_quit"))) {
		get_tree()->quit();
	} else if (PlayerActions::is_press(p_event, SNAME("speed_test_restart"))) {
		_start();
	}
}

void SpeedTest::_notification(int p_what) {
	if (Engine::get_singleton()->is_editor_hint()) {
		return;
	}
	switch (p_what) {
		case NOTIFICATION_READY: {
			for (const String &arg : OS::get_singleton()->get_cmdline_user_args()) {
				if (arg == "--speed-test-quit") {
					quit_when_done = true;
				} else if (arg.begins_with("--speed-test-seconds=")) {
					set_seconds(arg.get_slicec('=', 1).to_float());
				}
			}
			ERR_FAIL_COND_MSG(scenes.is_empty(), "Speed test: there are no scenes to play.");

			Window *window = get_window();
			window->set_flag(Window::FLAG_BORDERLESS, true);
			window->set_size(Size2i(WINDOW_WIDTH, WINDOW_HEIGHT));
			window->set_position(DisplayServer::get_singleton()->screen_get_position(window->get_current_screen()));
			DisplayServer::get_singleton()->window_set_vsync_mode(DisplayServerEnums::VSYNC_DISABLED);
			Engine::get_singleton()->set_max_fps(0);
			// Through ANGLE, the GPU timer gives nothing or nonsense.
			measure_gpu = RenderingServer::get_singleton()->get_current_rendering_driver_name() != "opengl3_angle";
			RenderingServer::get_singleton()->viewport_set_measure_render_time(get_viewport()->get_viewport_rid(), measure_gpu);

			_build_overlay();
			counter_start_usec = OS::get_singleton()->get_ticks_usec();
			set_process(true);
			set_process_unhandled_input(true);
			PlayerActions::warn_missing("SpeedTest", { "speed_test_restart", "speed_test_quit" });
			_start();
		} break;
		case NOTIFICATION_PROCESS: {
			_process_frame();
		} break;
	}
}

void SpeedTest::set_scenes(const Array &p_scenes) {
	scenes = p_scenes;
}

Array SpeedTest::get_scenes() const {
	return scenes;
}

void SpeedTest::set_titles(const PackedStringArray &p_titles) {
	titles = p_titles;
}

PackedStringArray SpeedTest::get_titles() const {
	return titles;
}

void SpeedTest::set_seconds(double p_seconds) {
	seconds = MAX(p_seconds, 0.1);
}

double SpeedTest::get_seconds() const {
	return seconds;
}

void SpeedTest::set_warmup_seconds(double p_seconds) {
	warmup_seconds = MAX(p_seconds, 0.0);
}

double SpeedTest::get_warmup_seconds() const {
	return warmup_seconds;
}

void SpeedTest::set_rounds(int p_rounds) {
	rounds = MAX(p_rounds, 1);
}

int SpeedTest::get_rounds() const {
	return rounds;
}

void SpeedTest::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_scenes", "scenes"), &SpeedTest::set_scenes);
	ClassDB::bind_method(D_METHOD("get_scenes"), &SpeedTest::get_scenes);
	ClassDB::bind_method(D_METHOD("set_titles", "titles"), &SpeedTest::set_titles);
	ClassDB::bind_method(D_METHOD("get_titles"), &SpeedTest::get_titles);
	ClassDB::bind_method(D_METHOD("set_seconds", "seconds"), &SpeedTest::set_seconds);
	ClassDB::bind_method(D_METHOD("get_seconds"), &SpeedTest::get_seconds);
	ClassDB::bind_method(D_METHOD("set_warmup_seconds", "seconds"), &SpeedTest::set_warmup_seconds);
	ClassDB::bind_method(D_METHOD("get_warmup_seconds"), &SpeedTest::get_warmup_seconds);
	ClassDB::bind_method(D_METHOD("set_rounds", "rounds"), &SpeedTest::set_rounds);
	ClassDB::bind_method(D_METHOD("get_rounds"), &SpeedTest::get_rounds);

	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "scenes"), "set_scenes", "get_scenes");
	ADD_PROPERTY(PropertyInfo(Variant::PACKED_STRING_ARRAY, "titles"), "set_titles", "get_titles");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "seconds"), "set_seconds", "get_seconds");
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "warmup_seconds"), "set_warmup_seconds", "get_warmup_seconds");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "rounds"), "set_rounds", "get_rounds");
}
