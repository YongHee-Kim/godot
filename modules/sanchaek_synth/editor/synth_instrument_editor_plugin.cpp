/**************************************************************************/
/*  synth_instrument_editor_plugin.cpp                                    */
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

#include "synth_instrument_editor_plugin.h"

#include "../audio_stream_mml.h"

#include "core/object/callable_mp.h"
#include "editor/docks/inspector_dock.h"
#include "scene/audio/audio_stream_player.h"
#include "scene/gui/button.h"
#include "scene/gui/line_edit.h"

using namespace sanchaek_synth;

static const char *ANY_NOTES = "L4 O4 V9 c e g >c2";

void SynthInstrumentPreview::_play() {
	wait = -1;
	const String line = notes->get_text().is_empty() ? String(ANY_NOTES) : notes->get_text();
	Ref<AudioStreamMML> s;
	s.instantiate();
	// A room is heard with a clap-like sound of the piano, everything else plays the notes itself.
	const bool room = instrument->get_family() == "room";
	s->set_preview(instrument);
	s->set_sheet(vformat("[%s: %s] MML@ %s ;", room ? "Piano" : "Preview", room ? "room=preview" : "room=hall", line));
	player->set_stream(s);
	player->play();
}

void SynthInstrumentPreview::_stop() {
	player->stop();
}

void SynthInstrumentPreview::_changed() {
	if (listen->is_pressed()) {
		wait = 0.25; // While a slider is still moving, only its last value is played.
		set_process(true);
	}
}

void SynthInstrumentPreview::_notes_changed(const String &p_text) {
	instrument->set_demo(p_text);
}

void SynthInstrumentPreview::_notification(int p_what) {
	if (p_what == NOTIFICATION_PROCESS && wait >= 0) {
		wait -= get_process_delta_time();
		if (wait < 0) {
			set_process(false);
			_play();
		}
	}
}

SynthInstrumentPreview::SynthInstrumentPreview(const Ref<SynthInstrument> &p_instrument) :
		instrument(p_instrument) {
	player = memnew(AudioStreamPlayer);
	add_child(player);
	notes = memnew(LineEdit);
	notes->set_placeholder(ANY_NOTES);
	notes->set_text(instrument->get_demo());
	notes->set_tooltip_text("Notes in MML that show this instrument off. Saved with it.");
	notes->connect(SceneStringName(text_changed), callable_mp(this, &SynthInstrumentPreview::_notes_changed));
	add_child(notes);
	HBoxContainer *row = memnew(HBoxContainer);
	add_child(row);
	Button *play = memnew(Button);
	play->set_text("Play");
	play->set_h_size_flags(SIZE_EXPAND_FILL);
	play->connect(SceneStringName(pressed), callable_mp(this, &SynthInstrumentPreview::_play));
	row->add_child(play);
	Button *stop = memnew(Button);
	stop->set_text("Stop");
	stop->connect(SceneStringName(pressed), callable_mp(this, &SynthInstrumentPreview::_stop));
	row->add_child(stop);
	listen = memnew(Button);
	listen->set_toggle_mode(true);
	listen->set_text("Listen");
	listen->set_tooltip_text("Play again after every change.");
	row->add_child(listen);
	instrument->connect_changed(callable_mp(this, &SynthInstrumentPreview::_changed));
}

bool SynthInstrumentInspectorPlugin::can_handle(Object *p_object) {
	return Object::cast_to<SynthInstrument>(p_object) != nullptr;
}

void SynthInstrumentInspectorPlugin::parse_begin(Object *p_object) {
	if (!described) {
		described = true;
		EditorInspector *inspector = InspectorDock::get_inspector_singleton();
		HashMap<String, String> texts; // One value name can belong to several families.
		for (const Family &f : families()) {
			for (int i = 0; i < f.count; i++) {
				String &t = texts[f.params[i].name];
				const String help = f.params[i].help;
				if (!t.contains(help)) {
					t += (t.is_empty() ? "" : "\n") + help;
				}
			}
		}
		for (const KeyValue<String, String> &t : texts) {
			inspector->add_custom_property_description("SynthInstrument", t.key, t.value);
		}
	}
	add_custom_control(memnew(SynthInstrumentPreview(Ref<SynthInstrument>(Object::cast_to<SynthInstrument>(p_object)))));
}

SynthInstrumentEditorPlugin::SynthInstrumentEditorPlugin() {
	Ref<SynthInstrumentInspectorPlugin> p;
	p.instantiate();
	add_inspector_plugin(p);
}
