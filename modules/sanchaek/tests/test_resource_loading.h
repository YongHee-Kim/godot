/**************************************************************************/
/*  test_resource_loading.h                                               */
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

#include "core/io/file_access.h"
#include "core/io/resource.h"
#include "core/io/resource_loader.h"
#include "core/os/os.h"
#include "core/os/thread.h"
#include "tests/test_macros.h"
#include "tests/test_utils.h"

namespace TestSanChaekResourceLoading {

// A resource says that it has changed when it gets its path, at the end of its loading. The loader passes this on itself
// if another resource is loading it. Meanwhile, another thread uses the cache.
struct CacheUser {
	static inline Thread thread;
	static inline std::atomic<bool> done{ false };
	static inline bool done_in_time = false;
	static inline int calls = 0;

	static void use_cache(void *) {
		ResourceCache::has("res://nothing.sanchaek_test");
		done = true;
	}

	static void on_changed() {
		if (calls++ > 0) {
			return;
		}
		thread.start(&CacheUser::use_cache, nullptr);
		for (int i = 0; i < 1000 && !done; i++) {
			OS::get_singleton()->delay_usec(1000);
		}
		done_in_time = done;
	}
};

class TestLoader : public ResourceFormatLoader {
	GDSOFTCLASS(TestLoader, ResourceFormatLoader);

public:
	virtual Ref<Resource> load(const String &p_path, const String &p_original_path, Error *r_error, bool p_use_sub_threads, float *r_progress, CacheMode p_cache_mode) override {
		Ref<Resource> resource;
		resource.instantiate();
		resource->connect_changed(callable_mp_static(&CacheUser::on_changed));
		if (r_error != nullptr) {
			*r_error = OK;
		}
		return resource;
	}
	virtual void get_recognized_extensions(List<String> *p_extensions) const override { p_extensions->push_back("sanchaek_test"); }
	virtual bool handles_type(const String &p_type) const override { return p_type == "Resource"; }
	virtual String get_resource_type(const String &p_path) const override { return p_path.has_extension("sanchaek_test") ? "Resource" : ""; }
	virtual bool exists(const String &p_path) const override { return true; }
};

TEST_CASE("[SceneTree][sanchaek] A resource that has loaded in the background doesn't lock the cache while it says so") {
	Ref<TestLoader> loader;
	loader.instantiate();
	ResourceLoader::add_resource_format_loader(loader, true);
	const String path = TestUtils::get_temp_path("outer.tres");
	Ref<FileAccess> file = FileAccess::open(path, FileAccess::WRITE);
	REQUIRE(file.is_valid());
	file->store_string("[gd_resource type=\"Resource\" format=3]\n\n[ext_resource type=\"Resource\" path=\"res://inner.sanchaek_test\" id=\"1\"]\n\n[resource]\nmetadata/inner = ExtResource(\"1\")\n");
	file.unref();
	REQUIRE(ResourceLoader::load_threaded_request(path, "Resource") == OK);
	const Ref<Resource> resource = ResourceLoader::load_threaded_get(path);
	CHECK(resource.is_valid());
	CHECK(resource->get_path() == path);
	CHECK(Ref<Resource>(resource->get_meta("inner"))->get_path() == "res://inner.sanchaek_test");
	REQUIRE(CacheUser::calls > 0);
	CacheUser::thread.wait_to_finish();
	CHECK(CacheUser::done_in_time);
	ResourceLoader::remove_resource_format_loader(loader);
}

} // namespace TestSanChaekResourceLoading
