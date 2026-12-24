/**************************************************************************/
/*  test_sanchaek.h                                                       */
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

#include "../app/sanchaek_config.h"

#include "core/object/class_db.h"
#include "tests/test_macros.h"

namespace TestSanChaek {

TEST_CASE("[sanchaek] SanChaekConfig ClassDB registration and metric standards") {
	CHECK(ClassDB::class_exists("SanChaekConfig"));
	CHECK(ClassDB::can_instantiate("SanChaekConfig"));

	Object *raw_obj = ClassDB::instantiate("SanChaekConfig");
	CHECK(raw_obj != nullptr);
	if (raw_obj == nullptr) {
		return;
	}

	SanChaekConfig *config = Object::cast_to<SanChaekConfig>(raw_obj);
	CHECK(config != nullptr);
	if (config == nullptr) {
		memdelete(raw_obj);
		return;
	}

	CHECK(config->get_seat_socket_height_m() == doctest::Approx(0.45));
	CHECK(config->get_seat_socket_tolerance_m() == doctest::Approx(0.005));

	const Vector2 door_size = config->get_door_opening_size_m();
	CHECK(door_size.x == doctest::Approx(1.2f));
	CHECK(door_size.y == doctest::Approx(2.4f));

	CHECK(config->get_capture_warmup_min_frames() == 30);
	CHECK(config->get_shipped_renderer() == "gl_compatibility");

	Variant reflected_renderer = raw_obj->call("get_shipped_renderer");
	CHECK(String(reflected_renderer) == "gl_compatibility");

	memdelete(raw_obj);
}

TEST_CASE("[sanchaek] SanChaekConfig renderer and seat socket height guards") {
	SanChaekConfig config;

	CHECK(config.is_shipped_renderer("gl_compatibility"));
	CHECK(config.is_shipped_renderer("  GL_COMPATIBILITY  "));
	CHECK_FALSE(config.is_shipped_renderer("forward_plus"));
	CHECK_FALSE(config.is_shipped_renderer("mobile"));
	CHECK_FALSE(config.is_shipped_renderer(""));

	CHECK(config.is_valid_seat_socket_height(0.45));
	CHECK(config.is_valid_seat_socket_height(0.454));
	CHECK(config.is_valid_seat_socket_height(0.446));
	CHECK_FALSE(config.is_valid_seat_socket_height(0.40));
	CHECK_FALSE(config.is_valid_seat_socket_height(0.50));
}

TEST_CASE("[sanchaek] SanChaekConfig socket and review camera naming conventions") {
	SanChaekConfig config;

	CHECK(config.is_valid_socket_name("SeatSocket_01"));
	CHECK(config.is_valid_socket_name("DoorSocket_02"));
	CHECK(config.is_valid_socket_name("LightSocket_12"));
	CHECK_FALSE(config.is_valid_socket_name("SeatSocket_00"));
	CHECK_FALSE(config.is_valid_socket_name("SeatSocket_1"));
	CHECK_FALSE(config.is_valid_socket_name("seat_socket_01"));
	CHECK_FALSE(config.is_valid_socket_name("UnknownSocket_01"));

	CHECK(config.is_valid_review_camera_name("shot_default"));
	CHECK(config.is_valid_review_camera_name("shot_three_quarter"));
	CHECK(config.is_valid_review_camera_name("shot_lounge_01"));
	CHECK_FALSE(config.is_valid_review_camera_name("shot_"));
	CHECK_FALSE(config.is_valid_review_camera_name("shot_Front"));
	CHECK_FALSE(config.is_valid_review_camera_name("shot_bad__name"));
	CHECK_FALSE(config.is_valid_review_camera_name("shot_trailing_"));
	CHECK_FALSE(config.is_valid_review_camera_name("Camera3D"));
}

} // namespace TestSanChaek
