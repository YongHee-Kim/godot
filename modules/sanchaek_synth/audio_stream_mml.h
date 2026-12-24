/**************************************************************************/
/*  audio_stream_mml.h                                                    */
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

#include "synth_instrument.h"

#include "synth/renderer.h"

#include "core/io/resource_loader.h"
#include "scene/resources/audio/audio_stream.h"

#include <atomic>
#include <memory>

class AudioStreamPlaybackMML;

// Music or a sound effect written as a sheet in expanded MML (docs/standards/sound.md). It is played by
// the synthesiser while it sounds; there is no recording anywhere. `.mml` files load as this class.
class AudioStreamMML : public AudioStream {
	GDCLASS(AudioStreamMML, AudioStream);
	friend class AudioStreamPlaybackMML;
	friend class ResourceFormatLoaderMML;

	String sheet;
	bool loop = false;
	int variation = 1;

	Ref<SynthInstrument> preview;
	mutable bool parsed = false;
	mutable sanchaek_synth::Score score;
	mutable LocalVector<Ref<SynthInstrument>> instruments; // Kept, so that they are read from disk only once.
	void _parse() const;

protected:
	static void _bind_methods();

public:
	static constexpr const char *FOLDER_SETTING = "audio/synth/instrument_folder";

	void set_sheet(const String &p_sheet);
	String get_sheet() const;
	// Starts again at the end of the longest part, while the last notes and the room still ring.
	// A file says so with `loop=on` in a label.
	void set_loop(bool p_loop);
	bool has_loop() const override;
	// The small irregularities of a living player. 0: different every time, for example for footsteps.
	// A file says so with `vary=on` in a label.
	void set_variation(int p_variation);
	int get_variation() const;
	// Mistakes in the sheet and missing instruments, as "line:column: text".
	PackedStringArray get_mistakes() const;
	int get_note_count() const;

	// Answers to the names "preview" and "room_preview": an instrument that isn't saved yet.
	void set_preview(const Ref<SynthInstrument> &p_instrument) { preview = p_instrument; }
	static Ref<SynthInstrument> find_instrument(const String &p_name);
	std::unique_ptr<sanchaek_synth::Renderer> make_renderer(float p_rate, uint32_t p_seed, double p_from = 0) const;

	Ref<AudioStreamPlayback> instantiate_playback() override;
	double get_length() const override;
	double get_bpm() const override;
	void get_parameter_list(List<Parameter> *r_parameters) override;
};

class AudioStreamPlaybackMML : public AudioStreamPlaybackResampled {
	GDCLASS(AudioStreamPlaybackMML, AudioStreamPlaybackResampled);
	friend class AudioStreamMML;

	static constexpr int CHUNK = 128;
	using Renderer = sanchaek_synth::Renderer;

	Ref<AudioStreamMML> stream;
	float rate = 48000;
	std::unique_ptr<Renderer> now;
	std::unique_ptr<Renderer> before; // Rings on while the loop has already begun again.
	// The audio thread must not allocate or free. The main thread leaves the next round in `spare` and
	// takes finished ones out of `used`.
	std::atomic<Renderer *> spare{ nullptr };
	std::atomic<Renderer *> used{ nullptr };
	SafeNumeric<float> expression;
	SafeFlag active;
	SafeNumeric<uint32_t> loops;

	uint32_t _seed() const;
	static void _update(void *p_self); // Main thread, every frame
	void _clear();

protected:
	int _mix_internal(AudioFrame *p_buffer, int p_frames) override;
	float get_stream_sampling_rate() override { return rate; }

public:
	void start(double p_from_pos = 0.0) override;
	void stop() override;
	bool is_playing() const override;
	int get_loop_count() const override { return int(loops.get()); }
	double get_playback_position() const override;
	void seek(double p_time) override;
	void set_parameter(const StringName &p_name, const Variant &p_value) override;
	Variant get_parameter(const StringName &p_name) const override;

	AudioStreamPlaybackMML();
	~AudioStreamPlaybackMML();
};

class ResourceFormatLoaderMML : public ResourceFormatLoader {
	GDCLASS(ResourceFormatLoaderMML, ResourceFormatLoader);

public:
	Ref<Resource> load(const String &p_path, const String &p_original_path = "", Error *r_error = nullptr, bool p_use_sub_threads = false, float *r_progress = nullptr, CacheMode p_cache_mode = CACHE_MODE_REUSE) override;
	void get_recognized_extensions(List<String> *p_extensions) const override;
	bool handles_type(const String &p_type) const override;
	String get_resource_type(const String &p_path) const override;
};
