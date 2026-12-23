/**************************************************************************/
/*  lightmap_bake_editor_plugin.h                                         */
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

#include "editor/plugins/editor_plugin.h"

class LightmapGI;

// Bakes the LightmapGI node of the scene opened on the command line, then quits the editor:
//
//   godot_console --editor --path game res://scene.tscn -- --sanchaek-bake
//
// The bake is the one the editor's "Bake Lightmaps" button runs, written next to the scene as
// `<scene>.lmbake` and `<scene>.exr`. Without the argument the plugin does nothing.
// Exit codes: 0 baked, 4 no scene or no LightmapGI, 5 the bake failed.
class LightmapBakeEditorPlugin : public EditorPlugin {
	GDCLASS(LightmapBakeEditorPlugin, EditorPlugin);

	static constexpr int SETTLE_FRAMES = 30; // Frames to wait after the scan, so meshes and materials are ready.
	static constexpr int MAX_WAIT_FRAMES = 20000;

	int settled_frames = 0;
	int waited_frames = 0;

	static LightmapGI *_find_lightmap(Node *p_node);
	void _bake();
	void _finish(int p_code, const String &p_message);

protected:
	void _notification(int p_what);

public:
	static constexpr const char *BAKE_ARG = "--sanchaek-bake";
	static constexpr const char *LOG_PREFIX = "SANCHAEK_BAKE";

	virtual String get_plugin_name() const override { return "SanChaekLightmapBake"; }

	LightmapBakeEditorPlugin();
};
