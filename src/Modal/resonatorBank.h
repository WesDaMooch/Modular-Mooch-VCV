

#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include "common.hpp"
#include "models.h"
#include "decay.h"
#include "stmlib/dsp/filter.h"


static constexpr int NUM_MODELS = 4; // TODO: is this used?
static constexpr int MODEL_BANK_SIZE = 2;


class ResonatorBank {
public:
	static constexpr int UPDATE_INTERVAL = 16;

	DecayEngine decayEngine;

	ResonatorBank() {
		for (Resonator& r : resonators)
			r.reset();
	}

	void setSampleRate(int sampleRate_) {
		sampleRate = std::max(sampleRate_, 1);

		maxFreq = sampleRate * 0.49f;
		freqSmoothCoef = 1.f - std::exp(-1.f / (freqSmoothTime * sampleRate));
		weightSmoothCoef = 1.f - std::exp(-1.f / (weightSmoothTime * sampleRate));

		decayEngine.setSampleRate(sampleRate);
	}

	void setMode(int mode, BaseModel* modelA, BaseModel* modelB, float mix) {
		if (mode < 0 || mode >= NUM_MODES)
			return;

		mix = mClamp(mix, 0.f, 1.f);
		Mode& m = modes[mode];

		if (m.modelA == modelA && m.modelB == modelB && m.mix == mix)
			return;

		m.modelA = modelA;
		m.modelB = modelB;
		m.mix = mix;
		dirty = true;
	}

	void setParams(float pitch_, float position_, float decay_,
		float timbre_, float timbreMod_, DecayEngine::Type type_) {

		if (pitch_ != pitch || position_ != position || decay_ != decay ||
			timbre_ != timbre || timbreMod_ != timbreMod || type_ != timbreType) {
			dirty = true;
		}

		pitch = pitch_;
		position = position_;
		decay = decay_;
		timbre = timbre_;
		timbreMod = timbreMod_;
		timbreType = type_;
	}

	float process(float in) {
		if (dirty && counter >= UPDATE_INTERVAL)
			update();

		if (counter < UPDATE_INTERVAL)
			counter++;

		float out = 0.f;
		for (Resonator& r : resonators) {

			if (r.state == State::FREE)
				continue;

			// Weight smoothing (fade in for new resonators, fade out for old ones)
			const float weightDifference = r.targetWeight - r.weight;

			if (weightDifference != 0.f) {
				r.weight += weightDifference * weightSmoothCoef;

				if (std::fabs(weightDifference) < 1e-6f)
					r.weight = r.targetWeight;
			}

			// Faded out, give the resonator back to the pool
			if (r.state == State::FADING && std::fabs(r.weight) < FREE_THRESHOLD) {
				r.weight = 0.f;
				r.state = State::FREE;
				continue;
			}


			// Frequency smoothing
			if (r.targetFreq > 0.f && r.currentFreq != r.targetFreq) {
				r.currentFreq += (r.targetFreq - r.currentFreq) * freqSmoothCoef;

				// Check if settled
				if (std::fabs(r.targetFreq - r.currentFreq) < 1e-4f * r.targetFreq)
					r.currentFreq = r.targetFreq;

				r.coefDirty = true;
			}

			if (r.coefDirty) {
				// Compute filter
				//const f = mClamp(r.freq, 20.f, maxFreq); //The clamp!
				r.svf.set_f_q<stmlib::FREQUENCY_FAST>(r.currentFreq / sampleRate, r.q);
				r.coefDirty = false;
			}

			// This damping when freq moves far is quite good, perhaps add later
			/*
			if (r.coefDirty) {
				float q = r.q;


				if (r.targetFreq > 0.f && r.freq > 0.f) {
					// How far is left to travel: 0 = arrived, 1 = an octave
					float distance = std::max(r.freq, r.targetFreq) / std::min(r.freq, r.targetFreq) - 1.f;
					float start = 1.f;
					const float dampStart = std::exp2(start / 12.f) - 1.f;  // half a semitone
					const float dampFull = std::exp2(start + 6.f / 12.f) - 1.f;  // four semitones
					float amount = mClamp((distance - dampStart) / (dampFull - dampStart), 0.f, 1.f);
					q += amount * (std::min(r.q, 2.f) - r.q);
				}


				r.svf.set_f_q<stmlib::FREQUENCY_FAST>(r.freq / sampleRate, q);
				r.coefDirty = false;
			}
			*/

			out += r.weight * r.svf.Process<stmlib::FILTER_MODE_BAND_PASS>(in);
		}

		return out;
	}


	// TODO: is this ever called
	void reset() {
		for (Resonator& r : resonators)
			r.reset();

		for (Mode& m : modes)
			m.resonator = -1;

		snap = true;

		counter = UPDATE_INTERVAL;
		dirty = true;
	}

	void getResonatorValues(
		std::array<float, NUM_MODES>& f,
		std::array<float, NUM_MODES>& w,
		std::array<float, NUM_MODES>& q) {

		for (int i = 0; i < NUM_MODES; i++) {
			const int idx = modes[i].resonator;

			if (idx < 0) {
				f[i] = 0.f;
				w[i] = 0.f;
				q[i] = 0.f;
				continue;
			}

			f[i] = resonators[idx].realFreq;
			w[i] = resonators[idx].weight;
			q[i] = resonators[idx].q;
		}
	}

	int getNumRunning() const {
		int n = 0;
		for (const Resonator& r : resonators) {
			if (r.state != State::FREE)
				n++;
		}
		return n;
	}

private:
	enum class State {
		FREE,
		ACTIVE,
		FADING
	};

	struct Resonator {
		stmlib::Svf svf;
		int mode = 0;
		State state = State::FREE;

		BaseModel* modelA = nullptr;
		BaseModel* modelB = nullptr;
		float mix = 0.f;

		float realFreq = 0.f;	// UI TODO: move to Mode
		float currentFreq = 0.f;
		float targetFreq = 0.f;

		float weight = 0.f;
		float targetWeight = 0.f;

		float q = 0.f;
		bool coefDirty = false;

		void reset() {
			svf.Init();
			modelA = nullptr;
			modelB = nullptr;
			mix = 0.f;
			mode = 0;
			state = State::FREE;
			realFreq = 0.f;
			currentFreq = 0.f;
			targetFreq = 0.f;
			weight = 0.f;
			targetWeight = 0.f;
			q = 0.f;
			coefDirty = false;
		}
	};

	struct Mode {
		BaseModel* modelA = nullptr;
		BaseModel* modelB = nullptr;
		float mix = 0.f;
		int resonator = -1;
	};

	struct ModeValue {
		float realFreq = 0.f;	// Unrestricted, for UI
		float freq = 0.f;		// Audible frequency, 0 = silent
		float weight = 0.f;
	};

	// Frequency (and weight) of one mode from a pair of models.
	// A model whose share of the mix is zero is not called.
	ModeValue evaluate(BaseModel* a, BaseModel* b, float mix, int mode, bool withWeight) const {
		if (!b) mix = 0.f;
		else if (!a) mix = 1.f;

		float freqA = 0.f, freqB = 0.f;
		float weightA = 0.f, weightB = 0.f;

		if (a && mix < 1.f) {
			freqA = a->frequency(mode, pitch);
			if (withWeight && freqA > 0.f)
				weightA = a->weight(mode, freqA, position);
		}

		if (b && mix > 0.f) {
			freqB = b->frequency(mode, pitch);
			if (withWeight && freqB > 0.f)
				weightB = b->weight(mode, freqB, position);
		}

		// If only one side exists use it, otherwise interp
		auto blend = [](float x, float y, float t) {
			if (x > 0.f && y > 0.f)
				return mInterp(t, x, y);
			return (x > 0.f) ? x : y;
		};

		// An out of range source counts as absent
		auto audible = [this](float x) { return x > maxFreq ? 0.f : x; };

		ModeValue v;
		v.realFreq = blend(freqA, freqB, mix);

		const float f = blend(audible(freqA), audible(freqB), mix);

		if (f > 0.f) {
			v.freq = mClamp(f, 20.f, maxFreq);
			v.weight = mInterp(mix, weightA, weightB);
		}

		return v;
	}

	int allocate() const {
		int steal = -1;

		for (int i = 0; i < NUM_RESONATORS; i++) {
			const Resonator& r = resonators[i];

			if (r.state == State::FREE)
				return i;
		}

		return steal;
	}

	void update() {

		bool pending = false;

		// If the model pair changes use a new resonator
		for (int i = 0; i < NUM_MODES; i++) {
			Mode& m = modes[i];

			if (!m.modelA && !m.modelB)
				continue;

			const int oldIdx = m.resonator;

			// No chnage of models
			if (oldIdx >= 0 &&
				resonators[oldIdx].modelA == m.modelA &&
				resonators[oldIdx].modelB == m.modelB)
				continue;

			const int newIdx = allocate();

			// No resonators available, try next update
			if (newIdx < 0) {
				pending = true;
				continue;
			}

			Resonator& newResonator = resonators[newIdx];

			if (oldIdx >= 0) {
				Resonator& oldResonator = resonators[oldIdx];

				newResonator.svf.Init();
				// Can copy filter states here but it rings,
				// TODO: could the states be dampended?

				oldResonator.state = State::FADING;
				oldResonator.targetWeight = 0.f;
			}
			else {
				newResonator.svf.Init();
			}

			newResonator.modelA = m.modelA;
			newResonator.modelB = m.modelB;
			newResonator.mix = m.mix;
			newResonator.mode = i;
			newResonator.state = State::ACTIVE;
			newResonator.weight = 0.f;
			newResonator.targetWeight = 0.f;
			newResonator.currentFreq = 0.f;
			newResonator.targetFreq = 0.f;
			newResonator.q = 0.f;
			newResonator.coefDirty = false;

			m.resonator = newIdx;
		}


		// Compute frequency and weight
		std::array<float, NUM_MODES> freqs = {};
		std::array<float, NUM_MODES> rawWeights = {};

		for (int i = 0; i < NUM_MODES; i++) {
			if (modes[i].resonator < 0)
				continue;

			Resonator& r = resonators[modes[i].resonator];
			r.mix = modes[i].mix;

			const ModeValue v = evaluate(r.modelA, r.modelB, r.mix, i, true);

			r.realFreq = v.realFreq; // kept for UI
			freqs[i] = v.freq;
			rawWeights[i] = v.weight;
		}

		// Decay (Q)
		decayEngine.set(decay, timbre, timbreMod, timbreType, freqs);

		float energy = 0.f;

		for (int i = 0; i < NUM_MODES; i++) {
			if (modes[i].resonator < 0)
				continue;

			Resonator& r = resonators[modes[i].resonator];
			const float f = freqs[i];

			if (f <= 0.f) {
				// Last frequency kept while weight fades
				r.targetFreq = 0.f;
				r.targetWeight = 0.f;
				continue;
			}

			const float q = decayEngine.get(i);

			const bool starting = (r.targetFreq <= 0.f) || snap;

			if (starting)
				r.currentFreq = f;

			if (starting || q != r.q) {
				r.q = q;
				r.coefDirty = true;
			}

			r.targetFreq = f;
			r.targetWeight = rawWeights[i];
			energy += r.targetWeight * r.targetWeight;
		}

		// Normalise weights of the resonators used in the modes
		const float norm = 1.f / std::sqrt(std::max(energy, 1e-12f));

		for (int i = 0; i < NUM_MODES; i++) {
			if (modes[i].resonator < 0)
				continue;

			Resonator& r = resonators[modes[i].resonator];
			r.targetWeight *= norm;

			if (snap)
				r.weight = r.targetWeight;
		}


		// Fading resonators update with pitch, q and weight are left alone
		for (Resonator& r : resonators) {
			if (r.state != State::FADING || r.targetFreq <= 0.f)
				continue;

			const ModeValue v = evaluate(r.modelA, r.modelB, r.mix, r.mode, false);

			if (v.freq > 0.f)
				r.targetFreq = v.freq;
		}

		snap = false;

		// TODO Later: after the normalisation add a fade out like Rings when approaching maxFreq (nyquist)
		counter = 0;
		dirty = pending;
	}

	std::array<Resonator, NUM_RESONATORS> resonators;
	std::array<Mode, NUM_MODES> modes;

	int sampleRate = 48000;
	float maxFreq = 20000.f;

	float pitch = -1.f;
	float position = 0.f;
	float decay = 0.f;
	float timbre = 0.f;
	float timbreMod = 0.f;
	DecayEngine::Type timbreType = DecayEngine::Type::RINGS;

	// Frequency
	static constexpr float freqSmoothTime = 0.005f;		// 5 ms
	float freqSmoothCoef = 0.f;

	// Weight
	static constexpr float weightSmoothTime = 0.005f;	// 5 ms
	float weightSmoothCoef = 0.f;

	// Resonator fade out
	static constexpr float FREE_THRESHOLD = 1e-4f;

	bool snap = true;

	bool dirty = true;
	int counter = UPDATE_INTERVAL;
};