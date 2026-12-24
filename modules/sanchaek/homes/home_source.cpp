/**************************************************************************/
/*  home_source.cpp                                                     */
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

#include "home_source.h"

#include "core/io/resource_loader.h"
#include "core/os/os.h"
#include "scene/3d/camera_3d.h"
#include "scene/3d/world_environment.h"
#include "servers/rendering/rendering_server.h"

// What a home scene needs only when it is looked at by itself.
static void _strip(Node *p_node) {
	for (int i = p_node->get_child_count() - 1; i >= 0; i--) {
		Node *child = p_node->get_child(i);
		if (Object::cast_to<Camera3D>(child) != nullptr || Object::cast_to<WorldEnvironment>(child) != nullptr) {
			memdelete(child);
		} else {
			_strip(child);
		}
	}
}

SceneHomeSource::SceneHomeSource(const Dictionary &p_homes, const Dictionary &p_doors, int64_t p_seed) {
	for (const KeyValue<Variant, Variant> &E : p_homes) {
		const Dictionary entry = E.value;
		Home home;
		home.scene = entry.get("scene", String());
		home.transform = entry.get("transform", Transform3D());
		for (const Variant &box : Array(entry.get("rooms", Array()))) {
			home.rooms.push_back(box);
		}
		homes.insert(E.key, home);
	}
	for (const KeyValue<Variant, Variant> &E : p_doors) {
		const Dictionary entry = E.value;
		Door door;
		for (const String &home : PackedStringArray(entry.get("homes", PackedStringArray()))) {
			ERR_CONTINUE_MSG(!homes.has(home), vformat("HomeDoors3D: the door \"%s\" lists the unknown home \"%s\".", E.key, home));
			door.homes.push_back(home);
		}
		door.random.seed(hash_murmur3_one_64(uint64_t(p_seed), String(E.key).hash()));
		doors.insert(E.key, door);
	}
}

SceneHomeSource::~SceneHomeSource() {
	LocalVector<Ticket> tickets;
	for (const KeyValue<Ticket, Job *> &E : jobs) {
		tickets.push_back(E.key);
	}
	for (Ticket ticket : tickets) {
		Node3D *root = _finish(ticket);
		if (root != nullptr) {
			memdelete(root);
		}
	}
}

StringName SceneHomeSource::choose(const StringName &p_door, const StringName &p_previous) {
	Door *door = doors.getptr(p_door);
	ERR_FAIL_NULL_V(door, StringName());
	LocalVector<StringName> fitting;
	for (const StringName &home : door->homes) {
		if (home != p_previous && !broken.has(home)) {
			fitting.push_back(home);
		}
	}
	return fitting.is_empty() ? StringName() : fitting[door->random.rand(fitting.size())];
}

Transform3D SceneHomeSource::get_transform(const StringName &p_home) const {
	return homes[p_home].transform;
}

const LocalVector<AABB> &SceneHomeSource::get_rooms(const StringName &p_home) const {
	return homes[p_home].rooms;
}

// Runs on another thread.
void SceneHomeSource::_make(void *p_job) {
	Job *job = static_cast<Job *>(p_job);
	Node *root = job->scene->instantiate();
	job->root = Object::cast_to<Node3D>(root);
	if (job->root == nullptr) {
		if (root != nullptr) {
			memdelete(root);
		}
		ERR_FAIL_MSG(vformat("HomeDoors3D: the home %s isn't a Node3D.", job->path));
	}
	_strip(root);
}

HomeSource::Ticket SceneHomeSource::request(const StringName &p_home) {
	Job *job = memnew(Job);
	job->path = homes[p_home].scene;
	job->failed = ResourceLoader::load_threaded_request(job->path, "PackedScene") != OK;
	jobs.insert(++last_ticket, job);
	return last_ticket;
}

bool SceneHomeSource::_is_finished(Job *p_job) {
	if (p_job->failed) {
		return true;
	}
	if (p_job->scene.is_null()) {
		if (ResourceLoader::load_threaded_get_status(p_job->path) == ResourceLoader::THREAD_LOAD_IN_PROGRESS) {
			return false;
		}
		p_job->scene = ResourceLoader::load_threaded_get(p_job->path);
		if (p_job->scene.is_null()) {
			p_job->failed = true;
			ERR_FAIL_V_MSG(true, vformat("HomeDoors3D: can't load the home %s.", p_job->path));
		}
	}
	if (p_job->task == WorkerThreadPool::INVALID_TASK_ID) {
		// One at a time: two doors may get the same home, and a PlaneMesh that two threads build at once ends up broken.
		if (making != nullptr && !WorkerThreadPool::get_singleton()->is_task_completed(making->task)) {
			return false;
		}
		making = p_job;
		p_job->task = WorkerThreadPool::get_singleton()->add_native_task(&SceneHomeSource::_make, p_job, false, "Make a home");
	}
	return WorkerThreadPool::get_singleton()->is_task_completed(p_job->task);
}

HomeSource::Progress SceneHomeSource::get_progress(Ticket p_ticket) {
	Job *job = jobs[p_ticket];
	if (!_is_finished(job)) {
		return PROGRESS_WORKING;
	}
	return job->root != nullptr ? PROGRESS_READY : PROGRESS_FAILED;
}

Node3D *SceneHomeSource::_finish(Ticket p_ticket) {
	Job *job = jobs[p_ticket];
	while (!_is_finished(job)) {
		RenderingServer::get_singleton()->sync(); // Loading waits for work that only this thread does.
		OS::get_singleton()->delay_usec(200);
	}
	if (job->task != WorkerThreadPool::INVALID_TASK_ID) {
		WorkerThreadPool::get_singleton()->wait_for_task_completion(job->task);
	}
	if (making == job) {
		making = nullptr;
	}
	Node3D *root = job->root;
	jobs.erase(p_ticket);
	memdelete(job);
	return root;
}

Node3D *SceneHomeSource::take(Ticket p_ticket) {
	const String path = jobs[p_ticket]->path;
	Node3D *root = _finish(p_ticket);
	if (root == nullptr) {
		for (const KeyValue<StringName, Home> &E : homes) {
			if (E.value.scene == path) {
				broken.insert(E.key);
			}
		}
	}
	return root;
}

void SceneHomeSource::cancel(Ticket p_ticket) {
	jobs[p_ticket]->cancelled = true;
}

void SceneHomeSource::_drop_cancelled() {
	LocalVector<Ticket> finished;
	for (const KeyValue<Ticket, Job *> &E : jobs) {
		if (E.value->cancelled && _is_finished(E.value)) {
			finished.push_back(E.key);
		}
	}
	for (Ticket ticket : finished) {
		Node3D *root = _finish(ticket);
		if (root != nullptr) {
			memdelete(root);
		}
	}
}

int SceneHomeSource::get_unfinished_count() {
	_drop_cancelled();
	int count = 0;
	for (const KeyValue<Ticket, Job *> &E : jobs) {
		count += E.value->cancelled;
	}
	return count;
}
