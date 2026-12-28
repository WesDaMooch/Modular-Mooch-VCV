// Voice.cpp


#include "voice.hpp"

Voice::Voice() {
	setSampleRate(sampleRate);

	// Init model bank select shaping
	// OLD
	for (int i = 0; i <= LUT_SIZE; i++) {
		const float phase = float(i) / float(LUT_SIZE);
		sineLUT[i] = std::sin(2.f * float(M_PI) * phase);
	}



	// voice.hpp
	const float bankSelectCurve = 2.f;

	const int numEven = NUM_MODES / 2;			
	const int numOdd = NUM_MODES - numEven;		

	for (int i = 0; i < NUM_MODES; i++) {
		if (i % 2 == 1) {
			// Even modes, select 0 to 0.5, highest first
			const int rank = (NUM_MODES - 1 - i) / 2;			
			const float u = float(rank + 1) / float(numEven);	
			bankSelectThresholds[i] = 0.5f * std::pow(u, bankSelectCurve);
		}
		else {
			// Odd modes, select 0.5 to 1, lowest first
			const int rank = i / 2;							
			const float v = float(numOdd - rank) / float(numOdd + 1);
			bankSelectThresholds[i] = 1.f - 0.5f * std::pow(v, bankSelectCurve);
		}
	}
}


void Voice::setSampleRate(int sampleRate) {
	this->sampleRate = std::max(sampleRate, 1);

	exciter.setSampleRate(this->sampleRate);

	for (auto& mb : modelBanks) {
		for (auto* m : mb)
			m->setSamplerate(this->sampleRate);
	}

	bank.setSampleRate(this->sampleRate);
}

void Voice::setParams(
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
) {
	// Model //
	modelBankSelect_ = mClamp(modelBankSelect_, 0.f, 1.f);
	modelSpread_ = mClamp(modelSpread_, 0.f, 1.f);
	modelMixA_ = mClamp(modelMixA_, 0.f, 1.f);
	modelMixB_ = mClamp(modelMixB_, 0.f, 1.f);
	modelMixC_ = mClamp(modelMixC_, 0.f, 1.f);

	if (modelBankSelect_ != modelBankSelect || 
		modelSpread_ != modelSpread ||
		modelMixA_ != modelMixes[0] ||
		modelMixB_ != modelMixes[1] ||
		modelMixC_ != modelMixes[2]) {

		modelBankSelect = modelBankSelect_;
		modelSpread = modelSpread_;
		modelMixes[0] = modelMixA_;
		modelMixes[1] = modelMixB_;
		modelMixes[2] = modelMixC_;

		const float modeScaler = 1.f / float(NUM_MODES); 
		const float maxBank = float(NUM_MODEL_BANKS - 1);

		for (int i = 0; i < NUM_MODES; ++i) {

			const float direction = (i % 2) ? 1.f : -1.f;
			const float offset = modelSpread * direction * (float(i) * modeScaler);	

			const float bankPosition = mClamp((modelBankSelect + offset) * maxBank, 0.f, maxBank);
			const int baseBank = std::min(int(bankPosition), NUM_MODEL_BANKS - 2);
			const float bankFraction = bankPosition - float(baseBank);

			const int bankIdx = (bankFraction >= bankSelectThresholds[i]) ? baseBank + 1 : baseBank;
			bank.setMode(i, modelBanks[bankIdx][0]);


			/* Old code
			float modeOffset = 0.f;

			// TODO: make diection a param
			if (i > 0) {
				// Alternating up/down linear model spread
				const int step = (i + 1) / 2;
				const float direction = (i % 2) ? 1.f : -1.f;
				//const float direction = -1.f; //down
				modeOffset = direction * float(step) / (NUM_MODES * 0.5f);
			}

			const float select = mClamp(modelBankSelect + modeOffset * modelSpread, 0.f, 1.f);
			const float bankPosition = select * (NUM_MODEL_BANKS - 1); 
			const int baseBank = std::min(int(bankPosition), NUM_MODEL_BANKS - 2); // TODO: NUM_MODEL_BANKS - 1?
			const float bankFraction = bankPosition - float(baseBank);

			// Sine warp shaping - near single mode area is increased
			const float lutIndex = bankFraction * LUT_SIZE;
			const int lutIndexTrunc = int(lutIndex);
			const float lutInterpMix = lutIndex - float(lutIndexTrunc);

			const float sineValue = mInterp(lutInterpMix, sineLUT[lutIndexTrunc], sineLUT[lutIndexTrunc + 1]);
			const float bankBlend = bankFraction - BANK_SINE_WARP_AMOUNT * sineValue;

			bank.setModel(i,
				modelBanks[baseBank][0], modelBanks[baseBank][1],
				modelBanks[baseBank + 1][0], modelBanks[baseBank + 1][1],
				modelMixes[baseBank], modelMixes[baseBank + 1], bankBlend);
			*/
		}
	}

	// Model params
	pitch = pitch_;
	position = position_;

	// Timbre //
	float timbreSelectDifference = timbreSelect_ - prevTimbreSelectValue;
	int timbreSelectDelta = std::round(timbreSelectDifference / TIMBRE_SELECT_INDENT);

	if (timbreSelectDelta != 0) {
		prevTimbreSelectValue += timbreSelectDelta * TIMBRE_SELECT_INDENT;

		const int numTypes = static_cast<int>(DecayEngine::Type::NUM_TYPES);
		int typeIndex = static_cast<int>(timbreType) + timbreSelectDelta;

		while (typeIndex < 0)
			typeIndex += numTypes;

		while (typeIndex >= numTypes)
			typeIndex -= numTypes;

		timbreType = static_cast<DecayEngine::Type>(typeIndex);
	}

	// Timbre
	decay = decay_;
	timbre = timbre_;
	timbreMod = timbreMod_;

	// Exciter params
	velocity = velocity_;
	exciter.setParams(exciterTexture_, exciterDensity_);
}


int Voice::getOrder() {
	return voiceOrder;
}


void Voice::setOrder(int order) {
	order = mClamp(order, 0, NUM_VOICES - 1);

	if (order == voiceOrder)
		return;

	voiceOrder = order;

	// Modes decay naturally for the first & second order voices
	// Run attack mode and sustain forever (until note becomes inactive)
	if (voiceOrder <= 0)
		return;
	
	switch (voiceOrder) {
	case 1:
		ampEnvelope.setParams(attackTime, 2.f);	// 2s
		ampEnvelope.release();
		break;
	case 2:
		ampEnvelope.setParams(attackTime, 1.f);	// 1s
		ampEnvelope.release();
		break;
	case 3:
		ampEnvelope.setParams(attackTime, 0.05f); // 50ms
		ampEnvelope.release();
		break;
	default:
		ampEnvelope.setParams(attackTime, 0.05f);	// 50ms
		ampEnvelope.release();
		break;
	}
}


bool Voice::isActive() const {
	return active;
}

// For debug
float Voice::getDebugOutput() const {
	//return envelopeFollower;
	//return ampEnvelope.getValue();
	//return punchEnvelope * punchAmount;
	return bank.getNumRunning();
}


void Voice::noteOn(float punchAmount_, float punchDecay_) {
	
	active = true;

	ampEnvelope.setParams(attackTime, 2.f);
	ampEnvelope.trigger();

	// Punch envelope 
	punchAmount_ = mClamp(punchAmount_, 0.f, 48.f);	// 24 semitone range
	punchDecay_ = mClamp(punchDecay_, 0.f, 2.f); //1e-4f

	punchAmount = punchAmount_;

	punchEnvelope = 1.f;
	punchDecayCoefficient = std::exp(-1.f / (punchDecay_ * sampleRate));
	
	// Reset envelope follower
	envelopeFollower = 0.f;
	quietTime = 0.f;

	// Trigger excitor
	exciter.trigger();
}


void Voice::deactivate() {
	active = false;
	voiceOrder = -1;

	// TODO: In poly mode deos this cause clicks?
	bank.reset();

	ampEnvelope.reset();

	// Reset envelope follower
	envelopeFollower = 0.f;
	quietTime = 0.f;
}



float Voice::process(float sampleTime) {
	if (!active)
		return 0.f;

	float excitation = exciter.process(sampleTime, velocity); //+ feedback; // Add feedback into exciter

	// Punch //
	// TODO: Move a lot of this out of process as its slow
	// Punch
	float pitchOffset = punchAmount * punchEnvelope;
	float pitchMultiplier = std::exp2(pitchOffset / 12.f);
	float outputPitch = pitch * pitchMultiplier;
	punchEnvelope *= punchDecayCoefficient;


	// Compute resonators
	bank.setParams(outputPitch, position, decay, timbre, timbreMod, timbreType);
	float out = bank.process(excitation);


	// Poly voice envelope
	float envelope = ampEnvelope.process();

	if (voiceOrder != 0 && ampEnvelope.getValue() <= 0.f)
		deactivate();

	out *= envelope;
	float envelopeFollowerInput = out;

	// TODO: I think this is a bit overkill, 
	// could just count the num samples under a threshold
	// 
	// Envelope follower, pre attack envelope
	// One-pole smoothing
	float input = std::abs(envelopeFollowerInput);
	float time = (input > envelopeFollower) ? envelopeAttack : envelopeRelease;

	time = std::max(time, 0.000001f);
	float coeff = std::exp(-sampleTime / time);
	envelopeFollower = coeff * envelopeFollower + (1.f - coeff) * input;

	// Voice sleep detection
	if (envelopeFollower < sleepThreshold) {
		quietTime += sampleTime;
	}
	else {
		quietTime = 0.0f;
	}

	if (voiceOrder != 0 && quietTime >= sleepTime)
		deactivate();
	
	return out * 0.5f; //* outputScaler;
}

// UI getter
DecayEngine::Type Voice::getType() const {
	return bank.decayEngine.getType();
}

void Voice::getResonatorValues(
	std::array<float, NUM_MODES>& f,
	std::array<float, NUM_MODES>& w,
	std::array<float, NUM_MODES>& q) {

	bank.getResonatorValues(f, w, q);
}