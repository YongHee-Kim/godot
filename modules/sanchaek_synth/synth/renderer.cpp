/**************************************************************************/
/*  renderer.cpp                                                          */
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

#include "renderer.h"

#include "dsp.h"

#include <algorithm>

namespace sanchaek_synth {

static constexpr int BLOCK = 32; // Slow things are renewed this often: 1,500 times a second.

// --- Room -------------------------------------------------------------------------------------

void Room::setup(const RoomParams &p, float p_rate) {
	static const int LENGTH[LINES] = { 1433, 1601, 1867, 2053, 2251, 2399, 2617, 2797, 2903, 3089, 3251, 3433, 3607, 3769, 3929, 4133 };
	const float scale = p.size * p_rate / 48000;
	const float w = TAU_F * 5000 / p_rate, c = std::cos(w);
	for (int i = 0; i < LINES; i++) {
		const int n = std::max(16, int(LENGTH[i] * scale));
		line[i].assign(n + 200, 0);
		pos[i] = 0;
		const float g = std::pow(10.0f, -3.0f * n / (p.seconds * p_rate));
		const float gh = std::pow(10.0f, -3.0f * n / (p.seconds * p.high_share * p_rate));
		const float q = std::min((gh / g) * (gh / g), 0.9999f);
		damp_a[i] = ((1 - q * c) - std::sqrt(std::max(0.0f, (1 - q * c) * (1 - q * c) - (1 - q) * (1 - q)))) / (1 - q);
		damp_g[i] = g;
		damp_state[i] = 0;
	}
	static const int AP[4] = { 211, 337, 499, 613 };
	for (int s = 0; s < 2; s++) {
		for (int k = 0; k < 4; k++) {
			ap[s][k].assign(std::max(8, int((AP[k] + s * 23) * std::sqrt(scale))), 0);
			ap_pos[s][k] = 0;
		}
		for (int k = 0; k < 10; k++) {
			// Reflections from walls, floor and ceiling, a little different for each ear.
			static const float MS[10] = { 3.1f, 7.9f, 11.3f, 17.3f, 21.7f, 29.9f, 37.1f, 43.3f, 53.9f, 67.1f };
			const float ms = MS[k] * p.size * (s ? 1.09f : 1.0f) + (s ? 0.7f : 0.0f);
			taps[s][k] = int((p.pre_seconds * 0.5f + ms * 0.001f) * p_rate);
			tap_gain[s][k] = ((k * 7 + s * 3) % 5 < 3 ? 1.0f : -1.0f) * std::pow(0.8f, float(k));
		}
	}
	pre_samples = std::max(1, int(p.pre_seconds * p_rate));
	const size_t n = size_t((p.pre_seconds + 0.09f * p.size + 0.01f) * p_rate) + BLOCK + 8;
	pre[0].assign(n, 0);
	pre[1].assign(n, 0);
	pre_pos = 0;
	early = db(p.early_db);
	late = db(p.output_db);
	low_k = 1 - std::exp(-TAU_F * p.low_cut / p_rate);
	high_k = 1 - std::exp(-TAU_F * std::min(p.high_cut, p_rate * 0.45f) / p_rate);
	mod_step = 0.43f * TAU_F / p_rate;
	depth = p.movement * 0.001f * p_rate;
}

void Room::process(const float *p_left, const float *p_right, float *r_left, float *r_right, int p_frames) {
	const size_t np = pre[0].size();
	const float *in[2] = { p_left, p_right };
	for (int i = 0; i < p_frames; i++) {
		float late_in[2], first[2];
		for (int s = 0; s < 2; s++) {
			in_state[s] += (in[s][i] - in_state[s]) * high_k; // High cut
			cut_low[s] += (in_state[s] - cut_low[s]) * low_k; // Low cut
			pre[s][pre_pos] = in_state[s] - cut_low[s];
			first[s] = 0;
			for (int k = 0; k < 10; k++) {
				first[s] += pre[s][(pre_pos + np - taps[s][k]) % np] * tap_gain[s][k];
			}
			float x = pre[s][(pre_pos + np - pre_samples) % np];
			for (int k = 0; k < 4; k++) {
				std::vector<float> &d = ap[s][k];
				size_t &q = ap_pos[s][k];
				const float y = d[q] - 0.62f * x;
				d[q] = x + 0.62f * y;
				q = q + 1 == d.size() ? 0 : q + 1;
				x = y;
			}
			late_in[s] = x;
		}
		pre_pos = pre_pos + 1 == np ? 0 : pre_pos + 1;

		float v[LINES];
		mod_phase += mod_step;
		if (mod_phase > TAU_F) {
			mod_phase -= TAU_F;
		}
		for (int k = 0; k < LINES; k++) {
			const std::vector<float> &d = line[k];
			const size_t n = d.size();
			float x;
			if (k % 4 == 0 && depth > 0) {
				// A parabola is close enough to a sine for this.
				float ph = mod_phase / TAU_F + k * (1.0f / LINES);
				ph -= std::floor(ph);
				const float m = ph < 0.5f ? 16 * ph * (0.5f - ph) : -16 * (ph - 0.5f) * (1 - ph);
				const float shift = 100 + std::clamp(m * depth, -98.0f, 98.0f);
				const int a = int(shift);
				const float f = shift - a;
				x = d[(pos[k] + a) % n] * (1 - f) + d[(pos[k] + a + 1) % n] * f;
			} else {
				x = d[(pos[k] + 100) % n];
			}
			damp_state[k] = x * (1 - damp_a[k]) + damp_state[k] * damp_a[k];
			v[k] = damp_state[k] * damp_g[k];
		}
		r_left[i] += late * (first[0] * early + 0.36f * (v[0] - v[3] + v[4] - v[7] + v[8] - v[11] + v[12] - v[15]));
		r_right[i] += late * (first[1] * early + 0.36f * (v[1] - v[2] + v[5] - v[6] + v[9] - v[10] + v[13] - v[14]));
		for (int h = 1; h < LINES; h *= 2) { // Every delay feeds every other one.
			for (int a = 0; a < LINES; a += h * 2) {
				for (int b = a; b < a + h; b++) {
					const float x = v[b], y = v[b + h];
					v[b] = x + y;
					v[b + h] = x - y;
				}
			}
		}
		for (int k = 0; k < LINES; k++) {
			std::vector<float> &d = line[k];
			d[pos[k]] = v[k] * 0.25f + late_in[k & 1] * 0.5f + 1e-20f;
			pos[k] = pos[k] + 1 == d.size() ? 0 : pos[k] + 1;
		}
	}
}

// --- Common -----------------------------------------------------------------------------------

struct Block {
	double t0, t1; // Seconds at the start and the end of this piece.
	int frames;
	float rate;
	float expression_db;
};

struct GroupPlayer {
	std::string label;
	float gain_l = 1, gain_r = 1, room = 0.3f;
	float buf_l[BLOCK] = {}, buf_r[BLOCK] = {};
	virtual ~GroupPlayer() {}
	virtual double next_event(double p_after) const = 0;
	virtual void process(const Block &b) = 0; // Adds to buf_l and buf_r.
	virtual int active() const = 0;
};

// Loudness is a straight line in decibels: every step of V is equally much louder. V0 is silent.
static float loud_db(float p_v, float p_dynamics) {
	return p_v < 1 ? 20 * std::log10(std::max(p_v, 1e-4f)) - p_dynamics : p_dynamics * (p_v - 15) / 14.0f;
}

static constexpr float LOUD_DEFAULT = 8;

// The game's own swell or fade is played, not turned up or down: it changes the effort, and so the tone.
static float swell(float p_v, float p_expression_db, float p_dynamics) {
	return p_v <= 0 ? 0 : std::clamp(p_v + p_expression_db * 14 / p_dynamics, 0.0f, 17.0f);
}

// --- Held notes ---------------------------------------------------------------------------------

// What a player does with one sustained line, whatever makes the sound: attacks, joins, slides, vibrato
// and the small irregularities. The families that hold a note add the wave.
template <class P>
struct HeldLine {
	std::vector<Note> notes;
	const Part *part = nullptr;
	std::vector<P> technique;
	Random random;
	size_t next = 0;
	int cur = -1;
	bool sounding = false;
	// Pitch
	float from = 60, to = 60;
	double glide_start = 0, glide_seconds = 0;
	bool glide_ready = false; // The slide into the next note has begun.
	float onset_cents = 0, onset_target = 0;
	// Envelope
	float env1 = 0, env2 = 0, attack = 0.1f;
	float accent = 0;
	float vib_env = 0, vib_phase = 0, vib_age = 0;
	float burst = 0, scratch = 0;
	float even = 1, even_target = 1;
	Drift drift_pitch, drift_level, drift_rate, drift_width, drift_tone;
	float smooth_loud = LOUD_DEFAULT;
	const std::vector<float> *even_table = nullptr;

	explicit HeldLine(uint32_t p_seed) :
			random(p_seed) {}

	void setup(const Instrument &p_instrument, const Part &p_part, int p_string, float p_rate) {
		part = &p_part;
		for (const std::string &t : p_part.techniques) {
			technique.push_back(p_instrument.params<P>(t));
		}
		for (const Note &n : p_part.notes) {
			if (n.chord_index == p_string) {
				notes.push_back(n);
			}
		}
		const float step_rate = p_rate / BLOCK;
		drift_pitch.setup(1.1f, step_rate);
		drift_level.setup(1.6f, step_rate);
		drift_rate.setup(0.9f, step_rate);
		drift_width.setup(1.3f, step_rate);
		drift_tone.setup(6, step_rate);
	}

	bool joined(size_t i) const { // Note i follows the one before without a gap.
		return i > 0 && i < notes.size() && notes[i].start - notes[i - 1].end < 0.03;
	}
	const P &params(size_t i) const { return technique[notes[std::min(i, notes.size() - 1)].technique]; }
	float slide_length(size_t i) const {
		return notes[i].slide_seconds >= 0 ? std::max(notes[i].slide_seconds, 0.004f) : params(i).slide_seconds;
	}
	double slide_begin(size_t i) const { return std::max(notes[i].start - params(i).slide_lead * slide_length(i), notes[i - 1].start + 0.02); }

	double next_event(double p_after) const {
		double t = 1e30;
		if (next < notes.size()) {
			t = notes[next].start;
			if (!glide_ready && joined(next) && (notes[next].flags & NOTE_SLIDE)) {
				t = std::min(t, slide_begin(next));
			}
		}
		if (sounding && cur >= 0 && notes[cur].end > p_after) {
			t = std::min(t, notes[cur].end);
		}
		return t;
	}

	float pitch_at(double t) const {
		if (glide_seconds <= 0 || t >= glide_start + glide_seconds) {
			return to;
		}
		return lerp(from, to, smooth(float((t - glide_start) / glide_seconds)));
	}

	void begin(double t) {
		const Note &n = notes[next];
		const P &p = params(next);
		const bool connected = joined(next) && sounding;
		const float v = part->controls[CTL_LOUD].eval(t, LOUD_DEFAULT) / 15;
		const float bite = part->controls[CTL_BITE].eval(t, 1);
		const bool slur = n.flags & NOTE_SLUR;
		if (!(connected && glide_ready)) {
			from = connected ? pitch_at(t) : n.pitch;
			to = n.pitch;
			glide_start = t;
			glide_seconds = !connected ? 0 : ((n.flags & NOTE_SLIDE) ? slide_length(next) : (slur ? p.slur_seconds : 0.014f));
		}
		glide_ready = false;
		if (!connected) {
			attack = p.attack_seconds * lerp(p.attack_soft_ratio, 1, v) / std::max(bite, 0.15f);
			env1 *= 0.3f;
			vib_env = 0;
			burst = std::max(burst, v * bite);
			scratch = v * bite;
			onset_target = p.onset_cents * random.signed_unit();
		} else {
			vib_env *= slur ? p.vibrato_carry : p.vibrato_carry * 0.7f;
			burst = std::max(burst, (slur ? 0.10f : 0.55f) * v * bite);
			scratch = std::max(scratch, (slur ? 0.0f : 0.35f) * v * bite);
			onset_target = p.onset_cents * random.signed_unit() * (slur ? 0.35f : 0.7f);
		}
		onset_cents = onset_target;
		if (n.flags & NOTE_ACCENT) {
			accent = p.accent_db;
			burst = std::max(burst, 0.9f);
		}
		vib_age = 0;
		sounding = true;
		cur = int(next++);
		if (even_table) {
			const int k = std::clamp(int(std::lround(n.pitch)), 0, 127);
			even_target = (*even_table)[k];
			if (!connected) {
				even = even_target;
			}
		}
	}

	// How far the tone gives way around the start of note i, in dB.
	float dip(size_t i, double t) const {
		if (!joined(i)) {
			return 0;
		}
		const Note &n = notes[i];
		const P &p = params(i);
		const bool slur = n.flags & NOTE_SLUR;
		const float w = 0.6f * (slur ? std::max(p.slur_seconds, 0.02f) : p.change_seconds);
		const float x = float(t - n.start) / w;
		float d = std::fabs(x) < 4 ? (slur ? p.slur_db : (n.flags & NOTE_TENUTO ? p.change_db * 0.5f : p.change_db)) * std::exp(-x * x) : 0;
		if (n.flags & NOTE_SLIDE) {
			const float len = slide_length(i), y = float(t - slide_begin(i) - len * 0.5) / (len * 0.45f);
			d += p.slide_db * std::exp(-y * y);
		}
		return d;
	}

	struct Now {
		float hertz, gain_db, effort, swing, width;
	};

	// Moves everything on by one block. False: silent.
	bool perform(const Block &b, Now &r) {
		while (next < notes.size() && !glide_ready && joined(next) && (notes[next].flags & NOTE_SLIDE) && sounding && b.t0 >= slide_begin(next) - 1e-7) {
			from = pitch_at(b.t0);
			to = notes[next].pitch;
			glide_start = b.t0;
			glide_seconds = slide_length(next);
			glide_ready = true;
		}
		while (next < notes.size() && b.t0 >= notes[next].start - 1e-7) {
			begin(b.t0);
		}
		if (sounding && b.t0 >= notes[cur].end - 1e-7 && !joined(cur + 1)) {
			sounding = false;
		}
		if (cur < 0 || (!sounding && env2 < 1e-5f)) {
			env1 = env2 = 0;
			return false;
		}
		const P &p = params(cur);
		const float dt = b.frames / b.rate;
		const double t = b.t1;
		const Curve *c = part->controls;

		// Loudness
		const float loud = swell(c[CTL_LOUD].eval(t, LOUD_DEFAULT), b.expression_db, p.dynamics_db);
		smooth_loud += (loud - smooth_loud) * (1 - std::exp(-dt / 0.02f));
		const float effort = clamp01((smooth_loud - 1) / 14);
		if (sounding) {
			const float k = 1 - std::exp(-dt / (attack * 0.28f));
			env1 += (1 - env1) * k;
			env2 += (env1 - env2) * k;
		} else {
			const float k = std::exp(-6.9f * dt / p.release_seconds);
			env1 *= k;
			env2 *= k;
		}
		accent *= std::exp(-dt / p.accent_seconds);
		// Vibrato
		vib_age += dt;
		if (vib_age > p.vibrato_delay) {
			vib_env += (1 - vib_env) * (1 - std::exp(-dt / std::max(p.vibrato_fade * 0.5f, 0.001f)));
		}
		const float wander = p.vibrato_spread;
		const float vib_hz = c[CTL_RATE].eval(t, p.vibrato_hertz) * (1 + wander * drift_rate.step(random));
		vib_phase += TAU_F * vib_hz * dt;
		if (vib_phase > TAU_F) {
			vib_phase -= TAU_F;
		}
		const float width = c[CTL_VIB].eval(t, p.vibrato_cents) * std::max(0.0f, 1 + 2 * wander * drift_width.step(random)) * vib_env;
		const float swing = std::sin(vib_phase + 0.25f * std::sin(vib_phase)); // Leans over a little, as a rolling finger does.
		// Pitch
		onset_cents *= std::exp(-dt / 0.045f);
		const float cents = width * (swing + p.vibrato_centre) + onset_cents + p.drift_cents * drift_pitch.step(random) + c[CTL_BEND].eval(t, 0);
		const float hz = hertz(pitch_at(t) + cents * 0.01f);

		float gain_db = loud_db(smooth_loud, p.dynamics_db) + accent + p.drift_db * drift_level.step(random) + p.output_db;
		if (p.vibrato_cents > 0) {
			gain_db += p.vibrato_db * swing * std::min(1.5f, width / 15);
		}
		gain_db -= dip(cur, t) + (size_t(cur) + 1 < notes.size() ? dip(cur + 1, t) : 0);
		even += (even_target - even) * (1 - std::exp(-dt / 0.05f));

		r = { hz, gain_db, effort, swing, width };
		return true;
	}
};

// --- Bow --------------------------------------------------------------------------------------

struct BowLine : HeldLine<BowParams> {
	float phase = 0, cycle = 1, strength = 1, slip = 0, inc = 0, level = 0, noise_level = 0;
	Svf low, hair;

	using HeldLine::HeldLine;

	void process(const Block &b, float *r_out) {
		Now now;
		if (!perform(b, now)) {
			level = 0;
			return;
		}
		const BowParams &p = params(cur);
		const float dt = b.frames / b.rate;
		const double t = b.t1;
		const float level_to = 0.25f * db(now.gain_db) * env2 * even;
		const float inc_to = now.hertz / b.rate;
		const float tone = part->controls[CTL_TONE].eval(t, 0);
		const float bright = now.effort + accent * 0.03f + 0.02f * drift_tone.step(random);
		const float cutoff = std::clamp(p.bright_hz * std::pow(p.bright_ratio, bright) * std::exp2(1.5f * tone), now.hertz * 1.5f, b.rate * 0.4f);
		low.set(cutoff, p.bright_q, b.rate);
		hair.set(p.noise_hertz * std::exp2(0.5f * tone), 0.5f, b.rate);
		burst *= std::exp(-dt / 0.045f);
		scratch *= std::exp(-dt / p.scratch_seconds);
		const float air = part->controls[CTL_AIR].eval(t, 1);
		const float noise_to = (p.noise + p.noise_attack * burst) * air;

		const float step = 1.0f / b.frames;
		const float dlevel = (level_to - level) * step, dinc = (inc_to - (inc > 0 ? inc : inc_to)) * step, dnoise = (noise_to - noise_level) * step;
		if (inc <= 0) {
			inc = inc_to;
		}
		const float rough = p.scratch * scratch;
		const float slip_fade = std::exp(-inc_to * 9);
		for (int i = 0; i < b.frames; i++) {
			level += dlevel;
			inc += dinc;
			noise_level += dnoise;
			const float w = inc * cycle;
			phase += w;
			if (phase >= 1) { // The string slips under the bow.
				phase -= 1;
				const float j = p.jitter + 0.03f * rough;
				cycle = std::clamp(1 + j * random.signed_unit() * 1.7f, 0.7f, 1.4f);
				strength = 1 + p.shimmer * random.signed_unit() + rough * 0.6f * random.signed_unit();
				slip = 1;
			}
			// A rising ramp that falls back at each slip. The corner is rounded so that it does not alias.
			float s = 2 * phase - 1;
			if (phase < w) {
				const float x = phase / w;
				s -= x + x - x * x - 1;
			} else if (phase > 1 - w) {
				const float x = (phase - 1) / w;
				s -= x * x + x + x + 1;
			}
			if (rough > 0.001f) { // Extra slips
				float q = phase * 2.07f + 0.3f;
				q -= std::floor(q);
				s += rough * 0.7f * (2 * q - 1);
			}
			slip *= slip_fade;
			float lo, ba, lo2, ba2;
			low.step(s * strength, lo, ba);
			hair.step(random.signed_unit(), lo2, ba2);
			const float hiss = ba2 * noise_level * (1 - p.noise_slip + p.noise_slip * 2.2f * slip);
			r_out[i] += (lo + hiss) * level;
		}
	}
};

struct BowGroup : GroupPlayer {
	std::vector<Part> parts;
	std::vector<std::unique_ptr<BowLine>> lines;
	ModalBank body, ring;
	std::vector<float> even_table;

	BowGroup(const Instrument &p_instrument, const std::vector<Part> &p_parts, float p_rate, uint32_t p_seed) :
			parts(p_parts) {
		const BowParams p = p_instrument.params<BowParams>();
		// Main resonances from the file
		Random r(uint32_t(p.body_seed));
		for (size_t i = 0; i + 2 < p_instrument.modes.size(); i += 3) {
			const float g = db(p_instrument.modes[i + 2]) * (i / 3 % 2 ? -1.0f : 1.0f);
			const float side = p.width * 0.35f * r.signed_unit();
			body.add_q(p_instrument.modes[i] * p.body_scale, p_instrument.modes[i + 1], g * (1 - side), g * (1 + side), p_rate);
		}
		// Many small ones, always the same for one seed
		for (float f = 260; f < 9500;) {
			f *= 1.052f + 0.026f * r.signed_unit();
			const float hill = std::log2(f / p.hill_hertz), top = std::log2(std::max(f / p.top_hertz, 1.0f));
			float g = db(-6 + p.hill_db * std::exp(-2.0f * hill * hill) - p.top_slope * top + p.plate_spread_db * r.signed_unit());
			g *= r.unit() < 0.5f ? -1 : 1;
			const float side = p.width * 1.2f * r.signed_unit();
			const float q = p.plate_q * (f < 1500 ? 1 : std::pow(1500 / f, 0.35f));
			body.add_q(f * p.body_scale, q, g * (1 - side), g * (1 + side), p_rate);
		}
		// Very broad ones, so that no partial is lost
		body.add_q(420 * p.body_scale, 0.5f, 0.12f, 0.12f, p_rate);
		body.add_q(p.hill_hertz * p.body_scale, 0.45f, 0.18f * db(p.hill_db), 0.18f * db(p.hill_db), p_rate);

		for (float s : p_instrument.strings) {
			for (int h = 1; h <= 10; h++) {
				const float hz = hertz(s) * h, g = db(p.ring_db - 5 * std::log2(float(h)));
				ring.add(hz, 6.9f / (p.ring_seconds / (1 + 0.12f * h)), g * (1 + 0.4f * p.width * r.signed_unit()), g * (1 + 0.4f * p.width * r.signed_unit()), p_rate);
			}
		}

		// How loud the body makes each pitch, and what evens it out
		even_table.assign(128, 1);
		std::vector<float> strength(128, 0);
		double sum = 0;
		int count = 0;
		for (int k = 24; k < 108; k++) {
			float a = 0, ref = 0;
			for (int h = 1; h <= 14; h++) {
				const float hz = hertz(float(k)) * h;
				if (hz > p_rate * 0.4f) {
					break;
				}
				const float s = 1.0f / h / std::sqrt(1 + std::pow(hz / (p.bright_hz * std::sqrt(p.bright_ratio)), 4.0f));
				const float m = body.response(hz, p_rate);
				a += s * s * m * m;
				ref += s * s;
			}
			strength[k] = std::sqrt(a / ref);
			if (k >= 36 && k <= 84) {
				sum += std::log(strength[k]);
				count++;
			}
		}
		const float mean = float(std::exp(sum / count));
		for (int k = 24; k < 108; k++) {
			even_table[k] = std::pow(mean / strength[k], p.evenness) / mean;
		}

		uint32_t seed = p_seed * 97 + 13;
		for (const Part &part : parts) {
			int strings = 1;
			for (const Note &n : part.notes) {
				strings = std::max(strings, std::min(n.chord_size, 4));
			}
			for (int s = 0; s < strings; s++) {
				auto l = std::make_unique<BowLine>(seed += 7919);
				l->setup(p_instrument, part, s, p_rate);
				l->even_table = &even_table;
				if (!l->notes.empty()) {
					lines.push_back(std::move(l));
				}
			}
		}
	}

	double next_event(double p_after) const override {
		double t = 1e30;
		for (const auto &l : lines) {
			t = std::min(t, l->next_event(p_after));
		}
		return t;
	}
	void process(const Block &b) override {
		float in[BLOCK] = {};
		for (auto &l : lines) {
			l->process(b, in);
		}
		body.process(in, buf_l, buf_r, b.frames);
		if (ring.count) {
			ring.process(in, buf_l, buf_r, b.frames);
		}
	}
	int active() const override {
		int n = 0;
		for (const auto &l : lines) {
			n += l->sounding || l->env2 > 1e-4f;
		}
		return n;
	}
};

// --- Wind -------------------------------------------------------------------------------------

// Sine waves whose balance follows the breath, and the noise of the breath itself.
struct WindLine : HeldLine<WindParams> {
	static constexpr int LANES = 8, PARTIALS = 48, REEDS = 4;
	struct Reed {
		float phase = 0, inc = 0;
	};
	Reed reeds[REEDS];
	float amp[PARTIALS] = {}, step[PARTIALS] = {}, wobble[PARTIALS] = {};
	float noise_level = 0, puff = 0, flutter_phase = 0, close = 0;
	Svf air;
	bool started = false;
	const std::vector<float> *peaks = nullptr; // Triples: Hz, Q, dB

	using HeldLine::HeldLine;

	void process(const Block &b, float *r_left, float *r_right) {
		Now now;
		if (!perform(b, now)) {
			started = false;
			noise_level = 0;
			std::fill(amp, amp + PARTIALS, 0.0f);
			return;
		}
		const WindParams &p = params(cur);
		const Curve *c = part->controls;
		const float dt = b.frames / b.rate, octave = std::log2(now.hertz / 261.6f);
		if (!started) {
			started = true;
			for (Reed &r : reeds) {
				r.phase = p.reeds > 0.5f ? random.unit() : 0;
			}
			for (float &w : wobble) {
				w = random.signed_unit();
			}
		}
		puff = std::max(puff, burst); // begin() sets the burst.
		burst = 0;
		puff *= std::exp(-dt / p.puff_seconds);
		// The tongue flutters and shuts most of the air off.
		if (p.flutter > 0) {
			flutter_phase += dt * p.flutter_hertz * (1 + 0.12f * drift_rate.step(random));
			flutter_phase -= std::floor(flutter_phase);
			const float open = 0.5f + 0.5f * std::cos(TAU_F * flutter_phase);
			close += (p.flutter * (1 - open) - close) * (1 - std::exp(-dt / 0.004f));
		} else {
			close *= std::exp(-dt / 0.02f);
		}
		// Overtones follow the air: they arrive last and leave first.
		const float breath = clamp01(now.effort * std::sqrt(env2) + accent * 0.04f + 0.02f * drift_tone.step(random) + p.vibrato_tone * now.swing * std::min(1.5f, now.width / 15) - 0.5f * close);
		const float tone = c[CTL_TONE].eval(b.t1, 0);
		const float reach = p.reach_hertz * std::pow(p.reach_ratio, breath) * std::exp2(1.5f * tone);
		const int count = std::clamp(int(std::min(p.partials, std::min(b.rate * 0.42f, 15000.0f) / (now.hertz * 1.02f))), 1, PARTIALS);
		float target[PARTIALS] = {}, sum = 0;
		for (int k = 0; k < count; k++) {
			const float n = float(k + 1), hz = n * now.hertz, x = hz / reach;
			float level = -p.slope_db * std::log2(n) - p.reach_slope * 0.5f * std::log2(1 + x * x);
			if (k % 2) {
				level -= p.even_db;
			}
			if (k) {
				level -= std::max(0.0f, p.high_db * octave) + p.soft_db * (1 - breath);
			}
			if (p.bell_hertz > 1) {
				const float y = p.bell_hertz / hz;
				level -= 2.5f * std::log2(1 + y * y);
			}
			for (size_t i = 0; i + 2 < peaks->size(); i += 3) {
				const float y = (*peaks)[i + 1] * (hz / (*peaks)[i] - (*peaks)[i] / hz);
				level += (*peaks)[i + 2] / (1 + y * y);
			}
			wobble[k] += (random.signed_unit() * 14 - wobble[k]) * std::min(1.0f, dt * 9);
			target[k] = db(level + p.shimmer_db * wobble[k]);
			sum += target[k] * target[k];
		}
		// Brightness alone doesn't make a note louder: that is what V is for.
		const float gain = 0.2f * db(now.gain_db - 20 * close) * env2 / std::sqrt(sum + 1e-9f);
		for (int k = 0; k < PARTIALS; k++) {
			// Some start upside down, so that the peaks of the wave stay low.
			target[k] *= gain * (k == 1 || k == 2 || k == 3 || k % 7 == 0 ? (k ? -1.0f : 1.0f) : 1.0f);
			step[k] = (target[k] - amp[k]) / b.frames;
		}

		const int voices = p.reeds > 0.5f ? std::clamp(int(p.reeds + 1.5f), 2, REEDS) : 1;
		const float beat = p.beat_hertz * std::exp2(0.45f * (octave - 0.75f));
		float start[PARTIALS];
		std::copy(amp, amp + PARTIALS, start);
		const int lanes = (std::max(count, last_count) + LANES - 1) / LANES;
		last_count = count;
		for (int v = 0; v < voices; v++) {
			// One reed in tune, one a little below, one a little above, one an octave below.
			const float hz = v == 0 ? now.hertz : (v == 1 ? now.hertz - 0.85f * beat : (v == 2 ? now.hertz + 1.15f * beat : now.hertz * 0.5f));
			const float share = v == 0 ? 1 : db(v == 3 ? p.octave_db : p.side_db);
			const float side = v == 1 ? -p.width : (v == 2 ? p.width : 0);
			const float gl = share * std::sqrt(1 - side), gr = share * std::sqrt(1 + side);
			Reed &r = reeds[v];
			const float inc_to = hz / b.rate;
			if (r.inc <= 0) {
				r.inc = inc_to;
			}
			const float dinc = (inc_to - r.inc) / b.frames;
			std::copy(start, start + PARTIALS, amp);
			for (int i = 0; i < b.frames; i++) {
				r.inc += dinc;
				r.phase += r.inc;
				r.phase -= r.phase >= 1 ? 1 : 0;
				// Eight sine waves at a time: sin((n + 8)x) = 2 cos(8x) sin(nx) - sin((n - 8)x)
				const float x = TAU_F * r.phase, s1 = std::sin(x), c1 = std::cos(x);
				float s[LANES], q[LANES];
				float a0 = 0, a1 = s1;
				for (int j = 0; j < LANES; j++) {
					s[j] = a1;
					const float a2 = 2 * c1 * a1 - a0;
					a0 = a1;
					a1 = a2;
				}
				q[LANES - 1] = 0;
				for (int j = 0; j < LANES - 1; j++) {
					q[j] = -s[LANES - 2 - j];
				}
				const float c2 = 2 * c1 * c1 - 1, c4 = 2 * c2 * c2 - 1, c8 = 2 * (2 * c4 * c4 - 1);
				float o[LANES] = {};
				for (int l = 0; l < lanes; l++) {
					float *m = amp + l * LANES;
					const float *d = step + l * LANES;
					for (int j = 0; j < LANES; j++) {
						m[j] += d[j];
						o[j] += m[j] * s[j];
						const float z = c8 * s[j] - q[j];
						q[j] = s[j];
						s[j] = z;
					}
				}
				const float y = ((o[0] + o[1]) + (o[2] + o[3])) + ((o[4] + o[5]) + (o[6] + o[7]));
				r_left[i] += y * gl;
				r_right[i] += y * gr;
			}
		}

		air.set(std::clamp(p.noise_hertz * std::exp2(0.5f * tone) + p.noise_track * now.hertz, 100.0f, b.rate * 0.4f), p.noise_q, b.rate);
		// Soft notes lose less noise than tone, so they are breathier.
		const float hush = db(p.output_db + (now.gain_db - p.output_db) * (1 - p.noise_soft));
		const float noise_to = 0.2f * hush * c[CTL_AIR].eval(b.t1, 1) * (p.noise * env2 + p.puff * puff) * (1 + 1.5f * close);
		const float dn = (noise_to - noise_level) / b.frames;
		for (int i = 0; i < b.frames; i++) {
			noise_level += dn;
			float lo, ba;
			air.step(random.signed_unit(), lo, ba);
			r_left[i] += ba * noise_level;
			r_right[i] += ba * noise_level;
		}
	}
	int last_count = 0;
};

struct WindGroup : GroupPlayer {
	std::vector<Part> parts;
	std::vector<std::unique_ptr<WindLine>> lines;
	std::vector<float> peaks;

	WindGroup(const Instrument &p_instrument, const std::vector<Part> &p_parts, float p_rate, uint32_t p_seed) :
			parts(p_parts), peaks(p_instrument.modes) {
		uint32_t seed = p_seed * 53 + 7;
		for (const Part &part : parts) {
			int reeds = 1;
			for (const Note &n : part.notes) {
				reeds = std::max(reeds, std::min(n.chord_size, 8));
			}
			for (int s = 0; s < reeds; s++) {
				auto l = std::make_unique<WindLine>(seed += 7919);
				l->setup(p_instrument, part, s, p_rate);
				l->peaks = &peaks;
				if (!l->notes.empty()) {
					lines.push_back(std::move(l));
				}
			}
		}
	}
	double next_event(double p_after) const override {
		double t = 1e30;
		for (const auto &l : lines) {
			t = std::min(t, l->next_event(p_after));
		}
		return t;
	}
	void process(const Block &b) override {
		for (auto &l : lines) {
			l->process(b, buf_l, buf_r);
		}
	}
	int active() const override {
		int n = 0;
		for (const auto &l : lines) {
			n += l->sounding || l->env2 > 1e-4f;
		}
		return n;
	}
};

// --- Strike -----------------------------------------------------------------------------------

struct StrikeVoice {
	static constexpr int LANES = ModalBank::LANES, MAX_LANES = 16;
	struct Lane {
		float pr[LANES], pi[LANES], zr[LANES], zi[LANES], gl[LANES], gr[LANES];
	};
	Lane lanes[MAX_LANES];
	int used = 0;
	float pitch = 0;
	double end = 0;
	float rise = 0, rise2 = 0, rise_k = 1;
	bool released = false, held = false;
	float knock_env = 0, knock_k = 0, knock_level = 0, knock_state = 0, knock_state2 = 0, knock_a = 1;
	float release_seconds = 0.2f;
	bool damped = true;
	uint32_t age = 0;
	int check = 0;

	float loudness() const {
		float a = 0;
		for (int k = 0; k < used; k++) {
			for (int j = 0; j < LANES; j++) {
				a = std::max(a, (std::fabs(lanes[k].zr[j]) + std::fabs(lanes[k].zi[j])) * (std::fabs(lanes[k].gl[j]) + std::fabs(lanes[k].gr[j])));
			}
		}
		return a;
	}
	void damp(float p_seconds, float p_rate) {
		const float r = std::exp(-6.9f / (p_seconds * p_rate));
		for (int k = 0; k < used; k++) {
			for (int j = 0; j < LANES; j++) {
				lanes[k].pr[j] *= r;
				lanes[k].pi[j] *= r;
			}
		}
		released = true;
	}
	void process(float *r_left, float *r_right, float *r_knock, int p_frames, Random &r) {
		float e[BLOCK];
		for (int i = 0; i < p_frames; i++) {
			rise += (1 - rise) * rise_k; // Felt gives way before it pushes, so the start is soft.
			rise2 += (rise - rise2) * rise_k;
			e[i] = rise2;
		}
		for (int k = 0; k < used; k++) {
			Lane &l = lanes[k];
			for (int i = 0; i < p_frames; i++) {
				float sl[LANES], sr[LANES];
				for (int j = 0; j < LANES; j++) {
					const float zr = l.pr[j] * l.zr[j] - l.pi[j] * l.zi[j];
					const float zi = l.pr[j] * l.zi[j] + l.pi[j] * l.zr[j];
					l.zr[j] = zr;
					l.zi[j] = zi;
					sl[j] = zi * l.gl[j];
					sr[j] = zi * l.gr[j];
				}
				r_left[i] += e[i] * (((sl[0] + sl[1]) + (sl[2] + sl[3])) + ((sl[4] + sl[5]) + (sl[6] + sl[7])));
				r_right[i] += e[i] * (((sr[0] + sr[1]) + (sr[2] + sr[3])) + ((sr[4] + sr[5]) + (sr[6] + sr[7])));
			}
		}
		if (knock_env > 1e-4f) {
			for (int i = 0; i < p_frames; i++) {
				knock_state += (r.signed_unit() * knock_env - knock_state) * knock_a;
				knock_state2 += (knock_state - knock_state2) * knock_a;
				knock_env *= knock_k;
				r_knock[i] += knock_state2 * knock_level * rise2;
			}
		}
		// The highest partials die first. Stop calculating them once nobody can hear them.
		if (++check >= 24) {
			check = 0;
			while (used > 0) {
				float a = 0;
				const Lane &l = lanes[used - 1];
				for (int j = 0; j < LANES; j++) {
					a = std::max(a, (std::fabs(l.zr[j]) + std::fabs(l.zi[j])) * (std::fabs(l.gl[j]) + std::fabs(l.gr[j])));
				}
				if (a > 8e-6f) {
					break;
				}
				used--;
			}
		}
	}
};

struct StrikeGroup : GroupPlayer {
	static constexpr int VOICES = 40;
	std::vector<Part> parts;
	std::vector<std::vector<StrikeParams>> technique; // For each part
	std::vector<size_t> next;
	std::vector<float> modes; // Ratios of the partials, if the instrument is not a string.
	std::unique_ptr<StrikeVoice[]> voices{ new StrikeVoice[VOICES] };
	ModalBank frame; // Wood and iron that answer the thump
	Random random;
	uint32_t clock = 0;
	float rate;
	float trem_phase = 0;
	StrikeParams base;
	float board[64]; // A fixed pattern of strong and weak regions, like one particular soundboard.
	double now = 0;

	StrikeGroup(const Instrument &p_instrument, const std::vector<Part> &p_parts, float p_rate, uint32_t p_seed) :
			parts(p_parts), modes(p_instrument.modes), random(p_seed * 31 + 5), rate(p_rate) {
		base = p_instrument.params<StrikeParams>();
		for (const Part &p : parts) {
			std::vector<StrikeParams> list;
			for (const std::string &t : p.techniques) {
				list.push_back(p_instrument.params<StrikeParams>(t));
			}
			technique.push_back(list);
			next.push_back(0);
		}
		Random r(77);
		for (float &b : board) {
			b = r.signed_unit();
		}
		for (float f = 70; f < 2600; f *= 1.14f + 0.05f * r.signed_unit()) {
			const float g = (r.unit() < 0.5f ? -1 : 1) * (0.5f + 0.5f * r.unit());
			const float side = base.width * r.signed_unit();
			frame.add_q(f, 7 + 5 * r.unit(), g * (1 - side), g * (1 + side), rate);
		}
	}

	double next_event(double p_after) const override {
		double t = 1e30;
		for (size_t i = 0; i < parts.size(); i++) {
			if (next[i] < parts[i].notes.size()) {
				t = std::min(t, parts[i].notes[next[i]].start);
			}
		}
		for (int i = 0; i < VOICES; i++) {
			if (voices[i].used && !voices[i].released && !voices[i].held && voices[i].end > p_after) {
				t = std::min(t, voices[i].end);
			}
		}
		return t;
	}

	void strike(const Note &n, const Part &part, const StrikeParams &p, float expression_db) {
		StrikeVoice *v = nullptr;
		for (int i = 0; i < VOICES; i++) {
			StrikeVoice &o = voices[i];
			if (o.used && std::fabs(o.pitch - n.pitch) < 0.01f && !(o.released && o.release_seconds < 0.08f)) {
				o.release_seconds = 0.07f; // The same string is struck again.
				o.damp(0.07f, rate);
			}
		}
		for (int i = 0; i < VOICES && !v; i++) {
			if (!voices[i].used) {
				v = &voices[i];
			}
		}
		if (!v) {
			float best = 1e30f;
			for (int i = 0; i < VOICES; i++) {
				const float a = voices[i].loudness() * (voices[i].released ? 0.3f : 1);
				if (a < best) {
					best = a;
					v = &voices[i];
				}
			}
		}
		const float loud = swell(part.controls[CTL_LOUD].eval(n.start, LOUD_DEFAULT), expression_db, p.dynamics_db) + ((n.flags & NOTE_ACCENT) ? 2 : 0) + ((n.flags & NOTE_GRACE) ? -1.5f : 0);
		if (loud <= 0) {
			return;
		}
		const float effort = clamp01((loud - 1) / 14);
		const float tone = part.controls[CTL_TONE].eval(n.start, 0), bite = part.controls[CTL_BITE].eval(n.start, 1);
		const float octave = (n.pitch - 60) / 12;
		const float f0 = hertz(n.pitch + part.controls[CTL_BEND].eval(n.start, 0) * 0.01f);
		const float gain = 0.18f * db(loud_db(loud, p.dynamics_db) + p.output_db + p.key_db * octave + 1.5f * p.vary * random.signed_unit());
		const float hammer = p.hammer_hertz * std::exp2(p.hammer_octaves * (effort - 0.5f) + p.hammer_track * octave + 1.5f * tone + p.vary * random.signed_unit());
		const float place = std::clamp(p.strike_place * (1 + 0.5f * p.vary * random.signed_unit()), 0.02f, 0.5f);
		const float stiff = p.stiffness * std::pow(p.stiffness_octave, octave);
		const float t60 = p.decay_seconds * std::pow(p.decay_octave, octave);
		const float pan = std::clamp(p.pan_octave * octave, -0.6f, 0.6f);

		const int partials = modes.empty() ? 64 : int(modes.size() / 3);
		StrikeVoice::Lane *lane = nullptr;
		int count = 0;
		Random fixed(uint32_t(n.pitch * 8) * 131 + 17); // The same for each stroke on one string
		for (int k = 1; k <= partials && count < StrikeVoice::LANES * StrikeVoice::MAX_LANES; k++) {
			float hz, decay = t60, level = 0;
			if (modes.empty()) {
				hz = f0 * k * std::sqrt((1 + stiff * k * k) / (1 + stiff));
				const float comb = std::fabs(std::sin(3.14159265f * k * place));
				level = 20 * std::log10(0.06f + 0.94f * comb) - p.slope_db * std::log2(float(k));
			} else {
				hz = f0 * modes[k * 3 - 3];
				decay = t60 * modes[k * 3 - 2];
				level = modes[k * 3 - 1];
			}
			const float r1 = fixed.signed_unit(), r2 = fixed.signed_unit(), r3 = fixed.signed_unit();
			if (hz > rate * 0.45f || hz > 16000) {
				if (modes.empty()) {
					break;
				}
				continue;
			}
			const float h = hz / hammer;
			level -= p.hammer_slope * 0.5f * std::log2(1 + h * h);
			level -= 6 * std::log2(1 + (p.low_hertz / hz) * (p.low_hertz / hz));
			const float where = std::clamp(std::log2(hz / 40) * 7, 0.0f, 62.0f);
			level += p.spread_db * (0.7f * lerp(board[int(where)], board[int(where) + 1], where - int(where)) + 0.6f * r1);
			const float amp = gain * db(level);
			if (amp < 2e-6f) {
				continue;
			}
			const float side = std::clamp(pan + p.width * r2, -0.9f, 0.9f);
			const float gl = std::sqrt((1 - side) * 0.5f) * 1.414f, gr = std::sqrt((1 + side) * 0.5f) * 1.414f;
			const float sigma = 6.9f / decay + p.decay_high * (hz * 0.001f) * (hz * 0.001f);
			const bool two = p.second_share > 0.01f && p.first_ratio > 1.01f;
			for (int half = 0; half < (two ? 2 : 1); half++) {
				if (count >= StrikeVoice::LANES * StrikeVoice::MAX_LANES) {
					break;
				}
				if (count % StrikeVoice::LANES == 0) {
					lane = &v->lanes[count / StrikeVoice::LANES];
					*lane = StrikeVoice::Lane{};
				}
				const int j = count++ % StrikeVoice::LANES;
				const float s = two ? (half ? sigma * 0.75f : sigma * p.first_ratio) : sigma;
				const float a = amp * (two ? (half ? p.second_share : 1 - p.second_share) : 1);
				const float cents = half ? p.detune_cents * (0.6f + 0.4f * r3) : 0;
				const float w = TAU_F * hz * std::exp2(cents / 1200) / rate, r = std::exp(-s / rate);
				lane->pr[j] = r * std::cos(w);
				lane->pi[j] = r * std::sin(w);
				lane->zr[j] = k % 2 ? 1.0f : -1.0f;
				lane->zi[j] = 0;
				lane->gl[j] = a * gl;
				lane->gr[j] = a * gr * (half ? 1 : 1);
			}
		}
		v->used = (count + StrikeVoice::LANES - 1) / StrikeVoice::LANES;
		v->pitch = n.pitch;
		v->end = n.end;
		v->rise = v->rise2 = 0;
		v->rise_k = 1 - std::exp(-1 / (std::max(p.attack_seconds * lerp(1.8f, 0.5f, effort) * std::exp2(-0.4f * octave) / std::max(bite, 0.2f), 0.00002f) * rate));
		v->released = v->held = false;
		v->damped = p.damped > 0.5f && n.pitch < p.undamped_pitch;
		v->release_seconds = p.release_seconds;
		v->knock_env = 1;
		v->knock_k = std::exp(-2.3f / (p.knock_seconds * rate));
		v->knock_level = 6 * gain * db(p.knock_db) * (0.6f + 0.4f * bite);
		v->knock_state = v->knock_state2 = 0;
		v->knock_a = 1 - std::exp(-TAU_F * std::min(p.knock_hertz * std::exp2(1.5f * (effort - 0.5f)), rate * 0.4f) / rate);
		v->age = clock++;
		v->check = 0;
	}

	void process(const Block &b) override {
		for (size_t i = 0; i < parts.size(); i++) {
			const std::vector<Note> &notes = parts[i].notes;
			while (next[i] < notes.size() && b.t0 >= notes[next[i]].start - 1e-7) {
				const Note &n = notes[next[i]++];
				strike(n, parts[i], technique[i][n.technique], b.expression_db);
			}
		}
		float pedal = 0;
		for (const Part &p : parts) {
			pedal = std::max(pedal, p.controls[CTL_PEDAL].eval(b.t0, 0));
		}
		float knock[BLOCK] = {};
		float l[BLOCK] = {}, r[BLOCK] = {};
		bool knocking = false;
		for (int i = 0; i < VOICES; i++) {
			StrikeVoice &v = voices[i];
			if (!v.used) {
				continue;
			}
			if (!v.released && v.damped && b.t0 >= v.end - 1e-7) {
				if (pedal < 0.9f) {
					v.damp(v.release_seconds * lerp(1, 10, smooth(pedal / 0.9f)), rate);
				} else {
					v.held = true;
				}
			}
			knocking = knocking || v.knock_env > 1e-4f;
			v.process(l, r, knock, b.frames, random);
		}
		frame.process(knock, l, r, b.frames);
		if (base.vibrato_db > 0) {
			trem_phase += TAU_F * base.vibrato_hertz * b.frames / b.rate;
			const float a = std::sin(trem_phase), gl = db(base.vibrato_db * 0.5f * a), gr = db(-base.vibrato_db * 0.2f * a);
			for (int i = 0; i < b.frames; i++) {
				l[i] *= gl;
				r[i] *= gr;
			}
		}
		for (int i = 0; i < b.frames; i++) {
			buf_l[i] += l[i];
			buf_r[i] += r[i];
		}
	}
	int active() const override {
		int n = 0;
		for (int i = 0; i < VOICES; i++) {
			n += voices[i].used > 0;
		}
		return n;
	}
};

// --- Renderer ---------------------------------------------------------------------------------

Renderer::Renderer(Score p_score, const InstrumentFinder &p_find, float p_rate, uint32_t p_seed, const std::string &p_only, double p_from) :
		score(std::move(p_score)), rate(p_rate) {
	const double warm_up = std::max(0.0, p_from - 4);
	if (warm_up > 0) {
		for (Part &p : score.parts) {
			p.notes.erase(std::remove_if(p.notes.begin(), p.notes.end(), [&](const Note &n) { return n.start < warm_up; }), p.notes.end());
		}
		frame = uint64_t(warm_up * rate) / BLOCK * BLOCK;
	}
	auto say = [&](const Place &p_place, const std::string &p_text) {
		score.messages.push_back({ p_place.line, p_place.column, p_text });
	};
	std::string room_name = "hall";
	Place room_place;
	float room_db = 0;
	for (const Group &g : score.groups) {
		if (const GroupOption *o = g.find_option("room")) {
			room_name = o->value;
			room_place = o->place;
		}
		room_db += g.option("room_db", 0);
	}
	for (size_t i = 0; i < score.groups.size(); i++) {
		const Group &g = score.groups[i];
		std::vector<Part> parts;
		for (const Part &p : score.parts) {
			if (p.group == int(i) && !p.notes.empty()) {
				parts.push_back(p);
			}
		}
		if (parts.empty() || (!p_only.empty() && p_only != g.label)) {
			continue;
		}
		std::string name = g.option_text("instrument", g.label.c_str());
		std::transform(name.begin(), name.end(), name.begin(), [](char c) { return c >= 'A' && c <= 'Z' ? char(c + 32) : (c == ' ' ? '_' : c); });
		const Instrument *instrument = p_find(name.empty() ? "piano" : name);
		if (!instrument) {
			const GroupOption *o = g.find_option("instrument");
			say(o ? o->place : g.place, "There is no instrument \"" + name + "\"");
			continue;
		}
		for (const Part &p : parts) {
			for (size_t k = 0; k < p.techniques.size(); k++) {
				if (!p.techniques[k].empty() && !instrument->techniques.count(p.techniques[k])) {
					say(p.technique_places[k], "\"" + name + "\" has no technique @" + p.techniques[k]);
				}
			}
		}
		std::unique_ptr<GroupPlayer> player;
		const uint32_t seed = p_seed + uint32_t(i) * 1009;
		if (instrument->family == "bow") {
			player = std::make_unique<BowGroup>(*instrument, parts, rate, seed);
		} else if (instrument->family == "wind") {
			player = std::make_unique<WindGroup>(*instrument, parts, rate, seed);
		} else {
			player = std::make_unique<StrikeGroup>(*instrument, parts, rate, seed);
		}
		const float gain = db(g.option("gain", 0)), pan = std::clamp(g.option("pan", 0), -1.0f, 1.0f);
		player->label = g.label;
		player->gain_l = gain * std::sqrt(1 - pan);
		player->gain_r = gain * std::sqrt(1 + pan);
		player->room = db(g.option("send", -9));
		groups.push_back(std::move(player));
	}
	if (room_name != "none") {
		const Instrument *r = p_find("room_" + room_name);
		if (!r || r->family != "room") {
			say(room_place, "There is no room \"" + room_name + "\"");
		} else {
			room = std::make_unique<Room>();
			room->setup(r->params<RoomParams>(), rate);
			room_gain = db(room_db);
		}
	}
	limiter = std::make_unique<Limiter>();
	limiter->setup(rate);
	while (get_seconds() < p_from) {
		float l[256], r[256];
		render(l, r, int(std::min<uint64_t>(256, uint64_t(std::ceil((p_from - get_seconds()) * rate)))));
	}
}

Renderer::~Renderer() {}

void Renderer::render(float *r_left, float *r_right, int p_frames) {
	int done = 0;
	while (done < p_frames) {
		// Pieces lie on a fixed grid in time, so that the sound doesn't depend on the size of the caller's buffer.
		int n = std::min(BLOCK - int(frame % BLOCK), p_frames - done);
		const double t0 = double(frame) / rate;
		// Notes begin on their exact sample.
		for (const auto &g : groups) {
			const double e = g->next_event(t0 + 0.5 / rate);
			const int64_t k = int64_t(std::llround(std::min((e - t0) * rate, 1e6)));
			if (k > 0 && k < n) {
				n = int(k);
			}
		}
		const Block b{ t0, double(frame + n) / rate, n, rate, expression_db };
		float l[BLOCK] = {}, r[BLOCK] = {}, sl[BLOCK] = {}, sr[BLOCK] = {};
		for (auto &g : groups) {
			std::fill(g->buf_l, g->buf_l + n, 0.0f);
			std::fill(g->buf_r, g->buf_r + n, 0.0f);
			g->process(b);
			for (int i = 0; i < n; i++) {
				const float x = g->buf_l[i] * g->gain_l, y = g->buf_r[i] * g->gain_r;
				l[i] += x;
				r[i] += y;
				sl[i] += x * g->room;
				sr[i] += y * g->room;
			}
		}
		if (room) {
			for (int i = 0; i < n; i++) {
				sl[i] *= room_gain;
				sr[i] *= room_gain;
			}
			room->process(sl, sr, l, r, n);
		}
		limiter->process(l, r, n);
		float peak = 0;
		for (int i = 0; i < n; i++) {
			peak = std::max(peak, std::max(std::fabs(l[i]), std::fabs(r[i])));
			r_left[done + i] = l[i];
			r_right[done + i] = r[i];
		}
		silent_frames = peak < 3e-5f ? silent_frames + n : 0;
		frame += n;
		done += n;
	}
}

bool Renderer::is_finished() const {
	return get_seconds() > score.length && silent_frames > uint64_t(rate * 0.25f);
}

int Renderer::get_active_notes() const {
	int n = 0;
	for (const auto &g : groups) {
		n += g->active();
	}
	return n;
}

void Renderer::set_expression(float p_db) {
	expression_db = p_db;
}

} // namespace sanchaek_synth
