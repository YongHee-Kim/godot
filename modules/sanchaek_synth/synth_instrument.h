/**************************************************************************/
/*  synth_instrument.h                                                    */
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

#include "synth/instrument.h"

#include "core/io/resource.h"

// An instrument is a text file: a family (the C++ model that makes the sound) and the values of its
// parameters. The Inspector shows them as sliders. A file only holds values that differ from the
// family's own, so it stays short enough to review as text.
class SynthInstrument : public Resource {
	GDCLASS(SynthInstrument, Resource);

	// Without a family until one is set, so that a file always names its own.
	bool has_family = false;
	sanchaek_synth::Instrument data = sanchaek_synth::make_instrument("strike");
	String demo;
	String origin;

protected:
	bool _set(const StringName &p_name, const Variant &p_value);
	bool _get(const StringName &p_name, Variant &r_ret) const;
	void _get_property_list(List<PropertyInfo> *p_list) const;
	bool _property_can_revert(const StringName &p_name) const;
	bool _property_get_revert(const StringName &p_name, Variant &r_property) const;
	static void _bind_methods();

public:
	void set_family(const String &p_family);
	String get_family() const;
	void set_title(const String &p_title);
	String get_title() const;
	// A few notes that show the instrument off. The Inspector plays them.
	void set_demo(const String &p_mml);
	String get_demo() const;
	// Who made it and from what: the provenance that every asset of the project records.
	void set_origin(const String &p_origin) { origin = p_origin; }
	String get_origin() const { return origin; }
	// Three numbers for each resonance. Strike: ratio to the note, share of the decay time, level in dB.
	// Bow: frequency in Hz, sharpness (Q), level in dB.
	void set_modes(const PackedFloat32Array &p_modes);
	PackedFloat32Array get_modes() const;
	// Bow: open strings that ring along, as MIDI pitches.
	void set_strings(const PackedFloat32Array &p_strings);
	PackedFloat32Array get_strings() const;
	// Ways of playing that a sheet can ask for with @name. Their values are named "name/parameter".
	PackedStringArray get_techniques() const;

	bool is_ready() const { return has_family; }
	const sanchaek_synth::Instrument &get_data() const { return data; }
	static const sanchaek_synth::ParamInfo *find_param(const String &p_family, const String &p_name);
};
