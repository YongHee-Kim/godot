/**************************************************************************/
/*  review_camera_3d.h                                                    */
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

#include "scene/3d/camera_3d.h"

class InputEvent;
class Path3D;

// SanChaek review camera (G01-F01-T04).
//
// Two ways to move:
// - Path playback: deterministic travel along `review_path` (a Path3D). The pose at time `t`
//   depends only on `t` (`sample_transform`), so Movie Maker runs at a fixed FPS give the same
//   frames every time, and perf runs follow the same route.
// - Free fly (when not playing and this is the current camera, never in the editor):
//   hold the right mouse button to look, WASD to move, Q/E down/up, Shift to go faster,
//   mouse wheel to change speed, P to start/stop path playback.
class ReviewCamera3D : public Camera3D {
	GDCLASS(ReviewCamera3D, Camera3D);

public:
	enum LookMode {
		LOOK_PATH_TANGENT,
		LOOK_AT_TARGET,
	};

	static constexpr double MAX_PITCH_DEGREES = 89.0;

private:
	NodePath review_path;
	LookMode look_mode = LOOK_PATH_TANGENT;
	NodePath look_target;
	Vector3 look_target_offset;
	double playback_duration = 12.0; // Seconds per lap; <= 0 means use playback_speed.
	double playback_speed = 0.5; // Metres per second, used when playback_duration <= 0.
	bool loop = true;

	bool free_fly_enabled = true;
	double fly_speed = 1.5; // Metres per second.
	double fast_multiplier = 4.0;
	double mouse_sensitivity = 0.15; // Degrees per mouse pixel.

	bool playing = false;
	double playback_time = 0.0;

	bool looking = false;
	double yaw = 0.0; // Radians, around +Y.
	double pitch = 0.0; // Radians, around local +X.

	void _sync_fly_angles_from_transform();
	void _process_playback(double p_delta);
	void _process_free_fly(double p_delta);
	bool _is_free_fly_active() const;
	void _set_looking(bool p_looking);

protected:
	void _notification(int p_what);
	static void _bind_methods();

public:
	virtual void unhandled_input(const Ref<InputEvent> &p_event) override;

	void set_review_path(const NodePath &p_path);
	NodePath get_review_path() const;

	void set_look_mode(LookMode p_mode);
	LookMode get_look_mode() const;

	void set_look_target(const NodePath &p_target);
	NodePath get_look_target() const;

	void set_look_target_offset(const Vector3 &p_offset);
	Vector3 get_look_target_offset() const;

	void set_playback_duration(double p_seconds);
	double get_playback_duration() const;

	void set_playback_speed(double p_metres_per_second);
	double get_playback_speed() const;

	void set_loop(bool p_loop);
	bool has_loop() const;

	void set_free_fly_enabled(bool p_enabled);
	bool is_free_fly_enabled() const;

	void set_fly_speed(double p_metres_per_second);
	double get_fly_speed() const;

	void set_fast_multiplier(double p_multiplier);
	double get_fast_multiplier() const;

	void set_mouse_sensitivity(double p_degrees_per_pixel);
	double get_mouse_sensitivity() const;

	virtual PackedStringArray get_configuration_warnings() const override;

	// Path queries.
	Path3D *get_review_path_node() const;
	Node3D *get_look_target_node() const;
	// Empty when the camera can play its review path; otherwise a human-readable reason.
	String get_configuration_error() const;
	bool has_valid_review_path() const;
	double get_path_length() const;
	// Seconds per lap: `playback_duration` when > 0, otherwise path length / `playback_speed`.
	double get_lap_duration() const;
	// Global pose at playback time `p_time` (pure: depends only on `p_time` and the scene).
	Transform3D sample_transform(double p_time) const;

	// Playback control.
	void start_playback(double p_from_time = 0.0);
	void stop_playback();
	bool is_playing() const;
	void seek(double p_time);
	double get_playback_time() const;
	// Applies the pose for the current time, then advances time by `p_delta`
	// (so the first frame after `start_playback(0)` shows t = 0).
	void advance(double p_delta);

	// Free-fly primitives (used by input handling; deterministic, so they are unit-tested).
	// `p_local_direction` uses camera axes: -Z forward, +X right, +Y up (world up for Y).
	void fly(const Vector3 &p_local_direction, double p_delta, bool p_fast);
	// `p_mouse_relative` in pixels; +x turns right, +y looks down.
	void look(const Vector2 &p_mouse_relative);

	ReviewCamera3D();
};

VARIANT_ENUM_CAST(ReviewCamera3D::LookMode);
