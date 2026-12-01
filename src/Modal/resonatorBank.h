


#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include "common.hpp"
#include "models.h"
#include "stmlib/dsp/filter.h"


class ResonatorBank {
public:
	// Expensive recompute (virtual calls, sinf, decayResponse) runs at most once
	// per this many samples, and only when something changed.
	static constexpr int CONTROL_INTERVAL = 16;

	ResonatorBank() {
		for (Resonator& m : resonators)
			m.svf.Init();
	}

	void setSampleRate(int sampleRate) {
		this->sampleRate = std::max(sampleRate, 1);
		maxFreq = this->sampleRate * 0.49f;
		//freqSlewCoeff = std::exp(-1.f / (freqSlewTime * this->sampleRate));
		//weightCoeff = 1.f - std::exp(-1.f / (weightSlewTime * this->sampleRate));
	}

	// Idempotent, cheap to call whenever the dial moves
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

	void setParams(float pitch_, float position_, float baseQ_,
		float timbre_, float timbreMod_, DecayResponse::Type type_) {

		if (pitch_ != pitch || position_ != position || baseQ_ != baseQ ||
			timbre_ != timbre || timbreMod_ != timbreMod || type_ != timbreType) {
			dirty = true;
		}

		pitch = pitch_;
		position = position_;
		baseQ = baseQ_;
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

			// Per mode freq slew

			// Per mode weight slew

			out += r.weight * r.svf.Process<stmlib::FILTER_MODE_BAND_PASS>(in);
		}

		return out;
	}

	// TODO: is this ever called
	void reset() {
		for (Resonator& r : resonators) 
			r.svf.Init();
		
		counter = CONTROL_INTERVAL;
		dirty = true;
	}


private:
	struct Resonator {
		stmlib::Svf svf;
		BaseModel* modelA = nullptr;
		BaseModel* modelB = nullptr;
		float blend = 0.f;
		float freq = 0.f;
		float weight = 0.f;
		float q = 0.f;
	};


	void update() {
		// Frequencies (both resonators keep tracking pitch while fading)
		std::array<float, MAX_MODES> freqs = {};
		std::array<float, MAX_MODES> rawWeights = {};


		for (int i = 0; i < MAX_MODES; i++) {
			const Resonator& r = resonators[i];

			float freqA = 0.f;
			float freqB = 0.f;
			float weightA = 0.f;
			float weightB = 0.f;

			if (r.modelA && r.blend < 1.f) {
				freqA = r.modelA->frequency(i, pitch);
				// if(fA < 0)
				weightA = r.modelA->weight(i, freqA, position);
			}

			if (r.modelB && r.blend > 0.f) {
				freqB = r.modelB->frequency(i, pitch);
				//if(fA < 0)
				weightB = r.modelB->weight(i, freqB, position);
			}

			// A model with no mode here (returns 0) must not drag the frequency
			// towards 0. Its weight of 0 fades the mode in or out instead.
			// What
			float f = 0.f;

			if (freqA > 0.f && freqB > 0.f) {
				f = mInterp(r.blend, freqA, freqB);
			}
			else {
				f = (freqA > 0.f) ? freqA : freqB;
			}

			f = (f > 0.f) ? mClamp(f, 20.f, maxFreq) : 0.f;
			freqs[i] = f;
			rawWeights[i] = (f > 0.f) ? mInterp(r.blend, weightA, weightB) : 0.f;
		
		}

		// Decay response (recomputes only if its inputs changed)
		decayResponse.set(timbre, timbreMod, timbreType, freqs);

		float energy = 0.f;

		for (int i = 0; i < MAX_MODES; i++) {
			Resonator& r = resonators[i];
			const float f = freqs[i];

			if (f <= 0.f) {
				r.freq = 0.f;       // coefficients are stale, so set them again if it comes back
				r.weight = 0.f;
				continue;
			}

			const float q = mClamp(decayResponse.get(i) * baseQ, 1e-4f, 2000.f);

			if (f != r.freq || q != r.q) {
				r.svf.set_f_q<stmlib::FREQUENCY_FAST>(f / sampleRate, q);
				r.freq = f;
				r.q = q;
			}

			r.weight = rawWeights[i]; // will be used when slew is on
			energy += r.weight * r.weight;
		}

		// 4. Normalise over the audible modes
		const float norm = 1.f / std::sqrt(std::max(energy, 1e-12f));

		for (Resonator& r : resonators)
			r.weight *= norm;

		// TODO Later: after the normalisation add a fade out like Rings when approaching maxFreq (nyquist)
		counter = 0;
		dirty = false;
	}

	std::array<Resonator, MAX_MODES> resonators;
	DecayResponse decayResponse;

	int sampleRate = 48000;
	float maxFreq = 20000.f;

	float pitch = 220.f;
	float position = 0.5f;
	float baseQ = 1.f;
	float timbre = 0.f;
	float timbreMod = 0.f;
	DecayResponse::Type timbreType = DecayResponse::Type::LOWPASS_SECOND_ORDER;

	// Frequency slew
	//static constexpr float freqSlewTime = 0.001f;       // 1 ms
	//float freqSlewCoeff = 0.f;

	// Weight slew
	//static constexpr float weightSlewTime = 0.005f;     // 5 ms
	//float weightCoeff = 0.01f;

	bool dirty = true;
	int counter = CONTROL_INTERVAL;
};