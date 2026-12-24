/**************************************************************************/
/*  colour_cycler.h                                                       */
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

#include "scene/main/node.h"

// Steps through the colours of painted objects while a scene runs: the actions `review_colour_1` to `review_colour_4`
// change one colour zone of every object, and `review_colour_all` changes all zones (G01-F15-T06). For review scenes; it does nothing in the editor.
//
// `objects` maps the path of an object, seen from this node, to three numbers for each of its zones: the number of the
// first shade of the zone's range, how many shades the range has, and which of them (from 0) is the object's own colour.
// Every zone starts at its own colour, and is back there after one round. The shade numbers are those of the shader
// value `paint` (tools/art/surface_entries.py in the game's repository): one per zone, out of 255, or 0 for the
// object's own colour.
class ColourCycler : public Node {
	GDCLASS(ColourCycler, Node);

public:
	static constexpr int MAX_ZONES = 4;

private:
	Dictionary objects;
	int steps[MAX_ZONES] = {};

	void _apply();

protected:
	void _notification(int p_what);
	static void _bind_methods();

public:
	void set_objects(const Dictionary &p_objects);
	Dictionary get_objects() const;

	// One colour further, in zone 1 to 4, or in all zones for 0.
	void step(int p_zone);
	Vector4 get_paint(const NodePath &p_object) const;

	virtual void unhandled_input(const Ref<InputEvent> &p_event) override;
};
