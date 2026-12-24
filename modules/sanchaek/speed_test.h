/**************************************************************************/
/*  speed_test.h                                                          */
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

#include "core/templates/local_vector.h"
#include "scene/main/node.h"

class Label;
class PackedScene;
class VBoxContainer;

// Plays scenes one after another, with an FPS counter, and shows how fast each one ran (G01-F15-T02).
//
// It is the main scene of the standalone speed test, for machines without the repository or Python. V-sync and
// the FPS cap are off, and the window is 1920x1080 without a border. Each scene warms up, then its ReviewCamera3D
// walks its path for `seconds`. Every second round runs backwards (A B C, C B A), so that a machine that gets
// warmer and slower doesn't put the last scene at a disadvantage. The results are also saved as text next to the
// program. The action `speed_test_quit` closes
// it and `speed_test_restart` starts again.
//
// User arguments, for automated runs: --speed-test-seconds=<s> and --speed-test-quit (close at the end).
class SpeedTest : public Node {
	GDCLASS(SpeedTest, Node);

public:
	struct Summary {
		int frames = 0;
		double fps = 0.0; // Frames divided by time, so slow frames count.
		double median_ms = 0.0;
		double p95_ms = 0.0;
	};

	static constexpr int WINDOW_WIDTH = 1920;
	static constexpr int WINDOW_HEIGHT = 1080;
	static constexpr double COUNTER_SECONDS = 0.25; // How often the counter changes.

private:
	struct Result {
		LocalVector<double> frame_ms;
		LocalVector<double> gpu_ms;
		LocalVector<Summary> rounds;
		int draw_calls = 0; // The most in one frame.
	};

	Array scenes;
	PackedStringArray titles;
	double seconds = 20.0;
	double warmup_seconds = 3.0;
	int rounds = 2;
	bool quit_when_done = false;

	LocalVector<int> order;
	LocalVector<Result> results;
	uint32_t step = 0; // Position in `order`. At its end, the results are shown.
	Node *current = nullptr;
	bool measuring = false;
	bool measure_gpu = true;
	uint64_t phase_start_usec = 0;
	uint64_t last_frame_usec = 0;
	LocalVector<double> round_ms;

	uint64_t counter_start_usec = 0;
	int counter_frames = 0;
	Label *counter = nullptr;
	Label *status = nullptr;
	VBoxContainer *panel = nullptr;
	Node *table = nullptr;

	String _title(int p_scene) const;
	void _build_overlay();
	void _start();
	void _start_step();
	void _start_camera();
	void _process_frame();
	void _update_counter(uint64_t p_now);
	void _finish();
	Vector<PackedStringArray> _table() const;
	String _report() const;

protected:
	void _notification(int p_what);
	static void _bind_methods();

public:
	virtual void unhandled_input(const Ref<InputEvent> &p_event) override;

	void set_scenes(const Array &p_scenes);
	Array get_scenes() const;
	void set_titles(const PackedStringArray &p_titles);
	PackedStringArray get_titles() const;
	void set_seconds(double p_seconds);
	double get_seconds() const;
	void set_warmup_seconds(double p_seconds);
	double get_warmup_seconds() const;
	void set_rounds(int p_rounds);
	int get_rounds() const;

	static LocalVector<int> make_order(int p_scenes, int p_rounds);
	static double percentile(const LocalVector<double> &p_values, double p_percent);
	static Summary summarize(const LocalVector<double> &p_frame_ms);
};
