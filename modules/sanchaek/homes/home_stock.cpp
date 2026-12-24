/**************************************************************************/
/*  home_stock.cpp                                                      */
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

#include "home_stock.h"

#include "core/os/os.h"
#include "scene/3d/lightmap_gi.h"
#include "scene/3d/node_3d.h"

HomeStock::HomeStock(HomeSource *p_source, Node3D *p_holder) {
	source = p_source;
	holder = p_holder;
}

HomeStock::~HomeStock() {
	while (!items.is_empty()) {
		_drop(items[0]);
	}
	for (Node *node : leaving) {
		memdelete(node);
	}
}

HomeStock::Item *HomeStock::_find(const StringName &p_door) const {
	for (Item *item : items) {
		if (item->wish.door == p_door) {
			return item;
		}
	}
	return nullptr;
}

int HomeStock::get_count() const {
	return items.size() + leaving.size() + source->get_unfinished_count();
}

Node3D *HomeStock::get_ready(const StringName &p_door) const {
	const Item *item = _find(p_door);
	return item != nullptr && item->stage == STAGE_READY ? item->root : nullptr;
}

bool HomeStock::has_failed(const StringName &p_door) const {
	const Item *item = _find(p_door);
	return item != nullptr && item->stage == STAGE_FAILED;
}

void HomeStock::_start(const Wish &p_wish) {
	Item *item = memnew(Item);
	item->wish = p_wish;
	item->ticket = source->request(p_wish.home);
	items.push_back(item);
}

void HomeStock::_take(Item *p_item) {
	p_item->root = source->take(p_item->ticket);
	if (p_item->root == nullptr) {
		p_item->stage = STAGE_FAILED;
		return;
	}
	Node3D *root = p_item->root;
	root->set_visible(false);
	root->set_process_mode(Node::PROCESS_MODE_DISABLED); // Also takes its bodies out of the world.
	root->add_to_group(SpaceCollision::OWN_BODIES);
	// A baked light looks for its meshes when it enters the tree, so it comes after them.
	for (const bool lightmap : { true, false }) {
		for (int i = root->get_child_count() - 1; i >= 0; i--) {
			if ((Object::cast_to<LightmapGI>(root->get_child(i)) != nullptr) == lightmap) {
				p_item->parts.push_back(root->get_child(i));
			}
		}
	}
	for (Node *part : p_item->parts) {
		root->remove_child(part);
		part->set_owner(nullptr);
	}
	p_item->stage = STAGE_ENTERING;
	root->set_transform(p_item->wish.place);
	holder->add_child(root, false, Node::INTERNAL_MODE_BACK);
}

bool HomeStock::_step(Item *p_item, bool p_props) {
	switch (p_item->stage) {
		case STAGE_LOADING: {
			if (source->get_progress(p_item->ticket) == HomeSource::PROGRESS_WORKING) {
				return false;
			}
			_take(p_item);
			return true;
		}
		case STAGE_ENTERING: {
			if (!p_item->parts.is_empty()) {
				Node *part = p_item->parts[p_item->parts.size() - 1];
				p_item->parts.resize(p_item->parts.size() - 1);
				p_item->root->add_child(part);
				return true;
			}
			p_item->builder.collect_below(p_item->root, SpaceCollision::KIND_WORLD);
			p_item->bodies = memnew(Node3D);
			p_item->bodies->set_name("Bodies");
			p_item->root->add_child(p_item->bodies, false, Node::INTERNAL_MODE_BACK);
			p_item->stage = STAGE_SOLID;
			return true;
		}
		case STAGE_SOLID:
		case STAGE_READY: {
			if (p_props && !p_item->has_props) {
				p_item->builder.collect_below(p_item->root, SpaceCollision::KIND_PROP);
				p_item->has_props = true;
			}
			if (p_item->builder.step(p_item->bodies)) {
				return true;
			}
			p_item->stage = STAGE_READY;
			return false;
		}
		case STAGE_FAILED: {
			return false;
		}
	}
	return false;
}

void HomeStock::_drop(Item *p_item) {
	if (p_item->stage == STAGE_LOADING) {
		source->cancel(p_item->ticket);
	}
	for (Node *part : p_item->parts) {
		p_item->root->add_child(part); // Goes the same way as the rest.
	}
	if (p_item->root != nullptr) {
		p_item->root->set_visible(false);
		holder->remove_child(p_item->root);
		leaving.push_back(p_item->root);
	}
	items.erase(p_item);
	memdelete(p_item);
}

bool HomeStock::_free_piece(LocalVector<Node *> &r_nodes) {
	if (r_nodes.is_empty()) {
		return false;
	}
	Node *node = r_nodes[0];
	while (node->get_child_count() > 0) {
		node = node->get_child(-1);
	}
	if (node == r_nodes[0]) {
		r_nodes.remove_at(0);
	}
	memdelete(node);
	return true;
}

void HomeStock::update(const LocalVector<Wish> &p_wishes, bool p_props) {
	for (int i = int(items.size()) - 1; i >= 0; i--) {
		if (!p_wishes.has(items[i]->wish)) {
			_drop(items[i]);
		}
	}
	if (p_wishes.is_empty() && leaving.is_empty()) {
		return;
	}
	for (const Wish &wish : p_wishes) {
		if (_find(wish.door) == nullptr && get_count() < MAX_HOMES) {
			_start(wish);
		}
	}
	const uint64_t start = OS::get_singleton()->get_ticks_usec();
	const auto has_time = [start]() { return OS::get_singleton()->get_ticks_usec() - start < STEP_USEC; };
	while (has_time() && _free_piece(leaving)) {
	}
	for (const Wish &wish : p_wishes) {
		Item *item = _find(wish.door);
		while (item != nullptr && has_time() && _step(item, p_props)) {
		}
	}
}

void HomeStock::finish(const LocalVector<Wish> &p_wishes, const StringName &p_door, bool p_props) {
	update(p_wishes, p_props);
	while (_free_piece(leaving)) {
	}
	for (const Wish &wish : p_wishes) {
		if (wish.door != p_door) {
			continue;
		}
		if (_find(p_door) == nullptr) {
			_start(wish);
		}
		Item *item = _find(p_door);
		if (item->stage == STAGE_LOADING) {
			_take(item);
		}
		while (_step(item, p_props)) {
		}
	}
}
