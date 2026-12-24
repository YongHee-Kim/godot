/**************************************************************************/
/*  home_source.h                                                       */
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

#include "core/math/aabb.h"
#include "core/math/random_pcg.h"
#include "core/object/worker_thread_pool.h"
#include "core/string/string_name.h"
#include "core/templates/hash_map.h"
#include "core/templates/hash_set.h"
#include "core/templates/local_vector.h"
#include "core/variant/dictionary.h"
#include "scene/resources/packed_scene.h"

class Node3D;

// Where the homes behind the doors come from (G01-F18): says which one comes next, and makes it in the background.
// The doors know nothing else about homes, so that homes made while the game runs can take the place of finished scenes.
class HomeSource {
public:
	typedef uint64_t Ticket;

	enum Progress {
		PROGRESS_WORKING,
		PROGRESS_READY,
		PROGRESS_FAILED,
	};

	// The home that comes after `p_previous` behind this door, never the same one. Empty if there is none.
	virtual StringName choose(const StringName &p_door, const StringName &p_previous) = 0;
	// From the home's own space to that of its entrance.
	virtual Transform3D get_transform(const StringName &p_home) const = 0;
	// Boxes in the home's own space.
	virtual const LocalVector<AABB> &get_rooms(const StringName &p_home) const = 0;

	virtual Ticket request(const StringName &p_home) = 0;
	virtual Progress get_progress(Ticket p_ticket) = 0;
	// The home, outside the tree. Waits for it if it isn't ready, and gives null if it can't be made.
	virtual Node3D *take(Ticket p_ticket) = 0;
	// Not wanted any more. A home that is being made is finished first, and counts until then.
	virtual void cancel(Ticket p_ticket) = 0;
	virtual int get_unfinished_count() = 0; // Cancelled, but still in memory.

	virtual ~HomeSource() {}
};

// Homes that are finished scenes, picked at random. Every door has its own order, which follows from the seed.
class SceneHomeSource : public HomeSource {
	struct Home {
		String scene;
		Transform3D transform;
		LocalVector<AABB> rooms;
	};
	struct Door {
		LocalVector<StringName> homes;
		RandomPCG random;
	};
	struct Job {
		String path;
		Ref<PackedScene> scene; // Null while it is loading.
		bool failed = false;
		Node3D *root = nullptr;
		WorkerThreadPool::TaskID task = WorkerThreadPool::INVALID_TASK_ID;
		bool cancelled = false;
	};

	HashMap<StringName, Home> homes;
	HashMap<StringName, Door> doors;
	HashSet<StringName> broken;
	HashMap<Ticket, Job *> jobs;
	Job *making = nullptr; // The last one that was given to another thread.
	Ticket last_ticket = 0;

	static void _make(void *p_job);
	// Takes the next step if the last one is done. False while there is nothing to do but wait.
	bool _is_finished(Job *p_job);
	Node3D *_finish(Ticket p_ticket);
	void _drop_cancelled();

public:
	virtual StringName choose(const StringName &p_door, const StringName &p_previous) override;
	virtual Transform3D get_transform(const StringName &p_home) const override;
	virtual const LocalVector<AABB> &get_rooms(const StringName &p_home) const override;
	virtual Ticket request(const StringName &p_home) override;
	virtual Progress get_progress(Ticket p_ticket) override;
	virtual Node3D *take(Ticket p_ticket) override;
	virtual void cancel(Ticket p_ticket) override;
	virtual int get_unfinished_count() override;

	// The properties of HomeDoors3D.
	SceneHomeSource(const Dictionary &p_homes, const Dictionary &p_doors, int64_t p_seed);
	~SceneHomeSource();
};
