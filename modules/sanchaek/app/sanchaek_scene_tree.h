/**************************************************************************/
/*  sanchaek_scene_tree.h                                                 */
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

#include "scene/main/scene_tree.h"

class ReviewHarness;

// SanChaek's main loop, selected with `application/run/main_loop_type="SanChaekSceneTree"`.
//
// Without `--sanchaek-*` user arguments it is a plain SceneTree that reads the player's graphics options
// (GraphicsOptions). With them (for example
// `godot --path game res://scene.tscn -- --sanchaek-mode=capture --sanchaek-out=<dir>`) it
// parses the arguments, refuses any renderer other than Compatibility, and adds a
// ReviewHarness that runs the capture, movie or perf job and quits with its exit code.
class SanChaekSceneTree : public SceneTree {
	GDCLASS(SanChaekSceneTree, SceneTree);

	ReviewHarness *harness = nullptr;
	bool uses_user_options = false;

protected:
	void _notification(int p_notification);
	static void _bind_methods();

public:
	virtual void initialize() override;

	ReviewHarness *get_review_harness() const;
};
