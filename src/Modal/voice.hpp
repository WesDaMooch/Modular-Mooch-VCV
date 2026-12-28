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
		float modelBankSelect_,
		float modelSpread_,
		float modelMixA_,
		float modelMixB_,
		float modelMixC_,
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
		std::array<float, NUM_MODES>& f,
		std::array<float, NUM_MODES>& w,
		std::array<float, NUM_MODES>& q);

protected:
	void deactivate();

	static constexpr int NUM_MODEL_BANKS = 3;
	static constexpr int LUT_SIZE = 255;

	static constexpr float BANK_SINE_WARP_AMOUNT = 1.f / (2.f * float(M_PI)); 

	// Voice //
	bool active = false;
	int voiceOrder = -1;
	int sampleRate = 48000;

	ASR ampEnvelope;
	float attackTime = 0.01f; // 10ms

	// Envelope follower
	constexpr static float envelopeAttack = 0.005f;	// 5ms
	constexpr static float envelopeRelease = 0.03f;	// 30ms

	constexpr static float sleepThreshold = 0.0001f;
	constexpr static float sleepTime = 0.01f;	// 10ms

	float envelopeFollower = 0.f;
	float quietTime = 0.f;


	// Resonator bank //
	ResonatorBank bank;

	// Exciter //
	Exciter exciter;
	float velocity = 0.f;

	// Models //
	FreeBeamModel freeBeamModel;
	CantileverBeamModel cantileverBeamModel;
	ChordModel chordModel;
	StringModel stringModel;
	WaveformModel waveformModel;
	DrumModel drumModel;
	DrumModel drumModelTemp2;
	//RectModel rectModel;

	std::array<BaseModel*, MODEL_BANK_SIZE> modelBankA = {
		&drumModel
		//&drumModelTemp2
	};

	std::array<BaseModel*, MODEL_BANK_SIZE> modelBankB = {
		&stringModel
		//&chordModel
	};

	std::array<BaseModel*, MODEL_BANK_SIZE> modelBankC = {
		&freeBeamModel
		//&cantileverBeamModel
	};


	const std::array<std::array<BaseModel*, MODEL_BANK_SIZE>, NUM_MODEL_BANKS> modelBanks = { {
		modelBankA, modelBankB, modelBankC
	} };

	std::array<float, NUM_MODES> bankSelectThresholds = {};

	std::array<float, 3> modelMixes = {};

	float modelBankSelect = -1.f;
	float modelSpread = 0.f;

	std::array<float, LUT_SIZE + 1> sineLUT = {};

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
	//float outputScaler = 1.f / (NUM_MODES * 0.5f);
};


