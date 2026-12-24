/**************************************************************************/
/*  mirror_3d.h                                                           */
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

#include "scene/3d/mesh_instance_3d.h"
#include "scene/resources/environment.h"
#include "scene/resources/material.h"

class Camera3D;
class Viewport;

// A flat mirror that shows the room from wherever the viewer stands (G01-F14-T01).
//
// The mesh is the glass: flat, in its own XY plane, facing +Z, of any outline. Every frame in which the viewer can
// see it, the world is drawn once more by a camera on the other side of the glass, just before the viewer's own
// picture and into a texture that covers only the part of the screen where the glass is. One pixel of the
// reflection is one pixel of the screen, so nothing is stretched or blurred. The camera's near plane lies on the
// glass, which cuts away the wall behind the mirror.
//
// The material draws the texture (`mirror_glass.gdshader`). It must have the parameters `reflecting`, `reflection`,
// `reflection_window` and `viewer_position`. Any other camera, such as that of a second mirror, is not at
// `viewer_position` and sees plain glass. So does everybody in the editor, with an orthogonal camera, and when
// `GraphicsOptions::mirror_reflections` is off.
class Mirror3D : public MeshInstance3D {
	GDCLASS(Mirror3D, MeshInstance3D);

public:
	static constexpr real_t CLIP_GAP = 0.0002; // Metres in front of the glass where the reflected room begins.
	static constexpr real_t MIN_DISTANCE = 0.01; // Metres from the glass within which a viewer sees no reflection.
	static constexpr int SIZE_STEP = 128; // Texture sides grow and shrink in steps, so they rarely change.
	static constexpr int EDGE_PIXELS = 2; // Drawn around the glass, for smooth edges.

	struct View {
		Transform3D camera;
		Projection projection;
		Rect2 window; // The part of the viewer's picture that the reflection covers, in pixels from the top left.
		Size2i size; // Of the reflection's texture.
		float share = 1; // See _get_share().
	};

	// The camera that draws the reflection, or false if the viewer can't see the glass.
	// `p_plane` is the glass's plane: rigid, its Z axis pointing out of the mirror; `p_glass` is the glass in its XY.
	static bool solve(const Transform3D &p_plane, const Rect2 &p_glass, const Transform3D &p_eye, const Projection &p_projection, const Size2 &p_screen, real_t p_far, float p_resolution, const Size2i &p_previous_size, View &r_view);

private:
	RID viewport;
	RID camera;
	Ref<Environment> environment;
	Size2i size;
	ObjectID viewer; // Set by set_viewer(); otherwise the viewport the mirror is in.
	ObjectID drawn_for; // The viewport whose settings the reflection has.
	bool reflecting = false;
	bool out_of_sight = false;
	bool measured = false;

	Viewport *_get_viewer() const;
	bool _find_view(View &r_view) const;
	void _draw(const View &p_view);
	void _stop();
	void _free();
	void _follow(Viewport *p_viewer);
	void _copy_environment(const Ref<Environment> &p_from);

protected:
	Ref<ShaderMaterial> glass; // This node's own copy of its material.

	bool _own_glass();
	virtual void _update();
	// What WindowGlass3D does differently: which option rules, and how much of the reflection a viewer at this distance
	// from the glass gets to see. Without a share nothing is drawn. The material gets it as `reflection_share`.
	virtual bool _is_wanted() const;
	virtual float _get_share(real_t p_distance) const;

	void _notification(int p_what);
	static void _bind_methods();

public:
	// Whose picture the reflection is for. Null: the viewport the mirror is in.
	void set_viewer(Viewport *p_viewer);
	// Set by ZoneVisibility3D while it hides the mirror.
	void set_out_of_sight(bool p_out_of_sight);

	// Whether the viewer can see the glass now, and whether it reflected in the last frame.
	bool can_be_seen() const;
	bool is_reflecting() const;

	// Milliseconds spent on the reflection. Zero unless measuring was asked for.
	void set_measure_render_time(bool p_measure);
	double get_render_time_cpu() const;
	double get_render_time_gpu() const;

	// All that aren't hidden in the scene.
	static void collect(Node *p_scene, LocalVector<Mirror3D *> &r_mirrors);

	PackedStringArray get_configuration_warnings() const override;

	Mirror3D();
	~Mirror3D();
};
