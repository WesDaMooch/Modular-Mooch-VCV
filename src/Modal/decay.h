// decay.h
// Decay Engine

#pragma once
#include <array>
#include <algorithm>
#include <cmath>
#include "common.hpp"


class DecayEngine {
public:
    enum class Type {
        RINGS,
        LOWPASS_SECOND_ORDER,
        BANDPASS_SECOND_ORDER,
        HIGHPASS_SECOND_ORDER,
        NUM_TYPES
    };


    // Rings style brightness - Want paramA to also control the amount of overtones (weights)
    // Auto? selects the modelled q for the current model?
    // Modelled plate??
    // Modelled string
    // Modelled drum?
    // Roland drum (606/707/808/909)?
    // Modelled material (stone > wood > metal > glass)?
    // Lowpass filter x
    // Highpass filter x
    // Bandpass filter x
    // Inverted Comb filter?
    // Formant filter(s)?


    void setSampleRate(int sampleRate_) {
        sampleRate = std::max(sampleRate_, 1);
    }


    DecayEngine() {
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


    DecayEngine::Type getType() const {
        return type;
    }

protected:

    void compute(std::array<float, MAX_MODES>& frequencies) {

        // TODO: Could just now make in const
        const float baseQ = mMap(std::pow(baseDecay, 3.f), 1e-4f, 1000.f);

        // Rings style
        // TODO: paramB needs to control something, it could a peak or tilk,
        // or some attenuation to the q to model bridge loss,
        // but this could be modelled if I add a coupled body resonator.
        if (type == Type::RINGS) {
            const float qLoss = mMap(paramA, 0.2f, 1.f);
            const float f0 = std::max(frequencies[0], 20.f);

            float qBase = baseQ; // TODO: bad names

            float highest = minQ;

            for (int i = 0; i < MAX_MODES; i++) {
                q[i] = std::max((frequencies[i] / f0) * qBase, minQ);
                highest = std::max(highest, q[i]);
                qBase *= qLoss;
            }

            maxQ = highest;  // TODO: just use a large number instead?
            return;
        }

        // Filter shape responses //
        const float filterBaseDecay = baseQ;
        const float maxCutoffFreq = 8000.f;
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
    Type type = Type::RINGS;

    std::array<float, MAX_MODES> q{};
    std::array<float, MAX_MODES> latestFrequenies{};
};