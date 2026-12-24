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

class CapsuleShape3D;
class CharacterBody3D;
class CollisionShape3D;
class InputEvent;
class Path3D;

// SanChaek review camera (G01-F01-T04), which is also the player for now (G01-F01-T10).
//
// Three ways to move:
// - Path playback: deterministic travel along `review_path` (a Path3D). The pose at time `t`
//   depends only on `t` (`sample_transform`), so Movie Maker runs at a fixed FPS give the same
//   frames every time, and perf runs follow the same route.
// - Walking (when not playing and this is the current camera, never in the editor): hold
//   `player_look` to look, walk with `player_forward` and its siblings, `player_sprint`, and lower
//   or raise the eyes with `player_down` and `player_up`. Walls, floors and ceilings are solid
//   (SpaceCollision); props are only with `collide_with_props`.
// - Flying, through everything: the same actions, with `player_fly_faster` and `player_fly_slower`.
// `player_toggle_fly` switches between walking and flying, and `review_toggle_ride` starts/stops path
// playback. The keys are in the project's Input Map, and the speeds in its settings. By default the camera walks
// in spaces (scenes with architecture) and flies elsewhere. Collision is made when the first step is
// taken, so captures, movies and perf runs never have any.
class ReviewCamera3D : public Camera3D {
	GDCLASS(ReviewCamera3D, Camera3D);

public:
	enum LookMode {
		LOOK_PATH_TANGENT,
		LOOK_AT_TARGET,
	};

	enum MoveMode {
		MOVE_AUTO, // Walk where there is architecture, fly elsewhere.
		MOVE_WALK,
		MOVE_FLY,
	};

	static constexpr double MAX_PITCH_DEGREES = 89.0;
	static constexpr double BODY_RADIUS = 0.25; // Metres; fits through the narrowest door, 0.8 m.
	static constexpr double HEAD_ROOM = 0.12; // From the eyes to the top of the body.
	static constexpr double MIN_EYE_HEIGHT = 0.4;

private:
	NodePath review_path;
	LookMode look_mode = LOOK_PATH_TANGENT;
	NodePath look_target;
	Vector3 look_target_offset;
	double playback_duration = 12.0; // Seconds per lap; <= 0 means use playback_speed.
	double playback_speed = 0.5; // Metres per second, used when playback_duration <= 0.
	bool loop = true;

	bool free_fly_enabled = true; // Off: neither flies nor walks.
	MoveMode move_mode = MOVE_AUTO;
	double walk_speed = 1.5; // Metres per second.
	double sprint_speed = 4.5;
	double eye_height = 1.6; // Metres above the floor.
	bool collide_with_props = false;
	double fly_speed = 1.5; // Metres per second.
	double fast_multiplier = 4.0;
	double mouse_sensitivity = 0.15; // Degrees per mouse pixel.

	bool playing = false;
	double playback_time = 0.0;

	bool looking = false;
	double yaw = 0.0; // Radians, around +Y.
	double pitch = 0.0; // Radians, around local +X.

	Node *collision = nullptr; // Holds the walking body and the bodies made for the scene.
	CharacterBody3D *body = nullptr; // Its origin is at the feet.
	CollisionShape3D *body_collision = nullptr;
	Ref<CapsuleShape3D> body_shape;
	bool has_prop_bodies = false;
	int found_architecture = -1; // -1: not looked for yet.
	bool standing = false; // The body is where the camera is.
	double current_eye_height = 1.6;
	Vector3 walked_to; // The camera's position after the last step, to notice when something else moves it.

	void _set_current_eye_height(double p_height);
	bool _stand();
	void _process_walk(const Vector3 &p_direction, double p_delta, bool p_sprint);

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

	void set_move_mode(MoveMode p_mode);
	MoveMode get_move_mode() const;

	void set_walk_speed(double p_metres_per_second);
	double get_walk_speed() const;

	void set_sprint_speed(double p_metres_per_second);
	double get_sprint_speed() const;

	void set_eye_height(double p_metres);
	double get_eye_height() const;

	void set_collide_with_props(bool p_enabled);
	bool is_colliding_with_props() const;

	// Makes the world solid, if no step has been taken yet.
	void make_collision();
	// Whether the keys make the camera walk, not fly.
	bool is_walking();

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

	// Registers the speeds as project settings. A new camera takes them as its defaults.
	static void define_settings();

	ReviewCamera3D();
};

VARIANT_ENUM_CAST(ReviewCamera3D::LookMode);
VARIANT_ENUM_CAST(ReviewCamera3D::MoveMode);
