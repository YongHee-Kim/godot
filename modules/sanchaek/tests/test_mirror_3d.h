/**************************************************************************/
/*  test_mirror_3d.h                                                      */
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

#include "../rendering/graphics_options.h"
#include "../rendering/mirror_3d.h"
#include "../rendering/zone_visibility_3d.h"

#include "core/math/random_pcg.h"
#include "core/object/class_db.h"
#include "scene/3d/camera_3d.h"
#include "scene/main/scene_tree.h"
#include "scene/main/window.h"
#include "scene/resources/3d/primitive_meshes.h"
#include "scene/resources/shader.h"
#include "servers/rendering/renderer_scene_render.h"
#include "tests/test_macros.h"

namespace TestSanChaekMirror {

const Rect2 GLASS(-0.4, -0.8, 0.8, 1.6);
const Size2 SCREEN(1920, 1080);

// Where a camera draws a point, in pixels from the top left; `r_depth` is -1 on its near plane and 1 on its far one.
inline Vector2 draw(const Transform3D &p_camera, const Projection &p_projection, const Size2 &p_size, const Vector3 &p_point, real_t &r_depth) {
	const Vector3 v = p_camera.affine_inverse().xform(p_point);
	const Vector4 c = p_projection.xform(Vector4(v.x, v.y, v.z, 1));
	r_depth = c.z / c.w;
	return Vector2(0.5 + 0.5 * c.x / c.w, 0.5 - 0.5 * c.y / c.w) * p_size;
}

TEST_CASE("[sanchaek] Mirror3D draws a point where its reflection is on the glass") {
	RandomPCG random(7);
	int seen = 0;
	int judged = 0;
	for (int i = 0; i < 400; i++) {
		// A mirror anywhere, turned and leaning, and a viewer in front of it who looks roughly at it.
		Transform3D plane;
		plane.basis = Basis::from_euler(Vector3(random.random(-0.4, 0.4), random.random(-3.0, 3.0), random.random(-0.3, 0.3)));
		plane.origin = Vector3(random.random(-9.0, 9.0), 1.4, random.random(-9.0, 9.0));
		const Vector3 normal = plane.basis.get_column(2);
		const Vector3 eye_at = plane.xform(Vector3(random.random(-3.0, 3.0), random.random(-0.6, 0.6), random.random(0.05, 5.0)));
		const Vector3 aim = plane.xform(Vector3(random.random(-0.6, 0.6), random.random(-0.8, 0.8), 0));
		const Transform3D eye = Transform3D(Basis(), eye_at).looking_at(aim);
		Projection lens;
		if (i % 2 == 0) {
			lens.set_perspective(random.random(30.0, 80.0), SCREEN.aspect(), 0.05, 80.0);
		} else {
			lens.set_frustum(0.06, SCREEN.aspect(), Vector2(0.02, -0.01), 0.05, 80.0);
		}
		Mirror3D::View view;
		if (!Mirror3D::solve(plane, GLASS, eye, lens, SCREEN, 80.0, 1.0, Size2i(), view)) {
			continue;
		}
		seen++;
		CHECK(view.camera.basis.determinant() == doctest::Approx(1.0).epsilon(0.001)); // An ordinary camera.

		for (int k = 0; k < 10; k++) {
			const Vector2 on_glass = GLASS.position + GLASS.size * Vector2(random.randf(), random.randf());
			const Vector3 hit = plane.xform(Vector3(on_glass.x, on_glass.y, 0));
			real_t depth = 0;
			const Vector2 pixel = draw(eye, lens, SCREEN, hit, depth);
			if (Math::abs(depth) > 1 || !Rect2(Vector2(), SCREEN).has_point(pixel)) {
				continue; // This part of the glass is not in the picture.
			}
			CHECK(view.window.has_point(pixel));
			// Light travels from the point to the glass and leaves at the same angle.
			const Vector3 way = (hit - eye_at).normalized().bounce(normal);
			CHECK(way.dot(normal) > 0);
			const Vector3 point = hit + way * random.random(0.5, 20.0);
			const Vector2 drawn = draw(view.camera, view.projection, view.size, point, depth);
			const Vector2 turned = view.window.position + Vector2(view.size.x - drawn.x, drawn.y);
			CHECK(turned.distance_to(pixel) < 0.1);
			if (way.dot(normal) > 0.01) {
				CHECK(depth > -1);
				CHECK(depth < 1);
			}
			// The same line of sight meets things behind the glass first. They must be cut away.
			(void)draw(view.camera, view.projection, view.size, hit - way * 0.02 - normal * 0.001, depth);
			CHECK(depth < -1);
			judged++;
		}
	}
	CHECK(seen > 200);
	CHECK(judged > 1000);
}

TEST_CASE("[sanchaek] Mirror3D covers only the pixels of the glass and keeps its texture while it can") {
	const Transform3D plane; // At the origin, facing +Z.
	const Transform3D eye(Basis(), Vector3(0, 0, 4));
	Projection lens;
	lens.set_perspective(50, SCREEN.aspect(), 0.05, 80);
	Mirror3D::View view;
	REQUIRE(Mirror3D::solve(plane, GLASS, eye, lens, SCREEN, 80, 1.0, Size2i(), view));
	// 1.6 m at 4 m are 463 pixels.
	CHECK(view.window.size.y >= 463);
	CHECK(view.window.size.y <= 463 + 2 * Mirror3D::EDGE_PIXELS + 2 + Mirror3D::SIZE_STEP);
	CHECK(Vector2(view.size) == view.window.size); // Pixel for pixel.
	CHECK(view.window.position == view.window.position.floor());
	const Size2i before = view.size;

	Mirror3D::View half;
	REQUIRE(Mirror3D::solve(plane, GLASS, eye, lens, SCREEN, 80, 0.5, Size2i(), half));
	CHECK(half.size.y < before.y);
	CHECK(half.window.size.y >= 463);

	REQUIRE(Mirror3D::solve(plane, GLASS, Transform3D(Basis(), Vector3(0, 0, 4.4)), lens, SCREEN, 80, 1.0, before, view));
	CHECK(view.size == before);
	REQUIRE(Mirror3D::solve(plane, GLASS, Transform3D(Basis(), Vector3(0, 0, 14)), lens, SCREEN, 80, 1.0, before, view));
	CHECK(view.size.y < before.y);

	// From behind, in the plane of the glass, looking away, and with an orthogonal lens there is nothing to draw.
	CHECK_FALSE(Mirror3D::solve(plane, GLASS, Transform3D(Basis(), Vector3(0, 0, -4)), lens, SCREEN, 80, 1.0, Size2i(), view));
	CHECK_FALSE(Mirror3D::solve(plane, GLASS, Transform3D(Basis(), Vector3(2, 0, 0)), lens, SCREEN, 80, 1.0, Size2i(), view));
	CHECK_FALSE(Mirror3D::solve(plane, GLASS, Transform3D(Basis::from_euler(Vector3(0, Math::PI, 0)), Vector3(0, 0, 4)), lens, SCREEN, 80, 1.0, Size2i(), view));
	Projection flat;
	flat.set_orthogonal(2, SCREEN.aspect(), 0.05, 80);
	CHECK_FALSE(Mirror3D::solve(plane, GLASS, eye, flat, SCREEN, 80, 1.0, Size2i(), view));
}

TEST_CASE("[sanchaek] The shadows of a reflection are made for an ordinary lens that sees as much") {
	const Transform3D plane; // The glass is at z = 0 and faces +Z.
	Projection lens;
	lens.set_perspective(50, SCREEN.aspect(), 0.05, 80);
	RendererSceneRender::CameraData data;
	data.set_camera(Transform3D(), lens, false, false);
	CHECK(data.straight_projection == lens); // Everybody else keeps their lens.

	const Vector3 eyes[] = { Vector3(0.5, 0.3, 4), Vector3(-2, 1, 1.5), Vector3(3, 0, 0.4) };
	for (const Vector3 &from : eyes) {
		const Transform3D eye = Transform3D(Basis(), from).looking_at(Vector3());
		Mirror3D::View view;
		REQUIRE(Mirror3D::solve(plane, GLASS, eye, lens, SCREEN, 80, 1.0, Size2i(), view));
		data.set_camera(view.camera, view.projection, false, false);
		const Projection &straight = data.straight_projection;
		CHECK(straight.get_z_far() == doctest::Approx(80).epsilon(0.02));
		CHECK(straight.get_z_near() > 0);
		CHECK(straight.get_z_near() < from.length() + 0.01);
		// Whatever the reflection shows is inside.
		int shown = 0;
		RandomPCG random(7);
		for (int i = 0; i < 20000; i++) {
			const Vector3 point = view.camera.xform(Vector3(random.random(-4.0f, 4.0f), random.random(-4.0f, 4.0f), random.random(-12.0f, 0.0f)));
			const Vector3 local = view.camera.xform_inv(point);
			const auto inside = [&](const Projection &p_lens) {
				const Vector4 clip = p_lens.xform(Vector4(local.x, local.y, local.z, 1));
				return Math::abs(clip.x) < clip.w && Math::abs(clip.y) < clip.w && Math::abs(clip.z) < clip.w;
			};
			if (inside(view.projection)) {
				CHECK(inside(straight));
				shown++;
			}
		}
		CHECK(shown > 10);
	}
}

inline Mirror3D *make_mirror() {
	Ref<Shader> shader;
	shader.instantiate();
	shader->set_code("shader_type spatial;");
	Ref<ShaderMaterial> material;
	material.instantiate();
	material->set_shader(shader);
	Ref<QuadMesh> mesh;
	mesh.instantiate();
	mesh->set_size(Size2(0.8, 1.6));
	mesh->set_material(material);
	Mirror3D *mirror = memnew(Mirror3D);
	mirror->set_mesh(mesh);
	return mirror;
}

TEST_CASE("[SceneTree][sanchaek] Mirror3D reflects while it can be seen, unless the option is off") {
	CHECK(ClassDB::can_instantiate("Mirror3D"));
	Node3D *root = memnew(Node3D);
	Camera3D *camera = memnew(Camera3D);
	Mirror3D *mirror = make_mirror();
	root->add_child(camera);
	root->add_child(mirror);
	SceneTree::get_singleton()->get_root()->add_child(root);
	camera->make_current();
	CHECK(mirror->get_configuration_warnings().is_empty());
	const auto draws = [&](const Vector3 &p_from, const Vector3 &p_at) {
		camera->look_at_from_position(p_from, p_at);
		mirror->notification(Node::NOTIFICATION_INTERNAL_PROCESS);
		return mirror->is_reflecting();
	};

	CHECK(draws(Vector3(1, 0, 3), Vector3()));
	CHECK_FALSE(draws(Vector3(1, 0, 3), Vector3(1, 0, 9))); // Looking away.
	CHECK_FALSE(draws(Vector3(1, 0, -3), Vector3())); // From behind.
	CHECK(draws(Vector3(1, 0, 3), Vector3()));
	mirror->hide();
	CHECK_FALSE(draws(Vector3(1, 0, 3), Vector3()));
	mirror->show();
	CHECK(draws(Vector3(1, 0, 3), Vector3()));

	GraphicsOptions::current.mirror_reflections = false;
	CHECK_FALSE(draws(Vector3(1, 0, 3), Vector3()));
	CHECK_FALSE(mirror->can_be_seen());
	GraphicsOptions::current = GraphicsOptions();
	CHECK(draws(Vector3(1, 0, 3), Vector3()));

	SceneTree::get_singleton()->get_root()->remove_child(root);
	CHECK_FALSE(mirror->is_reflecting());
	memdelete(root);
}

TEST_CASE("[SceneTree][sanchaek] ZoneVisibility3D shows what a visible mirror reflects") {
	// Rooms in a row along X: A sees B, B sees all, C sees B. A mirror hangs in B and faces the viewer in A.
	Dictionary zones;
	const char *names[] = { "a", "b", "c" };
	const char *seen[] = { "a,b", "a,b,c", "b,c" };
	for (int i = 0; i < 3; i++) {
		Dictionary zone;
		zone["box"] = AABB(Vector3(4.2 * i, 0, 0), Vector3(4, 3, 4));
		zone["visible"] = String(seen[i]).split(",");
		zones[names[i]] = zone;
	}
	Node3D *root = memnew(Node3D);
	Camera3D *camera = memnew(Camera3D);
	root->add_child(camera);
	Ref<BoxMesh> box;
	box.instantiate();
	MeshInstance3D *thing = memnew(MeshInstance3D); // In C.
	thing->set_mesh(box);
	thing->set_position(Vector3(10.4, 1, 2));
	root->add_child(thing);
	Mirror3D *mirror = make_mirror();
	mirror->set_transform(Transform3D(Basis::from_euler(Vector3(0, -Math::PI / 2, 0)), Vector3(8, 1.5, 2)));
	root->add_child(mirror);
	ZoneVisibility3D *visibility = memnew(ZoneVisibility3D);
	visibility->set_zones(zones);
	root->add_child(visibility);
	SceneTree::get_singleton()->get_root()->add_child(root);
	camera->make_current();
	const auto look = [&](const Vector3 &p_from, const Vector3 &p_at) {
		camera->look_at_from_position(p_from, p_at);
		visibility->notification(Node::NOTIFICATION_INTERNAL_PROCESS);
		mirror->notification(Node::NOTIFICATION_INTERNAL_PROCESS);
	};

	look(Vector3(2, 1.5, 2), Vector3(0, 1.5, 2)); // From A, away from the mirror.
	CHECK(visibility->is_geometry_hidden(thing));
	CHECK_FALSE(mirror->is_reflecting());
	look(Vector3(2, 1.5, 2), Vector3(8, 1.5, 2)); // At it.
	CHECK_FALSE(visibility->is_geometry_hidden(thing));
	CHECK(mirror->is_reflecting());
	look(Vector3(2, 1.5, 2), Vector3(0, 1.5, 2));
	CHECK(visibility->is_geometry_hidden(thing));

	// A mirror in a room out of sight is off, even when it lies in the direction of view.
	mirror->set_position(Vector3(11, 1.5, 2));
	visibility->refresh();
	look(Vector3(2, 1.5, 2), Vector3(8, 1.5, 2));
	CHECK(visibility->is_geometry_hidden(mirror));
	CHECK_FALSE(mirror->is_reflecting());
	ZoneVisibility3D::disable_all(root);
	mirror->notification(Node::NOTIFICATION_INTERNAL_PROCESS);
	CHECK(mirror->is_reflecting());

	SceneTree::get_singleton()->get_root()->remove_child(root);
	memdelete(root);
}

} // namespace TestSanChaekMirror
