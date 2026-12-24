/**************************************************************************/
/*  review_harness.cpp                                                    */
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

#include "review_harness.h"

#include "../app/sanchaek_config.h"
#include "../homes/home_doors_3d.h"
#include "../player/review_camera_3d.h"
#include "../rendering/mirror_3d.h"
#include "../rendering/zone_visibility_3d.h"

#include "core/config/engine.h"
#include "core/input/input.h"
#include "core/io/dir_access.h"
#include "core/io/file_access.h"
#include "core/io/image.h"
#include "core/io/json.h"
#include "core/math/math_funcs.h"
#include "core/object/class_db.h"
#include "core/os/os.h"
#include "core/string/print_string.h"
#include "core/templates/hash_set.h"
#include "main/performance.h"
#include "scene/3d/camera_3d.h"
#include "scene/3d/path_3d.h"
#include "scene/main/scene_tree.h"
#include "scene/main/viewport.h"
#include "scene/main/window.h"
#include "servers/audio/audio_driver.h"
#include "servers/display/display_server.h"
#include "servers/rendering/rendering_server.h"

namespace {

const char *const KEYS_CAPTURE[] = { "mode", "out", "sizes", "warmup", "shots", "root-check", "window", "graphics" };
const char *const KEYS_MOVIE[] = { "mode", "out", "seconds", "fps", "camera", "path", "window", "graphics" };
const char *const KEYS_PERF[] = { "mode", "out", "seconds", "warmup", "camera", "path", "allow-static", "window", "graphics" };
const char *const KEYS_PLAY[] = { "mode", "out", "warmup", "idle", "window", "graphics" };

template <size_t N>
bool _key_allowed(const char *const (&p_keys)[N], const String &p_key) {
	for (const char *key : p_keys) {
		if (p_key == key) {
			return true;
		}
	}
	return false;
}

Array _size_to_array(const Size2i &p_value) {
	Array result;
	result.push_back(p_value.width);
	result.push_back(p_value.height);
	return result;
}

Array _vector3_to_array(const Vector3 &p_value) {
	Array result;
	result.push_back(double(p_value.x));
	result.push_back(double(p_value.y));
	result.push_back(double(p_value.z));
	return result;
}

Dictionary _camera_info(const Camera3D *p_camera) {
	Dictionary info;
	const Transform3D xform = p_camera->get_global_transform();
	info["projection"] = p_camera->get_projection() == Camera3D::PROJECTION_PERSPECTIVE ? "perspective" : (p_camera->get_projection() == Camera3D::PROJECTION_ORTHOGONAL ? "orthogonal" : "frustum");
	info["fov_degrees"] = double(p_camera->get_fov());
	info["keep_aspect"] = p_camera->get_keep_aspect_mode() == Camera3D::KEEP_HEIGHT ? "height" : "width";
	info["near"] = double(p_camera->get_near());
	info["far"] = double(p_camera->get_far());
	info["position"] = _vector3_to_array(xform.origin);
	info["rotation_degrees"] = _vector3_to_array(xform.basis.get_euler(EulerOrder::YXZ) * (180.0 / Math::PI));
	return info;
}

void _collect_shots_recursive(Node *p_node, Vector<Camera3D *> &r_cameras) {
	Camera3D *camera = Object::cast_to<Camera3D>(p_node);
	if (camera != nullptr && String(p_node->get_name()).begins_with("shot_")) {
		r_cameras.push_back(camera);
	}
	for (int i = 0; i < p_node->get_child_count(false); i++) {
		_collect_shots_recursive(p_node->get_child(i, false), r_cameras);
	}
}

ReviewCamera3D *_find_review_camera_recursive(Node *p_node, const String &p_name) {
	ReviewCamera3D *camera = Object::cast_to<ReviewCamera3D>(p_node);
	if (camera != nullptr && (p_name.is_empty() || String(p_node->get_name()) == p_name)) {
		return camera;
	}
	for (int i = 0; i < p_node->get_child_count(false); i++) {
		ReviewCamera3D *found = _find_review_camera_recursive(p_node->get_child(i, false), p_name);
		if (found != nullptr) {
			return found;
		}
	}
	return nullptr;
}

Path3D *_find_path_recursive(Node *p_node, const String &p_name) {
	Path3D *path = Object::cast_to<Path3D>(p_node);
	if (path != nullptr && String(p_node->get_name()) == p_name) {
		return path;
	}
	for (int i = 0; i < p_node->get_child_count(false); i++) {
		Path3D *found = _find_path_recursive(p_node->get_child(i, false), p_name);
		if (found != nullptr) {
			return found;
		}
	}
	return nullptr;
}

// The file gets its name when it is complete, so that nobody reads half of it.
Error _store_json(const String &p_path, const Variant &p_data, const String &p_indent) {
	const String draft = p_path + ".tmp";
	Error err = OK;
	Ref<FileAccess> file = FileAccess::open(draft, FileAccess::WRITE, &err);
	if (file.is_null() || err != OK) {
		return err != OK ? err : ERR_FILE_CANT_WRITE;
	}
	file->store_string(JSON::stringify(p_data, p_indent, true));
	file->store_string("\n");
	file->close();
	return DirAccess::rename_absolute(draft, p_path);
}

template <typename T>
Array _to_array(const LocalVector<T> &p_values) {
	Array result;
	result.resize(p_values.size());
	for (uint32_t i = 0; i < p_values.size(); i++) {
		result[i] = p_values[i];
	}
	return result;
}

} // namespace

// --- ReviewHarnessOptions --------------------------------------------------------------------

bool ReviewHarnessOptions::has_harness_args(const Vector<String> &p_args) {
	for (const String &arg : p_args) {
		if (arg.begins_with(ARG_PREFIX)) {
			return true;
		}
	}
	return false;
}

bool ReviewHarnessOptions::parse_size(const String &p_text, Size2i &r_size) {
	const Vector<String> parts = p_text.strip_edges().split("x");
	if (parts.size() != 2 || !parts[0].is_valid_int() || !parts[1].is_valid_int()) {
		return false;
	}
	const int64_t width = parts[0].to_int();
	const int64_t height = parts[1].to_int();
	if (width < MIN_SIZE || width > MAX_SIZE || height < MIN_SIZE || height > MAX_SIZE) {
		return false;
	}
	r_size = Size2i(int(width), int(height));
	return true;
}

String ReviewHarnessOptions::mode_to_string(Mode p_mode) {
	switch (p_mode) {
		case MODE_CAPTURE:
			return "capture";
		case MODE_MOVIE:
			return "movie";
		case MODE_PERF:
			return "perf";
		case MODE_PLAY:
			return "play";
		case MODE_NONE:
			break;
	}
	return "none";
}

Error ReviewHarnessOptions::parse(const Vector<String> &p_args, ReviewHarnessOptions &r_options, String &r_error) {
	ReviewHarnessOptions options;
	HashSet<String> seen;
	bool sizes_given = false;
	bool seconds_given = false;
	const String prefix(ARG_PREFIX);

	for (const String &arg : p_args) {
		if (!arg.begins_with(prefix)) {
			continue; // Not ours: other user arguments are allowed and ignored.
		}
		const String body = arg.substr(prefix.length());
		const int eq = body.find_char('=');
		if (eq <= 0) {
			r_error = vformat("Expected %s<key>=<value>, got \"%s\".", prefix, arg);
			return ERR_INVALID_PARAMETER;
		}
		const String key = body.substr(0, eq);
		const String value = body.substr(eq + 1).strip_edges();
		if (seen.has(key)) {
			r_error = vformat("%s%s is given more than once.", prefix, key);
			return ERR_INVALID_PARAMETER;
		}
		seen.insert(key);

		if (key == "mode") {
			if (value == "capture") {
				options.mode = MODE_CAPTURE;
			} else if (value == "movie") {
				options.mode = MODE_MOVIE;
			} else if (value == "perf") {
				options.mode = MODE_PERF;
			} else if (value == "play") {
				options.mode = MODE_PLAY;
			} else {
				r_error = vformat("Unknown %smode \"%s\" (expected capture, movie, perf or play).", prefix, value);
				return ERR_INVALID_PARAMETER;
			}
		} else if (key == "out") {
			if (value.is_empty()) {
				r_error = vformat("%sout needs a path.", prefix);
				return ERR_INVALID_PARAMETER;
			}
			options.out_path = value;
		} else if (key == "sizes") {
			sizes_given = true;
			const Vector<String> items = value.split(",", false);
			if (items.is_empty()) {
				r_error = vformat("%ssizes needs at least one WIDTHxHEIGHT.", prefix);
				return ERR_INVALID_PARAMETER;
			}
			for (const String &item : items) {
				Size2i size;
				if (!parse_size(item, size)) {
					r_error = vformat("Invalid size \"%s\" (expected WIDTHxHEIGHT, each %d-%d).", item, MIN_SIZE, MAX_SIZE);
					return ERR_INVALID_PARAMETER;
				}
				if (options.sizes.has(size)) {
					r_error = vformat("Size %dx%d is listed twice.", size.width, size.height);
					return ERR_INVALID_PARAMETER;
				}
				options.sizes.push_back(size);
			}
		} else if (key == "warmup") {
			if (!value.is_valid_int()) {
				r_error = vformat("%swarmup must be an integer, got \"%s\".", prefix, value);
				return ERR_INVALID_PARAMETER;
			}
			const int64_t frames = value.to_int();
			if (frames < SanChaekConfig::CAPTURE_WARMUP_MIN_FRAMES || frames > 100000) {
				r_error = vformat("%swarmup must be %d-100000 frames (rendering.md: warm up at least %d frames), got %d.", prefix, SanChaekConfig::CAPTURE_WARMUP_MIN_FRAMES, SanChaekConfig::CAPTURE_WARMUP_MIN_FRAMES, frames);
				return ERR_INVALID_PARAMETER;
			}
			options.warmup_frames = int(frames);
		} else if (key == "seconds" || key == "idle") {
			if (!value.is_valid_float() || !Math::is_finite(value.to_float()) || value.to_float() <= 0.0 || value.to_float() > 3600.0) {
				r_error = vformat("%s%s must be a number > 0 and <= 3600, got \"%s\".", prefix, key, value);
				return ERR_INVALID_PARAMETER;
			}
			if (key == "idle") {
				options.idle_seconds = value.to_float();
			} else {
				seconds_given = true;
				options.seconds = value.to_float();
			}
		} else if (key == "fps") {
			if (!value.is_valid_int() || value.to_int() < 1 || value.to_int() > 240) {
				r_error = vformat("%sfps must be an integer 1-240, got \"%s\".", prefix, value);
				return ERR_INVALID_PARAMETER;
			}
			options.fps = int(value.to_int());
		} else if (key == "shots") {
			const Vector<String> items = value.split(",", false);
			if (items.is_empty()) {
				r_error = vformat("%sshots needs at least one shot camera name.", prefix);
				return ERR_INVALID_PARAMETER;
			}
			SanChaekConfig config;
			for (const String &item : items) {
				const String shot = item.strip_edges();
				if (!config.is_valid_review_camera_name(shot)) {
					r_error = vformat("\"%s\" is not a valid shot camera name (shot_<snake_case>).", shot);
					return ERR_INVALID_PARAMETER;
				}
				if (options.shots.has(shot)) {
					r_error = vformat("Shot \"%s\" is listed twice.", shot);
					return ERR_INVALID_PARAMETER;
				}
				options.shots.push_back(shot);
			}
		} else if (key == "camera" || key == "path" || key == "root-check" || key == "graphics") {
			if (value.is_empty()) {
				r_error = vformat("%s%s needs a %s.", prefix, key, key == "graphics" ? "path" : "node name");
				return ERR_INVALID_PARAMETER;
			}
			if (key == "camera") {
				options.camera_name = value;
			} else if (key == "path") {
				options.path_name = value;
			} else if (key == "graphics") {
				options.graphics_path = value;
			} else {
				options.root_check_shot = value;
			}
		} else if (key == "window") {
			if (!parse_size(value, options.window_size)) {
				r_error = vformat("%swindow must be WIDTHxHEIGHT (each %d-%d), got \"%s\".", prefix, MIN_SIZE, MAX_SIZE, value);
				return ERR_INVALID_PARAMETER;
			}
		} else if (key == "allow-static") {
			if (value == "1" || value == "true") {
				options.allow_static = true;
			} else if (value == "0" || value == "false") {
				options.allow_static = false;
			} else {
				r_error = vformat("%sallow-static must be 1/0 or true/false, got \"%s\".", prefix, value);
				return ERR_INVALID_PARAMETER;
			}
		} else {
			r_error = vformat("Unknown argument %s%s.", prefix, key);
			return ERR_INVALID_PARAMETER;
		}
	}

	if (seen.is_empty()) {
		r_options = options; // No harness arguments: a normal run.
		return OK;
	}
	if (options.mode == MODE_NONE) {
		r_error = vformat("%smode=capture|movie|perf|play is required when other %s* arguments are given.", prefix, prefix);
		return ERR_INVALID_PARAMETER;
	}
	for (const String &key : seen) {
		bool allowed = false;
		switch (options.mode) {
			case MODE_CAPTURE:
				allowed = _key_allowed(KEYS_CAPTURE, key);
				break;
			case MODE_MOVIE:
				allowed = _key_allowed(KEYS_MOVIE, key);
				break;
			case MODE_PERF:
				allowed = _key_allowed(KEYS_PERF, key);
				break;
			case MODE_PLAY:
				allowed = _key_allowed(KEYS_PLAY, key);
				break;
			case MODE_NONE:
				break;
		}
		if (!allowed) {
			r_error = vformat("%s%s does not apply to mode %s.", prefix, key, mode_to_string(options.mode));
			return ERR_INVALID_PARAMETER;
		}
	}
	if (options.out_path.is_empty()) {
		r_error = vformat("%sout=<path> is required.", prefix);
		return ERR_INVALID_PARAMETER;
	}
	if (options.mode == MODE_CAPTURE && !sizes_given) {
		options.sizes.push_back(Size2i(1920, 1080));
		options.sizes.push_back(Size2i(960, 540));
	}
	if (options.mode == MODE_PERF && !seconds_given) {
		options.seconds = DEFAULT_PERF_SECONDS;
	}
	if (!options.root_check_shot.is_empty() && !options.shots.is_empty() && !options.shots.has(options.root_check_shot)) {
		r_error = vformat("%sroot-check shot \"%s\" is not in %sshots.", prefix, options.root_check_shot, prefix);
		return ERR_INVALID_PARAMETER;
	}

	r_options = options;
	return OK;
}

// --- ReviewHarness: static helpers ------------------------------------------------------------

bool ReviewHarness::check_renderer(const String &p_rendering_method, const String &p_rendering_driver, String &r_error) {
	SanChaekConfig config;
	if (!config.is_shipped_renderer(p_rendering_method)) {
		r_error = vformat("Active rendering method is \"%s\" (driver \"%s\"), but review evidence must use \"%s\" (Compatibility). Pass --rendering-method %s and never a RenderingDevice driver (d3d12/vulkan/metal).",
				p_rendering_method, p_rendering_driver, config.get_shipped_renderer(), config.get_shipped_renderer());
		return false;
	}
	if (!p_rendering_driver.strip_edges().to_lower().begins_with("opengl3")) {
		r_error = vformat("Active rendering driver is \"%s\"; Compatibility evidence needs an OpenGL driver (opengl3 or opengl3_angle). --headless uses the dummy driver and draws nothing.", p_rendering_driver);
		return false;
	}
	return true;
}

Error ReviewHarness::collect_shot_cameras(Node *p_scene_root, Vector<Camera3D *> &r_cameras, String &r_error) {
	ERR_FAIL_NULL_V(p_scene_root, ERR_INVALID_PARAMETER);
	Vector<Camera3D *> cameras;
	_collect_shots_recursive(p_scene_root, cameras);

	SanChaekConfig config;
	HashSet<String> names;
	for (Camera3D *camera : cameras) {
		const String name = camera->get_name();
		if (!config.is_valid_review_camera_name(name)) {
			r_error = vformat("Camera \"%s\" starts with shot_ but is not a valid shot name (shot_<snake_case>).", name);
			return ERR_INVALID_DATA;
		}
		if (names.has(name)) {
			r_error = vformat("Two shot cameras are named \"%s\"; shot names must be unique in a scene.", name);
			return ERR_ALREADY_EXISTS;
		}
		names.insert(name);
	}
	r_cameras = cameras;
	return OK;
}

ReviewCamera3D *ReviewHarness::find_review_camera(Node *p_scene_root, const String &p_name) {
	ERR_FAIL_NULL_V(p_scene_root, nullptr);
	return _find_review_camera_recursive(p_scene_root, p_name);
}

SubViewport *ReviewHarness::create_capture_viewport(const Viewport *p_settings_source, const Camera3D *p_shot, const Size2i &p_size) {
	ERR_FAIL_NULL_V(p_shot, nullptr);

	SubViewport *viewport = memnew(SubViewport);
	viewport->set_name(vformat("Capture_%s_%dx%d", p_shot->get_name(), p_size.width, p_size.height));
	viewport->set_size(p_size);
	viewport->set_update_mode(SubViewport::UPDATE_ALWAYS);
	viewport->set_transparent_background(false);
	viewport->set_use_taa(false); // rendering.md: no temporal AA in captures.
	if (p_settings_source != nullptr) {
		viewport->set_use_hdr_2d(p_settings_source->is_using_hdr_2d());
		viewport->set_msaa_2d(p_settings_source->get_msaa_2d());
		viewport->set_msaa_3d(p_settings_source->get_msaa_3d());
		viewport->set_screen_space_aa(p_settings_source->get_screen_space_aa());
		viewport->set_scaling_3d_mode(p_settings_source->get_scaling_3d_mode());
		viewport->set_scaling_3d_scale(p_settings_source->get_scaling_3d_scale());
		viewport->set_fsr_sharpness(p_settings_source->get_fsr_sharpness());
		viewport->set_texture_mipmap_bias(p_settings_source->get_texture_mipmap_bias());
		viewport->set_anisotropic_filtering_level(p_settings_source->get_anisotropic_filtering_level());
		viewport->set_use_debanding(p_settings_source->is_using_debanding());
		viewport->set_mesh_lod_threshold(p_settings_source->get_mesh_lod_threshold());
		viewport->set_use_occlusion_culling(p_settings_source->is_using_occlusion_culling());
		viewport->set_positional_shadow_atlas_size(p_settings_source->get_positional_shadow_atlas_size());
		viewport->set_positional_shadow_atlas_16_bits(p_settings_source->get_positional_shadow_atlas_16_bits());
		for (int quadrant = 0; quadrant < 4; quadrant++) {
			viewport->set_positional_shadow_atlas_quadrant_subdiv(quadrant, p_settings_source->get_positional_shadow_atlas_quadrant_subdiv(quadrant));
		}
	}

	// Copy the shot's lens and view settings onto a fresh camera (not a duplicate: a duplicate
	// would also copy any children, such as lights, into the shared world).
	Camera3D *camera = memnew(Camera3D);
	camera->set_name(p_shot->get_name());
	camera->set_projection(p_shot->get_projection());
	camera->set_fov(p_shot->get_fov());
	camera->set_size(p_shot->get_size());
	camera->set_near(p_shot->get_near());
	camera->set_far(p_shot->get_far());
	camera->set_frustum_offset(p_shot->get_frustum_offset());
	camera->set_keep_aspect_mode(p_shot->get_keep_aspect_mode());
	camera->set_h_offset(p_shot->get_h_offset());
	camera->set_v_offset(p_shot->get_v_offset());
	camera->set_cull_mask(p_shot->get_cull_mask());
	camera->set_environment(p_shot->get_environment());
	camera->set_attributes(p_shot->get_attributes());
	camera->set_compositor(p_shot->get_compositor());
	// A SubViewport is not a Node3D, so the camera's local transform is its global transform.
	camera->set_transform(p_shot->is_inside_tree() ? p_shot->get_global_transform() : p_shot->get_transform());
	camera->set_current(true);
	viewport->add_child(camera);
	return viewport;
}

ReviewHarness::WindowCheck ReviewHarness::check_window(const Size2i &p_expected, const Size2i &p_actual, bool p_recording, int p_corrections_done, int p_max_corrections) {
	if (p_expected == Size2i() || p_actual == p_expected) {
		return WINDOW_OK;
	}
	// A frame recorded at the wrong size cannot be taken back, so a change while recording fails.
	if (p_recording || p_corrections_done >= p_max_corrections) {
		return WINDOW_FAIL;
	}
	return WINDOW_CORRECT;
}

String ReviewHarness::capture_file_name(const String &p_shot_name, const Size2i &p_size) {
	return vformat("%s_%dx%d.png", p_shot_name, p_size.width, p_size.height);
}

Dictionary ReviewHarness::renderer_info() {
	Dictionary info;
	RenderingServer *rs = RenderingServer::get_singleton();
	if (rs == nullptr) {
		return info;
	}
	const String method = rs->get_current_rendering_method();
	const String driver = rs->get_current_rendering_driver_name();
	info["method"] = method;
	info["driver"] = driver;
	info["adapter_name"] = rs->get_video_adapter_name();
	info["adapter_vendor"] = rs->get_video_adapter_vendor();
	info["adapter_api_version"] = rs->get_video_adapter_api_version();
	info["renderer_string"] = vformat("%s %s - %s - Using Device: %s - %s", driver, rs->get_video_adapter_api_version(), method, rs->get_video_adapter_vendor(), rs->get_video_adapter_name());
	return info;
}

// --- ReviewHarness: run ----------------------------------------------------------------------

void ReviewHarness::configure(const ReviewHarnessOptions &p_options) {
	options = p_options;
}

const ReviewHarnessOptions &ReviewHarness::get_options() const {
	return options;
}

void ReviewHarness::_fail(ExitCode p_code, const String &p_message) {
	print_error(vformat("%s FAIL (exit %d): %s", LOG_PREFIX, int(p_code), p_message));
	_write_play_closed(int(p_code), p_message);
	state = STATE_DONE;
	set_process(false);
	if (is_inside_tree()) {
		get_tree()->quit(int(p_code));
	}
}

void ReviewHarness::_finish_ok(const String &p_message) {
	print_line(vformat("%s PASS: %s", LOG_PREFIX, p_message));
	_write_play_closed(EXIT_CODE_OK, p_message);
	state = STATE_DONE;
	set_process(false);
	if (is_inside_tree()) {
		get_tree()->quit(EXIT_CODE_OK);
	}
}

Dictionary ReviewHarness::_base_meta() const {
	Dictionary meta;
	meta["schema"] = "sanchaek.harness/1";
	meta["mode"] = ReviewHarnessOptions::mode_to_string(options.mode);
	Node *scene = is_inside_tree() ? get_tree()->get_current_scene() : nullptr;
	meta["scene"] = scene != nullptr ? scene->get_scene_file_path() : String();
	meta["renderer"] = renderer_info();

	const Dictionary version = Engine::get_singleton()->get_version_info();
	Dictionary godot;
	godot["version"] = version.get("string", String());
	godot["hash"] = version.get("hash", String());
	meta["godot"] = godot;

	Dictionary display;
	display["offscreen"] = OS::get_singleton()->has_feature("offscreen");
	display["audio_driver"] = AudioDriver::get_singleton() != nullptr ? AudioDriver::get_singleton()->get_name() : "";
	meta["display"] = display;

	if (is_inside_tree()) {
		// The window's real pixel size (3D renders at this size). get_visible_rect() would give the
		// canvas_items stretch base size instead.
		meta["window_size"] = _size_to_array(get_tree()->get_root()->get_size());
	}
	Dictionary graphics;
	graphics["file"] = options.graphics_path;
	graphics["mirror_reflections"] = GraphicsOptions::current.mirror_reflections;
	graphics["mirror_resolution"] = double(GraphicsOptions::current.mirror_resolution);
	graphics["window_reflections"] = GraphicsOptions::current.window_reflections;
	graphics["window_strength"] = double(GraphicsOptions::current.window_strength);
	graphics["window_exact_distance"] = double(GraphicsOptions::current.window_exact_distance);
	graphics["metal_reflections"] = GraphicsOptions::current.metal_reflections;
	graphics["metal_strength"] = double(GraphicsOptions::current.metal_strength);
	meta["graphics"] = graphics;
	// The size --sanchaek-window asked for (null when unguarded), and every time the guard acted.
	meta["window_expected"] = options.window_size == Size2i() ? Variant() : Variant(_size_to_array(options.window_size));
	meta["window_corrections"] = window_corrections;
	meta["window_events"] = window_events.duplicate(true);
	meta["frames_drawn"] = int64_t(Engine::get_singleton()->get_frames_drawn());
	meta["process_frames"] = int64_t(Engine::get_singleton()->get_process_frames());

	PackedStringArray user_args;
	for (const String &arg : OS::get_singleton()->get_cmdline_user_args()) {
		user_args.push_back(arg);
	}
	meta["user_args"] = user_args;
	return meta;
}

bool ReviewHarness::_write_json(const String &p_path, const Variant &p_data, const String &p_indent) {
	Error err = DirAccess::make_dir_recursive_absolute(p_path.get_base_dir());
	if (err != OK && err != ERR_ALREADY_EXISTS) {
		_fail(EXIT_CODE_IO, vformat("Cannot create folder \"%s\" (error %d).", p_path.get_base_dir(), int(err)));
		return false;
	}
	err = _store_json(p_path, p_data, p_indent);
	if (err != OK) {
		_fail(EXIT_CODE_IO, vformat("Cannot write \"%s\" (error %d).", p_path, int(err)));
		return false;
	}
	return true;
}

Dictionary ReviewHarness::_window_event(const Size2i &p_size, const String &p_action) const {
	DisplayServer *ds = DisplayServer::get_singleton();
	const DisplayServerEnums::WindowID id = DisplayServerEnums::MAIN_WINDOW_ID;
	const int screen = ds->window_get_current_screen(id);
	const Rect2i usable = ds->screen_get_usable_rect(screen);
	Dictionary event;
	event["action"] = p_action;
	event["frame"] = int64_t(Engine::get_singleton()->get_frames_drawn());
	event["size"] = _size_to_array(p_size);
	event["expected"] = _size_to_array(options.window_size);
	event["position"] = _size_to_array(ds->window_get_position(id));
	event["mode"] = int(ds->window_get_mode(id));
	event["screen"] = screen;
	event["screen_size"] = _size_to_array(ds->screen_get_size(screen));
	event["screen_usable_rect"] = vformat("%d,%d %dx%d", usable.position.x, usable.position.y, usable.size.width, usable.size.height);
	event["screen_dpi"] = ds->screen_get_dpi(screen);
	event["screen_scale"] = double(ds->screen_get_scale(screen));
	event["focused"] = ds->window_is_focused(id);
	print_line(vformat("%s: window %s at frame %d: %dx%d (expected %dx%d), position %s, mode %d, screen %d (%s, usable %s, %d dpi)", LOG_PREFIX, p_action,
			int64_t(event["frame"]), p_size.width, p_size.height, options.window_size.width, options.window_size.height, ds->window_get_position(id),
			int(event["mode"]), screen, ds->screen_get_size(screen), String(event["screen_usable_rect"]), int(event["screen_dpi"])));
	return event;
}

bool ReviewHarness::_guard_window(bool p_recording) {
	if (options.window_size == Size2i() || state == STATE_DONE) {
		return true;
	}
	const Size2i actual = get_tree()->get_root()->get_size();
	switch (check_window(options.window_size, actual, p_recording, window_corrections)) {
		case WINDOW_OK: {
			return true;
		}
		case WINDOW_CORRECT: {
			window_corrections++;
			window_events.push_back(_window_event(actual, vformat("resized_back_%d", window_corrections)));
			DisplayServer *ds = DisplayServer::get_singleton();
			if (ds->window_get_mode(DisplayServerEnums::MAIN_WINDOW_ID) != DisplayServerEnums::WINDOW_MODE_WINDOWED) {
				ds->window_set_mode(DisplayServerEnums::WINDOW_MODE_WINDOWED, DisplayServerEnums::MAIN_WINDOW_ID);
			}
			ds->window_set_size(options.window_size, DisplayServerEnums::MAIN_WINDOW_ID);
			// Every warm-up frame must be drawn at the guarded size, so start the warm-up again.
			warmup_start_frame = Engine::get_singleton()->get_frames_drawn();
			warmup_frames_done = 0;
			return false;
		}
		case WINDOW_FAIL: {
			window_events.push_back(_window_event(actual, "failed"));
			if (p_recording) {
				_fail(EXIT_CODE_WINDOW, vformat("The root window changed to %dx%d while recording; it must stay %dx%d (--sanchaek-window). Something outside Godot resized it.", actual.width, actual.height, options.window_size.width, options.window_size.height));
			} else {
				_fail(EXIT_CODE_WINDOW, vformat("The root window is %dx%d, not %dx%d (--sanchaek-window), after %d resize request(s). The window manager or the screen size does not allow that size.", actual.width, actual.height, options.window_size.width, options.window_size.height, window_corrections));
			}
			return false;
		}
	}
	return false;
}

void ReviewHarness::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_READY: {
			set_process_mode(PROCESS_MODE_ALWAYS);
			set_process(true);
			print_line(vformat("%s: mode=%s out=%s", LOG_PREFIX, ReviewHarnessOptions::mode_to_string(options.mode), options.out_path));
			// The main scene is already in the tree when SceneTree::initialize() runs, so set up
			// before the first frame: the first recorded movie frame then shows playback time 0.
			if (_setup()) {
				state = (options.mode == ReviewHarnessOptions::MODE_MOVIE) ? STATE_RECORD : STATE_WARMUP;
				if (options.window_size != Size2i()) {
					window_events.push_back(_window_event(get_tree()->get_root()->get_size(), "start"));
					_guard_window(false); // Nothing is drawn yet, so a wrong size can still be corrected.
				}
			}
		} break;
		case NOTIFICATION_PROCESS: {
			_process_frame();
		} break;
	}
}

bool ReviewHarness::_setup() {
	Node *scene = get_tree()->get_current_scene();
	if (scene == nullptr) {
		setup_wait_frames++;
		if (setup_wait_frames > MAX_SCENE_WAIT_FRAMES) {
			_fail(EXIT_CODE_SCENE, "No scene is loaded. Pass the scene path (res://...) on the command line.");
		}
		return false;
	}

	if (!options.graphics_path.is_empty()) {
		Vector<String> problems;
		GraphicsOptions::load(options.graphics_path, GraphicsOptions::current, problems);
		if (!problems.is_empty()) {
			_fail(EXIT_CODE_USAGE, vformat("%s: %s.", options.graphics_path, String("; ").join(problems)));
			return false;
		}
	}
	if (options.mode == ReviewHarnessOptions::MODE_CAPTURE || options.mode == ReviewHarnessOptions::MODE_MOVIE) {
		HomeDoors3D::freeze_all(scene);
	}
	HomeDoors3D::set_waits_for_homes(options.mode == ReviewHarnessOptions::MODE_PLAY);
	mirrors.clear();
	Mirror3D::collect(scene, mirrors);

	switch (options.mode) {
		case ReviewHarnessOptions::MODE_CAPTURE: {
			if (!_setup_capture(scene)) {
				return false;
			}
		} break;
		case ReviewHarnessOptions::MODE_MOVIE: {
			if (Engine::get_singleton()->get_write_movie_path().is_empty()) {
				_fail(EXIT_CODE_USAGE, "Movie mode needs Movie Maker: pass --write-movie <file> --fixed-fps <fps>.");
				return false;
			}
			if (!_setup_review_camera(scene)) {
				return false;
			}
			if (review_camera == nullptr) {
				_fail(EXIT_CODE_SCENE, "Movie mode needs a ReviewCamera3D in the scene.");
				return false;
			}
			movie_seconds = options.seconds > 0.0 ? options.seconds : review_camera->get_lap_duration();
			movie_frames_total = int(Math::round(movie_seconds * options.fps));
			if (movie_frames_total < 1) {
				_fail(EXIT_CODE_USAGE, vformat("Movie length %.3f s at %d fps gives no frames.", movie_seconds, options.fps));
				return false;
			}
			// The harness poses the camera itself each frame (see _record_movie_frame), because the
			// engine smooths individual --fixed-fps steps; only their sum is exact.
			review_camera->seek(0.0);
		} break;
		case ReviewHarnessOptions::MODE_PERF: {
			if (!Engine::get_singleton()->get_write_movie_path().is_empty()) {
				_fail(EXIT_CODE_USAGE, "Perf mode runs in real time; do not combine it with --write-movie.");
				return false;
			}
			if (!_setup_review_camera(scene)) {
				return false;
			}
			if (review_camera == nullptr && !options.allow_static) {
				_fail(EXIT_CODE_SCENE, "Perf mode needs a ReviewCamera3D with a review path (or --sanchaek-allow-static=1 for a static view).");
				return false;
			}
			// Measure the cost of a frame: no v-sync wait and no FPS cap.
			DisplayServer::get_singleton()->window_set_vsync_mode(DisplayServerEnums::VSYNC_DISABLED);
			Engine::get_singleton()->set_max_fps(0);
			RenderingServer::get_singleton()->viewport_set_measure_render_time(get_tree()->get_root()->get_viewport_rid(), true);
			for (Mirror3D *mirror : mirrors) {
				mirror->set_measure_render_time(true);
			}
		} break;
		case ReviewHarnessOptions::MODE_PLAY: {
			for (const char *folder : { "in", "out" }) {
				const Error err = DirAccess::make_dir_recursive_absolute(options.out_path.path_join(folder));
				if (err != OK && err != ERR_ALREADY_EXISTS) {
					_fail(EXIT_CODE_IO, vformat("Cannot create a folder in \"%s\" (error %d).", options.out_path, int(err)));
					return false;
				}
			}
		} break;
		case ReviewHarnessOptions::MODE_NONE: {
			_fail(EXIT_CODE_USAGE, "No harness mode.");
			return false;
		}
	}

	warmup_start_frame = Engine::get_singleton()->get_frames_drawn();
	warmup_frames_done = 0;
	return true;
}

bool ReviewHarness::_setup_capture(Node *p_scene) {
	Vector<Camera3D *> shots;
	String error;
	if (collect_shot_cameras(p_scene, shots, error) != OK) {
		_fail(EXIT_CODE_SCENE, error);
		return false;
	}
	if (shots.is_empty()) {
		_fail(EXIT_CODE_SCENE, vformat("Scene \"%s\" has no shot_* Camera3D nodes to capture.", p_scene->get_scene_file_path()));
		return false;
	}
	if (!options.shots.is_empty()) {
		Vector<Camera3D *> selected;
		for (const String &name : options.shots) {
			Camera3D *match = nullptr;
			for (Camera3D *shot : shots) {
				if (String(shot->get_name()) == name) {
					match = shot;
				}
			}
			if (match == nullptr) {
				_fail(EXIT_CODE_SCENE, vformat("Shot \"%s\" is not in the scene.", name));
				return false;
			}
			selected.push_back(match);
		}
		shots = selected;
	}

	Error err = DirAccess::make_dir_recursive_absolute(options.out_path);
	if (err != OK && err != ERR_ALREADY_EXISTS) {
		_fail(EXIT_CODE_IO, vformat("Cannot create output folder \"%s\" (error %d).", options.out_path, int(err)));
		return false;
	}

	ZoneVisibility3D::disable_all(p_scene); // The shots are drawn at the same time, from different zones.
	const Viewport *root = get_tree()->get_root();
	for (Camera3D *shot : shots) {
		for (const Size2i &size : options.sizes) {
			CaptureTarget target;
			target.shot = shot;
			target.size = size;
			target.viewport = create_capture_viewport(root, shot, size);
			add_child(target.viewport, false, INTERNAL_MODE_BACK);
			capture_targets.push_back(target);
		}
		if (String(shot->get_name()) == options.root_check_shot) {
			root_check_camera = shot;
		}
	}
	if (!options.root_check_shot.is_empty()) {
		if (root_check_camera == nullptr) {
			_fail(EXIT_CODE_SCENE, vformat("Root-check shot \"%s\" is not in the scene.", options.root_check_shot));
			return false;
		}
		root_check_camera->make_current();
	}
	print_line(vformat("%s: capturing %d shot(s) x %d size(s) after %d warm-up frames", LOG_PREFIX, shots.size(), options.sizes.size(), options.warmup_frames));
	return true;
}

bool ReviewHarness::_setup_review_camera(Node *p_scene) {
	review_camera = find_review_camera(p_scene, options.camera_name);
	if (review_camera == nullptr) {
		if (!options.camera_name.is_empty()) {
			_fail(EXIT_CODE_SCENE, vformat("No ReviewCamera3D named \"%s\" in the scene.", options.camera_name));
			return false;
		}
		return true; // The caller decides whether a static view is allowed.
	}
	if (!options.path_name.is_empty()) {
		Path3D *path = _find_path_recursive(p_scene, options.path_name);
		if (path == nullptr) {
			_fail(EXIT_CODE_SCENE, vformat("No Path3D named \"%s\" in the scene.", options.path_name));
			return false;
		}
		review_camera->set_review_path(review_camera->get_path_to(path));
	}
	const String error = review_camera->get_configuration_error();
	if (!error.is_empty()) {
		_fail(EXIT_CODE_SCENE, vformat("ReviewCamera3D \"%s\": %s", review_camera->get_name(), error));
		return false;
	}
	Path3D *path = review_camera->get_review_path_node();
	review_path_name = path != nullptr ? String(path->get_name()) : String();
	review_camera->set_free_fly_enabled(false); // Input must not disturb automated runs.
	review_camera->make_current();
	review_camera->seek(0.0);
	return true;
}

void ReviewHarness::_process_frame() {
	// The size checked here is the size this iteration draws at: window events are handled before
	// the process step and the frame is drawn after it.
	bool recording = false;
	if (state == STATE_RECORD) {
		// Movie frame 1 is drawn after this step, so before it nothing has been recorded yet.
		recording = options.mode != ReviewHarnessOptions::MODE_MOVIE || movie_frames_done > 0;
	}
	if (state != STATE_SETUP && !_guard_window(recording)) {
		return;
	}
	switch (state) {
		case STATE_SETUP: {
			if (_setup()) {
				state = (options.mode == ReviewHarnessOptions::MODE_MOVIE) ? STATE_RECORD : STATE_WARMUP;
			}
		} break;
		case STATE_WARMUP: {
			warmup_frames_done++;
			if (options.mode == ReviewHarnessOptions::MODE_CAPTURE) {
				const uint64_t drawn = Engine::get_singleton()->get_frames_drawn() - warmup_start_frame;
				if (drawn >= uint64_t(options.warmup_frames)) {
					state = STATE_RECORD;
					_turn_mirrors();
					_step_capture();
				} else if (warmup_frames_done > options.warmup_frames + 600) {
					_fail(EXIT_CODE_RENDERER, "The window is not drawing (is it minimized?); no frames were rendered for the capture.");
				}
			} else if (options.mode == ReviewHarnessOptions::MODE_PERF && warmup_frames_done >= options.warmup_frames) {
				if (review_camera != nullptr) {
					review_camera->start_playback(0.0);
				}
				record_start_usec = OS::get_singleton()->get_ticks_usec();
				last_frame_usec = record_start_usec;
				state = STATE_RECORD;
			} else if (options.mode == ReviewHarnessOptions::MODE_PLAY && warmup_frames_done >= options.warmup_frames) {
				state = STATE_RECORD;
				if (_write_json(options.out_path.path_join("ready.json"), _base_meta(), "  ")) {
					_wait_for_play_command();
				}
			}
		} break;
		case STATE_RECORD: {
			if (options.mode == ReviewHarnessOptions::MODE_CAPTURE) {
				_step_capture();
			} else if (options.mode == ReviewHarnessOptions::MODE_MOVIE) {
				_record_movie_frame();
			} else if (options.mode == ReviewHarnessOptions::MODE_PERF) {
				_record_perf_frame();
			} else if (options.mode == ReviewHarnessOptions::MODE_PLAY) {
				_play_frame();
			}
		} break;
		case STATE_DONE: {
		} break;
	}
}

void ReviewHarness::_turn_mirrors() {
	Viewport *viewer = target_index < capture_targets.size() ? static_cast<Viewport *>(capture_targets[target_index].viewport) : get_tree()->get_root();
	for (Mirror3D *mirror : mirrors) {
		mirror->set_viewer(viewer);
	}
	target_start_frame = Engine::get_singleton()->get_frames_drawn();
}

// Reads the shots back. All of them are drawn in every frame, but a mirror reflects for one camera at a time. So in a
// scene with mirrors each shot, and then the root check, waits for the mirrors to turn to it.
void ReviewHarness::_step_capture() {
	while (true) {
		const uint64_t frame = Engine::get_singleton()->get_frames_drawn();
		if (!mirrors.is_empty() && frame - target_start_frame < uint64_t(MIRROR_SETTLE_FRAMES)) {
			return;
		}
		if (target_index >= capture_targets.size()) {
			_record_capture();
			return;
		}
		CaptureTarget &target = capture_targets[target_index];
		target.image = target.viewport->get_texture()->get_image();
		target.frame = int64_t(frame);
		target_index++;
		_turn_mirrors();
	}
}

void ReviewHarness::_record_capture() {
	Array images;
	const int64_t frame = int64_t(Engine::get_singleton()->get_frames_drawn());
	// The root check is the one capture that depends on the window, so check it before writing anything.
	Ref<Image> root_image;
	if (root_check_camera != nullptr) {
		root_image = get_tree()->get_root()->get_texture()->get_image();
		if (root_image.is_null() || root_image->is_empty()) {
			_fail(EXIT_CODE_RENDERER, "The root window returned no image for the root check.");
			return;
		}
		if (options.window_size != Size2i() && root_image->get_size() != options.window_size) {
			window_events.push_back(_window_event(root_image->get_size(), "failed"));
			_fail(EXIT_CODE_WINDOW, vformat("The root check rendered %dx%d, not %dx%d (--sanchaek-window).", root_image->get_width(), root_image->get_height(), options.window_size.width, options.window_size.height));
			return;
		}
	}
	for (const CaptureTarget &target : capture_targets) {
		Ref<Image> image = target.image;
		if (image.is_null() || image->is_empty()) {
			_fail(EXIT_CODE_RENDERER, vformat("Viewport for %s at %dx%d returned no image.", target.shot->get_name(), target.size.width, target.size.height));
			return;
		}
		if (image->get_size() != target.size) {
			_fail(EXIT_CODE_RENDERER, vformat("Viewport for %s returned %dx%d, expected %dx%d.", target.shot->get_name(), image->get_width(), image->get_height(), target.size.width, target.size.height));
			return;
		}
		image->convert(Image::FORMAT_RGB8);
		const String file_name = capture_file_name(target.shot->get_name(), target.size);
		const Error err = image->save_png(options.out_path.path_join(file_name));
		if (err != OK) {
			_fail(EXIT_CODE_IO, vformat("Cannot save %s (error %d).", options.out_path.path_join(file_name), int(err)));
			return;
		}
		Dictionary entry;
		entry["file"] = file_name;
		entry["shot"] = String(target.shot->get_name());
		entry["width"] = target.size.width;
		entry["height"] = target.size.height;
		entry["frame"] = target.frame;
		entry["camera"] = _camera_info(target.shot);
		images.push_back(entry);
	}

	Dictionary meta = _base_meta();
	meta["warmup_frames"] = options.warmup_frames;
	meta["images"] = images;

	if (root_check_camera != nullptr) {
		Ref<Image> image = root_image;
		image->convert(Image::FORMAT_RGB8);
		const Size2i size = image->get_size();
		const String file_name = "root_" + capture_file_name(root_check_camera->get_name(), size);
		const Error err = image->save_png(options.out_path.path_join(file_name));
		if (err != OK) {
			_fail(EXIT_CODE_IO, vformat("Cannot save %s (error %d).", file_name, int(err)));
			return;
		}
		Dictionary root_check;
		root_check["file"] = file_name;
		root_check["shot"] = String(root_check_camera->get_name());
		root_check["width"] = size.width;
		root_check["height"] = size.height;
		root_check["frame"] = frame;
		meta["root_check"] = root_check;
	}

	if (!_write_json(options.out_path.path_join("meta.json"), meta, "  ")) {
		return;
	}
	_finish_ok(vformat("wrote %d image(s) to %s", images.size(), options.out_path));
}

void ReviewHarness::_record_movie_frame() {
	// Pose the camera for the frame drawn in this iteration: frame k (1-based) shows t = (k - 1) / fps,
	// whatever the engine's per-step smoothing does.
	review_camera->seek(double(movie_frames_done) / double(options.fps));
	movie_elapsed += get_process_delta_time();
	movie_frames_done++;
	if (movie_frames_done < movie_frames_total) {
		return;
	}

	// The engine's fixed steps add up to frames / fps; a different total means --fixed-fps differs
	// from --sanchaek-fps and the movie would play at the wrong speed.
	const double expected_elapsed = double(movie_frames_total) / double(options.fps);
	if (Math::abs(movie_elapsed - expected_elapsed) > 2.0 / double(options.fps)) {
		_fail(EXIT_CODE_USAGE, vformat("%d frames took %.4f s of engine time, but %d fps needs %.4f s: pass --fixed-fps %d with --write-movie.", movie_frames_total, movie_elapsed, options.fps, expected_elapsed, options.fps));
		return;
	}

	Dictionary meta = _base_meta();
	Dictionary movie;
	movie["file"] = Engine::get_singleton()->get_write_movie_path();
	movie["fps"] = options.fps;
	movie["frames"] = movie_frames_total;
	movie["seconds"] = movie_seconds;
	movie["camera"] = String(review_camera->get_name());
	movie["review_path"] = review_path_name;
	movie["lap_seconds"] = review_camera->get_lap_duration();
	movie["path_length_m"] = review_camera->get_path_length();
	movie["engine_seconds"] = movie_elapsed;
	meta["movie"] = movie;
	if (!_write_json(options.out_path.path_join("meta.json"), meta, "  ")) {
		return;
	}
	// Quitting now still draws and records this frame, so the file holds exactly `frames` frames.
	_finish_ok(vformat("recorded %d frame(s) at %d fps", movie_frames_total, options.fps));
}

void ReviewHarness::_record_perf_frame() {
	const uint64_t now = OS::get_singleton()->get_ticks_usec();
	const double frame_ms = double(now - last_frame_usec) / 1000.0;
	last_frame_usec = now;

	Performance *performance = Performance::get_singleton();
	RenderingServer *rs = RenderingServer::get_singleton();
	const RID root_rid = get_tree()->get_root()->get_viewport_rid();

	sample_frame_ms.push_back(frame_ms);
	sample_draw_calls.push_back(int64_t(performance->get_monitor(Performance::RENDER_TOTAL_DRAW_CALLS_IN_FRAME)));
	sample_primitives.push_back(int64_t(performance->get_monitor(Performance::RENDER_TOTAL_PRIMITIVES_IN_FRAME)));
	sample_objects.push_back(int64_t(performance->get_monitor(Performance::RENDER_TOTAL_OBJECTS_IN_FRAME)));
	sample_video_mem.push_back(int64_t(performance->get_monitor(Performance::RENDER_VIDEO_MEM_USED)));
	sample_texture_mem.push_back(int64_t(performance->get_monitor(Performance::RENDER_TEXTURE_MEM_USED)));
	sample_buffer_mem.push_back(int64_t(performance->get_monitor(Performance::RENDER_BUFFER_MEM_USED)));
	double cpu_ms = rs->viewport_get_measured_render_time_cpu(root_rid) + rs->get_frame_setup_time_cpu();
	double gpu_ms = rs->viewport_get_measured_render_time_gpu(root_rid);
	int64_t reflecting = 0;
	for (const Mirror3D *mirror : mirrors) {
		cpu_ms += mirror->get_render_time_cpu();
		gpu_ms += mirror->get_render_time_gpu();
		reflecting += mirror->is_reflecting();
	}
	sample_cpu_render_ms.push_back(cpu_ms);
	sample_gpu_render_ms.push_back(gpu_ms);
	sample_mirrors.push_back(reflecting);

	if (double(now - record_start_usec) / 1000000.0 >= options.seconds) {
		if (_write_perf_samples()) {
			_finish_ok(vformat("recorded %d frame(s) in %.2f s", int(sample_frame_ms.size()), double(now - record_start_usec) / 1000000.0));
		}
	}
}

bool ReviewHarness::_write_perf_samples() {
	Dictionary meta = _base_meta();
	Dictionary run;
	run["seconds_requested"] = options.seconds;
	run["seconds_recorded"] = double(last_frame_usec - record_start_usec) / 1000000.0;
	run["warmup_frames"] = options.warmup_frames;
	run["frames"] = int64_t(sample_frame_ms.size());
	run["camera"] = review_camera != nullptr ? String(review_camera->get_name()) : String();
	run["review_path"] = review_path_name;
	run["static_view"] = review_camera == nullptr;
	run["lap_seconds"] = review_camera != nullptr ? review_camera->get_lap_duration() : 0.0;
	run["vsync_mode"] = int(DisplayServer::get_singleton()->window_get_vsync_mode(DisplayServerEnums::MAIN_WINDOW_ID));
	run["max_fps"] = Engine::get_singleton()->get_max_fps();
	run["real_time"] = true;
	meta["run"] = run;

	Dictionary samples;
	samples["frame_time_ms"] = _to_array(sample_frame_ms);
	samples["draw_calls"] = _to_array(sample_draw_calls);
	samples["primitives"] = _to_array(sample_primitives);
	samples["objects"] = _to_array(sample_objects);
	samples["video_mem_bytes"] = _to_array(sample_video_mem);
	samples["texture_mem_bytes"] = _to_array(sample_texture_mem);
	samples["buffer_mem_bytes"] = _to_array(sample_buffer_mem);
	samples["cpu_render_ms"] = _to_array(sample_cpu_render_ms);
	samples["gpu_render_ms"] = _to_array(sample_gpu_render_ms);
	samples["mirrors"] = _to_array(sample_mirrors);

	Dictionary document;
	document["meta"] = meta;
	document["samples"] = samples;
	return _write_json(options.out_path, document, "");
}

// --- ReviewHarness: play ---------------------------------------------------------------------

void ReviewHarness::_play_frame() {
	if (play_running) {
		const double delta = get_process_delta_time();
		play_seconds += delta;
		const uint64_t now = OS::get_singleton()->get_ticks_usec();
		play_longest_frame_usec = MAX(play_longest_frame_usec, now - play_frame_start_usec);
		play_frame_start_usec = now;
		Input *input = Input::get_singleton();
		Vector<Ref<InputEvent>> events;
		String shot;
		play_runner.advance(delta, input->get_mouse_mode() == Input::MouseMode::MOUSE_MODE_CAPTURED, events, shot);
		for (const Ref<InputEvent> &event : events) {
			input->parse_input_event(event);
		}
		if (!shot.is_empty() && !_save_play_shot(shot)) {
			return;
		}
		if (!play_runner.is_done()) {
			return;
		}
		play_running = false;
		if (!_answer_play_command(String())) {
			return;
		}
	}
	_wait_for_play_command();
}

// Blocks, so that the game stands still and draws nothing until there is something to do.
void ReviewHarness::_wait_for_play_command() {
	uint64_t since = OS::get_singleton()->get_ticks_msec();
	while (true) {
		const String path = options.out_path.path_join("in").path_join(vformat("%06d.json", play_command + 1));
		// Windows may refuse to open a file that has only just got its name. Then it is not there yet.
		Error read_error = ERR_FILE_NOT_FOUND;
		const String text = FileAccess::exists(path) ? FileAccess::get_file_as_string(path, &read_error) : String();
		if (read_error != OK) {
			if (double(OS::get_singleton()->get_ticks_msec() - since) / 1000.0 >= options.idle_seconds) {
				_finish_ok(vformat("closed after %s s without a command", String::num(options.idle_seconds)));
				return;
			}
			OS::get_singleton()->delay_usec(5000);
			continue;
		}

		play_command++;
		play_images.clear();
		const Variant parsed = JSON::parse_string(text);
		const Dictionary command = parsed.get_type() == Variant::DICTIONARY ? Dictionary(parsed) : Dictionary();
		if (command.has("quit")) {
			if (_answer_play_command(String())) {
				_finish_ok("closed by a command");
			}
			return;
		}
		Vector<PlayStep> steps;
		String error;
		if (PlayStep::parse_all(command.get("steps", Variant()), steps, error) == OK) {
			play_runner.start(steps);
			play_running = true;
			play_longest_frame_usec = 0;
			play_frame_start_usec = OS::get_singleton()->get_ticks_usec();
			return;
		}
		if (!_answer_play_command(error)) {
			return;
		}
		since = OS::get_singleton()->get_ticks_msec();
	}
}

bool ReviewHarness::_save_play_shot(const String &p_name) {
	const Ref<Image> image = get_tree()->get_root()->get_texture()->get_image();
	if (image.is_null() || image->is_empty()) {
		_fail(EXIT_CODE_RENDERER, vformat("The window returned no image for \"%s\".", p_name));
		return false;
	}
	image->convert(Image::FORMAT_RGB8);
	const String file_name = vformat("%03d_%s.png", play_command, p_name);
	const Error err = image->save_png(options.out_path.path_join(file_name));
	if (err != OK) {
		_fail(EXIT_CODE_IO, vformat("Cannot save %s (error %d).", file_name, int(err)));
		return false;
	}
	play_images.push_back(file_name);
	return true;
}

bool ReviewHarness::_answer_play_command(const String &p_error) {
	Dictionary answer;
	answer["ok"] = p_error.is_empty();
	answer["error"] = p_error;
	answer["images"] = play_images.duplicate();
	answer["seconds"] = play_seconds;
	answer["longest_frame_ms"] = play_longest_frame_usec / 1000.0;
	Dictionary doors;
	HomeDoors3D::collect_status(get_tree()->get_root(), doors);
	if (!doors.is_empty()) {
		answer["doors"] = doors;
	}
	answer["mouse"] = Array{ double(play_runner.get_mouse_position().x), double(play_runner.get_mouse_position().y) };
	const Camera3D *camera = get_tree()->get_root()->get_camera_3d();
	if (camera != nullptr) {
		Dictionary info = _camera_info(camera);
		info["name"] = String(camera->get_name());
		const ReviewCamera3D *review = Object::cast_to<ReviewCamera3D>(camera);
		info["on_path"] = review != nullptr && review->is_playing();
		answer["camera"] = info;
	}
	return _write_json(options.out_path.path_join("out").path_join(vformat("%06d.json", play_command)), answer, "  ");
}

// Doesn't report problems: it is called when the run ends, also because of an I/O error.
void ReviewHarness::_write_play_closed(int p_exit_code, const String &p_message) {
	if (options.mode != ReviewHarnessOptions::MODE_PLAY) {
		return;
	}
	Dictionary closed;
	closed["exit_code"] = p_exit_code;
	closed["message"] = p_message;
	_store_json(options.out_path.path_join("closed.json"), closed, "  ");
}

void ReviewHarness::_bind_methods() {
	// Internal driver node: nothing is exposed to scripts or scenes.
}
