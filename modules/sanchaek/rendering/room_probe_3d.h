/**************************************************************************/
/*  room_probe_3d.h                                                       */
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

#include "scene/3d/reflection_probe.h"

class GeometryInstance3D;
class Light3D;

// The picture of a room that its window panes reflect from afar, and whose colours its metal takes in (G01-F14).
//
// It is a reflection probe that only WindowGlass3D and objects with metal parts receive. Its box is the room, and
// reaches just beyond the panes. An object has metal parts if one of its materials has a parameter "metal" that isn't
// zero. It is put on METAL_LAYER, and the global shader parameter "metal_share" says how much of the paint gives way to
// the reflection. Without a probe that share is 0, so metal is plain paint, as it is in the editor.
//
// It takes one picture when it is first in view, from the middle of the box, and another one whenever the lights that
// reach the room have changed and then stayed the same for a moment. A light that keeps moving is only followed once it
// stops: a reflection that jumps several times a second would flicker. `renew()` asks for a picture for other reasons.
class RoomProbe3D : public ReflectionProbe {
	GDCLASS(RoomProbe3D, ReflectionProbe);

public:
	static constexpr double SETTLE_TIME = 0.2; // Seconds without a change before the next picture.
	static constexpr uint32_t METAL_LAYER = 1 << 2; // Only objects with metal parts are on it.
	static constexpr float METAL_SHARE = 0.45; // At strength 1. More looks dull, because the lamplight is in the paint.
	static constexpr int PICTURE_FRAMES = 2; // For how long the rooms around stay shown for a picture.

private:
	static int count; // Probes in the tree.
	static float metal_share; // As the shaders have it.

	LocalVector<ObjectID> lights;
	bool nodes_known = false; // Lights and metal.
	bool started = false;
	uint32_t seen = 0; // Signature of the lights in the last frame,
	uint32_t taken = 0; // and when the last picture was asked for.
	double still_for = 0;
	int frames_due = 0;
	bool taking = false;
	uint32_t shown_to = 0; // Layers that receive the picture; 0 is switched off.

	static void _set_metal_share(float p_share);
	void _collect(Node *p_node);
	void _node_changed(Node *p_node);
	bool _is_in_view() const;
	void _update(double p_delta);

protected:
	void _notification(int p_what);
	static void _bind_methods();

public:
	// Changes when a light that reaches the box is switched, moved, turned, dimmed or coloured noticeably.
	uint32_t get_light_signature();

	static bool has_metal(const GeometryInstance3D *p_object);
	static float get_metal_share() { return metal_share; }

	void renew();
	// Whether the picture is being taken in this frame. Then nothing around the probe may be hidden.
	bool is_taking_picture() const;

	RoomProbe3D();
};
