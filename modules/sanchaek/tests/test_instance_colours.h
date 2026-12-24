/**************************************************************************/
/*  test_instance_colours.h                                               */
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

#include "core/io/resource_loader.h"
#include "core/io/resource_saver.h"
#include "scene/3d/mesh_instance_3d.h"
#include "scene/main/scene_tree.h"
#include "scene/main/window.h"
#include "scene/resources/3d/primitive_meshes.h"
#include "scene/resources/material.h"
#include "scene/resources/packed_scene.h"
#include "tests/test_macros.h"
#include "tests/test_utils.h"

namespace TestSanChaekInstanceColours {

// A model with two meshes, such as a lamp and its shade, whose shader has one colour value per object.
inline Ref<PackedScene> make_model(const String &p_path) {
	Ref<Shader> shader;
	shader.instantiate();
	shader->set_code("shader_type spatial;\ninstance uniform vec4 paint = vec4(0.0);\nvoid fragment() { ALBEDO = paint.rgb; }\n");
	Ref<ShaderMaterial> material;
	material.instantiate();
	material->set_shader(shader);
	Ref<BoxMesh> box;
	box.instantiate();
	box->set_material(material);

	Node3D *model = memnew(Node3D);
	model->set_name("Model");
	for (const char *name : { "body", "shade" }) {
		MeshInstance3D *mesh = memnew(MeshInstance3D);
		mesh->set_name(name);
		mesh->set_mesh(box);
		model->add_child(mesh);
		mesh->set_owner(model);
	}
	Ref<PackedScene> packed;
	packed.instantiate();
	CHECK(packed->pack(model) == OK);
	CHECK(ResourceSaver::save(packed, p_path) == OK);
	memdelete(model);
	return ResourceLoader::load(p_path);
}

inline Variant paint_of(Node *p_scene, const char *p_mesh) {
	MeshInstance3D *mesh = Object::cast_to<MeshInstance3D>(p_scene->get_node(NodePath(String("Lamp/") + p_mesh)));
	return mesh->get_instance_shader_parameter("paint");
}

// Saves a scene with one recoloured model, and returns what it holds when it is opened again.
inline Node *save_and_reload(const Ref<PackedScene> &p_model, bool p_editable, const String &p_path) {
	Node3D *scene = memnew(Node3D);
	scene->set_name("Room");
	Node *lamp = p_model->instantiate(PackedScene::GEN_EDIT_STATE_INSTANCE);
	lamp->set_name("Lamp");
	scene->add_child(lamp);
	lamp->set_owner(scene);
	scene->set_editable_instance(lamp, p_editable);
	SceneTree::get_singleton()->get_root()->add_child(scene); // The properties appear once the materials are known.
	Object::cast_to<MeshInstance3D>(lamp->get_node(NodePath("body")))->set_instance_shader_parameter("paint", Color(0.1, 0.2, 0, 0));
	Object::cast_to<MeshInstance3D>(lamp->get_node(NodePath("shade")))->set_instance_shader_parameter("paint", Color(0.3, 0, 0, 0));

	Ref<PackedScene> packed;
	packed.instantiate();
	CHECK(packed->pack(scene) == OK);
	CHECK(ResourceSaver::save(packed, p_path) == OK);
	SceneTree::get_singleton()->get_root()->remove_child(scene);
	memdelete(scene);
	Ref<PackedScene> loaded = ResourceLoader::load(p_path, "", ResourceFormatLoader::CACHE_MODE_IGNORE);
	return loaded->instantiate();
}

TEST_CASE("[SceneTree][sanchaek] The colours of an object survive saving the scene, on every mesh of its model") {
	const Ref<PackedScene> model = make_model(TestUtils::get_temp_path("sanchaek_two_meshes.tscn"));

	Node *kept = save_and_reload(model, true, TestUtils::get_temp_path("sanchaek_editable.tscn"));
	CHECK(paint_of(kept, "body") == Variant(Color(0.1, 0.2, 0, 0)));
	CHECK(paint_of(kept, "shade") == Variant(Color(0.3, 0, 0, 0)));
	memdelete(kept);

	// Without `[editable]` Godot drops them, so every generated scene must have that line for a recoloured model.
	Node *lost = save_and_reload(model, false, TestUtils::get_temp_path("sanchaek_not_editable.tscn"));
	CHECK(paint_of(lost, "body").get_type() == Variant::NIL);
	CHECK(paint_of(lost, "shade").get_type() == Variant::NIL);
	memdelete(lost);
}

} // namespace TestSanChaekInstanceColours
