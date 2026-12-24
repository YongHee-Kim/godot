/**************************************************************************/
/*  window_glass_3d.h                                                     */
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

#include "mirror_3d.h"

// A window pane that reflects a little of the room, seen from inside (G01-F14-T03).
//
// The mesh follows the same rules as a mirror's: flat, in its own XY plane, facing +Z, into the room. One pane may
// cover several windows in one wall. From afar it shows the picture that the room's WindowProbe3D took. When the viewer
// comes closer than `GraphicsOptions::window_exact_distance`, it fades to an exact reflection, drawn as a mirror's.
//
// The material (`window_glass.gdshader`) needs the parameters of a mirror's, `reflection_share` and `strength`.
class WindowGlass3D : public Mirror3D {
	GDCLASS(WindowGlass3D, Mirror3D);

public:
	static constexpr uint32_t LAYER = 1 << 1; // Only panes are on it, so only they show what window probes took.
	static constexpr float FULL_SHARE = 0.7; // Of the exact distance: from here on the reflection is all exact.

private:
	bool clear = false;
	float strength = -1; // As the material has it.

protected:
	virtual void _update() override;
	virtual bool _is_wanted() const override;
	virtual float _get_share(real_t p_distance) const override;

	static void _bind_methods() {}

public:
	static float share_at(real_t p_distance, real_t p_exact_distance);

	WindowGlass3D();
};
