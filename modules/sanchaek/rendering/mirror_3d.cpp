/**************************************************************************/
/*  mirror_3d.cpp                                                         */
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

#include "mirror_3d.h"

#include "graphics_options.h"

#include "core/config/engine.h"
#include "core/object/class_db.h"
#include "scene/3d/camera_3d.h"
#include "scene/main/viewport.h"
#include "scene/main/window.h"
#include "scene/resources/3d/world_3d.h"
#include "servers/rendering/rendering_server.h"

namespace {

// Pixels that `p_viewport` draws its 3D world at.
Size2 _screen_size(Viewport *p_viewport) {
	const Window *window = Object::cast_to<Window>(p_viewport);
	const SubViewport *sub_viewport = Object::cast_to<SubViewport>(p_viewport);
	const Size2 pixels = window != nullptr ? Size2(window->get_size()) : (sub_viewport != nullptr ? Size2(sub_viewport->get_size()) : p_viewport->get_visible_rect().size);
	return pixels * p_viewport->get_scaling_3d_scale();
}

// Cuts away the part of a polygon, in clip space, where `p_axis` is beyond `p_sign` times w.
void _clip(LocalVector<Vector4> &r_polygon, int p_axis, real_t p_sign) {
	LocalVector<Vector4> kept;
	for (uint32_t i = 0; i < r_polygon.size(); i++) {
		const Vector4 &a = r_polygon[i];
		const Vector4 &b = r_polygon[(i + 1) % r_polygon.size()];
		const real_t in_a = a.w - p_sign * a[p_axis];
		const real_t in_b = b.w - p_sign * b[p_axis];
		if (in_a >= 0) {
			kept.push_back(a);
		}
		if ((in_a >= 0) != (in_b >= 0)) {
			kept.push_back(a + (b - a) * (in_a / (in_a - in_b)));
		}
	}
	r_polygon = kept;
}

int _side(real_t p_pixels, int p_previous) {
	const int needed = MAX(1, int(Math::ceil(p_pixels)));
	const int stepped = Math::division_round_up(needed, Mirror3D::SIZE_STEP) * Mirror3D::SIZE_STEP;
	return (p_previous >= needed && p_previous <= stepped + Mirror3D::SIZE_STEP) ? p_previous : stepped;
}

} // namespace

bool Mirror3D::solve(const Transform3D &p_plane, const Rect2 &p_glass, const Transform3D &p_eye, const Projection &p_projection, const Size2 &p_screen, real_t p_far, float p_resolution, const Size2i &p_previous_size, View &r_view) {
	const Vector3 normal = p_plane.basis.get_column(2);
	if (normal.dot(p_eye.origin - p_plane.origin) < MIN_DISTANCE || p_screen.x < 1 || p_screen.y < 1 || p_projection.is_orthogonal()) {
		return false;
	}

	// The part of the screen where the glass is.
	const Transform3D to_eye = p_eye.affine_inverse() * p_plane;
	LocalVector<Vector4> polygon;
	for (int i = 0; i < 4; i++) {
		const Vector2 corner = p_glass.position + p_glass.size * Vector2(i == 1 || i == 2, i >= 2);
		const Vector3 v = to_eye.xform(Vector3(corner.x, corner.y, 0));
		polygon.push_back(p_projection.xform(Vector4(v.x, v.y, v.z, 1)));
	}
	for (int axis = 0; axis < 3; axis++) {
		_clip(polygon, axis, -1);
		_clip(polygon, axis, 1);
	}
	if (polygon.size() < 3) {
		return false;
	}
	Rect2 window;
	for (uint32_t i = 0; i < polygon.size(); i++) {
		const Vector4 &v = polygon[i];
		const Vector2 pixel = Vector2(0.5 + 0.5 * v.x / v.w, 0.5 - 0.5 * v.y / v.w) * p_screen;
		if (i == 0) {
			window.position = pixel;
		} else {
			window.expand_to(pixel);
		}
	}
	const Vector2 end = window.get_end().ceil() + Vector2(EDGE_PIXELS, EDGE_PIXELS);
	window.position = window.position.floor() - Vector2(EDGE_PIXELS, EDGE_PIXELS); // Whole pixels: reflection and screen line up.
	r_view.size.x = _side((end.x - window.position.x) * p_resolution, p_previous_size.x);
	r_view.size.y = _side((end.y - window.position.y) * p_resolution, p_previous_size.y);
	window.size = Vector2(r_view.size) / p_resolution;
	r_view.window = window;

	// A mirrored camera would turn every triangle inside out. So its X axis is turned round, which makes it an
	// ordinary camera, and the picture is turned round again when the glass is drawn.
	const Basis turn = Basis::from_scale(Vector3(-1, 1, 1));
	const Basis flip = p_plane.basis * Basis::from_scale(Vector3(1, 1, -1)) * p_plane.basis.transposed();
	r_view.camera.basis = (flip * p_eye.basis * turn).orthonormalized();
	r_view.camera.origin = p_plane.origin + flip.xform(p_eye.origin - p_plane.origin);

	// The viewer's lens, narrowed to the window (whose left and right have changed places).
	const real_t left = 1 - 2 * window.get_end().x / p_screen.x;
	const real_t right = 1 - 2 * window.position.x / p_screen.x;
	const real_t top = 1 - 2 * window.position.y / p_screen.y;
	const real_t bottom = 1 - 2 * window.get_end().y / p_screen.y;
	const Vector2 half((right - left) / 2, (top - bottom) / 2);
	const Vector2 centre((right + left) / 2, (top + bottom) / 2);
	const Vector2 scale = Vector2(p_projection.columns[0][0], p_projection.columns[1][1]) / half;
	const Vector2 shift = (Vector2(-p_projection.columns[2][0], p_projection.columns[2][1]) + centre) / half;

	// The near plane goes onto the glass (E. Lengyel, "Oblique View Frustum Depth Projection and Clipping"): a point
	// is kept if `keep` is positive there. The depth range still reaches the far corner of the view.
	const Vector3 keep_normal = r_view.camera.basis.xform_inv(normal);
	const real_t keep_distance = normal.dot(r_view.camera.origin - p_plane.origin) - CLIP_GAP;
	const Vector3 corner(p_far * ((keep_normal.x < 0 ? -1 : 1) + shift.x) / scale.x, p_far * ((keep_normal.y < 0 ? -1 : 1) + shift.y) / scale.y, -p_far);
	const real_t reach = keep_normal.dot(corner) + keep_distance;
	if (reach <= 0) {
		return false;
	}

	const real_t depth = 2 * p_far / reach; // -1 on the glass, 1 in that corner.
	Projection projection;
	projection.columns[0] = Vector4(scale.x, 0, keep_normal.x * depth, 0);
	projection.columns[1] = Vector4(0, scale.y, keep_normal.y * depth, 0);
	projection.columns[2] = Vector4(shift.x, shift.y, keep_normal.z * depth + 1, -1);
	projection.columns[3] = Vector4(0, 0, keep_distance * depth, 0);
	r_view.projection = projection;
	return true;
}

Viewport *Mirror3D::_get_viewer() const {
	Viewport *chosen = ObjectDB::get_instance<Viewport>(viewer);
	return chosen != nullptr ? chosen : get_viewport();
}

bool Mirror3D::_find_view(View &r_view) const {
	if (!_is_wanted() || Engine::get_singleton()->is_editor_hint() || !is_visible_in_tree() || get_mesh().is_null()) {
		return false;
	}
	Viewport *viewport_seen = _get_viewer();
	const Camera3D *eye = viewport_seen->get_camera_3d();
	if (eye == nullptr || !eye->is_inside_tree() || (eye->get_cull_mask() & get_layer_mask()) == 0) {
		return false;
	}

	const Size2 screen = _screen_size(viewport_seen);
	const bool keep_width = eye->get_keep_aspect_mode() == Camera3D::KEEP_WIDTH;
	Projection projection;
	if (eye->get_projection() == Camera3D::PROJECTION_PERSPECTIVE) {
		projection.set_perspective(eye->get_fov(), screen.aspect(), eye->get_near(), eye->get_far(), keep_width);
	} else if (eye->get_projection() == Camera3D::PROJECTION_FRUSTUM) {
		projection.set_frustum(eye->get_size(), screen.aspect(), eye->get_frustum_offset(), eye->get_near(), eye->get_far(), keep_width);
	} else {
		return false;
	}

	// The glass without its scale, in metres.
	const Transform3D global = get_global_transform();
	const AABB box = get_mesh()->get_aabb();
	const Vector3 x = global.basis.get_column(0);
	const Vector3 y = global.basis.get_column(1);
	const Vector2 metres(x.length(), y.length());
	Transform3D plane;
	plane.basis = Basis(x, y, x.cross(y)).orthonormalized();
	plane.origin = global.xform(Vector3(0, 0, box.get_end().z));
	const Rect2 rect(Vector2(box.position.x, box.position.y) * metres, Vector2(box.size.x, box.size.y) * metres);
	const Vector3 local = plane.xform_inv(eye->get_camera_transform().origin);
	const Vector2 nearest = Vector2(local.x, local.y).clamp(rect.position, rect.get_end());
	r_view.share = _get_share(local.distance_to(Vector3(nearest.x, nearest.y, 0)));
	if (r_view.share <= 0) {
		return false;
	}
	return solve(plane, rect, eye->get_camera_transform().orthonormalized(), projection, screen, eye->get_far(), GraphicsOptions::current.mirror_resolution, size, r_view);
}

bool Mirror3D::_is_wanted() const {
	return GraphicsOptions::current.mirror_reflections;
}

float Mirror3D::_get_share(real_t p_distance) const {
	return 1;
}

bool Mirror3D::_own_glass() {
	if (glass.is_null()) {
		const Ref<ShaderMaterial> material = get_mesh().is_valid() ? get_active_material(0) : Ref<Material>();
		if (material.is_null()) {
			return false; // See get_configuration_warnings().
		}
		glass = material->duplicate(); // Each mirror has its own picture.
		RenderingServer::get_singleton()->instance_set_surface_override_material(get_instance(), 0, glass->get_rid());
	}
	return true;
}

void Mirror3D::_update() {
	View view;
	if (!out_of_sight && _find_view(view)) {
		_draw(view);
	} else if (!_is_wanted()) {
		_free();
	} else {
		_stop();
	}
}

void Mirror3D::_draw(const View &p_view) {
	RenderingServer *rs = RenderingServer::get_singleton();
	if (!_own_glass()) {
		return;
	}
	if (viewport.is_null()) {
		viewport = rs->viewport_create();
		rs->viewport_set_disable_2d(viewport, true);
		rs->viewport_set_update_mode(viewport, RSE::VIEWPORT_UPDATE_ALWAYS);
		rs->viewport_set_use_hdr_2d(viewport, true); // Lamps brighter than white must still glow in the mirror.
		rs->viewport_set_mesh_lod_threshold(viewport, 0); // Its projection is unusual; full detail is always right.
		rs->viewport_set_measure_render_time(viewport, measured);
		camera = rs->camera_create();
		environment.instantiate();
		rs->camera_set_environment(camera, environment->get_rid());
		rs->viewport_attach_camera(viewport, camera);
	}

	Viewport *eye_viewport = _get_viewer();
	const Camera3D *eye = eye_viewport->get_camera_3d();
	if (!reflecting || drawn_for != eye_viewport->get_instance_id()) {
		_stop();
		_follow(eye_viewport);
	}
	if (size != p_view.size) {
		size = p_view.size;
		rs->viewport_set_size(viewport, size.x, size.y);
	}

	Ref<World3D> world = get_world_3d();
	_copy_environment(eye->get_environment().is_valid() ? eye->get_environment() : (world->get_environment().is_valid() ? world->get_environment() : world->get_fallback_environment()));
	TypedArray<Projection> projections;
	projections.push_back(p_view.projection);
	rs->camera_set_transform(camera, p_view.camera);
	rs->camera_set_xr_projections(camera, projections); // One view: the only way to give a camera any matrix.
	rs->camera_set_cull_mask(camera, eye->get_cull_mask());

	// From SCREEN_UV to the texture, turned round left to right.
	const Vector2 scale = _screen_size(eye_viewport) / p_view.window.size;
	const Vector2 offset = p_view.window.position / p_view.window.size;
	const RID material = glass->get_rid();
	rs->material_set_param(material, "reflection_window", Vector4(-scale.x, scale.y, 1 + offset.x, -offset.y));
	rs->material_set_param(material, "viewer_position", eye->get_camera_transform().origin);
	rs->material_set_param(material, "reflection_share", p_view.share);
	if (!reflecting) {
		rs->material_set_param(material, "reflection", rs->viewport_get_texture(viewport));
		rs->material_set_param(material, "reflecting", true);
		reflecting = true;
	}
}

// Takes over the settings of the viewer's viewport. As its child, the reflection is drawn before it.
void Mirror3D::_follow(Viewport *p_viewer) {
	RenderingServer *rs = RenderingServer::get_singleton();
	rs->viewport_set_parent_viewport(viewport, p_viewer->get_viewport_rid());
	rs->viewport_set_scenario(viewport, get_world_3d()->get_scenario());
	rs->viewport_set_msaa_3d(viewport, RSE::ViewportMSAA(p_viewer->get_msaa_3d()));
	rs->viewport_set_anisotropic_filtering_level(viewport, RSE::ViewportAnisotropicFiltering(p_viewer->get_anisotropic_filtering_level()));
	rs->viewport_set_texture_mipmap_bias(viewport, p_viewer->get_texture_mipmap_bias());
	rs->viewport_set_positional_shadow_atlas_size(viewport, p_viewer->get_positional_shadow_atlas_size(), p_viewer->get_positional_shadow_atlas_16_bits());
	static const int subdivisions[] = { 0, 1, 4, 16, 64, 256, 1024 }; // By Viewport::PositionalShadowAtlasQuadrantSubdiv.
	for (int i = 0; i < 4; i++) {
		rs->viewport_set_positional_shadow_atlas_quadrant_subdivision(viewport, i, subdivisions[p_viewer->get_positional_shadow_atlas_quadrant_subdiv(i)]);
	}
	rs->viewport_set_active(viewport, true);
	drawn_for = p_viewer->get_instance_id();
}

// The viewer's sky, ambient light and fog. Glow, tonemapping, exposure and colour adjustments are left out: they are
// applied to the viewer's whole picture, mirror included. So is SSAO, which this renderer applies after drawing.
void Mirror3D::_copy_environment(const Ref<Environment> &p_from) {
	if (p_from.is_null()) {
		return;
	}
	environment->set_background(p_from->get_background());
	environment->set_sky(p_from->get_sky());
	environment->set_sky_custom_fov(p_from->get_sky_custom_fov());
	environment->set_sky_rotation(p_from->get_sky_rotation());
	environment->set_bg_color(p_from->get_bg_color());
	environment->set_bg_energy_multiplier(p_from->get_bg_energy_multiplier());
	environment->set_ambient_source(p_from->get_ambient_source());
	environment->set_ambient_light_color(p_from->get_ambient_light_color());
	environment->set_ambient_light_energy(p_from->get_ambient_light_energy());
	environment->set_ambient_light_sky_contribution(p_from->get_ambient_light_sky_contribution());
	environment->set_reflection_source(p_from->get_reflection_source());
	environment->set_fog_enabled(p_from->is_fog_enabled());
	environment->set_fog_mode(p_from->get_fog_mode());
	environment->set_fog_light_color(p_from->get_fog_light_color());
	environment->set_fog_light_energy(p_from->get_fog_light_energy());
	environment->set_fog_sun_scatter(p_from->get_fog_sun_scatter());
	environment->set_fog_density(p_from->get_fog_density());
	environment->set_fog_height(p_from->get_fog_height());
	environment->set_fog_height_density(p_from->get_fog_height_density());
	environment->set_fog_aerial_perspective(p_from->get_fog_aerial_perspective());
	environment->set_fog_sky_affect(p_from->get_fog_sky_affect());
	environment->set_fog_depth_curve(p_from->get_fog_depth_curve());
	environment->set_fog_depth_begin(p_from->get_fog_depth_begin());
	environment->set_fog_depth_end(p_from->get_fog_depth_end());
}

void Mirror3D::_stop() {
	if (!reflecting) {
		return;
	}
	RenderingServer *rs = RenderingServer::get_singleton();
	rs->viewport_set_active(viewport, false);
	rs->material_set_param(glass->get_rid(), "reflecting", false);
	reflecting = false;
}

void Mirror3D::_free() {
	_stop();
	if (viewport.is_valid()) {
		RenderingServer *rs = RenderingServer::get_singleton();
		rs->material_set_param(glass->get_rid(), "reflection", Variant());
		rs->free_rid(viewport);
		rs->free_rid(camera);
		viewport = RID();
		camera = RID();
		environment.unref();
		size = Size2i();
	}
}

void Mirror3D::_notification(int p_what) {
	switch (p_what) {
		case NOTIFICATION_ENTER_TREE: {
			set_process_internal(!Engine::get_singleton()->is_editor_hint());
		} break;
		case NOTIFICATION_INTERNAL_PROCESS: {
			_update();
		} break;
		case NOTIFICATION_EXIT_TREE: {
			_free();
		} break;
	}
}

void Mirror3D::set_viewer(Viewport *p_viewer) {
	viewer = p_viewer != nullptr ? p_viewer->get_instance_id() : ObjectID();
}

void Mirror3D::set_out_of_sight(bool p_out_of_sight) {
	out_of_sight = p_out_of_sight;
}

bool Mirror3D::can_be_seen() const {
	View view;
	return is_inside_tree() && _find_view(view);
}

bool Mirror3D::is_reflecting() const {
	return reflecting;
}

void Mirror3D::set_measure_render_time(bool p_measure) {
	measured = p_measure;
	if (viewport.is_valid()) {
		RenderingServer::get_singleton()->viewport_set_measure_render_time(viewport, measured);
	}
}

double Mirror3D::get_render_time_cpu() const {
	return reflecting ? RenderingServer::get_singleton()->viewport_get_measured_render_time_cpu(viewport) : 0.0;
}

double Mirror3D::get_render_time_gpu() const {
	return reflecting ? RenderingServer::get_singleton()->viewport_get_measured_render_time_gpu(viewport) : 0.0;
}

void Mirror3D::collect(Node *p_scene, LocalVector<Mirror3D *> &r_mirrors) {
	Mirror3D *mirror = Object::cast_to<Mirror3D>(p_scene);
	if (mirror != nullptr && mirror->is_visible_in_tree()) {
		r_mirrors.push_back(mirror);
	}
	for (int i = 0; i < p_scene->get_child_count(); i++) {
		collect(p_scene->get_child(i), r_mirrors);
	}
}

PackedStringArray Mirror3D::get_configuration_warnings() const {
	PackedStringArray warnings = MeshInstance3D::get_configuration_warnings();
	if (get_mesh().is_null()) {
		warnings.push_back("A mirror needs a flat mesh that faces +Z, such as a QuadMesh.");
	} else if (get_mesh()->get_aabb().size.z > 0.001) {
		warnings.push_back("The mesh of a mirror must be flat and face +Z.");
	} else {
		const Ref<ShaderMaterial> material = get_active_material(0);
		if (material.is_null()) {
			warnings.push_back("A mirror needs a material with the mirror glass shader.");
		}
	}
	return warnings;
}

void Mirror3D::_bind_methods() {
	ClassDB::bind_method(D_METHOD("can_be_seen"), &Mirror3D::can_be_seen);
	ClassDB::bind_method(D_METHOD("is_reflecting"), &Mirror3D::is_reflecting);
}

Mirror3D::Mirror3D() {
	set_process_priority(1100); // After the cameras have moved and ZoneVisibility3D has hidden rooms.
	set_gi_mode(GI_MODE_DISABLED);
	set_cast_shadows_setting(SHADOW_CASTING_SETTING_OFF);
}

Mirror3D::~Mirror3D() {
	_free();
}
