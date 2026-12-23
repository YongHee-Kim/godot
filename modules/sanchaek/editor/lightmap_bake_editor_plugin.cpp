/**************************************************************************/
/*  lightmap_bake_editor_plugin.cpp                                       */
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

#include "lightmap_bake_editor_plugin.h"

#include "core/os/os.h"
#include "core/string/print_string.h"
#include "editor/editor_node.h"
#include "editor/file_system/editor_file_system.h"
#include "scene/3d/lightmap_gi.h"
#include "scene/main/scene_tree.h"

LightmapGI *LightmapBakeEditorPlugin::_find_lightmap(Node *p_node) {
	LightmapGI *lightmap = Object::cast_to<LightmapGI>(p_node);
	if (lightmap) {
		return lightmap;
	}
	for (int i = 0; i < p_node->get_child_count(); i++) {
		lightmap = _find_lightmap(p_node->get_child(i));
		if (lightmap) {
			return lightmap;
		}
	}
	return nullptr;
}

void LightmapBakeEditorPlugin::_finish(int p_code, const String &p_message) {
	set_process(false);
	if (p_code == 0) {
		print_line(vformat("%s PASS: %s", LOG_PREFIX, p_message));
	} else {
		print_error(vformat("%s FAIL (exit %d): %s", LOG_PREFIX, p_code, p_message));
	}
	get_tree()->quit(p_code);
}

void LightmapBakeEditorPlugin::_bake() {
	Node *scene = EditorNode::get_singleton()->get_edited_scene();
	LightmapGI *lightmap = _find_lightmap(scene);
	if (!lightmap) {
		_finish(4, vformat("%s has no LightmapGI node", scene->get_scene_file_path()));
		return;
	}
	const String data_path = scene->get_scene_file_path().get_basename() + ".lmbake";
	const uint64_t started = OS::get_singleton()->get_ticks_msec();
	const LightmapGI::BakeError err = lightmap->bake(lightmap == scene ? lightmap : lightmap->get_parent(), data_path);
	if (err != LightmapGI::BAKE_ERROR_OK) {
		_finish(5, vformat("LightmapGI bake error %d for %s", int(err), data_path));
		return;
	}
	_finish(0, vformat("%s in %.1f s", data_path, (OS::get_singleton()->get_ticks_msec() - started) / 1000.0));
}

void LightmapBakeEditorPlugin::_notification(int p_what) {
	if (p_what != NOTIFICATION_PROCESS) {
		return;
	}
	if (++waited_frames > MAX_WAIT_FRAMES) {
		_finish(4, "no scene was opened; pass its res:// path before `--`");
		return;
	}
	const EditorFileSystem *file_system = EditorFileSystem::get_singleton();
	if (file_system->doing_first_scan() || file_system->is_scanning() || !EditorNode::get_singleton()->get_edited_scene()) {
		settled_frames = 0;
		return;
	}
	if (++settled_frames == SETTLE_FRAMES) {
		_bake();
	}
}

LightmapBakeEditorPlugin::LightmapBakeEditorPlugin() {
	for (const String &arg : OS::get_singleton()->get_cmdline_user_args()) {
		if (arg == BAKE_ARG) {
			set_process(true);
		}
	}
}
