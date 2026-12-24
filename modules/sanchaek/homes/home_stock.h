/**************************************************************************/
/*  home_stock.h                                                        */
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

#include "../player/space_collision.h"
#include "home_source.h"

class Node;
class Node3D;

// Keeps the few homes that may be needed soon, one per door, hidden and complete with collision (G01-F18).
//
// A home is loaded by its source on another thread. Then it enters the tree, gets its bodies and is freed again in small
// steps, one frame after another, so that the picture never stops.
class HomeStock {
public:
	static constexpr int MAX_HOMES = 3; // In memory at the same time, whatever state they are in.
	static constexpr uint64_t STEP_USEC = 2000; // Work per frame. The last piece of work may take it over that.

	struct Wish {
		StringName door;
		StringName home;
		Transform3D place;
		bool operator==(const Wish &p_other) const { return door == p_other.door && home == p_other.home; }
	};

private:
	enum Stage {
		STAGE_LOADING,
		STAGE_ENTERING, // The tree, part by part.
		STAGE_SOLID, // Getting its bodies.
		STAGE_READY,
		STAGE_FAILED,
	};
	struct Item {
		Wish wish;
		Stage stage = STAGE_LOADING;
		HomeSource::Ticket ticket = 0;
		Node3D *root = nullptr;
		Node3D *bodies = nullptr;
		LocalVector<Node *> parts; // Not in the tree yet. The next one is the last.
		SpaceCollision::Builder builder;
		bool has_props = false;
	};

	HomeSource *source = nullptr;
	Node3D *holder = nullptr;
	LocalVector<Item *> items;
	LocalVector<Node *> leaving; // Out of the tree, and freed bit by bit.

	Item *_find(const StringName &p_door) const;
	void _start(const Wish &p_wish);
	void _take(Item *p_item);
	bool _step(Item *p_item, bool p_props); // One piece of work. False if there is nothing to do but wait.
	void _drop(Item *p_item);
	static bool _free_piece(LocalVector<Node *> &r_nodes);

public:
	// Call once per frame with the homes that are wanted now, the most urgent first. All others go.
	// `p_props`: props are solid too.
	void update(const LocalVector<Wish> &p_wishes, bool p_props);
	// Gets this home ready now, however long it takes.
	void finish(const LocalVector<Wish> &p_wishes, const StringName &p_door, bool p_props);

	// The home behind this door if it is ready, or null.
	Node3D *get_ready(const StringName &p_door) const;
	bool has_failed(const StringName &p_door) const;
	int get_count() const;

	HomeStock(HomeSource *p_source, Node3D *p_holder);
	~HomeStock();
};
