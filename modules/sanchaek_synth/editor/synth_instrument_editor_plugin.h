/**************************************************************************/
/*  synth_instrument_editor_plugin.h                                      */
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

#include "../synth_instrument.h"

#include "editor/inspector/editor_inspector.h"
#include "editor/plugins/editor_plugin.h"
#include "scene/gui/box_container.h"

class AudioStreamMML;
class AudioStreamPlayer;
class Button;
class LineEdit;

// Above the values of an instrument: a line of MML and a button that plays it with the values as they
// are now, saved or not. After a change it plays again by itself if "Listen" is on.
class SynthInstrumentPreview : public VBoxContainer {
	GDCLASS(SynthInstrumentPreview, VBoxContainer);

	Ref<SynthInstrument> instrument;
	LineEdit *notes = nullptr;
	Button *listen = nullptr;
	AudioStreamPlayer *player = nullptr;
	double wait = -1;

	void _play();
	void _stop();
	void _changed();
	void _notes_changed(const String &p_text);

protected:
	void _notification(int p_what);

public:
	explicit SynthInstrumentPreview(const Ref<SynthInstrument> &p_instrument);
};

class SynthInstrumentInspectorPlugin : public EditorInspectorPlugin {
	GDCLASS(SynthInstrumentInspectorPlugin, EditorInspectorPlugin);

	bool described = false;

public:
	bool can_handle(Object *p_object) override;
	void parse_begin(Object *p_object) override;
};

class SynthInstrumentEditorPlugin : public EditorPlugin {
	GDCLASS(SynthInstrumentEditorPlugin, EditorPlugin);

public:
	String get_plugin_name() const override { return "SynthInstrument"; }
	SynthInstrumentEditorPlugin();
};
