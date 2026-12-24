/**************************************************************************/
/*  home_doors_3d.h                                                     */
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

#include "home_stock.h"

#include "scene/3d/node_3d.h"

class Light3D;
class StaticBody3D;
class ZoneVisibility3D;

// Doors that the player opens, with a home behind each (G01-F18). When a door has shut again and nobody is inside,
// another home is assigned to it.
//
// The boxes and the transforms of the doors are in this node's space:
//   doors = { door: { "leaf": NodePath, "transform": Transform3D, "opening": AABB, "homes": [home, ...],
//           "light": NodePath } }
//   homes = { home: { "scene": path, "transform": Transform3D, "rooms": [AABB, ...] } }
//   zones = { door: { home: <the zones of ZoneVisibility3D while this door is open> } }
// A leaf is a Node3D whose origin is the foot of the hinge. It turns towards the rooms. The transform of a door is the
// place of its entrance; that of a home takes the home's entrance to the origin. The light is optional. It stands in for
// what an open door lets through, because the space around is baked with its doors shut.
//
// One home at most is shown and solid. Those that may come next wait hidden (HomeStock). Which one comes next, and how
// it is made, is up to a HomeSource.
class HomeDoors3D : public Node3D {
	GDCLASS(HomeDoors3D, Node3D);

public:
	enum DoorState {
		DOOR_SHUT,
		DOOR_OPENING,
		DOOR_OPEN,
		DOOR_CLOSING,
	};

	static constexpr double PLAYER_GAP = 0.03; // Metres that a turning leaf keeps from the player.
	static constexpr double LEAF_THICKNESS = 0.04; // At least, so that thin models are solid too.
	static constexpr double STEP_DEGREES = 1.0; // The leaf looks for the player this often.
	static constexpr double ROOM_MARGIN = 0.2; // Metres around a room that count as inside: doorways within the home.
	static constexpr double NEARER = 0.3; // Metres by which another door must be nearer to take the place of a nearest one.

private:
	struct Door {
		StringName name;
		Node3D *leaf = nullptr;
		StaticBody3D *body = nullptr;
		ObjectID body_id;
		Transform3D shut; // The leaf's own transform.
		AABB box; // Of the leaf, in its own space.
		Transform3D place;
		AABB opening;
		Light3D *light = nullptr;
		double light_energy = 0.0;
		double direction = 1.0; // +1 or -1, the way it turns into the home.
		StringName home;
		DoorState state = DOOR_SHUT;
		double turned = 0.0; // From 0, shut, to 1.
	};
	struct Player {
		bool present = false;
		bool walking = false;
		bool props = false;
		Vector3 eye;
	};

	Dictionary doors;
	Dictionary homes;
	Dictionary zones;
	NodePath zone_visibility;
	int64_t seed = 0;
	double open_angle = 86.0; // Degrees.
	double open_seconds = 0.9;
	double reach = 2.0; // Metres.
	StringName open_at_start;

	static bool waits_for_homes;

	LocalVector<Door> parsed;
	HomeSource *source = nullptr;
	HomeStock *stock = nullptr;
	Dictionary shut_zones;
	int active = -1; // The door whose home is shown.
	int pending = -1; // Opens as soon as it can.
	int last_used = -1;
	int nearest = -1; // Without the active door.
	int second_nearest = -1; // Often the door across, which is just as near.

	bool _parse_door(const StringName &p_name, const Dictionary &p_entry, Door &r_door);
	void _start();
	void _stop();
	Player _get_player() const;
	Transform3D _get_home_place(const Door &p_door) const;
	bool _is_inside(const Door &p_door, const Vector3 &p_eye) const;
	double _get_angle(const Door &p_door, double p_turned) const;
	double _get_distance(const Door &p_door, double p_turned, const Vector3 &p_eye) const;
	void _turn(Door &r_door, double p_turned);
	void _move(Door &r_door, double p_delta, const Player &p_player);
	void _set_zones(const Dictionary &p_zones);
	void _open(int p_door);
	void _swap(int p_door);
	void _find_nearest(const Player &p_player);
	void _get_wishes(LocalVector<HomeStock::Wish> &r_wishes) const;
	void _update(double p_delta);

protected:
	void _notification(int p_what);
	static void _bind_methods();

public:
	virtual void unhandled_input(const Ref<InputEvent> &p_event) override;

	void set_doors(const Dictionary &p_doors);
	Dictionary get_doors() const;
	void set_homes(const Dictionary &p_homes);
	Dictionary get_homes() const;
	void set_zones(const Dictionary &p_zones);
	Dictionary get_zones() const;
	void set_zone_visibility(const NodePath &p_path);
	NodePath get_zone_visibility() const;
	void set_seed(int64_t p_seed);
	int64_t get_seed() const;
	void set_open_angle(double p_degrees);
	double get_open_angle() const;
	void set_open_seconds(double p_seconds);
	double get_open_seconds() const;
	void set_reach(double p_metres);
	double get_reach() const;
	// This door stands open with its home before the first frame: for shots and rides, which press no keys.
	void set_open_at_start(const StringName &p_door);
	StringName get_open_at_start() const;

	// The door that the camera looks at, near enough and with nothing solid in between. Empty if there is none.
	// Looking through the opening of an open door counts as well.
	StringName find_door_in_view() const;
	// Opens or closes a door, as the player does.
	void use_door(const StringName &p_door);

	// { door: { "state": "shut" | "opening" | "open" | "closing", "home": name, "ready": whether it can open at once } }
	Dictionary get_status() const;
	int get_home_count() const; // In memory.
	// The home that is shown, or null.
	Node3D *get_shown_home() const;

	// For runs that must give the same pictures every time: a door whose home isn't ready stops the game until it is,
	// instead of opening later. Off in the game.
	static void set_waits_for_homes(bool p_wait);
	// Keeps all doors as they are and loads nothing more: for stills and movies.
	static void freeze_all(Node *p_scene);
	static void collect_status(Node *p_scene, Dictionary &r_status);

	~HomeDoors3D();
};
