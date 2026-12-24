/**************************************************************************/
/*  space_collision.h                                                     */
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

#include "core/object/object.h"
#include "core/templates/hash_map.h"
#include "core/templates/local_vector.h"
#include "scene/resources/3d/concave_polygon_shape_3d.h"
#include "scene/resources/mesh.h"

class MeshInstance3D;
class Node;
class Node3D;

// Collision for scenes whose models have none of their own (G01-F01-T10): makes a static body in the exact shape of
// each mesh. What a mesh is follows from the file it comes from. Models in the folders of props, plants and
// characters are props. Everything else is the world: the architecture kits, the rooms of generated homes, and
// meshes that belong to the scene itself. Meshes hidden in the scene (the bake's stand-ins) are left out; what
// ZoneVisibility3D hides for a moment is not. Nodes in the group OWN_BODIES, with all below them, are left out too:
// something else makes their bodies, such as HomeDoors3D for its doors and homes.
class SpaceCollision {
public:
	enum Kind {
		KIND_WORLD,
		KIND_PROP,
	};

	// Physics layers, as bit masks.
	static constexpr uint32_t LAYER_WORLD = 1 << 0;
	static constexpr uint32_t LAYER_PROPS = 1 << 1;

	static constexpr const char *OWN_BODIES = "sanchaek_own_bodies";

	// Makes the bodies one by one, for a space that arrives while the game runs.
	class Builder {
		struct Item {
			ObjectID mesh;
			Transform3D place;
			Kind kind;
		};
		LocalVector<Item> items;
		uint32_t next = 0;
		HashMap<Ref<Mesh>, Ref<ConcavePolygonShape3D>> shapes;

		void _collect(Node *p_node, Kind p_kind, const Transform3D &p_to_holder, bool p_shown);

	public:
		// Lists the meshes at or below `p_root`, whose own place and visibility don't count: the bodies are for a holder
		// that is where `p_root` is. It must be in the tree.
		void collect_below(Node3D *p_root, Kind p_kind);
		// The same, for a holder at the origin of the world.
		void collect_world(Node *p_root, Kind p_kind);
		// Makes the next body. False if there are none left.
		bool step(Node *p_holder);
		bool is_done() const { return next >= items.size(); }
		int get_count() const { return items.size(); }
	};

	static Kind get_kind(const Node *p_mesh);
	// Whether `p_root` or something below it comes from an architecture kit: a space that one can walk in.
	static bool has_architecture(const Node *p_root);
	// Adds a body to `p_holder` for every mesh of this kind at or below `p_root`, and returns how many.
	static int add_bodies(Node *p_root, Kind p_kind, Node *p_holder);
};
