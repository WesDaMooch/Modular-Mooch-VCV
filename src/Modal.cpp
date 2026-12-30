
#include <array> //Used?
#include "plugin.hpp"
#include "Modal/voice.hpp"
#include "Modal/common.hpp"
#include "dsp/ramp.hpp"
#include "Modal/exciter2.h"

// Main TODOS:
// Redo reso filters:
// Direct form I or II with unity gain???
// Modulating pos and model clicks, add slew??

// Work on the exciter:
// Find exicter shapes that dont click (slower atk & dec)
// Implement the Air/Bow knob that changes the granular engine rate and stuff


// Ideas

// Models
// String x
// 
// Euler-Bernoulli beam
// 
// Plate
// https://www.acs.psu.edu/drussell/Demos/rect-membrane/rect-mem.html
// Those vibational patters
// Noise?


// Model banks idea
// Beams / plates / tubes - high inharmonic
// String / waveforms - harmonic
// Circle / rect membrane - low inharmonic


// FILTERS
// The conventional resonant filter in modal synthesis is designed by taking 
// a two-pole complex resonator and digitizing it with the Impulse-Invariant Transform. 
// 
// TODO:
// Different filter types
// Digital biquad - RBJ band-pass biquad?
// T Bridge (808-909)
// Wasp filter 
// Moog Ladder?
// How will this change the sound

// Bridge and body loss modelled when coupled body resonator is added
// Feedback amound though coupling filter and body resonator

// Randomness (see max msp book) on the amplitudes and q of modes ??

// TODO:
// Body resonitors (shell) 
// https://ccrma.stanford.edu/~jos/jnmr/Body_Resonators.html
// Guitar / violin 
// Piano soundboard
// Piano strings (comb filters like Rings?)
// Voice formants?

// some kinda noise resonator, highs

// Piano hammer model https://ccrma.stanford.edu/~jos/jnmr/Pianos.html

// Soft clip std::tanh for now
// See for tanh with ceiling limiter https://github.com/odoare/MechanOdd
// 
// Old (0s Mackie desk style clipping?
// Per harmonic soft clipping?

// Return of the muffle / soft attack button?
// - Stagger the exciter
// - Switching the polarity of the bandpass filters, how is this not going to click? 
// - Switch polarity of exciter per mode

// Range (Spread) shapes:
// Linear
// Bell (Gausian / power curve)
// Reverse bell
// Split sections (block areas split apart)
// Rand? 

struct Modal : Module
{
	enum ParamId
	{
		TRIG_PARAM,
		EXCITER_TEXTURE_PARAM,
		EXCITER_DENSITY_PARAM,
		VELOCITY_PARAM,
		PITCH_PARAM,
		POSITION_PARAM,
		MODEL_BANK_SELECT_PARAM,
		MODEL_SPREAD_PARAM,
		MORPH_PARAM,
		FREEZE_A_PARAM,
		FREEZE_B_PARAM,
		FREEZE_C_PARAM,
		ATTACK_PARAM, //
		DECAY_PARAM,
		TIMBRE_SELECT_PARAM,
		TIMBRE_A_PARAM,
		TIMBRE_B_PARAM,
		PUNCH_AMOUNT_PARAM,
		PUNCH_DECAY_PARAM,
		SOFT_ATTACK_PARAM, //
		PARAMS_LEN
	};
	enum InputId
	{
		TRIG_INPUT,
		EXCITER_INPUT,
		VELOCITY_INPUT,
		PITCH_INPUT,
		POSITION_INPUT,
		DECAY_INPUT,
		TIMBRE_A_INPUT,
		TIMBRE_B_INPUT,
		INPUTS_LEN
	};
	enum OutputId
	{
		AUDIO_OUTPUT,
		DEBUG_OUTPUT,
		OUTPUTS_LEN
	};
	enum LightId
	{
		TEST_LIGHT,
		LIGHTS_LEN
	};


	struct TimbreSelect : ParamQuantity {
		std::string getDisplayValueString() override {

			std::string s = "";

			auto* m = static_cast<Modal*>(module);

			if (!m) return s;
			if (m->latestVoiceIdx < 0 || m->latestVoiceIdx >= NUM_VOICES) return s;

			Voice* v = &m->voices[m->latestVoiceIdx];

			if (!v) return s; // TODO: Is this needed?

			switch (v->getType()) {
			case DecayEngine::Type::RINGS:
				s = "Rings";
				break;
			case DecayEngine::Type::LOWPASS_SECOND_ORDER:
				s = "Lowpass";
				break;
			case DecayEngine::Type::HIGHPASS_SECOND_ORDER:
				s = "Highpass";
				break;
			case DecayEngine::Type::BANDPASS_SECOND_ORDER:
				s = "Bandpass";
				break;
			case DecayEngine::Type::NUM_TYPES:
			default:
				break;
			}

			return s;
		}

		// Suppress behaviour
		void setDisplayValueString(std::string s) override {}
	};

	int srate = 48000; 

	std::array<Voice, NUM_VOICES> voices;
	int latestVoiceIdx = 0;
	int nextVoiceIdx = 0;

	dsp::BooleanTrigger trigBoolean;
	dsp::SchmittTrigger trigSchmitt;

	// Freeze
	dsp::BooleanTrigger freezeA_boolean;
	dsp::BooleanTrigger freezeB_boolean;
	dsp::BooleanTrigger freezeC_boolean;

	// Not used
	dsp::BooleanTrigger solfAttackBoolean;
	//Ramp muffleRamp;

	// Not used
	float feedback = 0.f;
	float feedbackParam = 0.f;

	// UI
	static constexpr float UI_FPS = 30.f;
	int uiUpdateCounter = 0;
	int uiUpdateInterval = 1600;	

	std::array<float, NUM_MODES> uiFreqs = {};
	std::array<float, NUM_MODES> uiWeights = {};
	std::array<float, NUM_MODES> uiQs = {};

	Modal() {
		config(PARAMS_LEN, INPUTS_LEN, OUTPUTS_LEN, LIGHTS_LEN);
		// Parameters
		configButton(TRIG_PARAM, "Trigger");
		configParam(EXCITER_TEXTURE_PARAM, 0.f, 1.f, 0.75f, "Exciter Texture");
		configParam(EXCITER_DENSITY_PARAM, 0.f, 1.f, 0.f, "Exciter Density");
		configParam(VELOCITY_PARAM, 0.f, 1.f, 0.8f, "Velocity");

		configParam(PITCH_PARAM, -54.f, 54.f, 0.f, "Pitch", " Hz", dsp::FREQ_SEMITONE, dsp::FREQ_C4);
		configParam(POSITION_PARAM, 0.f, 1.f, 0.5f, "Position");

		configParam(MODEL_BANK_SELECT_PARAM, 0.f, 1.f, 0.5f, "Model Select");
		configParam(MODEL_SPREAD_PARAM, 0.f, 1.f, 0.f, "Model Spread");
		configParam(MORPH_PARAM, 0.f, 1.f, 0.5f, "Morph");
		configButton(FREEZE_A_PARAM, "Freeze A");
		configButton(FREEZE_B_PARAM, "Freeze B");
		configButton(FREEZE_C_PARAM, "Freeze C");

		configParam(ATTACK_PARAM, 0.f, 1.f, 0.f, "Attack");	//
		configParam(DECAY_PARAM, 0.f, 1.f, 0.5f, "Decay"); 

		configParam<TimbreSelect>(TIMBRE_SELECT_PARAM, -INFINITY, +INFINITY, 0.f, "Timbre Select");
		configParam(TIMBRE_A_PARAM, 0.f, 1.f, 0.5f, "Timbre A");
		configParam(TIMBRE_B_PARAM, 0.f, 1.f, 0.5f, "Timbre B");

		configParam(PUNCH_AMOUNT_PARAM, 0.f, 1.f, 0.f, "Punch Amount");
		configParam(PUNCH_DECAY_PARAM, 0.f, 1.f, 0.f, "Punch Decay");
		configButton(SOFT_ATTACK_PARAM, "Soft Attack"); //

		// Inputs
		configInput(TRIG_INPUT, "Trigger");
		configInput(EXCITER_INPUT, "Exciter");
		configInput(VELOCITY_INPUT, "Velocity");

		configInput(PITCH_INPUT, "1V/octave pitch");
		configInput(POSITION_INPUT, "Position CV");
		configInput(DECAY_INPUT, "Decay CV");

		configInput(TIMBRE_A_INPUT, "Timbre A CV");
		configInput(TIMBRE_B_INPUT, "Timbre B CV");

		// Outputs
		configOutput(AUDIO_OUTPUT, "Output");
		configOutput(DEBUG_OUTPUT, "Debug");

		//muffleRamp.setCurrentValue(1.f);

		onSampleRateChange();
	}

	void onSampleRateChange() override 
	{
		srate = APP->engine->getSampleRate();

		for (auto& voice : voices)
			voice.setSampleRate(srate);
	}

	void onReset(const ResetEvent& e) override 
	{

	}
	

	json_t* dataToJson() override 
	{
		json_t* rootJ = json_object();
		return rootJ;
	}
	

	void dataFromJson(json_t* rootJ) override 
	{

	}

	void process(const ProcessArgs& args) override {
		float modelBankSelect = params[MODEL_BANK_SELECT_PARAM].getValue();
		float modelSpread = params[MODEL_SPREAD_PARAM].getValue();

		float morph = params[MORPH_PARAM].getValue();

		bool freezeA_value = params[FREEZE_A_PARAM].getValue() > 0.f;
		bool freezeA = freezeA_boolean.process(freezeA_value);
		bool freezeB_value = params[FREEZE_B_PARAM].getValue() > 0.f;
		bool freezeB = freezeB_boolean.process(freezeB_value);
		bool freezeC_value = params[FREEZE_C_PARAM].getValue() > 0.f;
		bool freezeC = freezeC_boolean.process(freezeC_value);


		// Exciter params
		bool velocityCvConnected = inputs[VELOCITY_INPUT].isConnected();
		float velocityCv = velocityCvConnected ? inputs[VELOCITY_INPUT].getVoltage() * 0.1f : 1.f;
		velocityCv = mClamp(velocityCv, 0.f, 1.f);
		float velocity = velocityCv * params[VELOCITY_PARAM].getValue();
		float exciterTexture = params[EXCITER_TEXTURE_PARAM].getValue();
		float exciterDensity = params[EXCITER_DENSITY_PARAM].getValue();

		// Resonator
		float freq = (params[PITCH_PARAM].getValue() / 12.f) + inputs[PITCH_INPUT].getVoltage();
		float pitch = dsp::FREQ_C4 * dsp::exp2_taylor5(freq);


		float positionCv = inputs[POSITION_INPUT].getVoltage() * 0.1f;
		float position = params[POSITION_PARAM].getValue() + positionCv;
		position = mClamp(position, 0.f, 1.f);

		float decayCv = inputs[DECAY_INPUT].getVoltage() * 0.1f;
		float decay = params[DECAY_PARAM].getValue() + decayCv;
		decay = mClamp(decay, 0.f, 1.f);


		// Timbre //
		float timbreSelect = params[TIMBRE_SELECT_PARAM].getValue();
		float timbreACv = inputs[TIMBRE_A_INPUT].getVoltage() * 0.1f;
		float timbreA = params[TIMBRE_A_PARAM].getValue() + timbreACv;
		timbreA = mClamp(timbreA, 0.f, 1.f);

		float timbreBCv = inputs[TIMBRE_B_INPUT].getVoltage() * 0.1f;
		float timbreB = params[TIMBRE_B_PARAM].getValue() + timbreBCv;
		timbreB = mClamp(timbreB, 0.f, 1.f);

		// Punch
		float punchAmountParam = params[PUNCH_AMOUNT_PARAM].getValue();
		float punchAmount = 48.f * punchAmountParam * punchAmountParam;
		float punchDecayParam = params[PUNCH_DECAY_PARAM].getValue();
		float punchDecay = 2.f * punchDecayParam * punchDecayParam * punchDecayParam ; // Cubic

		// A spare button
		//bool softAttack = solfAttackBoolean.process(params[SOFT_ATTACK_PARAM].getValue());

		// Set params
		voices[latestVoiceIdx].setParams(
			modelBankSelect,
			modelSpread,
			morph,
			pitch,
			timbreA,
			timbreB,
			timbreSelect,
			position,
			decay,
			velocity,
			exciterTexture,
			exciterDensity,
			freezeA,
			freezeB,
			freezeC
		);

		bool trig = params[TRIG_PARAM].getValue() > 0.f;	// Trigger button
		trigSchmitt.process(inputs[TRIG_INPUT].getVoltage(), 0.1f, 1.f);	// Trigger input

		bool gate = trig || trigSchmitt.isHigh();

		if (trigBoolean.process(gate)) {
			// Round robin voice allocation
			int voiceIdx = -1;
			//int activeVoiceCount = 0; // TODO: what was this used for?

			// Find inactive voice
			for (int i = 0; i < NUM_VOICES; i++) {

				int candidate = (nextVoiceIdx + i) % NUM_VOICES;

				if (voices[candidate].isActive()) {
					//activeVoiceCount++;
				}
				else if (voiceIdx == -1) {
					voiceIdx = candidate;
				}
			}

			// If all voices are active
			// reuse next voice
			if (voiceIdx == -1)
				voiceIdx = nextVoiceIdx;

			voices[voiceIdx].noteOn(punchAmount, punchDecay);
			latestVoiceIdx = voiceIdx;

			// Update the order of voices
			for (int i = 0; i < NUM_VOICES; i++) {

				if (i == voiceIdx) {
					voices[i].setOrder(0);
				}
				else if (voices[i].getOrder() >= 0) {
					voices[i].setOrder(voices[i].getOrder() + 1);
				}
			}
			
			// Advance position
			nextVoiceIdx = (voiceIdx + 1) % NUM_VOICES;
		}


		float output = 0.f;
		for (auto& voice : voices) {
			output += voice.process(args.sampleTime);
		}

		// TODO: mix output and clip!

		// TODO: look up coupling filter stuff
		// Add feedback back in when body is implemented
		//feedback = output * 0.f; //params[FEEDBACK].getValue();

		output = std::tanh(output);	// Solf clipping

		output *= 10.f;	// Convert to voltage range (-10 to +10)
		outputs[AUDIO_OUTPUT].setVoltage(output);

		// Debug
		outputs[DEBUG_OUTPUT].setVoltage(voices[latestVoiceIdx].getDebugOutput());

		// UI update
		if (++uiUpdateCounter >= uiUpdateInterval) {
			uiUpdateCounter = 0;
			
			voices[latestVoiceIdx].getResonatorValues(uiFreqs, uiWeights, uiQs);
		}
	}		
};


// UI screen thing


struct ModalDisplay : TransparentWidget {
	Modal* module = nullptr;

	ModalDisplay(Modal* m, Vec pos, Vec size) {
		module = m;

		box.pos = pos;
		box.size = size; 
	}
	
	void drawModes(const DrawArgs& args) {
		if (!module)
			return;

		std::array<float, NUM_MODES>& f = module->uiFreqs;
		std::array<float, NUM_MODES>& w = module->uiWeights;
		std::array<float, NUM_MODES>& q = module->uiQs;

		float minFreq = f[0];
		float maxFreq = f[0];

		float minQ = q[0];
		float maxQ = q[0];

		// Find min and max freqs
		for (int i = 1; i < NUM_MODES; i++) {
			minFreq = (f[i] < minFreq) ? f[i] : minFreq;
			maxFreq = (f[i] > maxFreq) ? f[i] : maxFreq;

			minQ = (q[i] < minQ) ? q[i] : minQ;
			maxQ = (q[i] > maxQ) ? q[i] : maxQ;
		}

		// Draw a line per mode
		for (int i = 0; i < NUM_MODES; i++) {

			if (w[i] == 0.f)
				continue;

			float freq = f[i];

			// Convert log freq to vertical px
			float normalized = std::log(freq / minFreq) / std::log(maxFreq / minFreq);
			float y = box.size.y * (1.f - normalized);

			float weight = mClamp(std::abs(w[i] * 2.f), 0.f, 1.f);
			float decay = mRemap(q[i], minQ, maxQ);

			// Convert weight to horizontal px
			float length = box.size.x * weight * decay;

			nvgBeginPath(args.vg);
			nvgMoveTo(args.vg, 0.f, y);
			nvgLineTo(args.vg, length, y);

			nvgStrokeWidth(args.vg, 2.f);
			nvgStrokeColor(args.vg, nvgRGBA(255, 255, 255, 255));
			nvgStroke(args.vg);
		}
	}

	void draw(const DrawArgs& args) override {
		// Background
		nvgBeginPath(args.vg);
		nvgRect(args.vg, 0.f, 0.f, box.size.x, box.size.y);
		nvgFillColor(args.vg, nvgRGB(0, 0, 0));
		nvgFill(args.vg);
	}

	void drawLayer(const DrawArgs& args, int layer) override {
		if (layer != 1)
			return;

		drawModes(args);

		Widget::drawLayer(args, layer);
	}
};


struct ModalModuleWidget : ModuleWidget 
{
	ModalModuleWidget(Modal* module) 
	{
		setModule(module);
		setPanel(createPanel(asset::plugin(pluginInstance, "res/panels/modal.svg")));
		// Srews
		addChild(createWidget<ThemedScrew>(Vec(RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ThemedScrew>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, 0)));
		addChild(createWidget<ThemedScrew>(Vec(RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));
		addChild(createWidget<ThemedScrew>(Vec(box.size.x - 2 * RACK_GRID_WIDTH, RACK_GRID_HEIGHT - RACK_GRID_WIDTH)));

		// Parameters
		addParam(createParamCentered<VCVButton>(mm2px(Vec(10.f, 20.f)), module, Modal::TRIG_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(mm2px(Vec(10.f, 80.f)), module, Modal::EXCITER_TEXTURE_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(mm2px(Vec(10.f, 100.f)), module, Modal::EXCITER_DENSITY_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(mm2px(Vec(25.f, 40.f)), module, Modal::VELOCITY_PARAM));

		addParam(createParamCentered<RoundBlackKnob>(mm2px(Vec(60.f, 20.f)), module, Modal::PITCH_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(mm2px(Vec(60.f, 60.f)), module, Modal::POSITION_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(mm2px(Vec(60.f, 80.f)), module, Modal::MORPH_PARAM));
		////addParam(createParamCentered<RoundBlackKnob>(mm2px(Vec(80.0f, 80.0f)), module, Modal::ATTACK_PARAM)); // Not used
		addParam(createParamCentered<RoundBlackKnob>(mm2px(Vec(60.0f, 100.0f)), module, Modal::DECAY_PARAM));

		addParam(createParamCentered<RoundBlackKnob>(mm2px(Vec(100.f, 20.f)), module, Modal::MODEL_SPREAD_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(mm2px(Vec(100.f, 40.f)), module, Modal::MODEL_BANK_SELECT_PARAM));

		addParam(createParamCentered<VCVButton>(mm2px(Vec(120.f, 20.f)), module, Modal::FREEZE_C_PARAM));
		addParam(createParamCentered<VCVButton>(mm2px(Vec(120.f, 60.f)), module, Modal::FREEZE_B_PARAM));
		addParam(createParamCentered<VCVButton>(mm2px(Vec(120.f, 100.f)), module, Modal::FREEZE_A_PARAM));


	
		addParam(createParamCentered<M1900hBlackEncoder>(mm2px(Vec(140.f, 60.f)), module, Modal::TIMBRE_SELECT_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(mm2px(Vec(160.f, 40.f)), module, Modal::TIMBRE_A_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(mm2px(Vec(160.f, 60.f)), module, Modal::TIMBRE_B_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(mm2px(Vec(140.f, 80.f)), module, Modal::PUNCH_AMOUNT_PARAM));
		addParam(createParamCentered<RoundBlackKnob>(mm2px(Vec(160.f, 80.f)), module, Modal::PUNCH_DECAY_PARAM));
		////addParam(createParamCentered<VCVButton>(mm2px(Vec(30.0f, 60.0f)), module, Modal::SOFT_ATTACK_PARAM)); // Not used


		// Inputs
		addInput(createInputCentered<BananutBlack>(mm2px(Vec(10.f, 40.f)), module, Modal::TRIG_INPUT));
		addInput(createInputCentered<BananutBlack>(mm2px(Vec(10.f, 60.f)), module, Modal::EXCITER_INPUT));
		addInput(createInputCentered<BananutBlack>(mm2px(Vec(25.f, 20.f)), module, Modal::VELOCITY_INPUT));

		addInput(createInputCentered<BananutBlack>(mm2px(Vec(50.f, 20.f)), module, Modal::PITCH_INPUT));
		addInput(createInputCentered<BananutBlack>(mm2px(Vec(50.f, 60.f)), module, Modal::POSITION_INPUT));
		addInput(createInputCentered<BananutBlack>(mm2px(Vec(50.f, 100.f)), module, Modal::DECAY_INPUT));

		addInput(createInputCentered<BananutBlack>(mm2px(Vec(160.f, 20.f)), module, Modal::TIMBRE_A_INPUT));
		addInput(createInputCentered<BananutBlack>(mm2px(Vec(140.f, 20.f)), module, Modal::TIMBRE_B_INPUT)); 
		
		// Ouputs
		addOutput(createOutputCentered<PJ301MPort>(mm2px(Vec(140.f, 110.f)), module, Modal::AUDIO_OUTPUT));
		addOutput(createOutputCentered<PJ301MPort>(mm2px(Vec(160.f, 110.f)), module, Modal::DEBUG_OUTPUT));

		ModalDisplay* display = new ModalDisplay(module, mm2px(Vec(70.f, 15.f)), mm2px(Vec(15.f, 90.f)));
		addChild(display);
	}
	
	void appendContextMenu(Menu* menu) override
	{
		//Modal* module = dynamic_cast<Modal*>(this->module);
		//menu->addChild(new MenuSeparator);
	}

};


Model* modelModal = createModel<Modal, ModalModuleWidget>("Modal");