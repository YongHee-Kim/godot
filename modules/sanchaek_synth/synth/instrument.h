/**************************************************************************/
/*  instrument.h                                                          */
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

// Instruments are data: a family (the C++ model that makes the sound) and values for its parameters.
#pragma once

#include <map>
#include <string>
#include <utility>
#include <vector>

namespace sanchaek_synth {

struct ParamInfo {
	const char *name;
	float value, min, max;
	const char *unit;
	const char *help;
};

// clang-format off
#define BOW_PARAMS(X) \
	X(output_db, 0, -40, 40, "dB", "Level of the whole instrument") \
	X(dynamics_db, 36, 6, 60, "dB", "Difference between V1 and V15") \
	X(bright_hz, 700, 100, 16000, "Hz", "Low-pass of the string with the lightest bow") \
	X(bright_ratio, 7, 1, 30, "x", "How many times higher it is with the full bow") \
	X(bright_q, 0.6f, 0.3f, 2, "", "Resonance of that low-pass") \
	X(attack_seconds, 0.09f, 0.004f, 1, "s", "Time a hard note needs to speak after silence") \
	X(attack_soft_ratio, 2.2f, 1, 8, "x", "How many times longer the softest note needs") \
	X(accent_db, 4, 0, 14, "dB", "How much louder an accented note begins") \
	X(accent_seconds, 0.12f, 0.01f, 1, "s", "How quickly the accent fades") \
	X(release_seconds, 0.22f, 0.02f, 3, "s", "Time to fall by 60 dB when the bow stops") \
	X(change_db, 5, 0, 30, "dB", "How far the tone gives way at a bow change") \
	X(change_seconds, 0.07f, 0.01f, 0.5f, "s", "Length of a bow change") \
	X(slur_db, 1.5f, 0, 24, "dB", "How far the tone gives way when only the finger changes") \
	X(slur_seconds, 0.035f, 0.004f, 0.5f, "s", "Time the pitch needs to move in a slur") \
	X(slide_seconds, 0.16f, 0.01f, 2, "s", "Length of a slide (~) without a number") \
	X(slide_lead, 0.6f, 0, 1, "", "Share of a slide that happens before the beat") \
	X(slide_db, 2, 0, 24, "dB", "How much lighter the bow is during a slide") \
	X(vibrato_cents, 14, 0, 150, "cents", "Vibrato width, each way, without @vib") \
	X(vibrato_hertz, 5.6f, 0.5f, 12, "Hz", "Vibrato speed without @rate") \
	X(vibrato_delay, 0.10f, 0, 2, "s", "How long a new note waits before vibrato") \
	X(vibrato_fade, 0.25f, 0, 2, "s", "How gradually it grows") \
	X(vibrato_carry, 0.45f, 0, 1, "", "Share of the vibrato that a slurred note takes over") \
	X(vibrato_spread, 0.07f, 0, 0.5f, "", "How much its speed and width wander") \
	X(vibrato_db, 0.5f, 0, 6, "dB", "Loudness swing on top of what the body does") \
	X(vibrato_centre, -0.25f, -1, 1, "", "Where the written pitch lies in the swing: -1 at its top") \
	X(drift_cents, 2.5f, 0, 30, "cents", "Slow wandering of the pitch") \
	X(drift_db, 0.8f, 0, 8, "dB", "Slow wandering of the loudness") \
	X(onset_cents, 10, 0, 150, "cents", "How far off a note may start before the finger settles") \
	X(jitter, 0.0018f, 0, 0.05f, "", "Irregularity of single cycles") \
	X(shimmer, 0.03f, 0, 0.5f, "", "Irregularity of their strength") \
	X(scratch, 0.35f, 0, 2, "", "Rough start before the string swings regularly") \
	X(scratch_seconds, 0.035f, 0.002f, 0.3f, "s", "Length of that start") \
	X(noise, 0.05f, 0, 1, "", "Sound of the bow hair while a note is held") \
	X(noise_attack, 0.22f, 0, 3, "", "The same as a note begins") \
	X(noise_hertz, 2600, 200, 12000, "Hz", "Centre of that sound") \
	X(noise_slip, 0.7f, 0, 1, "", "How much of it comes in bursts, one for each slip of the string") \
	X(body_scale, 1, 0.3f, 4, "x", "Moves all body resonances: 1 is a cello, about 2.7 a violin") \
	X(body_seed, 7, 1, 999, "", "Chooses the pattern of the small resonances, like a single instrument") \
	X(plate_q, 26, 4, 100, "", "Sharpness of the small resonances") \
	X(plate_spread_db, 6, 0, 15, "dB", "How much they differ") \
	X(hill_hertz, 1300, 200, 6000, "Hz", "Centre of the bridge hill, which carries the brilliance") \
	X(hill_db, 5, -12, 18, "dB", "Its height") \
	X(top_hertz, 3000, 500, 16000, "Hz", "Above this the body answers less and less") \
	X(top_slope, 9, 0, 30, "dB", "How much less for each octave") \
	X(evenness, 0.6f, 0, 1, "", "How far strong and weak notes are evened out") \
	X(ring_db, -16, -80, 6, "dB", "Open strings that ring along") \
	X(ring_seconds, 2.2f, 0.1f, 12, "s", "How long they ring") \
	X(width, 0.5f, 0, 1, "", "How different the body sounds to the left and the right ear")

#define STRIKE_PARAMS(X) \
	X(output_db, 0, -40, 40, "dB", "Level of the whole instrument") \
	X(dynamics_db, 36, 6, 60, "dB", "Difference between V1 and V15") \
	X(stiffness, 0.0004f, 0, 0.05f, "", "Stiffness at C4: makes high partials sharp") \
	X(stiffness_octave, 2.4f, 0.5f, 8, "x", "How much stiffer the strings are for each octave up") \
	X(slope_db, 4, 0, 24, "dB", "How much weaker the partials are for each octave") \
	X(hammer_hertz, 1400, 100, 16000, "Hz", "Low-pass of the hammer at V7.5 on C4") \
	X(hammer_octaves, 2.2f, 0, 6, "oct", "How far it moves from V0 to V15") \
	X(hammer_track, 0.45f, 0, 1.5f, "", "How much it follows the pitch") \
	X(hammer_slope, 12, 3, 36, "dB", "Its steepness for each octave") \
	X(strike_place, 0.12f, 0.02f, 0.5f, "", "Where the string is struck or plucked, as a share of its length") \
	X(low_hertz, 110, 10, 1000, "Hz", "Below this the body radiates less and less") \
	X(attack_seconds, 0.0025f, 0.0001f, 0.05f, "s", "Contact time of the hammer or finger on C4: longer is softer") \
	X(decay_seconds, 9, 0.02f, 60, "s", "Time C4 needs to fall by 60 dB") \
	X(decay_octave, 0.55f, 0.1f, 1.2f, "x", "The same one octave higher, as a share") \
	X(decay_high, 0.55f, 0, 40, "", "Extra damping of high partials") \
	X(first_ratio, 3, 1, 12, "x", "How much faster the first part of the decay is") \
	X(second_share, 0.3f, 0, 1, "", "Share of the sound that belongs to the slow second part") \
	X(detune_cents, 0.7f, 0, 20, "cents", "Strings of one note that are not quite in tune") \
	X(spread_db, 3, 0, 15, "dB", "How much single partials differ") \
	X(release_seconds, 0.25f, 0.01f, 5, "s", "Damper: time to fall by 60 dB when the key is let go") \
	X(undamped_pitch, 90, 0, 140, "", "From this pitch on there are no dampers") \
	X(damped, 1, 0, 1, "", "0: notes always ring out") \
	X(knock_db, -22, -80, 12, "dB", "Thump of the hammer against the frame") \
	X(knock_seconds, 0.012f, 0.0005f, 0.2f, "s", "Length of that thump") \
	X(knock_hertz, 900, 50, 12000, "Hz", "Its low-pass") \
	X(key_db, 0, -12, 12, "dB", "Extra level for each octave up") \
	X(vary, 0.04f, 0, 1, "", "How much single strokes differ") \
	X(pan_octave, 0.09f, -0.5f, 0.5f, "", "How far each octave up moves to the right") \
	X(width, 0.35f, 0, 1, "", "How far the partials of one note spread") \
	X(vibrato_db, 0, 0, 12, "dB", "Turning vanes or a tremolo: loudness swing") \
	X(vibrato_hertz, 5, 0.1f, 14, "Hz", "Its speed")

#define WIND_PARAMS(X) \
	X(output_db, 0, -40, 40, "dB", "Level of the whole instrument") \
	X(dynamics_db, 28, 6, 60, "dB", "Difference between V1 and V15") \
	X(partials, 48, 1, 48, "", "How many sine waves") \
	X(slope_db, 3, 0, 30, "dB", "How much weaker the partials are for each octave") \
	X(even_db, 0, -12, 40, "dB", "How much weaker the even partials are: a clarinet or an accordion sounds hollow") \
	X(reach_hertz, 900, 100, 16000, "Hz", "Up to here the softest breath carries") \
	X(reach_ratio, 3, 1, 20, "x", "How many times higher it carries with the full breath") \
	X(reach_slope, 12, 0, 48, "dB", "How much weaker each octave above that is") \
	X(soft_db, 0, 0, 40, "dB", "How much weaker all overtones are at the softest") \
	X(high_db, 0, 0, 24, "dB", "How much purer the tone gets for each octave above C4") \
	X(bell_hertz, 0, 0, 4000, "Hz", "Below this the bell or tube radiates less. 0: no bell") \
	X(shimmer_db, 0.6f, 0, 6, "dB", "How much single partials wander") \
	X(attack_seconds, 0.04f, 0.004f, 1, "s", "Time a hard note needs to speak") \
	X(attack_soft_ratio, 2, 1, 8, "x", "How many times longer the softest note needs") \
	X(accent_db, 4, 0, 14, "dB", "How much louder an accented note begins") \
	X(accent_seconds, 0.08f, 0.01f, 1, "s", "How quickly the accent fades") \
	X(release_seconds, 0.14f, 0.02f, 3, "s", "Time to fall by 60 dB when the breath stops") \
	X(change_db, 9, 0, 40, "dB", "How far the tone gives way when the tongue separates two notes") \
	X(change_seconds, 0.05f, 0.005f, 0.5f, "s", "Length of that gap") \
	X(slur_db, 3, 0, 24, "dB", "How far it gives way when only the fingers move") \
	X(slur_seconds, 0.022f, 0.004f, 0.5f, "s", "Time the pitch needs to move in a slur") \
	X(slide_seconds, 0.14f, 0.01f, 2, "s", "Length of a slide (~) without a number") \
	X(slide_lead, 0.6f, 0, 1, "", "Share of a slide that happens before the beat") \
	X(slide_db, 1, 0, 24, "dB", "How much softer the breath is during a slide") \
	X(vibrato_cents, 8, 0, 150, "cents", "Vibrato width, each way, without @vib") \
	X(vibrato_hertz, 5.2f, 0.5f, 12, "Hz", "Vibrato speed without @rate") \
	X(vibrato_delay, 0.25f, 0, 2, "s", "How long a new note waits before vibrato") \
	X(vibrato_fade, 0.3f, 0, 2, "s", "How gradually it grows") \
	X(vibrato_carry, 0.6f, 0, 1, "", "Share of the vibrato that a slurred note takes over") \
	X(vibrato_spread, 0.07f, 0, 0.5f, "", "How much its speed and width wander") \
	X(vibrato_db, 0.8f, 0, 6, "dB", "Loudness swing of the breath") \
	X(vibrato_tone, 0.04f, 0, 0.5f, "", "Brightness swing of the breath") \
	X(vibrato_centre, 0, -1, 1, "", "Where the written pitch lies in the swing: -1 at its top") \
	X(drift_cents, 2, 0, 30, "cents", "Slow wandering of the pitch") \
	X(drift_db, 0.6f, 0, 8, "dB", "Slow wandering of the loudness") \
	X(onset_cents, 12, 0, 150, "cents", "How far off a note may start before it settles") \
	X(noise, 0.03f, 0, 1, "", "Breath that is heard while a note is held") \
	X(noise_hertz, 2600, 200, 12000, "Hz", "Centre of that sound") \
	X(noise_track, 0, 0, 6, "", "How far the centre also follows the pitch") \
	X(noise_q, 0.5f, 0.3f, 8, "", "Its sharpness: higher whistles") \
	X(noise_soft, 0.35f, 0, 1, "", "How much of the breath is left when the tone gets soft") \
	X(puff, 0.12f, 0, 2, "", "Puff of air or stroke of the tongue as a note begins") \
	X(puff_seconds, 0.028f, 0.002f, 0.4f, "s", "How quickly it fades") \
	X(flutter, 0, 0, 1, "", "Flutter-tongue: how far the tongue shuts the air off") \
	X(flutter_hertz, 25, 5, 40, "Hz", "Its speed") \
	X(reeds, 0, 0, 3, "", "Extra reeds of an accordion: 1 below, 2 also above, 3 also an octave lower") \
	X(beat_hertz, 3, 0, 12, "Hz", "How far the extra reeds are out of tune at A4") \
	X(side_db, -7.5f, -60, 6, "dB", "Level of the reeds below and above") \
	X(octave_db, -7, -60, 6, "dB", "Level of the lower octave") \
	X(width, 0.4f, 0, 0.95f, "", "How far those reeds stand apart")

#define ROOM_PARAMS(X) \
	X(output_db, 0, -40, 20, "dB", "Level of the room") \
	X(seconds, 1.8f, 0.1f, 12, "s", "Time the room needs to fall by 60 dB") \
	X(high_share, 0.45f, 0.05f, 1, "", "The same at 5 kHz, as a share") \
	X(low_share, 1.1f, 0.3f, 2, "", "The same at 100 Hz, as a share") \
	X(size, 1, 0.1f, 4, "x", "Size: 1 is a small hall") \
	X(pre_seconds, 0.018f, 0, 0.2f, "s", "Silence before the room answers") \
	X(early_db, -8, -60, 12, "dB", "First reflections") \
	X(low_cut, 120, 10, 1000, "Hz", "Below this nothing enters the room") \
	X(high_cut, 7000, 500, 20000, "Hz", "Above this nothing enters the room") \
	X(movement, 0.3f, 0, 2, "ms", "Slow movement that keeps the tail from sounding metallic")
// clang-format on

#define SYNTH_FIELD(m_name, ...) float m_name;
struct BowParams {
	BOW_PARAMS(SYNTH_FIELD)
};
struct StrikeParams {
	STRIKE_PARAMS(SYNTH_FIELD)
};
struct WindParams {
	WIND_PARAMS(SYNTH_FIELD)
};
struct RoomParams {
	ROOM_PARAMS(SYNTH_FIELD)
};
#undef SYNTH_FIELD

struct Family {
	const char *name;
	const char *help;
	const ParamInfo *params;
	int count;
};

const Family *find_family(const std::string &p_name); // bow, strike, wind, room
const std::vector<Family> &families();

struct Instrument {
	std::string id, title, family = "strike";
	std::vector<float> values; // In the order of the family's table.
	std::vector<float> modes; // Triples: a frequency (or ratio), a Q (or decay share), a level in dB.
	std::vector<float> strings; // Pitches of open strings that ring along.
	std::map<std::string, std::vector<std::pair<int, float>>> techniques;

	bool set(const std::string &p_name, float p_value); // "vibrato_cents", or "pizz/release_seconds" for a technique.
	template <class T>
	T params(const std::string &p_technique = "") const {
		T t;
		static_assert(sizeof(T) % sizeof(float) == 0, "Only floats");
		std::vector<float> v = values;
		auto it = techniques.find(p_technique);
		if (it != techniques.end()) {
			for (const std::pair<int, float> &o : it->second) {
				v[o.first] = o.second;
			}
		}
		std::copy(v.begin(), v.end(), reinterpret_cast<float *>(&t));
		return t;
	}
};

Instrument make_instrument(const std::string &p_family);
// Reads the text form of a Godot resource (.tres). Every problem is added to r_errors.
Instrument parse_instrument(const std::string &p_id, const std::string &p_text, std::vector<std::string> &r_errors);

} // namespace sanchaek_synth
