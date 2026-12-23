

#pragma once
#include <array>
#include <cmath>
#include "common.hpp"

// TODO: seperate cant and free beams
// TODO: add rect plate model


static constexpr int NUM_MODELS = 4; // TODO: is this used?
static constexpr int MODEL_BANK_SIZE = 2;

// TODO: Could add this sort of thing for the models?
/*
enum class Type {
	LOWPASS_SECOND_ORDER,
	BANDPASS_SECOND_ORDER,
	HIGHPASS_SECOND_ORDER,
	NUM_TYPES
};
*/
// Or each model holds its own type?
// Or a its own name string - if used in UI?

class BaseModel {
public:
	virtual ~BaseModel() = default;

	virtual void setSamplerate(int samplerate) = 0;
	virtual float frequency(int mode, float pitch) const = 0;
	virtual float weight(int mode, float frequency, float position) const = 0;
};


class StringModel : public BaseModel {
	// Harmonic
public:
	void setSamplerate(int samplerate) override {
		maxFreq = std::max(samplerate, 1) * 0.49f;
	}

	float frequency(int mode, float pitch) const override {
		const float f = mClamp(pitch, 20.f, maxFreq) * float(mode + 1);
		return f;
	}

	float weight(int mode, float frequency, float position) const override {
		if (frequency > maxFreq)
			return 0.f;

		const float p = mMap(position, 0.05f, 0.95f);
		return std::sinf(float(M_PI) * float(mode + 1) * p);
	}

private:
	float maxFreq = 20000.f;
};


class WaveformModel : public BaseModel {
	// TODO: INFO - From a paper on Modal synthesis (localy downloaded)
	// Harmonic
public:
	void setSamplerate(int samplerate) override {
		maxFreq = std::max(samplerate, 1) * 0.49f;
	}

	float frequency(int mode, float pitch) const override {
		const float f = mClamp(pitch, 20.f, maxFreq) * float(mode + 1);
		return f;
	}

	float weight(int mode, float frequency, float position) const override {
		if (frequency > maxFreq)
			return 0.f;

		const float n = float(mode + 1);
		const float duty = mMap(position, 0.5f, 0.9999f);
		const float pi = float(M_PI);

		return std::fabs(std::sinf(n * pi * duty)) / (n * std::sinf(pi * duty));
	}

private:
	float maxFreq = 20000.f;
};


// TODO: is this free beam model correct?
class FreeBeamModel : public BaseModel {
	// Unclamped 'free-free' Euler-Bernoulli beam.
	// 
	// First two modes precomputed, the rest approximated as mode number (n) + 0.5. 
	// From Natan Ho - Exploring Modal Synthesis
public:
	FreeBeamModel() {
		constexpr double fundamentalRoot = 1.50561873;

		for (int i = 0; i < MAX_MODES; i++) {

			double root = double(i) + 1.5;

			// Pre compute first couple modes with Ho roots
			if (i == 0) root = 1.50561873;
			if (i == 1) root = 2.49975267;

			// Frequency ratio
			freeBeamRoot[i] = float(std::pow(root / fundamentalRoot, 2.0));

			const double l = M_PI * root;
			lambda[i] = l;

			const double e = std::exp(-l);
			const double sinL = std::sin(l);
			const double cosL = std::cos(l);

			const double denominator = 1.0 - e * e - 2.0 * sinL * e;
			sigma[i] = (1.0 + e * e - 2.0 * cosL * e) / denominator;

			shapeA[i] = (sinL + cosL - e) / denominator;

			shapeB[i] = (1.0 + (sinL - cosL) * e) / denominator;
		}
	}

	void setSamplerate(int samplerate) override {
		maxFreq = std::max(samplerate, 1) * 0.49f;
	}

	float frequency(int mode, float pitch) const override {
		const float f = mClamp(pitch, 20.f, maxFreq) * freeBeamRoot[mode];
		return f;
	}

	float weight(int mode, float frequency, float position) const override {
		if (frequency > maxFreq)
			return 0.f;

		const double p = mMap(position, 0.05f, 0.70f);
		const double l = lambda[mode];
		const double x = l * p;

		const double hyperbolic = shapeA[mode] * std::exp(x - l) + shapeB[mode] * std::exp(-x);
		const double shape = hyperbolic + std::cos(x) - sigma[mode] * std::sin(x);
		return float(shape);
	}

private:
	float maxFreq = 20000.f;

	std::array<float, MAX_MODES> freeBeamRoot = {};

	std::array<double, MAX_MODES> lambda = {};
	std::array<double, MAX_MODES> sigma = {};
	std::array<double, MAX_MODES> shapeA = {};
	std::array<double, MAX_MODES> shapeB = {};
};




class CantileverBeamModel : public BaseModel {
	// Cantilever 'clamped-free' Euler-Bernoulli beam.
	// 
	// First three modes precomputed, the rest approximated as mode number (n) + 0.5. 
	// From Natan Ho - Exploring Modal Synthesis
public:
	CantileverBeamModel() {
		constexpr double fundamentalRoot = 0.59686416;

		for (int i = 0; i < MAX_MODES; i++) {

			double root = double(i) + 0.5;

			// Pre compute first few modes with Ho roots
			if (i == 0) root = 0.59686416;
			if (i == 1) root = 1.49417561;
			if (i == 2) root = 2.50024695;

			// Frequency ratio
			cantBeamRoot[i] = float(std::pow(root / fundamentalRoot, 2.0));

			const double l = M_PI * root;
			lambda[i] = l;

			const double e = std::exp(-l);
			const double sinL = std::sin(l);
			const double cosL = std::cos(l);

			const double denominator = 1.0 - e * e + 2.0 * sinL * e;
			sigma[i] = (1.0 + e * e + 2.0 * cosL * e) / denominator;
			shapeA[i] = (sinL - cosL - e) / denominator;
			shapeB[i] = (1.0 + (sinL + cosL) * e) / denominator;
		}
	}

	void setSamplerate(int samplerate) override {
		maxFreq = std::max(samplerate, 1) * 0.49f;
	}

	float frequency(int mode, float pitch) const override {
		const float f = mClamp(pitch, 20.f, maxFreq) * cantBeamRoot[mode];
		return f;
	}

	float weight(int mode, float frequency, float position) const override {
		if (frequency > maxFreq)
			return 0.f;

		const double p = mMap(position, 0.5f, 0.95f); // 0.6 to 0.99?
		const double l = lambda[mode];
		const double x = l * p;

		const double hyperbolic = shapeA[mode] * std::exp(x - l) + shapeB[mode] * std::exp(-x);
		const double shape = hyperbolic - std::cos(x) + sigma[mode] * std::sin(x);

		return float(shape);
	}

private:
	float maxFreq = 20000.f;

	std::array<float, MAX_MODES> cantBeamRoot = {};

	std::array<double, MAX_MODES> lambda = {};
	std::array<double, MAX_MODES> sigma = {};
	std::array<double, MAX_MODES> shapeA = {};
	std::array<double, MAX_MODES> shapeB = {};
};





// https://www.acs.psu.edu/drussell/Demos/rect-membrane/rect-mem.html
// Rect model is stange as the frequency of the modes is not always assending depending on the aspect ratio
// TODO: figure out how to deal with this...



class DrumModel : public BaseModel {
	// Circular membrane (drum)
	//
	// Philip Mryers' JS from Ersatz' Max\MSP patch

	// Additions:
	// Use to seperate slightly deturned resonators per mode for sin and cos resonances,
	// as a real drum head is not perfectly uniform.
public:
	DrumModel() {
		for (int i = 0; i < NUM_DRUM_ROOTS; i++) {
			ratio[i] = float(roots[i].value / roots[0].value);

			for (int k = 0; k < LUT_SIZE; k++) {
				const double r = double(k) / double(LUT_SIZE - 1);
				rootsLut[i][k] = float(besselJ(roots[i].order, roots[i].value * r));
			}
		}
	}

	void setSamplerate(int samplerate) override {
		maxFreq = std::max(samplerate, 1) * 0.49f;
	}

	float frequency(int mode, float pitch) const override {
		if (mode >= NUM_DRUM_ROOTS)
			return 0.f;

		const float f = mClamp(pitch, 20.f, maxFreq) * ratio[mode];
		return f;
	}

	float weight(int mode, float frequency, float position) const override {
		if (mode >= NUM_DRUM_ROOTS || frequency > maxFreq)
			return 0.f;

		const float r = mMap(position, 0.f, 0.85f);

		const float x = r * float(LUT_SIZE - 1);
		const int k = std::min(int(x), LUT_SIZE - 2);

		return mInterp(x - float(k), rootsLut[mode][k], rootsLut[mode][k + 1]);
	}

private:
	static constexpr int NUM_DRUM_ROOTS = 24;
	static constexpr int LUT_SIZE = 256;

	struct DrumRoot {
		int order;
		double value;
	};

	// Bessel roots
	// https://mathworld.wolfram.com/BesselFunctionZeros.html
	// https://math.libretexts.org/Bookshelves/Differential_Equations/A_First_Course_in_Differential_Equations_for_Scientists_and_Engineers_%28Herman%29/04%3A_Series_Solutions/4.06%3A_Bessel_Functions
	std::array<DrumRoot, NUM_DRUM_ROOTS> roots = { {
		{0, 2.4048},  {1, 3.8317},  {2, 5.1356},  {0, 5.5201},
		{3, 6.3802},  {1, 7.0156},  {4, 7.5883},  {2, 8.4172},
		{0, 8.6537},  {5, 8.7715},  {3, 9.7610},  {6, 9.9361},
		{1, 10.1735}, {4, 11.0647}, {7, 11.0864}, {2, 11.6198},
		{0, 11.7915}, {8, 12.2251}, {5, 12.3386}, {3, 13.0152},
		{1, 13.3237}, {9, 13.3543}, {6, 13.5893}, {4, 14.3725}
	} };

	static double besselJ(int n, double x) {
		const int steps = 64;
		double sum = 0.0;

		for (int k = 0; k < steps; k++) {
			const double t = 2.0 * M_PI * double(k) / double(steps);
			sum += std::cos(double(n) * t - x * std::sin(t));
		}

		return sum / double(steps);
	}

	float maxFreq = 20000.f;
	std::array<float, NUM_DRUM_ROOTS> ratio = {};
	std::array<std::array<float, LUT_SIZE>, NUM_DRUM_ROOTS> rootsLut = {};
};


/*
#pragma once
#include <array>
#include <cmath>
#include "common.hpp"

// TODO: seperate cant and free beams
// TODO: add rect plate model


static constexpr int NUM_MODELS = 4; // TODO: is this used?
static constexpr int MODEL_BANK_SIZE = 2;

// TODO: Could add this sort of thing for the models?

//enum class Type {
//    LOWPASS_SECOND_ORDER,
//    BANDPASS_SECOND_ORDER,
//    HIGHPASS_SECOND_ORDER,
//    NUM_TYPES
//};

// Or each model holds its own type?
// Or a its own name string - if used in UI?

class BaseModel {
public:
    virtual ~BaseModel() = default;

    virtual void setSamplerate(int samplerate) = 0;
    virtual float frequency(int mode, float pitch) const = 0;
    virtual float weight(int mode, float frequency, float position) const = 0;
};


class StringModel : public BaseModel {
    // Harmonic
public:
    void setSamplerate(int samplerate) override {
        maxFreq = std::max(samplerate, 1) * 0.49f;
    }

    float frequency(int mode, float pitch) const override {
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
    // TODO: INFO - From a paper on Modal synthesis (localy downloaded)
    // Harmonic
public:
	void setSamplerate(int samplerate) override {
		maxFreq = std::max(samplerate, 1) * 0.49f;
	}

	float frequency(int mode, float pitch) const override {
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


// TODO: is this free beam model correct?
class FreeBeamModel : public BaseModel {
	// Unclamped 'free-free' Euler-Bernoulli beam.
	// 
	// First two modes precomputed, the rest approximated as mode number (n) + 0.5. 
	// From Natan Ho - Exploring Modal Synthesis
public:
	FreeBeamModel() {
		constexpr double fundamentalRoot = 1.50561873;

		for (int i = 0; i < MAX_MODES; i++) {

			double root = double(i) + 1.5;

			// Pre compute first couple modes with Ho roots
			if (i == 0) root = 1.50561873;
			if (i == 1) root = 2.49975267;

			// Frequency ratio
			freeBeamRoot[i] = float(std::pow(root / fundamentalRoot, 2.0));

			const double l = M_PI * root;
			lambda[i] = l;

			const double e = std::exp(-l);
			const double sinL = std::sin(l);
			const double cosL = std::cos(l);

			const double denominator = 1.0 - e * e - 2.0 * sinL * e;
			sigma[i] = (1.0 + e * e - 2.0 * cosL * e) / denominator;

			shapeA[i] = (sinL + cosL - e) / denominator;

			shapeB[i] = (1.0 + (sinL - cosL) * e) / denominator;
		}
	}

	void setSamplerate(int samplerate) override {
		maxFreq = std::max(samplerate, 1) * 0.49f;
	}

	float frequency(int mode, float pitch) const override {
		const float f = mClamp(pitch, 20.f, maxFreq) * freeBeamRoot[mode];
		return f > maxFreq ? 0.f : f;
	}

	float weight(int mode, float frequency, float position) const override {
		const double p = mMap(position, 0.05f, 0.70f);
		const double l = lambda[mode];
		const double x = l * p;

		const double hyperbolic = shapeA[mode] * std::exp(x - l) + shapeB[mode] * std::exp(-x);
		const double shape = hyperbolic + std::cos(x) - sigma[mode] * std::sin(x);
		return float(shape);
	}

private:
	float maxFreq = 20000.f;

	std::array<float, MAX_MODES> freeBeamRoot = {};

	std::array<double, MAX_MODES> lambda = {};
	std::array<double, MAX_MODES> sigma = {};
	std::array<double, MAX_MODES> shapeA = {};
	std::array<double, MAX_MODES> shapeB = {};
};




class CantileverBeamModel : public BaseModel {
	// Cantilever 'clamped-free' Euler-Bernoulli beam.
	// 
	// First three modes precomputed, the rest approximated as mode number (n) + 0.5. 
	// From Natan Ho - Exploring Modal Synthesis
public:
	CantileverBeamModel() {
		constexpr double fundamentalRoot = 0.59686416;

		for (int i = 0; i < MAX_MODES; i++) {

			double root = double(i) + 0.5;

			// Pre compute first few modes with Ho roots
			if (i == 0) root = 0.59686416;
			if (i == 1) root = 1.49417561;
			if (i == 2) root = 2.50024695;

			// Frequency ratio
			cantBeamRoot[i] = float(std::pow(root / fundamentalRoot, 2.0));

			const double l = M_PI * root;
			lambda[i] = l;

			const double e = std::exp(-l);
			const double sinL = std::sin(l);
			const double cosL = std::cos(l);

			const double denominator = 1.0 - e * e + 2.0 * sinL * e;
			sigma[i] = (1.0 + e * e + 2.0 * cosL * e) / denominator;
			shapeA[i] = (sinL - cosL - e) / denominator;
			shapeB[i] = (1.0 + (sinL + cosL) * e) / denominator;
		}
	}

	void setSamplerate(int samplerate) override {
		maxFreq = std::max(samplerate, 1) * 0.49f;
	}

	float frequency(int mode, float pitch) const override {
		const float f = mClamp(pitch, 20.f, maxFreq) * cantBeamRoot[mode];
		return f > maxFreq ? 0.f : f;
	}

	float weight(int mode, float frequency, float position) const override {
		const double p = mMap(position, 0.5f, 0.95f); // 0.6 to 0.99?
		const double l = lambda[mode];
		const double x = l * p;

		const double hyperbolic = shapeA[mode] * std::exp(x - l) + shapeB[mode] * std::exp(-x);
		const double shape = hyperbolic - std::cos(x) + sigma[mode] * std::sin(x);

		return float(shape);
	}

private:
	float maxFreq = 20000.f;

	std::array<float, MAX_MODES> cantBeamRoot = {};

	std::array<double, MAX_MODES> lambda = {};
	std::array<double, MAX_MODES> sigma = {};
	std::array<double, MAX_MODES> shapeA = {};
	std::array<double, MAX_MODES> shapeB = {};
};





// https://www.acs.psu.edu/drussell/Demos/rect-membrane/rect-mem.html
// Rect model is stange as the frequency of the modes is not always assending depending on the aspect ratio
// TODO: figure out how to deal with this...



class DrumModel : public BaseModel {
	// Circular membrane (drum)
	//
	// Philip Mryers' JS from Ersatz' Max\MSP patch

	// Additions:
	// Use to seperate slightly deturned resonators per mode for sin and cos resonances,
	// as a real drum head is not perfectly uniform.
public:
	DrumModel() {
		for (int i = 0; i < NUM_DRUM_ROOTS; i++) {
			ratio[i] = float(roots[i].value / roots[0].value);

			for (int k = 0; k < LUT_SIZE; k++) {
				const double r = double(k) / double(LUT_SIZE - 1);
				rootsLut[i][k] = float(besselJ(roots[i].order, roots[i].value * r));
			}
		}
	}

	void setSamplerate(int samplerate) override {
		maxFreq = std::max(samplerate, 1) * 0.49f;
	}

	float frequency(int mode, float pitch) const override {
		if (mode >= NUM_DRUM_ROOTS)
			return 0.f;

		const float f = mClamp(pitch, 20.f, maxFreq) * ratio[mode];
		return f > maxFreq ? 0.f : f;
	}

	float weight(int mode, float frequency, float position) const override {
		if (mode >= NUM_DRUM_ROOTS)
			return 0.f;

		const float r = mMap(position, 0.f, 0.85f);

		const float x = r * float(LUT_SIZE - 1);
		const int k = std::min(int(x), LUT_SIZE - 2);

		return mInterp(x - float(k), rootsLut[mode][k], rootsLut[mode][k + 1]);
	}

private:
	static constexpr int NUM_DRUM_ROOTS = 24; 
	static constexpr int LUT_SIZE = 256;

	struct DrumRoot {
		int order;
		double value;
	};

	// Bessel roots
	// https://mathworld.wolfram.com/BesselFunctionZeros.html
	// https://math.libretexts.org/Bookshelves/Differential_Equations/A_First_Course_in_Differential_Equations_for_Scientists_and_Engineers_%28Herman%29/04%3A_Series_Solutions/4.06%3A_Bessel_Functions
	std::array<DrumRoot, NUM_DRUM_ROOTS> roots = { {
		{0, 2.4048},  {1, 3.8317},  {2, 5.1356},  {0, 5.5201},
		{3, 6.3802},  {1, 7.0156},  {4, 7.5883},  {2, 8.4172},
		{0, 8.6537},  {5, 8.7715},  {3, 9.7610},  {6, 9.9361},
		{1, 10.1735}, {4, 11.0647}, {7, 11.0864}, {2, 11.6198},
		{0, 11.7915}, {8, 12.2251}, {5, 12.3386}, {3, 13.0152},
		{1, 13.3237}, {9, 13.3543}, {6, 13.5893}, {4, 14.3725}
	} };

	static double besselJ(int n, double x) {
		const int steps = 64;
		double sum = 0.0;

		for (int k = 0; k < steps; k++) {
			const double t = 2.0 * M_PI * double(k) / double(steps);
			sum += std::cos(double(n) * t - x * std::sin(t));
		}

		return sum / double(steps);
	}

	float maxFreq = 20000.f;
	std::array<float, NUM_DRUM_ROOTS> ratio = {};
	std::array<std::array<float, LUT_SIZE>, NUM_DRUM_ROOTS> rootsLut = {};
};
*/