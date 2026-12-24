/**************************************************************************/
/*  window_glass_3d.cpp                                                   */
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

#include "window_glass_3d.h"

#include "graphics_options.h"

#include "core/config/engine.h"
#include "servers/rendering/rendering_server.h"

float WindowGlass3D::share_at(real_t p_distance, real_t p_exact_distance) {
	if (p_distance >= p_exact_distance) {
		return 0;
	}
	return 1 - Math::smoothstep(p_exact_distance * FULL_SHARE, p_exact_distance, p_distance);
}

bool WindowGlass3D::_is_wanted() const {
	const GraphicsOptions &options = GraphicsOptions::current;
	return options.window_reflections && options.window_strength > 0 && options.window_exact_distance > 0;
}

float WindowGlass3D::_get_share(real_t p_distance) const {
	return share_at(p_distance, GraphicsOptions::current.window_exact_distance);
}

void WindowGlass3D::_update() {
	const GraphicsOptions &options = GraphicsOptions::current;
	const bool now_clear = !options.window_reflections || options.window_strength <= 0;
	if (now_clear != clear) {
		// Clear glass isn't drawn at all. Visibility belongs to the scene and to ZoneVisibility3D, so layers it is.
		clear = now_clear;
		RenderingServer::get_singleton()->instance_set_layer_mask(get_instance(), clear ? 0 : get_layer_mask());
	}
	if (!clear && strength != options.window_strength && _own_glass()) {
		strength = options.window_strength;
		RenderingServer::get_singleton()->material_set_param(glass->get_rid(), "strength", strength);
	}
	Mirror3D::_update();
}

WindowGlass3D::WindowGlass3D() {
	set_layer_mask(1 | LAYER);
}
