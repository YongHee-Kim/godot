/**************************************************************************/
/*  renderer.h                                                            */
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

// Turns a score into sound. The game and the WAV export use the same code.
#pragma once

#include "instrument.h"
#include "score.h"

#include <functional>
#include <memory>

namespace sanchaek_synth {

struct GroupPlayer;
class Room;
class Limiter;

// Finds an instrument or a room by its name. Returns nullptr if there is none.
using InstrumentFinder = std::function<const Instrument *(const std::string &p_name)>;

class Renderer {
	Score score;
	float rate;
	uint64_t frame = 0;
	std::vector<std::unique_ptr<GroupPlayer>> groups;
	std::unique_ptr<Room> room;
	std::unique_ptr<Limiter> limiter;
	float room_gain = 0;
	double last_sound = 0;
	uint64_t silent_frames = 0;

public:
	// p_only: when set, only the group with this label sounds.
	// Mistakes are added to the messages of the score. Allocates; everything after it does not.
	// p_from: begins this many seconds into the sheet. Only a few seconds before it are worked out, so that
	// notes and the room already sound; a pedal held for longer than that is not complete.
	Renderer(Score p_score, const InstrumentFinder &p_find, float p_rate = 48000, uint32_t p_seed = 1, const std::string &p_only = "", double p_from = 0);
	~Renderer();

	void render(float *r_left, float *r_right, int p_frames);
	bool has_ended() const { return get_seconds() >= score.written; } // A loop can begin again. Notes and the room may still ring.
	bool is_finished() const; // The last note has ended and the room is quiet.
	const Score &get_score() const { return score; }
	double get_seconds() const { return double(frame) / rate; }
	int get_active_notes() const;
	void set_expression(float p_db); // For all groups: the game can fade or swell a performance.

private:
	float expression_db = 0;
};

} // namespace sanchaek_synth
