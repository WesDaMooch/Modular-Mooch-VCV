// common.hpp

#pragma once
#include <cmath>
#include <algorithm>

static constexpr int NUM_MODES = 24; //16 //24 //48
static constexpr int NUM_RESONATORS = 60;

static constexpr int DIAL_RESOLUTION = 512; // TODO: is this used?

struct SvfCoefficients {
	float freq = 220.f;
	float q = 1.f;
	float amplitude = 0.f;
};


template <typename T>
inline T mClamp(T value, T low, T high) {
	return std::max(low, std::min(value, high));
}

// Expand a normalized value into a range
template <typename T>
inline T mMap(T value, T low, T high) {
	return low + value * (high - low);
}

// Compress a range into normalized 0 to 1
template <typename T>
T mRemap(T value, T inMin, T inMax) {
	if (inMin == inMax)
		return value >= inMax ? T(1) : T(0);

	return mClamp((value - inMin) / (inMax - inMin), T(0), T(1));
}

// Compress a range into normalized 1 to 0
template <typename T>
T mRemapInv(T value, T inMin, T inMax) {
	return T(1) - mRemap(value, inMin, inMax);
}

// Linear interpolate between two values
template <typename T>
inline T mInterp(T mix, T value1, T value2) {
	return (T(1) - mix) * value1 + mix * value2;
}

template <typename T>
inline T mInterpPower(T mix, T value1, T value2) {
	constexpr T HALF_PI = T(1.57079632679); // TODO: use M_PI_2?

	T a = std::cos(mix * HALF_PI);
	T b = std::sin(mix * HALF_PI);

	return a * value1 + b * value2;
}

// TODO: is this used?
inline void mInterpSvfCoefs(float mix, SvfCoefficients& output, const SvfCoefficients& coef1, const SvfCoefficients& coef2) {
	output.freq			= mInterp(mix, coef1.freq, coef2.freq);
	output.q			= mInterp(mix, coef1.q, coef2.q);
	output.amplitude	= mInterp(mix, coef1.amplitude, coef2.amplitude);
}

// TODO: is this used?
template <size_t N>
inline void mInterpolateArray(
	std::array<float, N>& output,
	const std::array<float, N>& a,
	const std::array<float, N>& b,
	float xFade) {

	for (size_t i = 0; i < N; i++)
		output[i] = a[i] + (b[i] - a[i]) * xFade;
}