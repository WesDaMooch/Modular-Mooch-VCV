// Voice.hpp


// TODO: find when to update filters
// TODO: seperate update amp, q, and freq in the structs 
// or send bools for which ones to compute

#pragma once
#include "common.hpp"
#include "exciter2.h"
#include "resonatorBank.h"
#include "../dsp/asr.hpp"

constexpr static int NUM_VOICES = 1; //4


class Voice {
public:

	Voice();
	void setSampleRate(int sampleRate);

	void setParams(
		float modelSelect_,
		float modelSpread_,
		float pitch_,
		float timbre_,
		float timbreMod_,
		float timbreSelect_,
		float position_,
		float decay_,
		float velocity_,
		float exciterTexture_,
		float exciterDensity_
	);

	int getOrder();
	void setOrder(int order);

	bool isActive() const;
	float getDebugOutput() const;
	void noteOn(float punchAmount_, float punchDecay_);
	float process(float sampleTime);

	DecayEngine::Type getType() const;

	void getResonatorValues(
		std::array<float, MAX_MODES>& f,
		std::array<float, MAX_MODES>& w, 
		std::array<float, MAX_MODES>& q);

protected:
	void deactivate();

	// Voice //
	bool active = false;
	int voiceOrder = -1;
	int sampleRate = 48000;

	ASR ampEnvelope;
	float attackTime = 0.01f; // 10ms

	// Envelope follower
	constexpr static float envelopeAttack = 0.005f;	// 5ms
	constexpr static float envelopeRelease = 0.03f;	// 50ms

	constexpr static float sleepThreshold = 0.0001f;
	constexpr static float sleepTime = 0.01f;	// 10ms

	float envelopeFollower = 0.f;
	float quietTime = 0.f;


	// Resonator bank //
	ResonatorBank bank;

	// Exciter //
	Exciter exciter;
	float velocity = 0.f;

	// Model //
	DrumModel drumModel;
	//RectModel rectModel;
	//WaveformModel waveformModel;
	StringModel stringModel;
	FreeBeamModel freeBeamModel;
	CantileverBeamModel cantileverBeamModel;

	std::array<BaseModel*, NUM_MODELS> models = {
		&drumModel,
		//&rectModel,
		//&waveformModel,
		&stringModel,
		&freeBeamModel,
		&cantileverBeamModel
	};

	float modelSelect = -1.f;
	float modelSpread = 0.f;

	// Params // 
	float pitch = -1.f;
	float position = 0.f; 
	float decay = 0.f;

	float timbre = 0.f; 
	float timbreMod = 0.f; 
	float prevTimbreSelectValue = 0.f;
	float TIMBRE_SELECT_INDENT = 1.f / 15.f;
	DecayEngine::Type timbreType = DecayEngine::Type::RINGS;


	// Punch //
	// Max 24 semitones range - 'midi' 
	static constexpr float SEMITONE_TO_OCTAVE = 1.f / 12.f;
	float punchAmount = 0.f;
	float punchEnvelope = 0.f;
	float punchDecayCoefficient = 0.f;

	// Space //


	// Output //
	//float outputScaler = 1.f / (MAX_MODES * 0.5f);
};


