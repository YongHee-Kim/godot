/**************************************************************************/
/*  test_speed_test.h                                                     */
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

#include "../review/speed_test.h"

#include "tests/test_macros.h"

namespace TestSanChaekSpeedTest {

TEST_CASE("[sanchaek][SpeedTest] Every second round runs backwards") {
	const LocalVector<int> order = SpeedTest::make_order(3, 2);
	const int expected[] = { 0, 1, 2, 2, 1, 0 };
	REQUIRE(order.size() == 6);
	for (int i = 0; i < 6; i++) {
		CHECK(order[i] == expected[i]);
	}
}

TEST_CASE("[sanchaek][SpeedTest] Statistics match tools/perf.py") {
	LocalVector<double> frames;
	for (double ms : { 40.0, 10.0, 30.0, 20.0 }) {
		frames.push_back(ms);
	}
	const SpeedTest::Summary summary = SpeedTest::summarize(frames);
	CHECK(summary.frames == 4);
	CHECK(summary.fps == doctest::Approx(40.0));
	CHECK(summary.median_ms == doctest::Approx(25.0));
	CHECK(summary.p95_ms == doctest::Approx(38.5));
	CHECK(SpeedTest::summarize(LocalVector<double>()).fps == 0.0);
}

} // namespace TestSanChaekSpeedTest
