/**************************************************************************/
/*  sanchaek_config.h                                                     */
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

#include "core/math/vector2.h"
#include "core/object/object.h"
#include "core/string/ustring.h"

class SanChaekConfig : public Object {
	GDCLASS(SanChaekConfig, Object);

protected:
	static void _bind_methods();

public:
	static constexpr double SEAT_SOCKET_HEIGHT_M = 0.45;
	static constexpr double SEAT_SOCKET_TOLERANCE_M = 0.005;
	static constexpr double DOOR_OPENING_WIDTH_M = 1.2;
	static constexpr double DOOR_OPENING_HEIGHT_M = 2.4;
	static constexpr int CAPTURE_WARMUP_MIN_FRAMES = 30;
	static constexpr const char *SHIPPED_RENDERER = "gl_compatibility";

	SanChaekConfig() = default;
	~SanChaekConfig() = default;

	double get_seat_socket_height_m() const;
	double get_seat_socket_tolerance_m() const;
	Vector2 get_door_opening_size_m() const;
	int get_capture_warmup_min_frames() const;
	String get_shipped_renderer() const;

	bool is_shipped_renderer(const String &p_renderer_name) const;
	bool is_valid_seat_socket_height(double p_height_m) const;
	bool is_valid_socket_name(const String &p_name) const;
	bool is_valid_review_camera_name(const String &p_name) const;
};
