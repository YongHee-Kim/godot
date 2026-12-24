/**************************************************************************/
/*  sanchaek_scene_tree.cpp                                               */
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

#include "sanchaek_scene_tree.h"

#include "../rendering/graphics_options.h"
#include "../review/review_harness.h"

#include "core/config/engine.h"
#include "core/object/class_db.h"
#include "core/os/os.h"
#include "core/string/print_string.h"
#include "scene/main/window.h"
#include "servers/rendering/rendering_server.h"

void SanChaekSceneTree::initialize() {
	SceneTree::initialize();

	if (Engine::get_singleton()->is_editor_hint()) {
		return;
	}

	Vector<String> args;
	for (const String &arg : OS::get_singleton()->get_cmdline_user_args()) {
		args.push_back(arg);
	}
	if (!ReviewHarnessOptions::has_harness_args(args)) {
		GraphicsOptions::use_user_file();
		uses_user_options = true;
		return; // A normal run: otherwise exactly like SceneTree.
	}

	ReviewHarnessOptions options;
	String error;
	if (ReviewHarnessOptions::parse(args, options, error) != OK) {
		print_error(vformat("%s FAIL (exit %d): %s", ReviewHarness::LOG_PREFIX, int(ReviewHarness::EXIT_CODE_USAGE), error));
		quit(ReviewHarness::EXIT_CODE_USAGE);
		return;
	}

	// Refuse to produce evidence with any renderer other than Compatibility, before rendering anything.
	RenderingServer *rs = RenderingServer::get_singleton();
	if (!ReviewHarness::check_renderer(rs->get_current_rendering_method(), rs->get_current_rendering_driver_name(), error)) {
		print_error(vformat("%s FAIL (exit %d): %s", ReviewHarness::LOG_PREFIX, int(ReviewHarness::EXIT_CODE_RENDERER), error));
		quit(ReviewHarness::EXIT_CODE_RENDERER);
		return;
	}

	harness = memnew(ReviewHarness);
	harness->set_name("SanChaekReviewHarness");
	harness->configure(options);
	get_root()->add_child(harness, false, Node::INTERNAL_MODE_BACK);
}

void SanChaekSceneTree::_notification(int p_notification) {
	if (p_notification == NOTIFICATION_APPLICATION_FOCUS_IN && uses_user_options) {
		GraphicsOptions::refresh_user_file();
	}
}

ReviewHarness *SanChaekSceneTree::get_review_harness() const {
	return harness;
}

void SanChaekSceneTree::_bind_methods() {
}
