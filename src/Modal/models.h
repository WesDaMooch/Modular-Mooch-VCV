
#pragma once
#include <array>
#include <algorithm> // for std::equal in decayResopnse
#include <cmath>
#include "common.hpp"


static constexpr int NUM_MODELS = 3;

// TODO: move to seperate file
class DecayResponse {
public:
	enum class Type {
		STRING,
		LOWPASS_SECOND_ORDER,
		BANDPASS_SECOND_ORDER,
		HIGHPASS_SECOND_ORDER,
		NUM_TYPES
	};


    void setSampleRate(int sampleRate_) {
        sampleRate = std::max(sampleRate_, 1);
    }

	DecayResponse() {
		const float f = 220.f;
		for (int i = 0; i < MAX_MODES; i++)
			latestFrequenies[i] = f * (i + 1);

		compute(latestFrequenies);
	}

	void set(float baseDecay_, float paramA_, float paramB_, Type type_,
		std::array<float, MAX_MODES>& frequencies) {

		bool update = false;

		baseDecay_ = mClamp(baseDecay_, 0.f, 1.f);
		paramA_ = mClamp(paramA_, 0.f, 1.f);
		paramB_ = mClamp(paramB_, 0.f, 1.f);

		if (baseDecay_ != baseDecay ||
			paramA_ != paramA || 
			paramB_ != paramB || 
			type_ != type) {

			baseDecay = baseDecay_;
			paramA = paramA_;
			paramB = paramB_;
			type = type_;
			update = true;
		}

		if (!std::equal(frequencies.begin(), frequencies.end(), latestFrequenies.begin())) {
			latestFrequenies = frequencies;
			update = true;
		}

		if (update)
			compute(latestFrequenies);
	}

	float get(int modeIdx) const {
		modeIdx = mClamp(modeIdx, 0, MAX_MODES - 1);
		return mClamp(q[modeIdx], minQ, maxQ);
	}

    DecayResponse::Type getType() const {
        return type;
    }

protected:

	void compute(std::array<float, MAX_MODES>& frequencies) {

        // TODO: Could just now make in const
        const float baseQ = mMap(std::pow(baseDecay, 3.f), 1e-4f, 1000.f);

        // Rings style
        if (type == Type::STRING) {
            const float qLoss = mMap(paramA, 0.2f, 1.f); // 0.2 lowest
            const float f0 = std::max(frequencies[0], 20.f);

            float qBase = baseQ; // TODO: bad names

            float highest = minQ;
            for (int i = 0; i < MAX_MODES; i++) {
                q[i] = std::max((frequencies[i] / f0) * qBase, minQ);
                highest = std::max(highest, q[i]);
                qBase *= qLoss;
            }

            maxQ = highest;  
            return;
        }

        // Filter shape responses //
        const float filterBaseDecay = baseQ;
        const float maxCutoffFreq = 6000.f;
        const float cutoff = 20.f * std::pow(maxCutoffFreq / 20.f, paramA);
        const float resonance = std::pow(paramB, 4.f);

        float filterQ = 1.f;
        switch (type) {
        case Type::LOWPASS_SECOND_ORDER:
        case Type::HIGHPASS_SECOND_ORDER:
            filterQ = mMap(resonance, 0.7071f, 50.f);
            maxQ = filterBaseDecay * filterQ;
            break;
        case Type::BANDPASS_SECOND_ORDER:
            filterQ = mMap(resonance, 0.5f, 10.f);
            maxQ = filterBaseDecay;           
            break;
        default:
            break;
        }

        maxQ = std::max(maxQ, minQ);    // min <= max

        for (int i = 0; i < MAX_MODES; i++) {
            const float ratio = frequencies[i] / cutoff;
            const float a = 1.f - ratio * ratio;
            const float b = ratio / filterQ;
            const float denominator = std::sqrt(a * a + b * b);

            switch (type) {
            case Type::LOWPASS_SECOND_ORDER:
                q[i] = (1.f / denominator) * filterBaseDecay;
                break;
            case Type::BANDPASS_SECOND_ORDER:
                q[i] = (b / denominator) * filterBaseDecay;
                break;
            case Type::HIGHPASS_SECOND_ORDER:
                q[i] = (ratio * ratio / denominator) * filterBaseDecay;
                break;
            default:
                q[i] = 0.f;
                break;
            }
        }
	}

    float sampleRate = 48000.f; // TODO: not used

    float minQ = 1e-4f;
    float maxQ = 1000.f;

	float baseDecay = 1e-4f;
	float paramA = 0.f;
	float paramB = 0.f;
	Type type = Type::STRING;

	std::array<float, MAX_MODES> q{};
	std::array<float, MAX_MODES> latestFrequenies{};
};






class BaseModel {
public:
	// TODO: Could add this sort of thing for the models?
	/*
	enum class Type {
		LOWPASS_SECOND_ORDER,
		BANDPASS_SECOND_ORDER,
		HIGHPASS_SECOND_ORDER,
		NUM_TYPES
	};
	*/

    virtual ~BaseModel() = default;

    virtual void setSamplerate(int samplerate) = 0;
    virtual float frequency(int mode, float pitch) const = 0;
    virtual float weight(int mode, float frequency, float position) const = 0;
};


class StringModel : public BaseModel {
public:
    void setSamplerate(int samplerate) override {
        maxFreq = std::max(samplerate, 1) * 0.49f;
    }

    float frequency(int mode, float pitch) const override {
		// Harmonic
        const float f = mClamp(pitch, 20.f, maxFreq) * float(mode + 1);
        return f > maxFreq ? 0.f : f;
    }

    float weight(int mode, float frequency,float position) const override {
        const float p = mMap(position, 0.05f, 0.95f);
        return std::sinf(float(M_PI) * float(mode + 1) * p);
    }

private:
    float maxFreq = 20000.f;
};


class WaveformModel : public BaseModel {
public:
	void setSamplerate(int samplerate) override {
		maxFreq = std::max(samplerate, 1) * 0.49f;
	}

	float frequency(int mode, float pitch) const override {
		// Harmonic
		const float f = mClamp(pitch, 20.f, maxFreq) * float(mode + 1);
		return f > maxFreq ? 0.f : f;
	}

	float weight(int mode, float frequency, float position) const override {
		const float n = float(mode + 1);                          
		const float duty = mMap(position, 0.5f, 0.9999f);         
		const float pi = float(M_PI);

		return std::fabs(std::sinf(n * pi * duty)) / (n * std::sinf(pi * duty));
	}

private:
	float maxFreq = 20000.f;
};


class BeamModel : public BaseModel {
public:
    BeamModel() {
        // From Natan Ho - Exploring Modal Synthesis
        // Normalised frequency ratio (fk) proportional to f0

        //const float freeFundamentalRoot = 1.50561873f;
        const float cantFundamentalRoot = 0.59686416f;

        for (int i = 0; i < MAX_MODES; i++) {
            //float freeRoot = float(i) + 1.5f;
            float cantRoot = float(i) + 0.5f;

            //freeBeamRoot[i] = std::pow(freeRoot / freeFundamentalRoot, 2.f);
            cantBeamRoot[i] = std::pow(cantRoot / cantFundamentalRoot, 2.f);
        }

        // Override the first few modes with Natan Ho roots
        //freeBeamRoot[0] = 1.f;
        //freeBeamRoot[1] = std::pow(2.49975267f / freeFundamentalRoot, 2.f);

        cantBeamRoot[0] = 1.f;
        cantBeamRoot[1] = std::pow(1.49417561f / cantFundamentalRoot, 2.f);
        cantBeamRoot[2] = std::pow(2.50024695f / cantFundamentalRoot, 2.f);
    }

    void setSamplerate(int samplerate) override {
        maxFreq = std::max(samplerate, 1) * 0.49f;
    }

    float frequency(int mode, float pitch) const override {
        const float f = mClamp(pitch, 20.f, maxFreq) * cantBeamRoot[mode];
        return f > maxFreq ? 0.f : f;
    }

    float weight(int mode, float frequency, float position) const override {
        // TODO: Add beam position
        return 1.f;
    }

private:
    float maxFreq = 20000.f;
    //std::array<float, MAX_MODES> freeBeamRoot = {};
    std::array<float, MAX_MODES> cantBeamRoot = {};
};