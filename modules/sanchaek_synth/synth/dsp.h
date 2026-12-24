/**************************************************************************/
/*  dsp.h                                                                 */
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

// Signal building blocks shared by every instrument family. No engine types, no allocation while playing.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace sanchaek_synth {

constexpr float TAU_F = 6.28318530718f;

inline float db(float p_db) { return std::pow(10.0f, p_db * 0.05f); }
inline float hertz(float p_pitch) { return 440.0f * std::exp2((p_pitch - 69.0f) / 12.0f); }
inline float lerp(float a, float b, float x) { return a + (b - a) * x; }
inline float clamp01(float x) { return x < 0 ? 0 : (x > 1 ? 1 : x); }
inline float smooth(float x) {
	x = clamp01(x);
	return x * x * (3 - 2 * x);
}

struct Random {
	uint32_t state = 1;
	explicit Random(uint32_t p_seed = 1) :
			state(p_seed * 2654435761u + 0x9E3779B9u) {
		if (!state) {
			state = 1;
		}
		next();
		next();
	}
	uint32_t next() {
		state ^= state << 13;
		state ^= state >> 17;
		state ^= state << 5;
		return state;
	}
	float signed_unit() { return float(int32_t(next())) * (1.0f / 2147483648.0f); }
	float unit() { return float(next() >> 8) * (1.0f / 16777216.0f); }
};

// Slow random movement with an average size of 1.
struct Drift {
	float a = 0, b = 0, k = 0, gain = 1;
	void setup(float p_hz, float p_rate) {
		k = 1 - std::exp(-TAU_F * p_hz / p_rate);
		gain = 1.0f / std::sqrt(k * 0.25f * (1.0f / 3.0f) * 1.0f + 1e-12f);
	}
	float step(Random &r) {
		a += (r.signed_unit() - a) * k;
		b += (a - b) * k;
		return std::clamp(b * gain, -2.5f, 2.5f);
	}
};

// State-variable filter after Simper: clean while its frequency moves.
struct Svf {
	float s1 = 0, s2 = 0, a1 = 0, a2 = 0, a3 = 0, k = 1;
	void set(float p_hz, float p_q, float p_rate) {
		const float g = std::tan(3.14159265f * std::min(p_hz, p_rate * 0.45f) / p_rate);
		k = 1 / p_q;
		a1 = 1 / (1 + g * (g + k));
		a2 = g * a1;
		a3 = g * a2;
	}
	void step(float in, float &r_low, float &r_band) {
		const float d = in - s2;
		const float v1 = a1 * s1 + a2 * d;
		const float v2 = s2 + a2 * s1 + a3 * d;
		s1 = 2 * v1 - s1;
		s2 = 2 * v2 - s2;
		r_low = v2;
		r_band = k * v1;
	}
};

// Many resonances side by side, eight at a time so that the compiler can use vector instructions.
struct ModalBank {
	static constexpr int LANES = 8;
	struct Lane {
		float pr[LANES] = {}, pi[LANES] = {}, zr[LANES] = {}, zi[LANES] = {}, gl[LANES] = {}, gr[LANES] = {};
	};
	std::vector<Lane> lanes;
	int count = 0;

	void clear() {
		lanes.clear();
		count = 0;
	}
	// A resonance whose loudest point has the level p_left / p_right.
	void add(float p_hz, float p_decay_per_second, float p_left, float p_right, float p_rate) {
		if (p_hz >= p_rate * 0.45f) {
			return;
		}
		if (count % LANES == 0) {
			lanes.emplace_back();
		}
		Lane &l = lanes.back();
		const int j = count++ % LANES;
		const float r = std::exp(-p_decay_per_second / p_rate), w = TAU_F * p_hz / p_rate;
		l.pr[j] = r * std::cos(w);
		l.pi[j] = r * std::sin(w);
		l.gl[j] = p_left * (1 - r) * 2;
		l.gr[j] = p_right * (1 - r) * 2;
	}
	void add_q(float p_hz, float p_q, float p_left, float p_right, float p_rate) {
		add(p_hz, 3.14159265f * p_hz / p_q, p_left, p_right, p_rate);
	}
	void process(const float *p_in, float *r_left, float *r_right, int p_frames) {
		for (Lane &l : lanes) {
			for (int i = 0; i < p_frames; i++) {
				const float x = p_in[i];
				float sl[LANES], sr[LANES];
				for (int j = 0; j < LANES; j++) {
					const float zr = l.pr[j] * l.zr[j] - l.pi[j] * l.zi[j] + x;
					const float zi = l.pr[j] * l.zi[j] + l.pi[j] * l.zr[j];
					l.zr[j] = zr;
					l.zi[j] = zi;
					sl[j] = zr * l.gl[j];
					sr[j] = zr * l.gr[j];
				}
				r_left[i] += ((sl[0] + sl[1]) + (sl[2] + sl[3])) + ((sl[4] + sl[5]) + (sl[6] + sl[7]));
				r_right[i] += ((sr[0] + sr[1]) + (sr[2] + sr[3])) + ((sr[4] + sr[5]) + (sr[6] + sr[7]));
			}
			for (int j = 0; j < LANES; j++) { // Keep silence free of very small numbers, which are slow.
				if (std::fabs(l.zr[j]) + std::fabs(l.zi[j]) < 1e-15f) {
					l.zr[j] = l.zi[j] = 0;
				}
			}
		}
	}
	// Strength of the response to a steady sine (left and right together).
	float response(float p_hz, float p_rate) const {
		float lr = 0, li = 0, rr = 0, ri = 0;
		const float c = std::cos(TAU_F * p_hz / p_rate), s = -std::sin(TAU_F * p_hz / p_rate);
		for (const Lane &l : lanes) {
			for (int j = 0; j < LANES; j++) {
				// Real part of a complex one-pole = half the sum of the pole and its mirror image.
				for (int m = -1; m <= 1; m += 2) {
					const float pi = l.pi[j] * m;
					const float dr = 1 - (l.pr[j] * c - pi * s), di = -(l.pr[j] * s + pi * c);
					const float q = 0.5f / (dr * dr + di * di + 1e-20f);
					lr += l.gl[j] * dr * q;
					li -= l.gl[j] * di * q;
					rr += l.gr[j] * dr * q;
					ri -= l.gr[j] * di * q;
				}
			}
		}
		return std::sqrt(0.5f * (lr * lr + li * li + rr * rr + ri * ri));
	}
};

struct RoomParams;

// A room: early reflections, then sixteen delays that feed each other.
class Room {
	static constexpr int LINES = 16;
	std::vector<float> pre[2], line[LINES], ap[2][4];
	size_t pre_pos = 0, pos[LINES] = {}, ap_pos[2][4] = {};
	float damp_state[LINES] = {}, damp_a[LINES] = {}, damp_g[LINES] = {};
	float depth = 0, cut_low[2] = {}; // Movement in samples; state of the low cut.
	int taps[2][10] = {};
	float tap_gain[2][10] = {};
	float early = 0.4f, late = 1, low_k = 0, high_k = 1, in_state[2] = {};
	int pre_samples = 1;
	float mod_phase = 0, mod_step = 0;

public:
	void setup(const RoomParams &p, float p_rate);
	void process(const float *p_left, const float *p_right, float *r_left, float *r_right, int p_frames);
};

// Looks a few milliseconds ahead and turns peaks down before they arrive.
class Limiter {
	std::vector<float> dl, dr;
	std::vector<float> need;
	size_t pos = 0;
	float gain = 1, release = 0;
	float ceiling = 0.89f;

public:
	void setup(float p_rate) {
		const size_t n = size_t(p_rate * 0.003f);
		dl.assign(n, 0);
		dr.assign(n, 0);
		need.assign(n, 1);
		release = 1 - std::exp(-1 / (0.25f * p_rate));
	}
	void process(float *l, float *r, int p_frames) {
		const size_t n = dl.size();
		const float attack = 1 - std::exp(-5.0f / float(n));
		for (int i = 0; i < p_frames; i++) {
			const float peak = std::max(std::fabs(l[i]), std::fabs(r[i]));
			need[pos] = peak > ceiling ? ceiling / peak : 1;
			float target = 1;
			if (peak > ceiling || gain < 0.9999f) {
				for (size_t j = 0; j < n; j++) {
					target = std::min(target, need[j]);
				}
			}
			gain += (target - gain) * (target < gain ? attack : release);
			std::swap(l[i], dl[pos]);
			std::swap(r[i], dr[pos]);
			l[i] = std::clamp(l[i] * gain, -ceiling, ceiling);
			r[i] = std::clamp(r[i] * gain, -ceiling, ceiling);
			pos = pos + 1 == n ? 0 : pos + 1;
		}
	}
};

} // namespace sanchaek_synth
