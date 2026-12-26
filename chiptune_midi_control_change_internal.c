// NOLINTBEGIN(clang-analyzer-security.insecureAPI.DeprecatedOrUnsafeBufferHandling)

#ifdef _MSC_VER
#define _CRT_SECURE_NO_WARNINGS
#define _CRT_NONSTDC_NO_WARNINGS
#endif
#include <stdio.h>	// IWYU pragma: keep
#include <string.h>

#include "chiptune_common_internal.h"
#include "chiptune_printf_internal.h"

#include "chiptune_channel_controller_internal.h"
#include "chiptune_oscillator_internal.h"
#include "chiptune_event_internal.h"
#include "chiptune_envelope_internal.h"
#include "chiptune_midi_effect_internal.h"

#include "chiptune_midi_control_change_internal.h"

#define EFFECTIVE_PRESSURE_LEVEL(NORMALIZED_PRESSURE_LEVEL)	\
	DIVIDE_BY_16(((NORMALIZED_PRESSURE_LEVEL) - 1) + 15)

#define EFFECTIVE_BREATH_LEVEL(NORMALIZED_BREATH_LEVEL) \
	(NORMALIZED_BREATH_LEVEL)

#define SOFT_PEDAL_LOUDNESS_RATIO					(0.75)
#define SOFT_PEDAL_LOUDNESS(LOUDNESS)				\
	MULTIPLY_THEN_DIVIDE_BY_128((uint8_t)(INT8_MAX_PLUS_1 * SOFT_PEDAL_LOUDNESS_RATIO + 0.5) , (LOUDNESS))

uint16_t calculate_loudness(normalized_midi_level_t const velocity,
						  normalized_midi_level_t const volume, normalized_midi_level_t const pressure,
						  normalized_midi_level_t const expression, normalized_midi_level_t const breath,
							bool is_soft_pedal_on)
{
	int16_t expression_pressure_breath_sum = expression + EFFECTIVE_PRESSURE_LEVEL(pressure)
			+ EFFECTIVE_BREATH_LEVEL(breath);
	uint32_t temp = DIVIDE_BY_128((uint32_t)velocity
								 * expression_pressure_breath_sum * volume);
	if(temp > INT16_MAX_PLUS_1){
		CHIPTUNE_PRINTF(cDeveloping, "WARNING :: loudness over INT16_MAX_PLUS_1 in %s\r\n", __func__);
		temp = INT16_MAX_PLUS_1;
	}

	if(true == is_soft_pedal_on){
		temp = SOFT_PEDAL_LOUDNESS(temp);
	}
	return (uint16_t)temp;
}

/**********************************************************************************/

static inline void process_modulation_wheel(uint32_t const tick, int8_t const voice, midi_value_t const value)
{
	CHIPTUNE_PRINTF(cMidiControlChange, "tick = %u, MIDI_CC_MODULATION_WHEEL(%d) :: voice = %d, value = %d\r\n",
					tick, MIDI_CC_MODULATION_WHEEL, voice, value);
	get_channel_controller_pointer_from_index(voice)->modulation_wheel
			= (normalized_midi_level_t)NORMALIZE_MIDI_LEVEL(value);
}

/**********************************************************************************/

#define SEVEN_BITS_VALID(VALUE)						((0x7F) & (VALUE))

static void process_cc_registered_parameter(uint32_t const tick, int8_t const voice)
{
	channel_controller_t * const p_channel_controller = get_channel_controller_pointer_from_index(voice);
	switch(p_channel_controller->registered_parameter_number)
	{
	case MIDI_CC_RPN_PITCH_BEND_SENSITIVY:
		p_channel_controller->pitch_wheel_bend_range_in_semitones
				= (midi_value_t)SEVEN_BITS_VALID(p_channel_controller->registered_parameter_value >> 8);
		CHIPTUNE_PRINTF(cMidiControlChange, "tick = %d, MIDI_CC_RPN_PITCH_BEND_SENSITIVY(%d) :: voice = %d, pitch_wheel_bend_range_in_semitones = %d\r\n",
						tick, MIDI_CC_RPN_PITCH_BEND_SENSITIVY,
						voice, p_channel_controller->pitch_wheel_bend_range_in_semitones);
		if(0 != SEVEN_BITS_VALID(p_channel_controller->registered_parameter_value)){
			CHIPTUNE_PRINTF(cMidiControlChange, "tick = %d, MIDI_CC_RPN_PITCH_BEND_SENSITIVY(%d) :: voice = %d, cents = %d %s\r\n",
						tick, MIDI_CC_RPN_PITCH_BEND_SENSITIVY,
						voice, SEVEN_BITS_VALID(p_channel_controller->registered_parameter_number), "(NOT IMPLEMENTED YET)");
		}
		break;
	case MIDI_CC_RPN_CHANNEL_FINE_TUNING: {
			short fourteen_bits_value
					= (SEVEN_BITS_VALID(p_channel_controller->registered_parameter_value >> 8) << 7)
					+ SEVEN_BITS_VALID(p_channel_controller->registered_parameter_value & 0xFF);
			p_channel_controller->fine_tuning_value = fourteen_bits_value;
			CHIPTUNE_PRINTF(cMidiControlChange, "tick = %d, MIDI_CC_RPN_CHANNEL_FINE_TUNING(%d) :: voice = %d, fine tuning in semitones = %+3.2f\r\n",
							tick, MIDI_CC_RPN_CHANNEL_FINE_TUNING,
							voice, (p_channel_controller->fine_tuning_value - MIDI_FOURTEEN_BITS_CENTER_VALUE)/(float)MIDI_FOURTEEN_BITS_CENTER_VALUE);
			p_channel_controller->tuning_in_semitones
					= (float)(p_channel_controller->coarse_tuning_value - MIDI_SEVEN_BITS_CENTER_VALUE)
					+ (p_channel_controller->fine_tuning_value - MIDI_FOURTEEN_BITS_CENTER_VALUE)/(float)MIDI_FOURTEEN_BITS_CENTER_VALUE;
		} break;
	case MIDI_CC_RPN_CHANNEL_COARSE_TUNING:
		p_channel_controller->coarse_tuning_value
				= (midi_value_t)SEVEN_BITS_VALID(p_channel_controller->registered_parameter_value >> 8);
		CHIPTUNE_PRINTF(cMidiControlChange, "tick = %d, MIDI_CC_RPN_CHANNEL_COARSE_TUNING(%d) :: voice = %d, tuning in semitones = %+d\r\n",
						tick, MIDI_CC_RPN_CHANNEL_COARSE_TUNING, voice, p_channel_controller->coarse_tuning_value - MIDI_SEVEN_BITS_CENTER_VALUE);
		p_channel_controller->tuning_in_semitones
							= (float)(p_channel_controller->coarse_tuning_value - MIDI_SEVEN_BITS_CENTER_VALUE)
							+ (p_channel_controller->fine_tuning_value - MIDI_FOURTEEN_BITS_CENTER_VALUE)/(float)MIDI_FOURTEEN_BITS_CENTER_VALUE;
		break;
	case MIDI_CC_RPN_TURNING_PROGRAM_CHANGE:
		CHIPTUNE_PRINTF(cMidiControlChange, "tick = %d, MIDI_CC_RPN_TURNING_PROGRAM_CHANGE(%d) :: voice = %d, value = %d, value = %d (%s)\r\n",
						tick, MIDI_CC_RPN_TURNING_PROGRAM_CHANGE,
						voice, p_channel_controller->registered_parameter_value,
						"(NOT IMPLEMENTED YET)");
		break;
	case MIDI_CC_RPN_TURNING_BANK_SELECT:
		CHIPTUNE_PRINTF(cMidiControlChange, "tick = %d, MIDI_CC_RPN_TURNING_BANK_SELECT(%d) :: voice = %d, value = %d %s\r\n",
						tick, MIDI_CC_RPN_TURNING_BANK_SELECT, voice, p_channel_controller->registered_parameter_value,
						"(NOT IMPLEMENTED YET)");
		break;
	case MIDI_CC_RPN_MODULATION_DEPTH_RANGE:
		CHIPTUNE_PRINTF(cMidiControlChange, "tick = %d, MIDI_CC_RPN_MODULATION_DEPTH_RANGE(%d) :: voice = %d, value = %d %s\r\n",
						tick, MIDI_CC_RPN_MODULATION_DEPTH_RANGE, voice, p_channel_controller->registered_parameter_value,
						"(NOT IMPLEMENTED YET)");
		break;
	case MIDI_CC_RPN_NULL:
		CHIPTUNE_PRINTF(cMidiControlChange, "---- MIDI_CC_RPN_NULL :: voice = %d\r\n", voice);
		p_channel_controller->registered_parameter_value = 0;
		break;
	default:
		CHIPTUNE_PRINTF(cMidiControlChange, "---- MIDI_CC_RPN code = %d :: voice = %d, value = %d \r\n",
						p_channel_controller->registered_parameter_number, voice, p_channel_controller->registered_parameter_value);
		break;
	}
}

/**********************************************************************************/
enum
{
	LoudnessChangePressure = 0,
	LoudnessChangeVolume,
	LoudnessChangeExpression,
	LoudessChangeBreathController,
};

static void process_loudness_change(uint32_t const tick, int8_t const voice, midi_value_t const value,
									int8_t const loudness_change_type)
{
	normalized_midi_level_t const normalized_value
			= (normalized_midi_level_t)NORMALIZE_MIDI_LEVEL(value);
	channel_controller_t * const p_channel_controller = get_channel_controller_pointer_from_index(voice);
	normalized_midi_level_t pressure = p_channel_controller->pressure;
	normalized_midi_level_t expression = p_channel_controller->expression;
	normalized_midi_level_t volume = p_channel_controller->volume;
	normalized_midi_level_t breath = p_channel_controller->breath;
	do
	{
		if(LoudessChangeBreathController == loudness_change_type){
			breath = normalized_value;
			break;
		}
		if(LoudnessChangePressure == loudness_change_type){
			pressure = normalized_value;
			break;
		}
		if(LoudnessChangeExpression == loudness_change_type){
			expression = normalized_value;
			break;
		}

		if(LoudnessChangeVolume == loudness_change_type){
			volume = normalized_value;
			break;
		}
	}while(0);

	do {
		int16_t oscillator_index = get_occupied_oscillator_head_index();
		int16_t const occupied_oscillator_number = get_occupied_oscillator_number();
		for(int16_t i = 0; i < occupied_oscillator_number; i++){
			oscillator_t * const p_oscillator = get_oscillator_pointer_from_index(oscillator_index);
			do {
				if(voice != p_oscillator->voice){
					break;
				}
				if(true == IS_FREEING_OR_PREPARE_TO_FREE(p_oscillator->state_bits)){
					break;
				}
				/*
				 * NOTE_OFF + note-off hold tail: ignore loudness updates.
				 * Reason: loudness-driven envelope adjustment WILL leave the oscillator in a
				 * state that cannot re-enter EnvelopeStateNoteOffHoldSustain in the current design.
				 */
				if(false == IS_NOTE_ON(p_oscillator->state_bits)){
					break;
				}
				if(EnvelopeStateFreeRelease == p_oscillator->envelope_state){
					break;
				}

				bool is_soft_pedal_on = get_channel_controller_pointer_from_index(p_oscillator->voice);
				uint16_t updated_loudness = calculate_loudness(p_oscillator->velocity, volume,
															   pressure, expression, breath, is_soft_pedal_on);
				uint16_t original_pre_effect_loudness = calculate_loudness(
							p_oscillator->velocity, p_channel_controller->volume, p_channel_controller->pressure,
							p_channel_controller->expression, p_channel_controller->breath, is_soft_pedal_on);

				updated_loudness = (updated_loudness * p_oscillator->loudness + original_pre_effect_loudness/2)
						/ ZERO_AS_ONE(original_pre_effect_loudness);
				if(updated_loudness == p_oscillator->loudness){
					break;
				}

				uint16_t updated_sustain_amplitude
						= calculate_sustain_amplitude((uint16_t)updated_loudness,
													p_channel_controller->envelope_note_on_sustain_level);
				uint8_t to_envelope_state = EnvelopeStateDecay;
				if(p_oscillator->amplitude < updated_sustain_amplitude){
					to_envelope_state = EnvelopeStateAttack;
				}

				switch_melodic_envelope_state(p_oscillator, to_envelope_state);
				p_oscillator->loudness = (int16_t)updated_loudness;
			} while(0);
			oscillator_index = get_occupied_oscillator_next_index(oscillator_index);
		}
	} while(0);
}

/**********************************************************************************/

static void process_breath_controller(uint32_t const tick, int8_t const voice, midi_value_t const value)
{
	CHIPTUNE_PRINTF(cMidiControlChange, "tick = %u, MIDI_CC_BREATH_CONTROLLER(%d) :: voice = %d, value = %d\r\n",
					tick, MIDI_CC_BREATH_CONTROLLER, voice, value);
	process_loudness_change(tick, voice, value, LoudessChangeBreathController);
	get_channel_controller_pointer_from_index(voice)->breath
			= (normalized_midi_level_t)NORMALIZE_MIDI_LEVEL(value);
}

/**********************************************************************************/

static void process_cc_volume(uint32_t const tick, int8_t const voice, midi_value_t const value)
{
	CHIPTUNE_PRINTF(cMidiControlChange, "tick = %u, MIDI_CC_VOLUME(%d) :: voice = %d, value = %d\r\n",
					tick, MIDI_CC_VOLUME, voice, value);
	process_loudness_change(tick, voice, value, LoudnessChangeVolume);
	get_channel_controller_pointer_from_index(voice)->volume
			= (normalized_midi_level_t)NORMALIZE_MIDI_LEVEL(value);
}

/**********************************************************************************/

static void process_cc_pan(uint32_t const tick, int8_t const voice, midi_value_t const value)
{
#define PAN_BAR_SCALE_NUMBER						(16)
#define PAN_BAR_DELTA_TICK							((INT8_MAX + 1)/PAN_BAR_SCALE_NUMBER)
	char panning_bar_string[PAN_BAR_SCALE_NUMBER + 1] = "";
	do {
		int location = (value + PAN_BAR_DELTA_TICK/2)/PAN_BAR_DELTA_TICK;
		for(int i = 0; i < location - 1; i++){
			snprintf(&panning_bar_string[strlen(&panning_bar_string[0])],
					sizeof(panning_bar_string) - strlen(&panning_bar_string[0]), "-");
		}
		snprintf(&panning_bar_string[strlen(&panning_bar_string[0])],
				sizeof(panning_bar_string) - strlen(&panning_bar_string[0]), "+");
		for(int i = location + 1; i < PAN_BAR_SCALE_NUMBER; i++){
			snprintf(&panning_bar_string[strlen(&panning_bar_string[0])],
					sizeof(panning_bar_string) - strlen(&panning_bar_string[0]), "-");
		}
	} while (0);
	CHIPTUNE_PRINTF(cMidiControlChange, "tick = %u, MIDI_PAN_VOLUME(%d) :: voice = %2d, value = %3d  %s\r\n",
					tick, MIDI_CC_PAN, voice, value, &panning_bar_string);
	get_channel_controller_pointer_from_index(voice)->pan = value;
}

/**********************************************************************************/

static void process_cc_expression(uint32_t const tick, int8_t const voice, midi_value_t const value)
{
	CHIPTUNE_PRINTF(cMidiControlChange, "tick = %u, MIDI_CC_EXPRESSION(%d) :: voice = %d, value = %d\r\n",
					tick, MIDI_CC_EXPRESSION, voice, value);
	process_loudness_change(tick, voice, value, LoudnessChangeExpression);
	get_channel_controller_pointer_from_index(voice)->expression
			= (normalized_midi_level_t)NORMALIZE_MIDI_LEVEL(value);
}

/**********************************************************************************/
static void process_cc_damper_pedal(uint32_t const tick, int8_t const voice, midi_value_t const value)
{
	bool is_damper_pedal_on = (MIDI_SEVEN_BITS_CENTER_VALUE > value) ? false : true;
	CHIPTUNE_PRINTF(cMidiControlChange, "tick = %u, MIDI_CC_DAMPER_PEDAL(%d) :: voice = %d, %s\r\n",
					tick, MIDI_CC_DAMPER_PEDAL, voice, is_damper_pedal_on ? "on" : "off");

	channel_controller_t * const p_channel_controller = get_channel_controller_pointer_from_index(voice);
	p_channel_controller->is_damper_pedal_on = is_damper_pedal_on;
	if(true == is_damper_pedal_on){
		return ;
	}

	int16_t oscillator_index = get_occupied_oscillator_head_index();
	int16_t const occupied_oscillator_number = get_occupied_oscillator_number();
	for(int16_t i = 0; i < occupied_oscillator_number; i++){
		oscillator_t const * const p_oscillator = get_oscillator_pointer_from_index(oscillator_index);
		do {
			if(voice != p_oscillator->voice){
				break;
			}
			if(false == IS_PRIMARY_OSCILLATOR(p_oscillator)){
				break;
			}
			if(true == IS_NOTE_ON(p_oscillator->state_bits)){
				break;
			}
			if(true == IS_FREEING_OR_PREPARE_TO_FREE(p_oscillator->state_bits)){
				break;
			}
			if(true == p_oscillator->is_sostenuto_latched){
				break;
			}
			put_event(EventTypeFree, oscillator_index, tick);
			process_effects(tick, EventTypeFree, voice, p_oscillator->note,
							p_oscillator->velocity, oscillator_index);
		} while(0);
		oscillator_index = get_occupied_oscillator_next_index(oscillator_index);
	}
}

/**********************************************************************************/
static void process_cc_sostenuto_pedal(uint32_t const tick, int8_t const voice, midi_value_t const value)
{
	bool is_sostenuto_pedal_on = (MIDI_SEVEN_BITS_CENTER_VALUE > value) ? false : true;
	CHIPTUNE_PRINTF(cMidiControlChange, "tick = %u, MIDI_CC_SOSTENUTO_PEDAL(%d) :: voice = %d, %s\r\n",
					tick, MIDI_CC_SOSTENUTO_PEDAL, voice, is_sostenuto_pedal_on ? "on" : "off");

	channel_controller_t * const p_channel_controller = get_channel_controller_pointer_from_index(voice);
	if(p_channel_controller->is_sostenuto_pedal_on == is_sostenuto_pedal_on){
		return ;
	}

	p_channel_controller->is_sostenuto_pedal_on = is_sostenuto_pedal_on;
	int16_t oscillator_index = get_occupied_oscillator_head_index();
	int16_t const occupied_oscillator_number = get_occupied_oscillator_number();
	for(int16_t i = 0; i < occupied_oscillator_number; i++){
		oscillator_t * const p_oscillator = get_oscillator_pointer_from_index(oscillator_index);

		do {
			if(voice != p_oscillator->voice){
				break;
			}
			if(false == IS_PRIMARY_OSCILLATOR(p_oscillator)){
				break;
			}
			if(true == IS_FREEING_OR_PREPARE_TO_FREE(p_oscillator->state_bits)){
				break;
			}
			if(false == is_sostenuto_pedal_on){
				do
				{
					if(true == p_channel_controller->is_damper_pedal_on){
						break;
					}
					if(false == p_oscillator->is_sostenuto_latched){
						break;
					}
					if(true == IS_NOTE_ON(p_oscillator->state_bits)){
						break;
					}
					put_event(EventTypeFree, oscillator_index, tick);
					process_effects(tick, EventTypeFree, voice, p_oscillator->note,
									p_oscillator->velocity, oscillator_index);
				}while(0);

				p_oscillator->is_sostenuto_latched = false;
				break;
			}
#if(0)
			/* MIDI semantics: latch only notes that are still Note On. */
			if(false == IS_NOTE_ON(p_oscillator->state_bits)){
#else
			/* Piano semantics: also latch notes currently held by damper. */
			if(false == IS_NOTE_ON(p_oscillator->state_bits)
					&& false == p_channel_controller->is_damper_pedal_on){
#endif
				break;
			}
			p_oscillator->is_sostenuto_latched = true;
		} while(0);

		oscillator_index = get_occupied_oscillator_next_index(oscillator_index);
	}
}

/**********************************************************************************/
static void process_cc_soft_pedal(uint32_t const tick, int8_t const voice, midi_value_t const value)
{
	bool is_soft_pedal_on = (MIDI_SEVEN_BITS_CENTER_VALUE > value) ? false : true;
	CHIPTUNE_PRINTF(cMidiControlChange, "tick = %u, MIDI_CC_SOFT_PEDAL(%d) :: voice = %d, %s\r\n",
					tick, MIDI_CC_SOFT_PEDAL, voice, is_soft_pedal_on ? "on" : "off");
	get_channel_controller_pointer_from_index(voice)->is_soft_pedal_on = is_soft_pedal_on;
}

/**********************************************************************************/
static void rest_effect_oscillators(uint32_t const tick, int8_t const voice, uint8_t const midi_effect_type)
{
	if(MIDI_PERCUSSION_CHANNEL == voice){
		return;
	}

	int16_t oscillator_index = get_occupied_oscillator_head_index();
	while(UNOCCUPIED_OSCILLATOR != oscillator_index){
		oscillator_t const * const p_oscillator = get_oscillator_pointer_from_index(oscillator_index);
		do {
			if(voice != p_oscillator->voice){
				break;
			}
			if(0 == (midi_effect_type & p_oscillator->midi_effect_association)){
				break;
			}
			if(true == IS_FREEING(p_oscillator->state_bits)){
				break;
			}
			if(true == IS_RESTING(p_oscillator->state_bits)){
				break;
			}

			put_event(EventTypeRest, oscillator_index, tick);
		} while(0);
		oscillator_index = get_occupied_oscillator_next_index(oscillator_index);
	}
}

/**********************************************************************************/
static void process_cc_effect(uint32_t const tick, int8_t const voice, uint8_t const midi_effect_type,
							  normalized_midi_level_t const original_depth, midi_value_t const value)
{
	if(0 == original_depth){
		return;
	}
	if(0 != value){
		return;
	}

	rest_effect_oscillators(tick, voice, midi_effect_type);
}

/**********************************************************************************/
static void process_cc_reverb_effect(uint32_t const tick, int8_t const voice, midi_value_t const value)
{
	CHIPTUNE_PRINTF(cMidiControlChange, "tick = %u, MIDI_CC_REVERB_EFFECT(%d) :: voice = %d, depth = %d\r\n",
					tick, MIDI_CC_REVERB_EFFECT, voice, value);
	channel_controller_t * const p_channel_controller = get_channel_controller_pointer_from_index(voice);
	process_cc_effect(tick, voice, MidiEffectReverb, p_channel_controller->reverb, value);

	p_channel_controller->reverb = (normalized_midi_level_t)NORMALIZE_MIDI_LEVEL(value);
}

/**********************************************************************************/
static void process_cc_tremolo_effect(uint32_t const tick, int8_t const voice, midi_value_t const value)
{
	CHIPTUNE_PRINTF(cMidiControlChange, "tick = %u, MIDI_CC_TREMOLO_EFFECT(%d) :: voice = %d, depth = %d\r\n",
					tick, MIDI_CC_TREMOLO_EFFECT, voice, value);
	get_channel_controller_pointer_from_index(voice)->tremolo
			= (normalized_midi_level_t)NORMALIZE_MIDI_LEVEL(value);
}

/**********************************************************************************/
static void process_cc_chorus_effect(uint32_t const tick, int8_t const voice, midi_value_t const value)
{
	CHIPTUNE_PRINTF(cMidiControlChange, "tick = %u, MIDI_CC_CHORUS_EFFECT(%d) :: voice = %d, depth = %d\r\n",
					tick, MIDI_CC_CHORUS_EFFECT, voice, value);
	channel_controller_t * const p_channel_controller = get_channel_controller_pointer_from_index(voice);
	process_cc_effect(tick, voice, MidiEffectChorus, p_channel_controller->chorus, value);

	p_channel_controller->chorus = (normalized_midi_level_t)NORMALIZE_MIDI_LEVEL(value);
}

/**********************************************************************************/
static void process_cc_detune_effect(uint32_t const tick, int8_t const voice, midi_value_t const value)
{
	CHIPTUNE_PRINTF(cMidiControlChange, "tick = %u, MIDI_CC_DETUNE_EFFECT(%d) :: voice = %d, depth = %d\r\n",
					tick, MIDI_CC_DETUNE_EFFECT, voice, value);
	channel_controller_t * const p_channel_controller = get_channel_controller_pointer_from_index(voice);
	process_cc_effect(tick, voice, MidiEffectDetune, p_channel_controller->detune, value);

	p_channel_controller->detune = (normalized_midi_level_t)NORMALIZE_MIDI_LEVEL(value);
}

/**********************************************************************************/
static void process_cc_phaser_effect(uint32_t const tick, int8_t const voice, midi_value_t const value)
{
	CHIPTUNE_PRINTF(cMidiControlChange, "tick = %u, MIDI_CC_PHASER_EFFECT(%d) :: voice = %d, depth = %d\r\n",
					tick, MIDI_CC_PHASER_EFFECT, voice, value);
	channel_controller_t * const p_channel_controller = get_channel_controller_pointer_from_index(voice);
	process_cc_effect(tick, voice, MidiEffectPhaser, p_channel_controller->phaser, value);

	p_channel_controller->phaser = (normalized_midi_level_t)NORMALIZE_MIDI_LEVEL(value);
}

/**********************************************************************************/

static void process_cc_all_sound_off(uint32_t const tick, int8_t const voice, midi_value_t const value)
{
	(void)value;
	CHIPTUNE_PRINTF(cMidiControlChange, "tick = %u, MIDI_CC_ALL_SOUND_OFF(%d) :: voice = %d\r\n",
					tick, MIDI_CC_ALL_SOUND_OFF, voice);

	int16_t oscillator_index = get_occupied_oscillator_head_index();
	int16_t const occupied_oscillator_number = get_occupied_oscillator_number();
	for(int16_t i = 0; i < occupied_oscillator_number; i++){
		oscillator_t const * const p_oscillator = get_oscillator_pointer_from_index(oscillator_index);
		do {
			if(voice != p_oscillator->voice){
				break;
			}
			if(false == IS_ACTIVATED(p_oscillator->state_bits)){
				break;
			}
			put_event(EventTypeDeactivate, oscillator_index, tick);
		} while(0);
		oscillator_index = get_occupied_oscillator_next_index(oscillator_index);
	}
}

/**********************************************************************************/

static void process_cc_reset_all_controllers(uint32_t const tick, int8_t const voice, midi_value_t const value)
{
	(void)value;
	CHIPTUNE_PRINTF(cMidiControlChange, "tick = %u, MIDI_CC_RESET_ALL_CONTROLLERS(%d) :: voice = %d\r\n",
					tick, MIDI_CC_RESET_ALL_CONTROLLERS, voice);
	rest_effect_oscillators(tick, voice, MidiEffectAll);
	reset_channel_controller_to_midi_defaults(voice);
}

/**********************************************************************************/
static void process_cc_all_notes_off(uint32_t const tick, int8_t const voice, midi_value_t const value)
{
	(void)value;
	CHIPTUNE_PRINTF(cMidiControlChange, "tick = %u, MIDI_CC_ALL_NOTES_OFF(%d) :: voice = %d\r\n",
					tick, MIDI_CC_ALL_NOTES_OFF, voice);

	do {
		int16_t const occupied_oscillator_number = get_occupied_oscillator_number();

		int16_t oscillator_index = get_occupied_oscillator_head_index();
		for(int16_t i = 0; i < occupied_oscillator_number; i++){
			oscillator_t * const p_oscillator = get_oscillator_pointer_from_index(oscillator_index);

			do {
				/*
				 * Do not skip release here when p_channel_controller->is_damper_pedal_on is true.
				 * MIDI_CC_ALL_NOTES_OFF(CC123) is normally allowed to keep damper-held notes sounding.
				 * However, some sequencers use MIDI_CC_ALL_NOTES_OFF(CC123) as a stop/pause cleanup
				 * message without sending MIDI_CC_DAMPER_PEDAL(CC64) off or
				 * MIDI_CC_ALL_SOUND_OFF(CC120). Honoring the damper here causes stuck notes.
				 * Treat MIDI_CC_ALL_NOTES_OFF as a real cleanup command and ignore the damper state.
				 */

				if(true == IS_FREEING_OR_PREPARE_TO_FREE(p_oscillator->state_bits)){
					break;
				}
				if(false == IS_PRIMARY_OSCILLATOR(p_oscillator)){
					break;
				}
				if(voice != p_oscillator->voice){
					break;
				}

				put_event(EventTypeFree, oscillator_index, tick);
				process_effects(tick, EventTypeFree, p_oscillator->voice, p_oscillator->note,
								p_oscillator->velocity, oscillator_index);
			} while(0);
			oscillator_index = get_occupied_oscillator_next_index(oscillator_index);
		}
	} while(0);
}

/**********************************************************************************/

static void print_cc_unsupported_message(uint32_t const tick, int8_t const voice,
										   midi_value_t const number, midi_value_t const value)
{
	int const print_type = cMidiControlChange;
	CHIPTUNE_PRINTF(print_type, "tick = %u, ", tick);
	do
	{
		if(MIDI_CC_BANK_SELECT_MSB == number){
			CHIPTUNE_PRINTF(print_type, "MIDI_CC_BANK_SELECT_MSB(%d)", number);
			break;
		}
		if(MIDI_CC_BANK_SELECT_LSB == number){
			CHIPTUNE_PRINTF(print_type, "MIDI_CC_BANK_SELECT_LSB(%d)", number);
			break;
		}
		CHIPTUNE_PRINTF(print_type, "MIDI_CC code = %d",
							tick, number, voice);
	} while(0);
	CHIPTUNE_PRINTF(print_type, " :: voices = %d %s\r\n", voice, "(NOT SUPPORTED)");
}

/**********************************************************************************/

int process_control_change_message(uint32_t const tick, int8_t const voice,
								   midi_value_t const number, midi_value_t const value)
{
	channel_controller_t * const p_channel_controller = get_channel_controller_pointer_from_index(voice);
	switch(number)
	{
	case MIDI_CC_BANK_SELECT_MSB:
		print_cc_unsupported_message(tick, voice, number, value);
		break;
	case MIDI_CC_MODULATION_WHEEL:
		process_modulation_wheel(tick, voice, value);
		break;
	case MIDI_CC_BREATH_CONTROLLER:
		process_breath_controller(tick, voice, value);
		break;
	case MIDI_CC_DATA_ENTRY_MSB:
		CHIPTUNE_PRINTF(cMidiControlChange, "tick = %u, MIDI_CC_DATA_ENTRY_MSB(%d) :: voice = %d, value = %d\r\n",
						tick, number, voice, value);
		p_channel_controller->registered_parameter_value
				= ((value & 0xFF) << 8) | (p_channel_controller->registered_parameter_value & (0xFF << 0));
		process_cc_registered_parameter(tick, voice);
		break;
	case MIDI_CC_VOLUME:
		process_cc_volume(tick, voice, value);
		break;
	case MIDI_CC_PAN:
		process_cc_pan(tick, voice, value);
		break;
	case MIDI_CC_EXPRESSION:
		process_cc_expression(tick, voice, value);
		break;
	case MIDI_CC_BANK_SELECT_LSB:
		print_cc_unsupported_message(tick, voice, number, value);
		break;
	case MIDI_CC_DATA_ENTRY_LSB:
		CHIPTUNE_PRINTF(cMidiControlChange, "tick = %u, MIDI_CC_DATA_ENTRY_LSB(%d) :: voice = %d, value = %d\r\n",
						tick, number, voice, value);
		p_channel_controller->registered_parameter_value
				= (p_channel_controller->registered_parameter_value & (0xFF << 8)) | ((value & 0xFF) << 0);
		process_cc_registered_parameter(tick, voice);
		break;
	case MIDI_CC_DAMPER_PEDAL:
		process_cc_damper_pedal(tick, voice, value);
		break;
	case MIDI_CC_SOSTENUTO_PEDAL:
		process_cc_sostenuto_pedal(tick, voice, value);
		break;
	case MIDI_CC_SOFT_PEDAL:
		process_cc_soft_pedal(tick, voice, value);
		break;
	case MIDI_CC_REVERB_EFFECT:
		process_cc_reverb_effect(tick, voice, value);
		break;
	case MIDI_CC_TREMOLO_EFFECT:
		process_cc_tremolo_effect(tick, voice, value);
		break;
	case MIDI_CC_CHORUS_EFFECT:
		process_cc_chorus_effect(tick, voice, value);
		break;
	case MIDI_CC_DETUNE_EFFECT:
		process_cc_detune_effect(tick, voice, value);
		break;
	case MIDI_CC_PHASER_EFFECT:
		process_cc_phaser_effect(tick, voice, value);
		break;
	case MIDI_CC_RPN_LSB:
		CHIPTUNE_PRINTF(cMidiControlChange, "tick = %u, MIDI_CC_RPN_LSB(%d) :: voice = %d, value = %d\r\n",
						tick, number, voice, value);
		p_channel_controller->registered_parameter_number
				= (p_channel_controller->registered_parameter_number & (0xFF << 8)) | ((value & 0xFF) << 0);
		break;
	case MIDI_CC_RPN_MSB:
		CHIPTUNE_PRINTF(cMidiControlChange, "tick = %u, MIDI_CC_RPN_MSB(%d) :: voice = %d, value = %d\r\n",
						tick, number, voice, value);
		p_channel_controller->registered_parameter_number
				= ((value & 0xFF) << 8) | (p_channel_controller->registered_parameter_number & (0xFF << 0));
		break;
	case MIDI_CC_ALL_SOUND_OFF:
		process_cc_all_sound_off(tick, voice, value);
		break;
	case MIDI_CC_RESET_ALL_CONTROLLERS:
		process_cc_reset_all_controllers(tick, voice, value);
		break;
	case MIDI_CC_ALL_NOTES_OFF:
		process_cc_all_notes_off(tick, voice, value);
		break;
	default:
		do
		{
			int const print_type = cMidiControlChange;
			if(MIDI_CC_EFFECT_5 == number){
				CHIPTUNE_PRINTF(print_type, "tick = %u, MIDI_CC_EFFECT_5(%d) :: voice = %d, depth = %d %s\r\n",
								tick, number, voice, value, "(NOT IMPLEMENTED YET)");
				break;
			}
			if(MIDI_CC_NRPN_LSB == number){
				CHIPTUNE_PRINTF(print_type, "tick = %u, MIDI_CC_NRPN_LSB(%d) :: voice = %d, value = %d %s\r\n",
								tick, voice, number, value, "(NOT IMPLEMENTED YET)");
				break;
			}
			if(MIDI_CC_NRPN_MSB == number){
				CHIPTUNE_PRINTF(print_type, "tick = %u, MIDI_CC_NRPN_MSB(%d) :: voice = %d, value = %d %s\r\n",
								tick, voice, number, value, "(NOT IMPLEMENTED YET)");
				break;
			}
			CHIPTUNE_PRINTF(print_type, "tick = %u, MIDI_CC code = %d :: voice = %d, value = %d %s\r\n",
							tick, number, voice, value, "(NOT IMPLEMENTED YET)");
		} while(0);
		break;
	}

	return 0;
}

/**********************************************************************************/

int process_channel_pressure_message(uint32_t const tick, int8_t const voice, midi_value_t const value)
{
	CHIPTUNE_PRINTF(cMidiChannelPressure, "tick = %u, MIDI_MESSAGE_CHANNEL_PRESSURE :: voice = %d, value = %d, and expression = %d\r\n",
					tick, voice, value, get_channel_controller_pointer_from_index(voice)->expression);

	process_loudness_change(tick, voice, value, LoudnessChangePressure);
	get_channel_controller_pointer_from_index(voice)->pressure = (normalized_midi_level_t)NORMALIZE_MIDI_LEVEL(value);
	return 0;
}

// NOLINTEND(clang-analyzer-security.insecureAPI.DeprecatedOrUnsafeBufferHandling)
