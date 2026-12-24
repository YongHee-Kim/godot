/**************************************************************************/
/*  colour_cycler.cpp                                                     */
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

#include "colour_cycler.h"

#include "core/config/engine.h"
#include "core/input/input_event.h"
#include "core/object/class_db.h"
#include "scene/3d/visual_instance_3d.h"
#include "scene/main/viewport.h"

static void paint_all(Node *p_node, const Vector4 &p_paint) {
	GeometryInstance3D *geometry = Object::cast_to<GeometryInstance3D>(p_node);
	if (geometry != nullptr) {
		geometry->set_instance_shader_parameter(SNAME("paint"), p_paint);
	}
	for (int i = 0; i < p_node->get_child_count(); i++) {
		paint_all(p_node->get_child(i), p_paint);
	}
}

void ColourCycler::_apply() {
	for (const KeyValue<Variant, Variant> &E : objects) {
		Node *object = get_node_or_null(E.key);
		ERR_CONTINUE_MSG(object == nullptr, vformat("ColourCycler: there is no object at %s.", String(E.key)));
		paint_all(object, get_paint(E.key));
	}
}

void ColourCycler::_notification(int p_what) {
	if (p_what == NOTIFICATION_READY) {
		set_process_unhandled_key_input(!Engine::get_singleton()->is_editor_hint());
	}
}

void ColourCycler::set_objects(const Dictionary &p_objects) {
	objects = p_objects;
}

Dictionary ColourCycler::get_objects() const {
	return objects;
}

Vector4 ColourCycler::get_paint(const NodePath &p_object) const {
	const PackedInt32Array ranges = objects.get(p_object, PackedInt32Array());
	Vector4 paint;
	for (int zone = 0; zone < MIN(int(ranges.size() / 3), MAX_ZONES); zone++) {
		const int first = ranges[zone * 3];
		const int count = ranges[zone * 3 + 1];
		const int own = ranges[zone * 3 + 2];
		if (count > 0 && steps[zone] % count != 0) {
			paint[zone] = (first + (own + steps[zone]) % count) / 255.0;
		}
	}
	return paint;
}

void ColourCycler::step(int p_zone) {
	ERR_FAIL_INDEX(p_zone, MAX_ZONES + 1);
	for (int zone = 0; zone < MAX_ZONES; zone++) {
		if (p_zone == 0 || p_zone == zone + 1) {
			steps[zone]++;
		}
	}
	_apply();
}

void ColourCycler::unhandled_key_input(const Ref<InputEvent> &p_event) {
	const Ref<InputEventKey> key = p_event;
	if (key.is_null() || !key->is_pressed() || key->is_echo() || !key->is_command_or_control_pressed() || key->is_alt_pressed()) {
		return;
	}
	// The place of the key counts, because some keyboards need Shift for digits.
	const Key code = key->get_physical_keycode();
	int zone = -1;
	if (code >= Key::KEY_0 && code <= Key::KEY_4) {
		zone = int(code) - int(Key::KEY_0);
	} else if (code >= Key::KP_0 && code <= Key::KP_4) {
		zone = int(code) - int(Key::KP_0);
	} else {
		return;
	}
	step(zone);
	get_viewport()->set_input_as_handled();
}

void ColourCycler::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_objects", "objects"), &ColourCycler::set_objects);
	ClassDB::bind_method(D_METHOD("get_objects"), &ColourCycler::get_objects);
	ClassDB::bind_method(D_METHOD("step", "zone"), &ColourCycler::step);
	ClassDB::bind_method(D_METHOD("get_paint", "object"), &ColourCycler::get_paint);

	ADD_PROPERTY(PropertyInfo(Variant::DICTIONARY, "objects"), "set_objects", "get_objects");
}
