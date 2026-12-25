#include "chiptune_common_internal.h"
#include "chiptune_printf_internal.h" // IWYU pragma: export
#include "chiptune_oscillator_internal.h"
#include "chiptune_channel_controller_internal.h"
#include "chiptune_event_internal.h"

#include "chiptune_midi_effect_internal.h"

#if DETUNE_EFFECT_ASSOCIATE_OSCILLATOR_NUMBER > SINGLE_EFFECT_MAX_ASSOCIATE_OSCILLATOR_NUMBER
	#error "DETUNE_EFFECT_ASSOCIATE_OSCILLATOR_NUMBER > SINGLE_EFFECT_MAX_ASSOCIATE_OSCILLATOR_NUMBER"
#endif
#if CHORUS_EFFECT_ASSOCIATE_OSCILLATOR_NUMBER > SINGLE_EFFECT_MAX_ASSOCIATE_OSCILLATOR_NUMBER
	#error "CHORUS_EFFECT_ASSOCIATE_OSCILLATOR_NUMBER > SINGLE_EFFECT_MAX_ASSOCIATE_OSCILLATOR_NUMBER"
#endif
#if REVERB_EFFECT_ASSOCIATE_OSCILLATOR_NUMBER > SINGLE_EFFECT_MAX_ASSOCIATE_OSCILLATOR_NUMBER
	#error "REVERB_EFFECT_ASSOCIATE_OSCILLATOR_NUMBER > SINGLE_EFFECT_MAX_ASSOCIATE_OSCILLATOR_NUMBER"
#endif
#if PHASER_EFFECT_ASSOCIATE_OSCILLATOR_NUMBER > SINGLE_EFFECT_MAX_ASSOCIATE_OSCILLATOR_NUMBER
	#error "PHASER_EFFECT_ASSOCIATE_OSCILLATOR_NUMBER > SINGLE_EFFECT_MAX_ASSOCIATE_OSCILLATOR_NUMBER"
#endif

/**********************************************************************************/

static void discard_oscillators(int16_t const oscillator_number, int16_t const * const p_oscillator_indexes)
{
	for(int16_t i = 0; i < oscillator_number; i++){
		discard_oscillator(p_oscillator_indexes[i]);
	}
}

/**********************************************************************************/

static int replicate_oscillators(int16_t const original_oscillator_index, int16_t const oscillator_number,
								 int16_t * const p_replicated_oscillator_indexes)
{
	for(int16_t i = 0; i < oscillator_number; i++){
		if(NULL == replicate_oscillator(original_oscillator_index, &p_replicated_oscillator_indexes[i])){
			discard_oscillators(i, p_replicated_oscillator_indexes);
			return -1;
		}
	}
	return 0;
}

/**********************************************************************************/

#define	DEFAULT_MAX_DETUNE_DETUNE_IN_SEMITONE	(0.5f)
static float s_max_detune_detune_in_semitones = DEFAULT_MAX_DETUNE_DETUNE_IN_SEMITONE;

static normalized_midi_level_t get_effective_detune_depth(midi_value_t const note,
														  normalized_midi_level_t const detune_depth)
{
	if(0 == detune_depth){
		return 0;
	}

	int32_t scale_detune_note_multiply_128 = 0;
	do
	{
#define MIDI_NOTE_C3									(48)//130.81
		if(MIDI_NOTE_C3 >= note){
			break;
		}
#define MIDI_NOTE_C4									(60)//261.63
		if(MIDI_NOTE_C4 > note){
			scale_detune_note_multiply_128
					= ((note - MIDI_NOTE_C3) * INT8_MAX_PLUS_1)/(MIDI_NOTE_C4 - MIDI_NOTE_C3);
			break;
		}
		scale_detune_note_multiply_128 = INT8_MAX_PLUS_1;
	}while(0);

	return DIVIDE_BY_128(scale_detune_note_multiply_128 * detune_depth);
}

/**********************************************************************************/

static float const calculate_detune_detune_in_semitones(normalized_midi_level_t const effective_detune_depth,
														float const max_detune_detune_in_semitones)
{
	if(0 == effective_detune_depth){
		return 0.0;
	}

	float detune_in_semitones = (float)effective_detune_depth/(float)(INT8_MAX_PLUS_1);
	detune_in_semitones *= max_detune_detune_in_semitones;
	return detune_in_semitones;
}

/**********************************************************************************/

#define ENHANCE_DETUNE_LOUDNESS(LOUDNESS, REVERB_VALUE)	\
	(LOUDNESS)

static int process_detune_effect(uint32_t const tick, int8_t const event_type,
								 int8_t const voice, midi_value_t const note,
								 normalized_midi_level_t const velocity,
								 int16_t const primary_oscillator_index)
{
	(void)note;
	(void)velocity;
	if(MIDI_PERCUSSION_CHANNEL == voice){
		return 1;
	}
	channel_controller_t const * const p_channel_controller = get_channel_controller_pointer_from_index(voice);
	normalized_midi_level_t effective_detune
			= get_effective_detune_depth(note, p_channel_controller->detune);
	if(0 == effective_detune){
		return 2;
	}

	int ret = 0;
	do {
		if(EventTypeActivate == event_type){
			int16_t cooperative_oscillator_number = 0;
			cooperative_oscillator_number += 1;
			cooperative_oscillator_number += calculate_all_subordinate_oscillator_number(
						WITHOUT_EFFECT(MidiEffectDetune | MidiEffectChorus), primary_oscillator_index);
			STACK_ARRAY(int16_t, cooperative_oscillator_indexes, cooperative_oscillator_number);
			cooperative_oscillator_indexes[0] = primary_oscillator_index;
			collect_subordinate_oscillator_indexes(
						WITHOUT_EFFECT(MidiEffectDetune | MidiEffectChorus),
						primary_oscillator_index, &cooperative_oscillator_indexes[1]);

			float oscillator_detune_in_semitones = calculate_detune_detune_in_semitones(
						effective_detune, s_max_detune_detune_in_semitones);
			float detunes_in_semitones[DETUNE_EFFECT_ASSOCIATE_OSCILLATOR_NUMBER]
					= {oscillator_detune_in_semitones, -oscillator_detune_in_semitones};

			for(int k = 0; k < cooperative_oscillator_number; k++){
				int16_t associate_oscillator_indexes[DETUNE_EFFECT_ASSOCIATE_OSCILLATOR_NUMBER];
				ret = replicate_oscillators(cooperative_oscillator_indexes[k], DETUNE_EFFECT_ASSOCIATE_OSCILLATOR_NUMBER,
											&associate_oscillator_indexes[0]);
				if(0 != ret){
					break;
				}

				oscillator_t  * const p_cooperative_oscillator
						= get_oscillator_pointer_from_index(cooperative_oscillator_indexes[k]);

				int32_t const enhanced_loudness = ENHANCE_DETUNE_LOUDNESS(p_cooperative_oscillator->loudness,
																		  effective_detune);
				int16_t const enhanced_loudness_over_64 = DIVIDE_BY_64(enhanced_loudness);
				int16_t bucket = enhanced_loudness_over_64 * (1 + DIVIDE_BY_8(effective_detune - 1));
				int16_t loudnesses[1 + DETUNE_EFFECT_ASSOCIATE_OSCILLATOR_NUMBER] = { 0, bucket, bucket};
				loudnesses[0] = enhanced_loudness - (loudnesses[1] + loudnesses[2]);

				for(int16_t i = 0; i < DETUNE_EFFECT_ASSOCIATE_OSCILLATOR_NUMBER; i++){
					oscillator_t * const p_oscillator
							= get_oscillator_pointer_from_index(associate_oscillator_indexes[i]);
					p_oscillator->midi_effect_association = MidiEffectDetune;
					p_oscillator->loudness = loudnesses[i + 1];
					p_oscillator->pitch_detune_in_semitones
							+= detunes_in_semitones[i];
					update_oscillator_phase_increment(p_oscillator);
				}
				ret = store_associate_oscillator_indexes(MidiEffectDetune, cooperative_oscillator_indexes[k],
														 &associate_oscillator_indexes[0]);
				if(0 != ret){
					discard_oscillators(DETUNE_EFFECT_ASSOCIATE_OSCILLATOR_NUMBER, &associate_oscillator_indexes[0]);
					break;
				}
				p_cooperative_oscillator->loudness = loudnesses[0];
			}
			break;
		}
	} while(0);

	{
		int16_t effect_subordinate_oscillator_number = 0;
		effect_subordinate_oscillator_number = calculate_all_subordinate_oscillator_number(MidiEffectDetune,
																				 primary_oscillator_index);
		STACK_ARRAY(int16_t, effect_subordinate_oscillator_indexes, effect_subordinate_oscillator_number);
		collect_subordinate_oscillator_indexes(MidiEffectDetune, primary_oscillator_index,
											   &effect_subordinate_oscillator_indexes[0]);
		for(int16_t i = 0; i < effect_subordinate_oscillator_number; i++){
			put_event(event_type, effect_subordinate_oscillator_indexes[i], tick);
		}
	}
	return ret;
}

/**********************************************************************************/

#define MAX_CHORUS_OSCILLAOTERS_OVERALL_INTERVAL_IN_SECOND	\
													(0.033)
#define EACH_CHORUS_OSCILLATER_MIN_TIME_INTERVAL_IN_SECOND	\
	(MAX_CHORUS_OSCILLAOTERS_OVERALL_INTERVAL_IN_SECOND / \
	(float)( CHORUS_EFFECT_ASSOCIATE_OSCILLATOR_NUMBER * (INT8_MAX_PLUS_1)) )

static float s_min_chorus_delta_tick =
		(float)(EACH_CHORUS_OSCILLATER_MIN_TIME_INTERVAL_IN_SECOND * MIDI_DEFAULT_TEMPO * MIDI_DEFAULT_RESOLUTION / (60.0));

#define	DEFAULT_MAX_CHORUS_DETUNE_IN_SEMITONE	(0.25f)
static float s_max_chorus_detune_in_semitones = DEFAULT_MAX_CHORUS_DETUNE_IN_SEMITONE;

/**********************************************************************************/

static inline uint32_t calculate_chorus_delta_tick(normalized_midi_level_t const chorus_depth)
{
	uint32_t chorus_delta_tick = (uint32_t)(chorus_depth * s_min_chorus_delta_tick + 0.5);
	chorus_delta_tick = ZERO_AS_ONE(chorus_delta_tick);
	return chorus_delta_tick;
}

/**********************************************************************************/

//xor-shift pesudo random https://en.wikipedia.org/wiki/Xorshift
static uint32_t s_chorus_random_seed = 20240129;

static uint16_t generate_xorshift_random(void)
{
	s_chorus_random_seed ^= s_chorus_random_seed << 13;
	s_chorus_random_seed ^= s_chorus_random_seed >> 17;
	s_chorus_random_seed ^= s_chorus_random_seed << 5;
	return (uint16_t)(s_chorus_random_seed);
}

/**********************************************************************************/

static inline uint16_t generate_chorus_detune_value()
{
	return generate_xorshift_random();
}

/**********************************************************************************/

#define RANDOM_RANGE_TO_PLUS_MINUS_ONE(VALUE) \
	( ((int32_t)DIVIDE_BY_2(UINT16_MAX + 1) - (int32_t)(VALUE)) \
	 / (float)DIVIDE_BY_2(UINT16_MAX + 1) )

static float const calculate_chorus_detune_in_semitones(normalized_midi_level_t const chorus_depth,
											  float const max_chorus_detune_in_semitones)
{
	if(0 == chorus_depth){
		return 0.0;
	}

	float chorus_detune_semitones
			= RANDOM_RANGE_TO_PLUS_MINUS_ONE(generate_chorus_detune_value())
			* (float)chorus_depth/(float)(INT8_MAX_PLUS_1);
	chorus_detune_semitones *= max_chorus_detune_in_semitones;
	//CHIPTUNE_PRINTF(cDeveloping, "chorus_detune_semitones = %3.2f\r\n", chorus_detune_semitones);
	return chorus_detune_semitones;
}

/**********************************************************************************/

enum ChorusEffectProfile
{
	ChorusEffectProfileLeadDominant = 0,
	ChorusEffectProfileEvenEnsemble,
	ChorusEffectProfileMax
};

static int16_t const s_chorus_loudness_proportional_coefficients \
	[ChorusEffectProfileMax][1 + CHORUS_EFFECT_ASSOCIATE_OSCILLATOR_NUMBER] =
{
	{ 11, 6, 7, 8}, // ChorusEffectProfileLeadDominant
	{ 8, 9, 7, 8}, // ChorusEffectProfileEvenEnsemble
};

static int process_chorus_effect(uint32_t const tick, int8_t const event_type,
								 int8_t const voice, midi_value_t const note,
								 normalized_midi_level_t const velocity,
								 int16_t const primary_oscillator_index)
{
	(void)note;
	(void)velocity;
	if(MIDI_PERCUSSION_CHANNEL == voice){
		return 1;
	}
	channel_controller_t const * const p_channel_controller = get_channel_controller_pointer_from_index(voice);
	if(0 == p_channel_controller->chorus){
		return 2;
	}

	int ret = 0;
	do {
		if(EventTypeActivate == event_type){
			int16_t cooperative_oscillator_number = 0;
			cooperative_oscillator_number += 1;
			cooperative_oscillator_number += calculate_all_subordinate_oscillator_number(
						WITHOUT_EFFECT(MidiEffectChorus|MidiEffectDetune), primary_oscillator_index);
			STACK_ARRAY(int16_t, cooperative_oscillator_indexes, cooperative_oscillator_number);
			cooperative_oscillator_indexes[0] = primary_oscillator_index;
			collect_subordinate_oscillator_indexes(
						WITHOUT_EFFECT(MidiEffectChorus|MidiEffectDetune),
						primary_oscillator_index, &cooperative_oscillator_indexes[1]);

			uint8_t const chorus_effect_profile = ChorusEffectProfileLeadDominant;
			for(int k = 0; k < cooperative_oscillator_number; k++){
				int16_t associate_oscillator_indexes[CHORUS_EFFECT_ASSOCIATE_OSCILLATOR_NUMBER];
				ret = replicate_oscillators(cooperative_oscillator_indexes[k], CHORUS_EFFECT_ASSOCIATE_OSCILLATOR_NUMBER,
											&associate_oscillator_indexes[0]);
				if(0 != ret){
					break;
				}

				oscillator_t *p_cooperative_oscillator
						= get_oscillator_pointer_from_index(cooperative_oscillator_indexes[k]);
				int16_t const loudness = p_cooperative_oscillator->loudness;
				int16_t loudness_over_32 = DIVIDE_BY_32(loudness);
				int16_t loudnesses[1 + CHORUS_EFFECT_ASSOCIATE_OSCILLATOR_NUMBER]
						= { 0,
							loudness_over_32
								* s_chorus_loudness_proportional_coefficients[chorus_effect_profile][1],
							loudness_over_32
								* s_chorus_loudness_proportional_coefficients[chorus_effect_profile][2],
							loudness_over_32
								* s_chorus_loudness_proportional_coefficients[chorus_effect_profile][3]
						  };
				loudnesses[0] = loudness - (loudnesses[1] + loudnesses[2] + loudnesses[3]);

				for(int16_t i = 0; i < CHORUS_EFFECT_ASSOCIATE_OSCILLATOR_NUMBER; i++){
					oscillator_t * const p_oscillator
							= get_oscillator_pointer_from_index(associate_oscillator_indexes[i]);
					p_oscillator->midi_effect_association = MidiEffectChorus;
					p_oscillator->loudness = loudnesses[i + 1];
					p_oscillator->pitch_detune_in_semitones
							+= calculate_chorus_detune_in_semitones(
								p_channel_controller->chorus, s_max_chorus_detune_in_semitones);
					update_oscillator_phase_increment(p_oscillator);
				}
				ret = store_associate_oscillator_indexes(MidiEffectChorus, cooperative_oscillator_indexes[k],
														 &associate_oscillator_indexes[0]);
				if(0 != ret){
					discard_oscillators(CHORUS_EFFECT_ASSOCIATE_OSCILLATOR_NUMBER, &associate_oscillator_indexes[0]);
					break;
				}
				p_cooperative_oscillator->loudness = loudnesses[0];
			}
			break;
		}
	} while(0);

	uint32_t const chorus_delta_tick = calculate_chorus_delta_tick(p_channel_controller->chorus);
	{
		int16_t effect_subordinate_oscillator_number = 0;
		effect_subordinate_oscillator_number = calculate_all_subordinate_oscillator_number(MidiEffectChorus,
																				 primary_oscillator_index);
		STACK_ARRAY(int16_t, effect_subordinate_oscillator_indexes, effect_subordinate_oscillator_number);
		collect_subordinate_oscillator_indexes(MidiEffectChorus, primary_oscillator_index,
											   &effect_subordinate_oscillator_indexes[0]);
		int jj = 0;
		for(int16_t i = 0; i < effect_subordinate_oscillator_number; i++){
			put_event(event_type, effect_subordinate_oscillator_indexes[i], tick + (jj + 1) * chorus_delta_tick);
			jj += 1;
			jj %= CHORUS_EFFECT_ASSOCIATE_OSCILLATOR_NUMBER;
		}
	}

	return ret;
}

/**********************************************************************************/
static int process_phaser_effect(uint32_t const tick, int8_t const event_type,
								 int8_t const voice, midi_value_t const note,
								 normalized_midi_level_t const velocity,
								 int16_t const primary_oscillator_index)
{
	(void)note;
	(void)velocity;
	if(MIDI_PERCUSSION_CHANNEL == voice){
		return 1;
	}
	channel_controller_t * const p_channel_controller = get_channel_controller_pointer_from_index(voice);
	if(0 == p_channel_controller->phaser){
		return 2;
	}

	int ret = 0;
	do {
		if(EventTypeActivate == event_type){
			int16_t cooperative_oscillator_number = 0;
			cooperative_oscillator_number += 1;
			cooperative_oscillator_number += calculate_all_subordinate_oscillator_number(
						WITHOUT_EFFECT(MidiEffectPhaser), primary_oscillator_index);
			STACK_ARRAY(int16_t, cooperative_oscillator_indexes, cooperative_oscillator_number);
			cooperative_oscillator_indexes[0] = primary_oscillator_index;
			collect_subordinate_oscillator_indexes(
						WITHOUT_EFFECT(MidiEffectPhaser),
						primary_oscillator_index, &cooperative_oscillator_indexes[1]);

			for(int k = 0; k < cooperative_oscillator_number; k++){
				int16_t associate_oscillator_indexes[PHASER_EFFECT_ASSOCIATE_OSCILLATOR_NUMBER];
				ret = replicate_oscillators(cooperative_oscillator_indexes[k], PHASER_EFFECT_ASSOCIATE_OSCILLATOR_NUMBER,
											&associate_oscillator_indexes[0]);
				if(0 != ret){
					break;
				}

				oscillator_t * const p_cooperative_oscillator
						= get_oscillator_pointer_from_index(cooperative_oscillator_indexes[k]);
				uint16_t const loudness = p_cooperative_oscillator->loudness;
				uint16_t const associate_loudness
						= DIVIDE_BY_16(DIVIDE_BY_64(loudness) * p_channel_controller->phaser) * 3;
				uint16_t const original_loudness = loudness - associate_loudness;

				for(int16_t i = 0; i < PHASER_EFFECT_ASSOCIATE_OSCILLATOR_NUMBER; i++){
					oscillator_t * const p_oscillator
							= get_oscillator_pointer_from_index(associate_oscillator_indexes[i]);
					p_oscillator->midi_effect_association = MidiEffectPhaser;
					p_oscillator->loudness = associate_loudness;
					ret = attach_phaser_filter_state(p_oscillator);
					if(0 != ret){
						break;
					}
				}
				if(0 == ret){
					ret = store_associate_oscillator_indexes(MidiEffectPhaser, cooperative_oscillator_indexes[k],
															 &associate_oscillator_indexes[0]);
				}
				if(0 != ret){
					discard_oscillators(PHASER_EFFECT_ASSOCIATE_OSCILLATOR_NUMBER, &associate_oscillator_indexes[0]);
					break;
				}
				p_cooperative_oscillator->loudness = original_loudness;
			}
			break;
		}
	} while(0);

	{
		int16_t effect_subordinate_oscillator_number = 0;
		effect_subordinate_oscillator_number = calculate_all_subordinate_oscillator_number(MidiEffectPhaser,
																				 primary_oscillator_index);
		STACK_ARRAY(int16_t, effect_subordinate_oscillator_indexes, effect_subordinate_oscillator_number);
		collect_subordinate_oscillator_indexes(MidiEffectPhaser, primary_oscillator_index,
											   &effect_subordinate_oscillator_indexes[0]);
		for(int16_t i = 0; i < effect_subordinate_oscillator_number; i++){
			put_event(event_type, effect_subordinate_oscillator_indexes[i], tick);
		}
	}
	return ret;
}

/**********************************************************************************/

#define MAX_REVERB_OSCILLAOTERS_OVERALL_INTERVAL_IN_SECOND	\
													(0.150)
#define EACH_REVERB_OSCILLATER_MIN_TIME_INTERVAL_IN_SECOND	\
	(MAX_REVERB_OSCILLAOTERS_OVERALL_INTERVAL_IN_SECOND / \
	(float)( REVERB_EFFECT_ASSOCIATE_OSCILLATOR_NUMBER *(INT8_MAX_PLUS_1)) )


static float s_min_reverb_delta_tick =
		(float)(EACH_REVERB_OSCILLATER_MIN_TIME_INTERVAL_IN_SECOND * MIDI_DEFAULT_TEMPO * MIDI_DEFAULT_RESOLUTION / (60.0));

/**********************************************************************************/

static inline uint32_t calculate_reverb_delta_tick(normalized_midi_level_t reverb_depth)
{
	uint32_t reverb_delta_tick = (uint32_t)(reverb_depth * s_min_reverb_delta_tick + 0.5);
	reverb_delta_tick = ZERO_AS_ONE(reverb_delta_tick);
	return reverb_delta_tick;
}

/**********************************************************************************/

//#define ENHANCE_REVERB_LOUDNESS(LOUDNESS, REVERB_VALUE)	\
//	(LOUDNESS)

#define ENHANCE_REVERB_LOUDNESS(LOUDNESS, REVERB_VALUE) \
	( (int32_t)(LOUDNESS) + \
		DIVIDE_BY_8( \
				DIVIDE_BY_128( (int32_t)(LOUDNESS) * (int32_t)(REVERB_VALUE) ) \
		) \
	)

enum ReverbEffectProfile
{
	ReverbEffectProfileAudioRoom = 0,
	ReverbEffectProfileBathroom,
	ReverbEffectProfileCave,
	ReverbEffectProfileMax
};

static int16_t const s_reverb_loudness_proportional_coefficients \
	[ReverbEffectProfileMax][1 + REVERB_EFFECT_ASSOCIATE_OSCILLATOR_NUMBER] =
{
	{ 10, 8, 6, 4}, // ReverbEffectProfileAudioRoom
	{ 10, 7, 9, 4}, // ReverbEffectProfileBathroom
	{ 10, 9, 6, 7}, // ReverbEffectProfileCave
};

/*
 * Frequency response of the reverb oscillators.
 *
 * 零. Relative amplitudes of the reflections.
 *
 * Let r = (CC91 + 1) / 128 for nonzero CC91.
 *
 * For ReverbEffectProfileAudioRoom, ignoring integer truncation,
 * the loudness distribution in units of enhanced_loudness / 32 is
 *
 *     primary      : 32 - (8 + 6 + 4) * r
 *     reflection 1 : 8 * r
 *     reflection 2 : 6 * r
 *     reflection 3 : 4 * r
 *
 * Taking the primary oscillator as the reference and accounting
 * for the alternating polarity,
 *
 *     c0 =  1
 *     c1 = -8*r / (32 - 18*r)
 *     c2 = +6*r / (32 - 18*r)
 *     c3 = -4*r / (32 - 18*r)
 *
 * 壹. Superposition of the primary wave and its reflections.
 *
 * Let tau be the time interval between successive reflections.
 * For a steady tone, model each reflection as a delayed copy of x(t).
 *
 *     y(t) = sum(k = 0 to 3) ck * x(t - k*tau)
 *
 * For a single frequency component,
 *
 *     x(t) = sin(omega*t)
 *     theta = omega*tau
 *
 * Thus,
 *
 *     y(t) =      sin(omega*t)
 *          + c1 * sin(omega*t - theta)
 *          + c2 * sin(omega*t - 2*theta)
 *          + c3 * sin(omega*t - 3*theta)
 *
 * 貳. Frequency response.
 *
 * Let X(omega) and Y(omega) be the complex amplitudes at angular
 * frequency omega of the primary wave x(t) and the superposed
 * waveform y(t), respectively.
 *
 * Applying the Fourier transform,
 *
 *     Y(omega) = X(omega) * sum(k = 0 to 3) ck * exp(-j*k*omega*tau)
 *
 * For X(omega) != 0,
 *
 *     H(omega) = Y(omega) / X(omega)
 *              = 1 + c1 * exp(-j*theta)
 *                  + c2 * exp(-j*2*theta)
 *                  + c3 * exp(-j*3*theta)
 *
 * The amplitude gain relative to the primary oscillator is
 *
 *     G(omega) = |Y(omega)| / |X(omega)|
 *              = |H(omega)|
 *
 *     G(omega) > 1 : constructive interference
 *     G(omega) < 1 : destructive interference
 *
 * 參. Numerical examples.
 *
 * Let CC91 = 88, ignoring MIDI tick quantization.
 *
 *     r   = (88 + 1) / 128
 *     tau = (0.150 / 3) * r = 0.034765625 seconds
 *
 *     c0 =  1
 *     c1 = -0.285485
 *     c2 = +0.214114
 *     c3 = -0.142743
 *
 *     omega = 2*pi*f
 *     gain_dB = 20 * log10(G(omega))
 *
 *     Note    f (Hz)    G(omega)     dB      G(2*omega)    dB
 *     E2       82.41     0.9062    -0.856      0.8023    -1.914
 *     C3      130.81     1.5704    +3.920      0.8803    -1.108
 *     G#3     207.65     0.8290    -1.629      1.5244    +3.662
 *     E4      329.63     1.5909    +4.033      0.8621    -1.289
 *     C5      523.25     0.8684    -1.226      1.2568    +1.985
 *     G#5     830.61     0.9027    -0.889      0.8003    -1.934
 *     E6     1318.51     0.8991    -0.924      0.9414    -0.524
 */
static int process_reverb_effect(uint32_t const tick, int8_t const event_type,
								 int8_t const voice, midi_value_t const note,
								 normalized_midi_level_t const velocity,
								 int16_t const primary_oscillator_index)
{
	(void)note;
	(void)velocity;
	if(MIDI_PERCUSSION_CHANNEL == voice){
		return 1;
	}
	channel_controller_t const * const p_channel_controller = get_channel_controller_pointer_from_index(voice);
	if(0 == p_channel_controller->reverb){
		return 2;
	}

	int ret = 0;
	do {
		if(EventTypeActivate == event_type){
			int16_t cooperative_oscillator_number = 0;
			cooperative_oscillator_number += 1;
			cooperative_oscillator_number += calculate_all_subordinate_oscillator_number(
						WITHOUT_EFFECT(MidiEffectReverb), primary_oscillator_index);
			STACK_ARRAY(int16_t, cooperative_oscillator_indexes, cooperative_oscillator_number);
			cooperative_oscillator_indexes[0] = primary_oscillator_index;
			collect_subordinate_oscillator_indexes(
						WITHOUT_EFFECT(MidiEffectReverb),
						primary_oscillator_index, &cooperative_oscillator_indexes[1]);

			uint8_t const reverb_effect_profile = ReverbEffectProfileAudioRoom;
			for(int k = 0; k < cooperative_oscillator_number; k++){
				int16_t associate_oscillator_indexes[REVERB_EFFECT_ASSOCIATE_OSCILLATOR_NUMBER];
				ret = replicate_oscillators(cooperative_oscillator_indexes[k], REVERB_EFFECT_ASSOCIATE_OSCILLATOR_NUMBER,
											&associate_oscillator_indexes[0]);
				if(0 != ret){
					break;
				}

				oscillator_t  * const p_cooperative_oscillator
						= get_oscillator_pointer_from_index(cooperative_oscillator_indexes[k]);

				int32_t const enhanced_loudness = ENHANCE_REVERB_LOUDNESS(p_cooperative_oscillator->loudness,
																		  p_channel_controller->reverb);
				int16_t const enhanced_loudness_over_32 = DIVIDE_BY_32(enhanced_loudness);
				int16_t loudnesses[1 + REVERB_EFFECT_ASSOCIATE_OSCILLATOR_NUMBER]
						= { 0,
							enhanced_loudness_over_32
								* s_reverb_loudness_proportional_coefficients[reverb_effect_profile][1],
							enhanced_loudness_over_32
								* s_reverb_loudness_proportional_coefficients[reverb_effect_profile][2],
							enhanced_loudness_over_32
								* s_reverb_loudness_proportional_coefficients[reverb_effect_profile][3]
						  };
				for(int16_t i = 1; i <= REVERB_EFFECT_ASSOCIATE_OSCILLATOR_NUMBER; i++){
					loudnesses[i] = MULTIPLY_THEN_DIVIDE_BY_128(loudnesses[i], p_channel_controller->reverb);
				}

				for(int16_t i = 0; i < REVERB_EFFECT_ASSOCIATE_OSCILLATOR_NUMBER; i++){
					oscillator_t * const p_oscillator
							= get_oscillator_pointer_from_index(associate_oscillator_indexes[i]);
					p_oscillator->midi_effect_association = MidiEffectReverb;
					p_oscillator->loudness = loudnesses[1 + i];
					// Alternate reflection polarity (-, +, -) to reduce DC buildup on asymmetric pulses.
					if(0 == i % 2){
						SET_INVERTED_POLARITY(p_oscillator->state_bits);
					}
				}
				loudnesses[0] = enhanced_loudness - (loudnesses[1] + loudnesses[2] + loudnesses[3]);
				ret = store_associate_oscillator_indexes(MidiEffectReverb, cooperative_oscillator_indexes[k],
														 &associate_oscillator_indexes[0]);
				if(0 != ret){
					discard_oscillators(REVERB_EFFECT_ASSOCIATE_OSCILLATOR_NUMBER, &associate_oscillator_indexes[0]);
					break;
				}
				p_cooperative_oscillator->loudness = loudnesses[0];
			}
			break;
		}
	} while(0);

	uint32_t const reverb_delta_tick = calculate_reverb_delta_tick(p_channel_controller->reverb);
	{
		int16_t effect_subordinate_oscillator_number = 0;
		effect_subordinate_oscillator_number = calculate_all_subordinate_oscillator_number(MidiEffectReverb,
																				 primary_oscillator_index);
		STACK_ARRAY(int16_t, effect_subordinate_oscillator_indexes, effect_subordinate_oscillator_number);
		collect_subordinate_oscillator_indexes(MidiEffectReverb, primary_oscillator_index,
											   &effect_subordinate_oscillator_indexes[0]);
		int jj = 0;
		for(int16_t i = 0; i < effect_subordinate_oscillator_number; i++){
			put_event(event_type, effect_subordinate_oscillator_indexes[i],
					  tick + (jj + 1) * reverb_delta_tick);
			jj += 1;
			jj %= REVERB_EFFECT_ASSOCIATE_OSCILLATOR_NUMBER;
		}
	}
	return ret;
}

/**********************************************************************************/

int process_effects(uint32_t const tick, int8_t const event_type, int8_t const voice, midi_value_t const note,
					normalized_midi_level_t const velocity, int16_t const primary_oscillator_index)
{
	process_detune_effect(tick, event_type, voice, note, velocity, primary_oscillator_index);
	process_chorus_effect(tick, event_type, voice, note, velocity, primary_oscillator_index);
	process_phaser_effect(tick, event_type, voice, note, velocity, primary_oscillator_index);
	process_reverb_effect(tick, event_type, voice, note, velocity, primary_oscillator_index);
	return 0;
}

/**********************************************************************************/

void update_effect_tick(void)
{
	float const playing_tempo = get_playing_tempo();
	uint32_t const resolution = get_resolution();
	s_min_reverb_delta_tick = (float)(EACH_REVERB_OSCILLATER_MIN_TIME_INTERVAL_IN_SECOND
									  * playing_tempo * resolution / 60.0);
	s_min_chorus_delta_tick = (float)(EACH_CHORUS_OSCILLATER_MIN_TIME_INTERVAL_IN_SECOND
									  * playing_tempo * resolution / 60.0);
}

