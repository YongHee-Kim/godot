/**************************************************************************/
/*  zone_visibility_3d.h                                                  */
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

#include "core/templates/hash_set.h"
#include "scene/3d/node_3d.h"

class GeometryInstance3D;

// Hides what can't be seen from where the camera is (G01-F12-T09).
//
// `zones` lists rooms: { "hall": { "box": AABB, "visible": ["hall", "living"] }, ... }, with boxes in this
// node's space. The lists come from the generator's plans, so nothing is worked out while running: when the
// camera enters another zone, geometry is shown if it touches a zone on that zone's list, and hidden if not.
// In a doorway the lists of both zones count. Outside every zone, and in the editor, everything is shown.
// While the viewer can see a Mirror3D, the list of the mirror's own zone counts too, for what it reflects.
// The same goes for a WindowProbe3D while it takes its picture.
//
// Only drawing is switched. Lights stay on, because light from a hidden room may still reach a visible one,
// and `Node3D.visible` is not touched. Call `refresh()` after adding or moving geometry.
class ZoneVisibility3D : public Node3D {
	GDCLASS(ZoneVisibility3D, Node3D);

public:
	static constexpr real_t DOORWAY_MARGIN = 0.3; // Metres around a zone in which its list already counts.
	static constexpr real_t TOUCH_MARGIN = 0.05; // Walls and furniture touch the room they belong to.

private:
	struct Zone {
		StringName name;
		AABB box;
		LocalVector<int> visible;
	};
	struct Item {
		ObjectID id;
		LocalVector<int> zones; // Empty: always shown.
		bool mirror = false;
		bool hidden = false;
	};

	Dictionary zones;
	bool enabled = true;
	LocalVector<Zone> parsed;
	LocalVector<Item> items;
	LocalVector<ObjectID> probes;
	LocalVector<bool> shown; // By zone, when the geometry was last switched. Empty: everything.
	bool collected = false;

	void _parse_zones();
	void _collect(Node *p_node, const Transform3D &p_to_local);
	void _find_zones(const Vector3 &p_position, LocalVector<int> &r_zones) const;
	void _show_from(const LocalVector<int> &p_zones, LocalVector<bool> &r_shown) const;
	void _hide(Item &r_item, bool p_hide);
	void _update();
	void _show_all();

protected:
	void _notification(int p_what);
	static void _bind_methods();

public:
	void set_zones(const Dictionary &p_zones);
	Dictionary get_zones() const;

	void set_enabled(bool p_enabled);
	bool is_enabled() const;

	// The zones that may be seen from a position in this node's space. Empty means all.
	PackedStringArray get_visible_zones(const Vector3 &p_position) const;

	void refresh();
	int get_geometry_count() const;
	int get_hidden_count() const;
	bool is_geometry_hidden(const Node *p_geometry) const;

	// Captures use many cameras at once, so they can't hide anything.
	static void disable_all(Node *p_scene);

	PackedStringArray get_configuration_warnings() const override;

	ZoneVisibility3D();
};
