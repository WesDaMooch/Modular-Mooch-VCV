


#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include "common.hpp"
#include "models.h"
#include "decay.h"
#include "stmlib/dsp/filter.h"


class ResonatorBank {
public:
	// Expensive recompute (virtual calls, sinf, decayResponse) runs at most once
	// per this many samples, and only when something changed.
	static constexpr int CONTROL_INTERVAL = 16;

	DecayEngine decayEngine;

	ResonatorBank() {
		for (Resonator& m : resonators)
			m.svf.Init();
	}

	void setSampleRate(int sampleRate_) {
		sampleRate = std::max(sampleRate_, 1);

		maxFreq = sampleRate * 0.49f;
		freqSmoothCoef = 1.f - std::exp(-1.f / (freqSmoothTime * sampleRate));
		weightSmoothCoef = 1.f - std::exp(-1.f / (weightSmoothTime * sampleRate));

		decayEngine.setSampleRate(sampleRate);
	}

	// Idempotent, cheap to call whenever the dial moves
	/*
	void setModel(int m, BaseModel* modelA, BaseModel* modelB, float blend) {
		Resonator& r = resonators[m];
		blend = mClamp(blend, 0.f, 1.f);

		if (r.modelA == modelA && r.modelB == modelB && r.blend == blend)
			return;

		r.modelA = modelA;
		r.modelB = modelB;
		r.blend = blend;
		dirty = true;
	}
	*/

	// Set modes with new banks of models
	void setModel2(int m, 
		BaseModel* modelA1, BaseModel* modelA2, 
		BaseModel* modelB1, BaseModel* modelB2,
		float mixA, float mixB, float blend) {

		Resonator& r = resonators[m];

		mixA = mClamp(mixA, 0.f, 1.f);
		mixB = mClamp(mixB, 0.f, 1.f);
		blend = mClamp(blend, 0.f, 1.f);

		if (r.modelA1 == modelA1 &&
			r.modelA2 == modelA2 &&
			r.modelB1 == modelB1 && 
			r.modelB2 == modelB2 &&
			r.mixA == mixA &&
			r.mixB == mixB &&
			r.blend == blend)
			return;

		r.modelA1 = modelA1;
		r.modelA2 = modelA2;
		r.modelB1 = modelB1;
		r.modelB2 = modelB2;
		r.mixA = mixA;
		r.mixB = mixB;
		r.blend = blend;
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
		if (dirty && counter >= CONTROL_INTERVAL)
			update();

		if (counter < CONTROL_INTERVAL)
			counter++;

		float out = 0.f;
		for (Resonator& r : resonators) {

			// Frequency smoothing
			if (r.targetFreq > 0.f && r.freq != r.targetFreq) {
				r.freq += (r.targetFreq - r.freq) * freqSmoothCoef;

				// Check if settled
				if (std::fabs(r.targetFreq - r.freq) < 1e-4f * r.targetFreq)
					r.freq = r.targetFreq;

				r.coefDirty = true;
			}

			if (r.coefDirty) {
				// Compute filter
				r.svf.set_f_q<stmlib::FREQUENCY_FAST>(r.freq / sampleRate, r.q);
				r.coefDirty = false;
			}

			// Weight smoothing
			const float weightDifference = r.targetWeight - r.weight;

			if (weightDifference != 0.f) {
				r.weight += weightDifference * weightSmoothCoef;

				if (std::fabs(weightDifference) < 1e-6f)
					r.weight = r.targetWeight;      
			}

			out += r.weight * r.svf.Process<stmlib::FILTER_MODE_BAND_PASS>(in);
		}

		return out;
	}


	// TODO: is this ever called
	void reset() {
		for (Resonator& r : resonators) {
			r.svf.Init();
			r.targetFreq = 0.f;
			r.freq = 0.f;
		}

		snap = true;

		counter = CONTROL_INTERVAL;
		dirty = true;
	}

	void getResonatorValues(
		std::array<float, MAX_MODES>& f,
		std::array<float, MAX_MODES>& w,
		std::array<float, MAX_MODES>& q) {

		for (int i = 0; i < MAX_MODES; i++) {
			f[i] = resonators[i].freq;
			w[i] = resonators[i].weight;
			q[i] = resonators[i].q;
		}
	}

private:
	struct Resonator {
		stmlib::Svf svf;

		BaseModel* modelA1 = nullptr;
		BaseModel* modelA2 = nullptr;
		BaseModel* modelB1 = nullptr;
		BaseModel* modelB2 = nullptr;
		float mixA = 0.f;
		float mixB = 0.f;
		float blend = 0.f;

		float freq = 0.f;           
		float targetFreq = 0.f;     

		float weight = 0.f;         
		float targetWeight = 0.f;   

		float q = 0.f;
		bool coefDirty = false;
	};


	void update() {
		// Temp buffers
		std::array<float, MAX_MODES> freqs = {};
		std::array<float, MAX_MODES> rawWeights = {};

		for (int i = 0; i < MAX_MODES; i++) {

			const Resonator& r = resonators[i];
			float freqA1 = 0.f;
			float freqA2 = 0.f;
			float freqB1 = 0.f;
			float freqB2 = 0.f;

			float weightA1 = 0.f;
			float weightA2 = 0.f;
			float weightB1 = 0.f;
			float weightB2 = 0.f;
			
			// Lambda
			auto blendFrequency = [](float a, float b, float mix) {
				if (a > 0.f && b > 0.f)
					return mInterp(mix, a, b);
				return (a > 0.f) ? a : b;
			};

			if (r.modelA1 && r.mixA < 1.f) {
				freqA1 = r.modelA1->frequency(i, pitch);
				if (freqA1 > 0.f)
					weightA1 = r.modelA1->weight(i, freqA1, position);
			}

			if (r.modelA2 && r.mixA > 0.f) {
				freqA2 = r.modelA2->frequency(i, pitch);
				if (freqA2 > 0.f)
					weightA2 = r.modelA2->weight(i, freqA2, position);
			}

			if (r.modelB1 && r.mixB < 1.f) {
				freqB1 = r.modelB1->frequency(i, pitch);
				if (freqB1 > 0.f)
					weightB1 = r.modelB1->weight(i, freqB1, position);
			}

			if (r.modelB2 && r.mixB > 0.f) {
				freqB2 = r.modelB2->frequency(i, pitch);
				if (freqB2 > 0.f)
					weightB2 = r.modelB2->weight(i, freqB2, position);
			}

			// Blend within each bank, then between banks.
			const float freqA = blendFrequency(freqA1, freqA2, r.mixA);
			const float freqB = blendFrequency(freqB1, freqB2, r.mixB);
			const float weightA = mInterp(r.mixA, weightA1, weightA2);
			const float weightB = mInterp(r.mixB, weightB1, weightB2);

			const float f = blendFrequency(freqA, freqB, r.blend);
			freqs[i] = (f > 0.f) ? mClamp(f, 20.f, maxFreq) : 0.f;
			rawWeights[i] = (f > 0.f) ? mInterp(r.blend, weightA, weightB) : 0.f;
			
		}

		// Decay response (recomputes only if its inputs changed)
		decayEngine.set(decay, timbre, timbreMod, timbreType, freqs);

		float energy = 0.f;

		for (int i = 0; i < MAX_MODES; i++) {
			Resonator& r = resonators[i];
			const float f = freqs[i];


			if (f <= 0.f) {
				// The resonator keeps its last frequency while the weight fades
				r.targetFreq = 0.f;
				r.targetWeight = 0.f;
				continue;
			}

			const float q = decayEngine.get(i);

			const bool starting = (r.targetFreq <= 0.f) || snap;

			if (starting)
				r.freq = f;

			if (starting || q != r.q) {
				r.q = q;
				r.coefDirty = true;
			}

			r.targetFreq = f;
			r.targetWeight = rawWeights[i];
			energy += r.targetWeight * r.targetWeight;

		}

		// Normalise weights
		const float norm = 1.f / std::sqrt(std::max(energy, 1e-12f));

		for (Resonator& r : resonators) {
			r.targetWeight *= norm;


			if (snap)
				r.weight = r.targetWeight;
		}

		snap = false;

		// TODO Later: after the normalisation add a fade out like Rings when approaching maxFreq (nyquist)
		counter = 0;
		dirty = false;
	}


	std::array<Resonator, MAX_MODES> resonators;

	int sampleRate = 48000;
	float maxFreq = 20000.f;

	float pitch = -1.f;
	float position = 0.f;
	float decay = 0.f;
	float timbre = 0.f;
	float timbreMod = 0.f;
	DecayEngine::Type timbreType = DecayEngine::Type::RINGS;

	// Frequency
	static constexpr float freqSmoothTime = 0.001f;	// 1 ms
	float freqSmoothCoef = 0.f;

	// Weight
	static constexpr float weightSmoothTime = 0.005f;	// 5 ms
	float weightSmoothCoef = 0.01f;

	bool snap = true;

	bool dirty = true;
	int counter = CONTROL_INTERVAL;
};