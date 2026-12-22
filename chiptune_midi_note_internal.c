//NOLINTBEGIN(clang-analyzer-security.insecureAPI.DeprecatedOrUnsafeBufferHandling)
#ifdef _MSC_VER
#define _CRT_SECURE_NO_WARNINGS
#define _CRT_NONSTDC_NO_WARNINGS
#endif
#include <stdio.h>	// IWYU pragma: keep

#include "chiptune_midi_define.h"
#include "chiptune_printf_internal.h"

#include "chiptune_oscillator_internal.h"
#include "chiptune_channel_controller_internal.h"
#include "chiptune_event_internal.h"
#include "chiptune_envelope_internal.h"
#include "chiptune_midi_effect_internal.h"
#include "chiptune_midi_control_change_internal.h"

#include "chiptune_midi_note_internal.h"

/**********************************************************************************/
static void finalize_melodic_oscillator_setup(uint32_t const tick, int8_t const voice,
											  midi_value_t const note, normalized_midi_level_t const velocity,
											  oscillator_t * const p_oscillator)
{
	(void)tick; (void)voice; (void)note; (void)velocity;
	do
	{
		if(true == IS_PERCUSSION_OSCILLATOR(p_oscillator)){
			break;
		}

		p_oscillator->amplitude = 0;
		p_oscillator->envelope_state = EnvelopeStateAttack;
		p_oscillator->envelope_same_index_count = 0;
		p_oscillator->envelope_table_index = 0;
		p_oscillator->envelope_reference_amplitude = 0;

		p_oscillator->midi_effect_association = MidiEffectNone;

		p_oscillator->vibrato_table_index = 0;
		p_oscillator->vibrato_same_index_count = 0;

		p_oscillator->is_sostenuto_latched = false;

		p_oscillator->tremolo_table_index = 0;
		p_oscillator->tremolo_same_index_count = 0;

		p_oscillator->pitch_detune_in_semitones = 0.0;
		update_oscillator_phase_increment(p_oscillator);
	} while(0);
}

/**********************************************************************************/

static void finalize_percussion_oscillator_setup(uint32_t const tick, int8_t const voice,
												 midi_value_t const note, normalized_midi_level_t const velocity,
												 oscillator_t * const p_oscillator)
{
	(void)tick; (void)voice; (void)note; (void)velocity;
	do
	{
		if(false == (true == IS_PERCUSSION_OSCILLATOR(p_oscillator))){
			break;
		}

		p_oscillator->percussion_waveform_segment_index = 0;
		p_oscillator->percussion_waveform_segment_duration_sample_count = 0;
		p_oscillator->percussion_envelope_same_index_count = 0;
		p_oscillator->percussion_envelope_table_index = 0;

		percussion_t const * const p_percussion = get_percussion_pointer_from_key(note);
		p_oscillator->base_phase_increment = p_percussion->base_phase_increment;
		//p_oscillator->amplitude = PERCUSSION_ENVELOPE(p_oscillator->loudness,
		//				p_percussion->p_amplitude_envelope_table[p_oscillator->percussion_envelope_table_index]);
	} while(0);
}

/**********************************************************************************/

static void rest_occupied_oscillator_with_same_voice_note(uint32_t const tick, int8_t const voice,
														  midi_value_t const note,
														  normalized_midi_level_t const velocity)
{
	int16_t oscillator_index = get_occupied_oscillator_head_index();
	int16_t const occupied_oscillator_number = get_occupied_oscillator_number();
	for(int16_t i = 0; i < occupied_oscillator_number; i++){
		oscillator_t * const p_oscillator = get_oscillator_pointer_from_index(oscillator_index);
		do {
			if(note != p_oscillator->note){
				break;
			}
			if(voice != p_oscillator->voice){
				break;
			}
			if(false == IS_PRIMARY_OSCILLATOR(p_oscillator)){
				break;
			}
			if(true == IS_FREEING_OR_PREPARE_TO_FREE(p_oscillator->state_bits)){
				break;
			}
			if(true == IS_RESTING_OR_PREPARE_TO_REST(p_oscillator->state_bits)){
				break;
			}
			put_event(EventTypeRest, oscillator_index, tick);
			process_effects(tick, EventTypeRest, voice, note, velocity, oscillator_index);
		} while(0);
		oscillator_index = get_occupied_oscillator_next_index(oscillator_index);
	}
}

/**********************************************************************************/

static int process_note_on_message(uint32_t const tick, int8_t const voice,
								   midi_value_t const note, normalized_midi_level_t const velocity)
{
	channel_controller_t const * const p_channel_controller = get_channel_controller_pointer_from_index(voice);

	rest_occupied_oscillator_with_same_voice_note(tick, voice, note, velocity);

	int16_t oscillator_index;
	oscillator_t * const p_oscillator = acquire_oscillator(&oscillator_index);
	if(NULL == p_oscillator){
		return -1;
	}
	RESET_STATE_BITES(p_oscillator->state_bits);
	SET_NOTE_ON(p_oscillator->state_bits);
	p_oscillator->current_phase = 0;
	do{
		if(MIDI_PERCUSSION_CHANNEL == voice){
			break;
		}
		if(WaveformSquare != p_channel_controller->waveform){
			break;
		}
		/*
		 * Center the positive pulse on the triangle wave's peak at pi/2.
		 *
		 * cell = one_turn / 16 = pi/8. The bar marks pi/2.
		 *
		 *     Duty    Original               Aligned               initial_phase
		 *     50%     ++++|++++ ---- ---- -> ++++|++++ ---- ----     0
		 *     25%     ++++|---- ---- ---- -> --++|++-- ---- ----    -2 * cell
		 *     75%     ++++|++++ ++++ ---- -> ++++|++++ ++-- --++    +2 * cell
		 *     12.5%   ++--|---- ---- ---- -> ---+|+--- ---- ----    -3 * cell
		 *
		 * In this implementation, one_turn = (UINT16_MAX + 1).
		 * Thus, cell = DIVIDE_BY_16(UINT16_MAX + 1).
		 *
		 *
		 * Below is the general derivation of fundamental phase alignment.
		 *
		 * 零. Fourier series from Wikipedia, "Pulse wave":
		 * https://en.wikipedia.org/wiki/Pulse_wave#Frequency-domain_representation
		 *
		 *     x(t) = A*d + (2*A/pi) * sum(n = 1 to infinity)
		 *                  [(1/n) * sin(pi*n*d) * cos(n*omega*t)]
		 *
		 * 壹. Find the target pulse center.
		 *
		 * Pulse center: 0 -> theta_c
		 *     cos(n*omega*t) -> cos(n*(omega*t - theta_c))
		 *
		 * Fundamental (n = 1):
		 *
		 * Identity:
		 *     cos(omega*t - theta_c)
		 *       = sin(omega*t - theta_c + pi/2)
		 *
		 * Requirement (target phase phi_desired):
		 *     sin(omega*t - theta_c + pi/2) = sin(omega*t + phi_desired)
		 *
		 * Therefore:
		 *     -theta_c + pi/2 = phi_desired
		 *     theta_c = pi/2 - phi_desired
		 *
		 * 貳. Account for the original pulse center in this implementation.
		 *
		 *     theta_original : original pulse center
		 *     phi_shift      : additional phase shift required to move
		 *                      the original pulse center to theta_c,
		 *                      i.e., f(theta - phi_shift)
		 *     theta_c        : target pulse center
		 *
		 * Thus,
		 *     theta_c   = theta_original + phi_shift
		 * and theta_c   = pi/2 - phi_desired
		 *  => phi_shift = pi/2 - phi_desired - theta_original
		 *
		 *     Duty    theta_original  phi_shift
		 *     50%         pi/2        pi/2 - phi_desired -   pi/2
		 *     25%         pi/4        pi/2 - phi_desired -   pi/4
		 *     75%       3*pi/4        pi/2 - phi_desired - 3*pi/4
		 *     12.5%       pi/8        pi/2 - phi_desired -   pi/8
		 *
		 * NOTE: theta_original = pi * duty_cycle, where duty_cycle is 'd' in
		 *       Wikipedia's formula.
		 *
		 * 參. Align the pulse fundamental with the triangle fundamental.
		 *
		 * In this implementation, the triangle wave starts at zero
		 * and rises. Its fundamental is therefore in phase with sin(omega*t).
		 *
		 * Thus,
		 *     sin(omega*t + phi_desired) = sin(omega*t)
		 *  => phi_desired = 0
		 *
		 *     cell = one_turn / 16 = pi/8
		 *     Duty    phi_shift (radians)        phi_shift      Original               Target
		 *     50%     pi/2 -   pi/2 =       0      0            ++++|++++ ---- ---- -> ++++|++++ ---- ----
		 *     25%     pi/2 -   pi/4 =   +pi/4     +2 * cell     ++++|---- ---- ---- -> --++|++-- ---- ----
		 *     75%     pi/2 - 3*pi/4 =   -pi/4     -2 * cell     ++++|++++ ++++ ---- -> ++++|++++ ++-- --++
		 *     12.5%   pi/2 -   pi/8 = +3*pi/8     +3 * cell     ++--|---- ---- ---- -> ---+|+--- ---- ----
		 *
		 * Waveform shift:
		 *     f(omega*t - phi_shift)
		 *
		 * Phase accumulator implementation:
		 *     f(omega*t + initial_phase)
		 *
		 * Therefore:
		 *     initial_phase = -phi_shift
		 *                   = theta_original - pi/2
		 *
		 *     theta_original = pi * duty_cycle
		 *                    = (2*pi) * duty_cycle / 2
		 *
		 * In phase units (2*pi radians = one_turn = UINT16_MAX + 1 units):
		 *     theta_original = one_turn * duty_cycle / 2
		 *                    = duty_cycle_critical_phase / 2
		 *
		 *     initial_phase = duty_cycle_critical_phase / 2 - one_turn / 4
		 */
		p_oscillator->current_phase = (uint16_t)(
				DIVIDE_BY_2(p_channel_controller->duty_cycle_critical_phase) - DIVIDE_BY_4(UINT16_MAX + 1));
	}while(0);
	p_oscillator->loudness = calculate_loudness(velocity, p_channel_controller->volume,
											  p_channel_controller->pressure, p_channel_controller->expression,
											  p_channel_controller->breath, p_channel_controller->is_soft_pedal_on);

	p_oscillator->voice = voice;
	p_oscillator->note = note;
	p_oscillator->velocity = velocity;
	do {
		if(MIDI_PERCUSSION_CHANNEL == voice){
			finalize_percussion_oscillator_setup(tick, voice, note, velocity, p_oscillator);
			break;
		}
		finalize_melodic_oscillator_setup(tick, voice, note, velocity, p_oscillator);
	} while(0);

	put_event(EventTypeActivate, oscillator_index, tick);
	process_effects(tick, EventTypeActivate, voice, note, velocity, oscillator_index);
	return 0;
}

/**********************************************************************************/
static int process_note_off_hold(int16_t const primary_oscillator_index)
{
	oscillator_t const * const p_primary_oscillator = get_oscillator_pointer_from_index(primary_oscillator_index);
	if(true == IS_PERCUSSION_OSCILLATOR(p_primary_oscillator)){
		return -1;
	}

	channel_controller_t const * const p_channel_controller
			= get_channel_controller_pointer_from_index(p_primary_oscillator->voice);
	if(false == IS_NOTE_OFF_HOLD(p_primary_oscillator)){
		return 1;
	}

	int16_t cooperative_oscillator_number = 0;
	cooperative_oscillator_number += 1;
	cooperative_oscillator_number += calculate_all_subordinate_oscillator_number(MidiEffectAll,
																			 primary_oscillator_index);
	STACK_ARRAY(int16_t, cooperative_oscillator_indexes, cooperative_oscillator_number);
	cooperative_oscillator_indexes[0] = primary_oscillator_index;
	collect_subordinate_oscillator_indexes(MidiEffectAll,
										   primary_oscillator_index,
										   &cooperative_oscillator_indexes[1]);

	for(int16_t i = 0; i < cooperative_oscillator_number; i++){
		oscillator_t * const p_oscillator = get_oscillator_pointer_from_index(cooperative_oscillator_indexes[i]);
		SET_NOTE_OFF(p_oscillator->state_bits);
		uint8_t evelope_state = EnvelopeStateNoteOffHoldEntryRelease;
		if(p_oscillator->amplitude < calculate_sustain_amplitude(p_oscillator->loudness, p_channel_controller->envelope_note_off_hold_sustain_level)){
			evelope_state = EnvelopeStateNoteOffHoldSustain;
		}
		switch_melodic_envelope_state(p_oscillator, evelope_state);
	}
	return 0;
}

/**********************************************************************************/
static int process_note_off_message(uint32_t const tick, int8_t const voice,
								   midi_value_t const note, normalized_midi_level_t const velocity)
{
	bool is_found = false;
	int16_t oscillator_index = get_occupied_oscillator_head_index();
	int16_t const occupied_oscillator_number = get_occupied_oscillator_number();
	for(int16_t i = 0; i < occupied_oscillator_number; i++){
		oscillator_t * const p_oscillator = get_oscillator_pointer_from_index(oscillator_index);
		do {
			if(note != p_oscillator->note){
				break;
			}
			if(voice != p_oscillator->voice){
				break;
			}
			if(false == IS_PRIMARY_OSCILLATOR(p_oscillator)){
				break;
			}
			if(false == IS_NOTE_ON(p_oscillator->state_bits)){
				break;
			}
			if(true == IS_FREEING_OR_PREPARE_TO_FREE(p_oscillator->state_bits)){
				break;
			}

			is_found = true;
			bool is_note_off_hold_applied = false;
			do
			{
				if(true == IS_RESTING_OR_PREPARE_TO_REST(p_oscillator->state_bits)){
					break;
				}
				if(false == IS_NOTE_OFF_HOLD(p_oscillator)){
					break;
				}
				process_note_off_hold(oscillator_index);
				is_note_off_hold_applied = true;
			}while(0);
			if(true == is_note_off_hold_applied){
				break;
			}

			put_event(EventTypeFree, oscillator_index, tick);
			process_effects(tick, EventTypeFree, voice, note, velocity, oscillator_index);
		} while(0);
		if(true == is_found){
			break;
		}
		oscillator_index = get_occupied_oscillator_next_index(oscillator_index);
	}

	if(false == is_found){
		CHIPTUNE_PRINTF(cDeveloping, "WARNING::dangling off note:: tick = %u, voice = %d, note = %u\r\n",
						tick, voice, note);
		return -2;
	}
	return 0;
}

/**********************************************************************************/

int process_note_message(uint32_t const tick, bool const is_note_on,
						 int8_t const voice, midi_value_t const note, midi_value_t const velocity)
{
	if(MIDI_PERCUSSION_CHANNEL == voice){
		if(NULL == get_percussion_pointer_from_key(note)){
			CHIPTUNE_PRINTF(cDeveloping, "WARNING:: tick = %u, PERCUSSION_INSTRUMENT = %d (%s)"
										 " does not be defined in the MIDI standard, ignored\r\n",
							tick, note, is_note_on ? "on" : "off");
			return 1;
		}
	}
	normalized_midi_level_t const normalized_velocity
			= (normalized_midi_level_t)NORMALIZE_MIDI_LEVEL(velocity);

	if(true == is_note_on){
		do {
			if(MIDI_PERCUSSION_CHANNEL == voice){
				percussion_t const * const p_percussion = get_percussion_pointer_from_key(note);
				char not_implemented_string[24] = {0};
				if(false == p_percussion->is_implemented){
					snprintf(&not_implemented_string[0], sizeof(not_implemented_string), "%s", "(NOT IMPLEMENTED)");
				}
				CHIPTUNE_PRINTF(cMidiNote, "tick = %u, %s :: voice = %d, %s%s, velocity = %d\r\n",
							tick,  "MIDI_MESSAGE_NOTE_ON",
							voice, get_percussion_name_string(note), not_implemented_string, velocity);
				break;
			}
			char pitch_wheel_bend_string[32] = "";
#ifdef _PRINT_MIDI_PITCH_WHEEL
			if(0.0f != get_channel_controller_pointer_from_index(voice)->pitch_wheel_bend_in_semitones){
				snprintf(&pitch_wheel_bend_string[0], sizeof(pitch_wheel_bend_string),
					", pitch wheel bend in semitone = %+3.2f", get_channel_controller_pointer_from_index(voice)->pitch_wheel_bend_in_semitones);
			}
#endif
			CHIPTUNE_PRINTF(cMidiNote, "tick = %u, %s :: voice = %d, note = %d, velocity = %d%s\r\n",
							tick, "MIDI_MESSAGE_NOTE_ON",
							voice, note, velocity, &pitch_wheel_bend_string[0]);
		} while(0);
		return process_note_on_message(tick, voice, note, normalized_velocity);
	}

	do {
		if(MIDI_PERCUSSION_CHANNEL == voice){
			CHIPTUNE_PRINTF(cMidiNote, "tick = %u, %s :: voice = %d, %s, velocity = %d\r\n",
							tick,  "MIDI_MESSAGE_NOTE_OFF",
							voice, get_percussion_name_string(note), velocity);
			break;
		}
		CHIPTUNE_PRINTF(cMidiNote, "tick = %u, %s :: voice = %d, note = %d, velocity = %d\r\n",
						tick,  "MIDI_MESSAGE_NOTE_OFF",
						voice, note, velocity);
	} while(0);
	return process_note_off_message(tick, voice, note, normalized_velocity);
}
