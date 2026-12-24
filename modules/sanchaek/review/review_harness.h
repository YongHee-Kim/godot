/**************************************************************************/
/*  review_harness.h                                                      */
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

#include "core/math/vector2i.h"
#include "../rendering/graphics_options.h"
#include "play_steps.h"

#include "core/io/image.h"
#include "core/string/ustring.h"
#include "core/templates/local_vector.h"
#include "core/templates/vector.h"
#include "core/variant/dictionary.h"
#include "scene/main/node.h"

class Camera3D;
class Mirror3D;
class ReviewCamera3D;
class SubViewport;
class Viewport;

// Parsed `--sanchaek-*` user arguments (the ones after `--` on the Godot command line).
//
//   --sanchaek-mode=capture|movie|perf|play   required when any other --sanchaek-* argument is given
//   --sanchaek-out=<path>                capture/movie/play: output folder; perf: samples JSON file
//   --sanchaek-sizes=1920x1080,960x540   capture: still sizes (default 1920x1080,960x540)
//   --sanchaek-warmup=<frames>           capture/perf/play: warm-up frames, >= 30 (default 30)
//   --sanchaek-seconds=<s>               movie: length (default one lap); perf: length (default 60)
//   --sanchaek-fps=<n>                   movie: must match --fixed-fps (default 30)
//   --sanchaek-shots=shot_a,shot_b       capture: only these shot cameras (default all shot_*)
//   --sanchaek-camera=<name>             movie/perf: ReviewCamera3D node name (default the first)
//   --sanchaek-path=<name>               movie/perf: Path3D node name to use as the review path
//   --sanchaek-root-check=<shot>         capture: also save the root window's render of <shot>
//   --sanchaek-allow-static=1            perf: allow a scene with no ReviewCamera3D (static view)
//   --sanchaek-idle=<s>                  play: end after this long without a command (default 600)
//   --sanchaek-window=WxH                all modes: the size the root window must have (see
//                                        ReviewHarness::check_window); omit when only SubViewport stills matter
//   --sanchaek-graphics=<path>           all modes: a graphics options file (default: the default options,
//                                        never the player's own file)
struct ReviewHarnessOptions {
	enum Mode {
		MODE_NONE,
		MODE_CAPTURE,
		MODE_MOVIE,
		MODE_PERF,
		MODE_PLAY,
	};

	static constexpr const char *ARG_PREFIX = "--sanchaek-";
	static constexpr int MIN_SIZE = 16;
	static constexpr int MAX_SIZE = 8192;
	static constexpr double DEFAULT_PERF_SECONDS = 60.0;
	static constexpr int DEFAULT_FPS = 30;
	static constexpr double DEFAULT_IDLE_SECONDS = 600.0;

	Mode mode = MODE_NONE;
	String out_path;
	Vector<Size2i> sizes;
	int warmup_frames = 30;
	double seconds = 0.0;
	int fps = DEFAULT_FPS;
	Vector<String> shots;
	String camera_name;
	String path_name;
	String root_check_shot;
	bool allow_static = false;
	Size2i window_size; // (0, 0): the root window's size is not guarded.
	String graphics_path;
	double idle_seconds = DEFAULT_IDLE_SECONDS;

	static bool has_harness_args(const Vector<String> &p_args);
	// Returns OK and fills `r_options`, or an error code with a one-line reason in `r_error`.
	static Error parse(const Vector<String> &p_args, ReviewHarnessOptions &r_options, String &r_error);
	static bool parse_size(const String &p_text, Size2i &r_size);
	static String mode_to_string(Mode p_mode);
};

// Drives one automated run (capture / movie / perf / play) and quits the SceneTree with an exit code.
// Added by SanChaekSceneTree as an internal child of the root window; never placed in scenes.
//
// Play mode lets another program use the game with simulated input (tools/play.py). In the output folder it reads
// `in/000001.json`, `in/000002.json` and so on, each `{"steps": [...]}` (see PlayStep) or `{"quit": true}`, and answers
// in `out/` under the same name. `ready.json` says that it takes commands, `closed.json` that it has ended. The game
// stands still while it waits. Run it with `--fixed-fps`, or the wait counts as one very long frame.
class ReviewHarness : public Node {
	GDCLASS(ReviewHarness, Node);

public:
	enum ExitCode {
		EXIT_CODE_OK = 0,
		EXIT_CODE_USAGE = 2,
		EXIT_CODE_RENDERER = 3,
		EXIT_CODE_SCENE = 4,
		EXIT_CODE_IO = 5,
		EXIT_CODE_WINDOW = 6, // The root window could not be kept at --sanchaek-window.
	};

	// What to do when the root window's size is checked (every process frame, before it is drawn).
	enum WindowCheck {
		WINDOW_OK, // No guarded size, or the window has it.
		WINDOW_CORRECT, // Wrong size before recording: resize it back and restart the warm-up.
		WINDOW_FAIL, // Wrong size while recording, or no corrections left: exit EXIT_CODE_WINDOW.
	};

	static constexpr const char *LOG_PREFIX = "SANCHAEK_HARNESS";
	static constexpr int MAX_SCENE_WAIT_FRAMES = 10;
	static constexpr int MAX_WINDOW_CORRECTIONS = 3;
	static constexpr int MIRROR_SETTLE_FRAMES = 3; // Drawn after the mirrors turned to another shot.

	struct CaptureTarget {
		Camera3D *shot = nullptr;
		Size2i size;
		SubViewport *viewport = nullptr;
		Ref<Image> image;
		int64_t frame = 0;
	};

private:
	enum State {
		STATE_SETUP,
		STATE_WARMUP,
		STATE_RECORD,
		STATE_DONE,
	};

	ReviewHarnessOptions options;
	State state = STATE_SETUP;
	int setup_wait_frames = 0;
	uint64_t warmup_start_frame = 0;
	int warmup_frames_done = 0;

	// Window guard.
	int window_corrections = 0;
	Array window_events;

	// Capture.
	LocalVector<CaptureTarget> capture_targets;
	Camera3D *root_check_camera = nullptr;
	uint32_t target_index = 0; // The shot the mirrors reflect for; past the last one: the root check.
	uint64_t target_start_frame = 0;

	LocalVector<Mirror3D *> mirrors;

	// Movie and perf.
	ReviewCamera3D *review_camera = nullptr;
	String review_path_name;
	int movie_frames_total = 0;
	int movie_frames_done = 0;
	double movie_seconds = 0.0;
	double movie_elapsed = 0.0; // Sum of engine process steps over the recorded frames.

	// Perf samples (one entry per recorded frame).
	uint64_t record_start_usec = 0;
	uint64_t last_frame_usec = 0;
	LocalVector<double> sample_frame_ms;
	LocalVector<int64_t> sample_draw_calls;
	LocalVector<int64_t> sample_primitives;
	LocalVector<int64_t> sample_objects;
	LocalVector<int64_t> sample_video_mem;
	LocalVector<int64_t> sample_texture_mem;
	LocalVector<int64_t> sample_buffer_mem;
	LocalVector<double> sample_cpu_render_ms;
	LocalVector<double> sample_gpu_render_ms;
	LocalVector<int64_t> sample_mirrors; // How many reflected.

	// Play.
	PlayRunner play_runner;
	bool play_running = false;
	int play_command = 0; // The last one read.
	double play_seconds = 0.0; // Game time spent on commands.
	Array play_images; // Saved for the current command.
	uint64_t play_frame_start_usec = 0;
	uint64_t play_longest_frame_usec = 0; // In real time, during the current command. Saving a picture counts.

	void _fail(ExitCode p_code, const String &p_message);
	void _finish_ok(const String &p_message);

	void _process_frame();
	// Checks the root window against --sanchaek-window. Returns false when this frame must not
	// continue (the window was resized back and the warm-up restarted, or the run failed).
	bool _guard_window(bool p_recording);
	Dictionary _window_event(const Size2i &p_size, const String &p_action) const;
	bool _setup();
	bool _setup_capture(Node *p_scene);
	bool _setup_review_camera(Node *p_scene);
	void _turn_mirrors();
	void _step_capture();
	void _record_capture();
	void _record_movie_frame();
	void _record_perf_frame();
	bool _write_perf_samples();
	void _play_frame();
	void _wait_for_play_command();
	bool _save_play_shot(const String &p_name);
	bool _answer_play_command(const String &p_error);
	void _write_play_closed(int p_exit_code, const String &p_message);

	Dictionary _base_meta() const;
	bool _write_json(const String &p_path, const Variant &p_data, const String &p_indent);

protected:
	void _notification(int p_what);
	static void _bind_methods();

public:
	// Returns true when the renderer can produce review evidence; otherwise fills `r_error`.
	static bool check_renderer(const String &p_rendering_method, const String &p_rendering_driver, String &r_error);
	// All `shot_*` Camera3D nodes under `p_scene_root` (inclusive), in tree order.
	static Error collect_shot_cameras(Node *p_scene_root, Vector<Camera3D *> &r_cameras, String &r_error);
	// The ReviewCamera3D named `p_name` (or the first one in tree order when `p_name` is empty).
	static ReviewCamera3D *find_review_camera(Node *p_scene_root, const String &p_name);
	// A SubViewport of `p_size` rendering the shared World3D through a copy of `p_shot`, using
	// the render settings of `p_settings_source` (normally the root window). The caller adds it
	// to the tree; the camera copy is positioned once it is inside the tree.
	static SubViewport *create_capture_viewport(const Viewport *p_settings_source, const Camera3D *p_shot, const Size2i &p_size);
	static String capture_file_name(const String &p_shot_name, const Size2i &p_size);
	static Dictionary renderer_info();
	// The window guard's decision; pure, so it can be unit tested. `p_expected` (0, 0) means unguarded.
	static WindowCheck check_window(const Size2i &p_expected, const Size2i &p_actual, bool p_recording, int p_corrections_done, int p_max_corrections = MAX_WINDOW_CORRECTIONS);

	void configure(const ReviewHarnessOptions &p_options);
	const ReviewHarnessOptions &get_options() const;
};
