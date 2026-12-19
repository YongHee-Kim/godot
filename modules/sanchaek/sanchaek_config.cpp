/**************************************************************************/
/*  sanchaek_config.cpp                                                   */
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

#include "sanchaek_config.h"

#include "core/math/math_funcs.h"
#include "core/object/class_db.h"

namespace {

bool _is_ascii_lower(char32_t p_ch) {
	return p_ch >= 'a' && p_ch <= 'z';
}

bool _is_ascii_digit(char32_t p_ch) {
	return p_ch >= '0' && p_ch <= '9';
}

} // namespace

double SanChaekConfig::get_seat_socket_height_m() const {
	return SEAT_SOCKET_HEIGHT_M;
}

double SanChaekConfig::get_seat_socket_tolerance_m() const {
	return SEAT_SOCKET_TOLERANCE_M;
}

Vector2 SanChaekConfig::get_door_opening_size_m() const {
	return Vector2(static_cast<real_t>(DOOR_OPENING_WIDTH_M), static_cast<real_t>(DOOR_OPENING_HEIGHT_M));
}

int SanChaekConfig::get_capture_warmup_min_frames() const {
	return CAPTURE_WARMUP_MIN_FRAMES;
}

String SanChaekConfig::get_shipped_renderer() const {
	return String(SHIPPED_RENDERER);
}

bool SanChaekConfig::is_shipped_renderer(const String &p_renderer_name) const {
	return p_renderer_name.strip_edges().to_lower() == SHIPPED_RENDERER;
}

bool SanChaekConfig::is_valid_seat_socket_height(double p_height_m) const {
	return Math::abs(p_height_m - SEAT_SOCKET_HEIGHT_M) <= SEAT_SOCKET_TOLERANCE_M;
}

bool SanChaekConfig::is_valid_socket_name(const String &p_name) const {
	static const char *k_prefixes[] = {
		"SeatSocket_",
		"DoorSocket_",
		"LightSocket_",
	};

	String suffix;
	bool matched_prefix = false;
	for (const char *prefix : k_prefixes) {
		const String prefix_str(prefix);
		if (p_name.begins_with(prefix_str)) {
			suffix = p_name.substr(prefix_str.length());
			matched_prefix = true;
			break;
		}
	}

	if (!matched_prefix || suffix.length() < 2) {
		return false;
	}

	bool any_nonzero = false;
	for (int i = 0; i < suffix.length(); i++) {
		const char32_t ch = suffix[i];
		if (!_is_ascii_digit(ch)) {
			return false;
		}
		if (ch != '0') {
			any_nonzero = true;
		}
	}
	return any_nonzero;
}

bool SanChaekConfig::is_valid_review_camera_name(const String &p_name) const {
	const String prefix("shot_");
	if (!p_name.begins_with(prefix)) {
		return false;
	}

	const String suffix = p_name.substr(prefix.length());
	if (suffix.is_empty() || !_is_ascii_lower(suffix[0]) || suffix[suffix.length() - 1] == '_') {
		return false;
	}

	bool prev_underscore = false;
	for (int i = 0; i < suffix.length(); i++) {
		const char32_t ch = suffix[i];
		if (ch == '_') {
			if (prev_underscore) {
				return false;
			}
			prev_underscore = true;
			continue;
		}
		prev_underscore = false;
		if (!_is_ascii_lower(ch) && !_is_ascii_digit(ch)) {
			return false;
		}
	}
	return true;
}

void SanChaekConfig::_bind_methods() {
	ClassDB::bind_method(D_METHOD("get_seat_socket_height_m"), &SanChaekConfig::get_seat_socket_height_m);
	ClassDB::bind_method(D_METHOD("get_seat_socket_tolerance_m"), &SanChaekConfig::get_seat_socket_tolerance_m);
	ClassDB::bind_method(D_METHOD("get_door_opening_size_m"), &SanChaekConfig::get_door_opening_size_m);
	ClassDB::bind_method(D_METHOD("get_capture_warmup_min_frames"), &SanChaekConfig::get_capture_warmup_min_frames);
	ClassDB::bind_method(D_METHOD("get_shipped_renderer"), &SanChaekConfig::get_shipped_renderer);
	ClassDB::bind_method(D_METHOD("is_shipped_renderer", "renderer_name"), &SanChaekConfig::is_shipped_renderer);
	ClassDB::bind_method(D_METHOD("is_valid_seat_socket_height", "height_m"), &SanChaekConfig::is_valid_seat_socket_height);
	ClassDB::bind_method(D_METHOD("is_valid_socket_name", "name"), &SanChaekConfig::is_valid_socket_name);
	ClassDB::bind_method(D_METHOD("is_valid_review_camera_name", "name"), &SanChaekConfig::is_valid_review_camera_name);
}
