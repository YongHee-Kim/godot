/**************************************************************************/
/*  register_types.cpp                                                    */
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

#include "register_types.h"

#include "app/sanchaek_config.h"
#include "app/sanchaek_scene_tree.h"
#include "homes/home_doors_3d.h"
#include "player/review_camera_3d.h"
#include "rendering/mirror_3d.h"
#include "rendering/room_probe_3d.h"
#include "rendering/window_glass_3d.h"
#include "rendering/zone_visibility_3d.h"
#include "review/colour_cycler.h"
#include "review/review_harness.h"
#include "review/speed_test.h"

#include "core/object/class_db.h"

#ifdef TOOLS_ENABLED
#include "editor/lightmap_bake_editor_plugin.h"
#endif

void initialize_sanchaek_module(ModuleInitializationLevel p_level) {
#ifdef TOOLS_ENABLED
	if (p_level == MODULE_INITIALIZATION_LEVEL_EDITOR) {
		EditorPlugins::add_by_type<LightmapBakeEditorPlugin>();
	}
#endif
	if (p_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}

	ReviewCamera3D::define_settings();

	GDREGISTER_CLASS(SanChaekConfig);
	GDREGISTER_CLASS(ReviewCamera3D);
	GDREGISTER_CLASS(SanChaekSceneTree);
	GDREGISTER_CLASS(HomeDoors3D);
	GDREGISTER_CLASS(ZoneVisibility3D);
	GDREGISTER_CLASS(Mirror3D);
	GDREGISTER_CLASS(WindowGlass3D);
	GDREGISTER_CLASS(RoomProbe3D);
	GDREGISTER_CLASS(SpeedTest);
	GDREGISTER_CLASS(ColourCycler);
	GDREGISTER_INTERNAL_CLASS(ReviewHarness);
}

void uninitialize_sanchaek_module(ModuleInitializationLevel p_level) {
	if (p_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
}
