/**************************************************************************/
/*  audio_stream_mml.cpp                                                  */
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

#include "audio_stream_mml.h"

#include "core/config/project_settings.h"
#include "core/io/file_access.h"
#include "core/math/math_funcs.h"
#include "core/object/class_db.h"
#include "servers/audio/audio_server.h"

using namespace sanchaek_synth;

// --- Stream -----------------------------------------------------------------------------------

void AudioStreamMML::_parse() const {
	if (parsed) {
		return;
	}
	const CharString u = sheet.utf8();
	score = parse_mml(std::string(u.get_data(), u.length()));
	parsed = true;
}

void AudioStreamMML::set_sheet(const String &p_sheet) {
	sheet = p_sheet;
	parsed = false;
	emit_changed();
}

String AudioStreamMML::get_sheet() const {
	return sheet;
}

void AudioStreamMML::set_loop(bool p_loop) {
	loop = p_loop;
}

bool AudioStreamMML::has_loop() const {
	return loop;
}

void AudioStreamMML::set_variation(int p_variation) {
	variation = MAX(0, p_variation);
}

int AudioStreamMML::get_variation() const {
	return variation;
}

Ref<SynthInstrument> AudioStreamMML::find_instrument(const String &p_name) {
	const String path = String(GLOBAL_GET(FOLDER_SETTING)).path_join(p_name + ".tres");
	if (!p_name.is_valid_filename() || !ResourceLoader::exists(path)) {
		return Ref<SynthInstrument>();
	}
	return ResourceLoader::load(path, "SynthInstrument");
}

std::unique_ptr<Renderer> AudioStreamMML::make_renderer(float p_rate, uint32_t p_seed, double p_from) const {
	_parse();
	// The renderer copies the values, so changes in the Inspector never disturb a playing sound.
	LocalVector<Ref<SynthInstrument>> keep;
	auto find = [&](const std::string &p_name) -> const Instrument * {
		const bool mine = preview.is_valid() && (p_name == "preview" || p_name == "room_preview");
		Ref<SynthInstrument> i = mine ? preview : find_instrument(String::utf8(p_name.c_str()));
		if (i.is_null() || !i->is_ready()) {
			return nullptr;
		}
		keep.push_back(i);
		return &i->get_data();
	};
	std::unique_ptr<Renderer> r = std::make_unique<Renderer>(score, find, p_rate, p_seed, "", p_from);
	instruments = keep;
	return r;
}

PackedStringArray AudioStreamMML::get_mistakes() const {
	PackedStringArray r;
	const std::unique_ptr<Renderer> renderer = make_renderer(48000, 1);
	for (const Message &m : renderer->get_score().messages) {
		r.push_back(m.line ? vformat("%d:%d: %s", m.line, m.column, String::utf8(m.text.c_str())) : String::utf8(m.text.c_str()));
	}
	return r;
}

int AudioStreamMML::get_note_count() const {
	_parse();
	int n = 0;
	for (const Part &p : score.parts) {
		n += int(p.notes.size());
	}
	return n;
}

Ref<AudioStreamPlayback> AudioStreamMML::instantiate_playback() {
	Ref<AudioStreamPlaybackMML> p;
	p.instantiate();
	p->stream = Ref<AudioStreamMML>(this);
	p->rate = AudioServer::get_singleton()->get_mix_rate();
	return p;
}

double AudioStreamMML::get_length() const {
	_parse();
	return score.length;
}

double AudioStreamMML::get_bpm() const {
	_parse();
	return score.tempo.empty() ? 0 : score.tempo[0].bpm;
}

void AudioStreamMML::get_parameter_list(List<Parameter> *r_parameters) {
	r_parameters->push_back(Parameter(PropertyInfo(Variant::FLOAT, "expression", PROPERTY_HINT_RANGE, "-40,12,0.1,suffix:dB", PROPERTY_USAGE_EDITOR | PROPERTY_USAGE_STORAGE), 0.0));
}

void AudioStreamMML::_bind_methods() {
	ClassDB::bind_method(D_METHOD("set_sheet", "sheet"), &AudioStreamMML::set_sheet);
	ClassDB::bind_method(D_METHOD("get_sheet"), &AudioStreamMML::get_sheet);
	ClassDB::bind_method(D_METHOD("set_loop", "loop"), &AudioStreamMML::set_loop);
	ClassDB::bind_method(D_METHOD("has_loop"), &AudioStreamMML::has_loop);
	ClassDB::bind_method(D_METHOD("set_variation", "variation"), &AudioStreamMML::set_variation);
	ClassDB::bind_method(D_METHOD("get_variation"), &AudioStreamMML::get_variation);
	ClassDB::bind_method(D_METHOD("get_mistakes"), &AudioStreamMML::get_mistakes);
	ClassDB::bind_method(D_METHOD("get_note_count"), &AudioStreamMML::get_note_count);

	ADD_PROPERTY(PropertyInfo(Variant::STRING, "sheet", PROPERTY_HINT_MULTILINE_TEXT), "set_sheet", "get_sheet");
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "loop"), "set_loop", "has_loop");
	ADD_PROPERTY(PropertyInfo(Variant::INT, "variation", PROPERTY_HINT_RANGE, "0,1000,1,or_greater"), "set_variation", "get_variation");
}

// --- Playback ---------------------------------------------------------------------------------

uint32_t AudioStreamPlaybackMML::_seed() const {
	return stream->variation ? uint32_t(stream->variation) + loops.get() * 31 : Math::rand();
}

void AudioStreamPlaybackMML::_update(void *p_self) {
	AudioStreamPlaybackMML *self = static_cast<AudioStreamPlaybackMML *>(p_self);
	delete self->used.exchange(nullptr);
	if (self->active.is_set() && self->stream->loop && !self->spare.load()) {
		self->spare.store(self->stream->make_renderer(self->rate, self->_seed() + 31).release());
	}
}

void AudioStreamPlaybackMML::_clear() {
	now.reset();
	before.reset();
	delete spare.exchange(nullptr);
	delete used.exchange(nullptr);
}

void AudioStreamPlaybackMML::start(double p_from_pos) {
	active.clear();
	_clear();
	loops.set(0);
	now = stream->make_renderer(rate, _seed(), MAX(0.0, p_from_pos));
	for (const Message &m : now->get_score().messages) {
		const String where = stream->get_path().is_empty() ? "Sheet" : stream->get_path();
		WARN_PRINT(vformat("%s:%d:%d: %s", where, m.line, m.column, String::utf8(m.text.c_str())));
	}
	active.set();
	begin_resample();
}

void AudioStreamPlaybackMML::stop() {
	active.clear();
}

bool AudioStreamPlaybackMML::is_playing() const {
	return active.is_set();
}

double AudioStreamPlaybackMML::get_playback_position() const {
	return active.is_set() && now ? now->get_seconds() : 0;
}

void AudioStreamPlaybackMML::seek(double p_time) {
	if (active.is_set()) {
		start(p_time);
	}
}

int AudioStreamPlaybackMML::_mix_internal(AudioFrame *p_buffer, int p_frames) {
	int done = 0;
	while (done < p_frames && active.is_set()) {
		if (stream->loop && now->has_ended()) {
			Renderer *next = spare.exchange(nullptr);
			if (next) { // Otherwise the main thread is late, and the room rings on until it has caught up.
				if (before) {
					// The round before the last one is long silent. If the main thread hasn't fetched the one
					// before that, there is nowhere to put it; this can't happen while the game runs.
					Renderer *none = nullptr;
					if (used.compare_exchange_strong(none, before.get())) {
						before.release();
					}
				}
				if (!before) {
					before = std::move(now);
					now.reset(next);
					loops.increment();
				} else {
					spare.store(next);
				}
			}
		} else if (!stream->loop && now->is_finished()) {
			active.clear();
			break;
		}
		const int n = MIN(CHUNK, p_frames - done);
		float l[CHUNK], r[CHUNK];
		now->set_expression(expression.get());
		now->render(l, r, n);
		for (int i = 0; i < n; i++) {
			p_buffer[done + i] = AudioFrame(l[i], r[i]);
		}
		if (before && !before->is_finished()) {
			before->render(l, r, n);
			for (int i = 0; i < n; i++) {
				p_buffer[done + i] += AudioFrame(l[i], r[i]);
			}
		}
		done += n;
	}
	for (int i = done; i < p_frames; i++) {
		p_buffer[i] = AudioFrame(0, 0);
	}
	return done;
}

void AudioStreamPlaybackMML::set_parameter(const StringName &p_name, const Variant &p_value) {
	if (p_name == SNAME("expression")) {
		expression.set(CLAMP(float(p_value), -80.0f, 24.0f));
	}
}

Variant AudioStreamPlaybackMML::get_parameter(const StringName &p_name) const {
	return p_name == SNAME("expression") ? Variant(expression.get()) : Variant();
}

AudioStreamPlaybackMML::AudioStreamPlaybackMML() {
	AudioServer::get_singleton()->add_update_callback(_update, this);
}

AudioStreamPlaybackMML::~AudioStreamPlaybackMML() {
	AudioServer::get_singleton()->remove_update_callback(_update, this);
	_clear();
}

// --- Files ------------------------------------------------------------------------------------

Ref<Resource> ResourceFormatLoaderMML::load(const String &p_path, const String &p_original_path, Error *r_error, bool p_use_sub_threads, float *r_progress, CacheMode p_cache_mode) {
	Error err;
	const String text = FileAccess::get_file_as_string(p_path, &err);
	if (r_error) {
		*r_error = err;
	}
	if (err != OK) {
		return Ref<Resource>();
	}
	Ref<AudioStreamMML> s;
	s.instantiate();
	s->set_sheet(text);
	s->_parse();
	for (const Group &g : s->score.groups) {
		s->loop = s->loop || g.option_text("loop", "") == "on";
		if (g.option_text("vary", "") == "on") {
			s->variation = 0;
		}
	}
	return s;
}

void ResourceFormatLoaderMML::get_recognized_extensions(List<String> *p_extensions) const {
	p_extensions->push_back("mml");
}

bool ResourceFormatLoaderMML::handles_type(const String &p_type) const {
	return p_type == "AudioStream" || p_type == "AudioStreamMML";
}

String ResourceFormatLoaderMML::get_resource_type(const String &p_path) const {
	return p_path.has_extension("mml") ? "AudioStreamMML" : "";
}
