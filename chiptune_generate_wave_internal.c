#include "chiptune_common_internal.h"
#include "chiptune_printf_internal.h"
#include "chiptune_oscillator_internal.h"
#include "chiptune_channel_controller_internal.h"
#include "chiptune_envelope_internal.h"

#include "chiptune_generate_wave_internal.h"

#ifdef _ENABLE_SINE_WAVEFORM
#define _USE_MATH_DEFINES
#include <math.h>

#define SINE_TABLE_LENGTH							(2048)
static int16_t s_sine_table[SINE_TABLE_LENGTH]		= {0};

/**********************************************************************************/
void initialize_sine_wave_table(void)
{
	for(int16_t i = 0; i < SINE_TABLE_LENGTH; i++){
		s_sine_table[i] = (int16_t)(INT16_MAX * sinf((float)(2.0 * M_PI * i/SINE_TABLE_LENGTH)));
	}
}

/**********************************************************************************/
#endif
#define NORMALIZE_VIBRATO_PHASE_INCREMENT(VALUE)	DIVIDE_BY_128(DIVIDE_BY_128(((int32_t)(VALUE))))

#define VIBRATO_PHASE_INCREMENT(MODULATION_WHEEL, MAX_VIBRATO_PHASE_INCREMENT, VIBRATO_TABLE_VALUE) \
	NORMALIZE_VIBRATO_PHASE_INCREMENT( \
		(MAX_VIBRATO_PHASE_INCREMENT) * ((MODULATION_WHEEL) * (VIBRATO_TABLE_VALUE)) )

void perform_vibrato(oscillator_t * const p_oscillator)
{
	do {
		if(true == is_stereo()
				&& false == is_processing_left_channel()){
			break;
		}

		if(true == IS_PERCUSSION_OSCILLATOR(p_oscillator)){
			break;
		}

		channel_controller_t *p_channel_controller = get_channel_controller_pointer_from_index(p_oscillator->voice);
		normalized_midi_level_t const modulation_wheel = p_channel_controller->modulation_wheel;
		if(0 >= modulation_wheel){
			break;
		}

		p_oscillator->current_phase +=
				VIBRATO_PHASE_INCREMENT(modulation_wheel, p_oscillator->max_vibrato_phase_increment,
										p_channel_controller->p_vibrato_phase_table[p_oscillator->vibrato_table_index]);
		p_oscillator->vibrato_same_index_count += 1;
		if(p_channel_controller->vibrato_same_index_number == p_oscillator->vibrato_same_index_count){
			p_oscillator->vibrato_same_index_count = 0;
			p_oscillator->vibrato_table_index = REMAINDER_OF_DIVIDE_BY_CHANNEL_CONTROLLER_LOOKUP_TABLE_LENGTH(
						p_oscillator->vibrato_table_index + 1);
		}
	} while(0);
}

/**********************************************************************************/
void perform_melodic_envelope(oscillator_t * const p_oscillator)
{
	do {
		if(true == is_stereo()
				&& false == is_processing_left_channel()){
			break;
		}
		if(true == IS_PERCUSSION_OSCILLATOR(p_oscillator)){
			break;
		}

		update_melodic_envelope(p_oscillator);
	} while(0);
}

/**********************************************************************************/
void perform_percussion(oscillator_t * const p_oscillator)
{
	do {
		if(true == is_stereo()
				&& false == is_processing_left_channel()){
			break;
		}
		if(false == (true == IS_PERCUSSION_OSCILLATOR(p_oscillator))){
			break;
		}

		update_percussion_envelope(p_oscillator);
	}while(0);
}

/**********************************************************************************/
#ifdef _ENABLE_SINE_WAVEFORM
static inline int16_t obtain_sine_wave(uint16_t const phase)
{
#define DIVIDE_BY_UINT16_MAX_PLUS_ONE(VALUE)		(((int32_t)(VALUE)) >> 16)
	return s_sine_table[DIVIDE_BY_UINT16_MAX_PLUS_ONE(phase * SINE_TABLE_LENGTH)];
}

/**********************************************************************************/
#endif
static uint16_t s_noise_random_seed = 1;

static uint16_t generate_lfsr15_random(void)
{
	uint8_t feedback;
	/*hardware chiptune project version :*/
	feedback=((s_noise_random_seed >> 13) & 1)^((s_noise_random_seed >> 14) & 1 );
	s_noise_random_seed = (s_noise_random_seed<<1) + feedback;
	s_noise_random_seed &= 0x7fff;
	/*
	 * NES version :
	 * feedback = ((s_noise_random_seed >> 0) & 1) ^ ((s_noise_random_seed >> 1) & 1);
	 * s_noise_random_seed  = (s_noise_random_seed >> 1) + (feedback << 14) ;
	 */
	return s_noise_random_seed;
}

/**********************************************************************************/
static uint16_t generate_waveform_noise_value(void)
{
	return MULTIPLY_BY_2(generate_lfsr15_random()) - INT16_MAX_PLUS_1;
}

/**********************************************************************************/
#ifdef _ENABLE_SINE_WAVEFORM
#define SINE_WAVE(PHASE)							(obtain_sine_wave(PHASE))
#endif

void update_mono_wave_amplitude(oscillator_t * const p_oscillator)
{
	do
	{
		if(true == is_stereo()
				&& false == is_processing_left_channel()){
			break;
		}

		channel_controller_t const *p_channel_controller
				= get_channel_controller_pointer_from_index(p_oscillator->voice);

		int8_t waveform = p_channel_controller->waveform;
		uint16_t critical_phase = p_channel_controller->duty_cycle_critical_phase;
		if(true == IS_PERCUSSION_OSCILLATOR(p_oscillator)){
			percussion_t const * const p_percussion = get_percussion_pointer_from_key(p_oscillator->note);
			waveform = p_percussion->waveform[p_oscillator->percussion_waveform_segment_index];
			critical_phase = INT16_MAX_PLUS_1;
		}

		int16_t wave = 0;
		switch(waveform)
		{
		case WaveformSquare:
			do {
				/*
				 * Center the positive pulse on the triangle wave's peak at pi/2.
				 *
				 * cell = one_turn / 16 = pi/8. The bar marks pi/2.
				 *
				 *     Duty    Original               Aligned               -phi_shift
				 *     50%     ++++|++++ ---- ---- -> ++++|++++ ---- ----     0
				 *     25%     ++++|---- ---- ---- -> --++|++-- ---- ----    -2 * cell
				 *     75%     ++++|++++ ++++ ---- -> ++++|++++ ++-- --++    +2 * cell
				 *     12.5%   ++--|---- ---- ---- -> ---+|+--- ---- ----    -3 * cell
				 *
				 * cell = one_turn / 16 = DIVIDE_BY_8(INT16_MAX_PLUS_1).
				 *
				 * Thus, the phase adjustments are
				 *     0,
				 *     -DIVIDE_BY_4(INT16_MAX_PLUS_1),
				 *     +DIVIDE_BY_4(INT16_MAX_PLUS_1) and
				 *     -3 * DIVIDE_BY_8(INT16_MAX_PLUS_1),
				 * respectively.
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
				 * From the phase alignment requirement:
				 *
				 *     phi_desired = 0
				 *     phi_shift = pi/2 - phi_desired - theta_original
				 *               = pi/2 - 0 - theta_original
				 *               = pi/2 - theta_original
				 *
				 * From the duty cycle:
				 *
				 *     theta_original = pi * duty_cycle
				 *                    = (2*pi) * duty_cycle / 2
				 *
				 * In phase units (pi radians = INT16_MAX_PLUS_1 units):
				 *
				 *     theta_original = one_turn * duty_cycle / 2
				 *                    = critical_phase / 2
				 *
				 * Waveform shift:
				 *
				 *     f(theta - phi_shift) = f(theta_adjusted)
				 *
				 * Thus,
				 *
				 *     theta_adjusted = theta - phi_shift
				 *                    = theta + (theta_original - pi/2)
				 *                    = current_phase + (critical_phase / 2 - INT16_MAX_PLUS_1 / 2)
				 */
				uint16_t const current_phase_adjusted_by_duty_cycle
						= p_oscillator->current_phase
						+ (DIVIDE_BY_2(critical_phase) - DIVIDE_BY_2(INT16_MAX_PLUS_1));

				wave = (critical_phase > current_phase_adjusted_by_duty_cycle)
						? INT16_MAX : -INT16_MAX_PLUS_1;
			} while(0);
			break;
		case WaveformTriangle:
			do {
				uint16_t const current_phase_advanced_by_quarter_cycle
						= p_oscillator->current_phase + DIVIDE_BY_2(INT16_MAX_PLUS_1);

				if(INT16_MAX_PLUS_1 > current_phase_advanced_by_quarter_cycle){
					wave = -INT16_MAX_PLUS_1 + MULTIPLY_BY_2(current_phase_advanced_by_quarter_cycle);
					break;
				}
				wave = INT16_MAX - MULTIPLY_BY_2(current_phase_advanced_by_quarter_cycle - INT16_MAX_PLUS_1);
			} while(0);
			break;
		case WaveformSaw:
		{
			uint16_t const current_phase_advanced_by_half_cycle
					= p_oscillator->current_phase + INT16_MAX_PLUS_1;

			wave = -INT16_MAX_PLUS_1 + current_phase_advanced_by_half_cycle;
			break;
		}
		case WaveformNoise:
			wave = (int16_t)generate_waveform_noise_value();
			break;
#ifdef _ENABLE_SINE_WAVEFORM
		case WaveformSine:
			wave = SINE_WAVE(p_oscillator->current_phase);
			break;
#endif
		default:
			CHIPTUNE_PRINTF(cDeveloping, "ERROR :: waveform = %d in %s\r\n ",
							waveform, __func__);
			wave = 0;
			break;
		}
		p_oscillator->current_phase += p_oscillator->base_phase_increment;

		p_oscillator->mono_wave_amplitude = wave * (int32_t)p_oscillator->amplitude;
	} while(0);
}

/**********************************************************************************/
void process_tremolo(oscillator_t * const p_oscillator)
{
	do {
		if(true == is_stereo()
				&& false == is_processing_left_channel()){
			break;
		}
		if(true == IS_PERCUSSION_OSCILLATOR(p_oscillator)){
			break;
		}
		channel_controller_t const * const p_channel_controller
				= get_channel_controller_pointer_from_index(p_oscillator->voice);
		if(0 == p_channel_controller->tremolo){
			break;
		}

#define TREMOLO_DEPTH_LEVEL(MODULATION, TREMOLO)			DIVIDE_BY_256((uint32_t)(MODULATION) * (TREMOLO))
		uint16_t const tremolo_depth_level = TREMOLO_DEPTH_LEVEL(
					p_channel_controller->p_tremolo_lookup_table[p_oscillator->tremolo_table_index],
					p_channel_controller->tremolo);
#define TREMOLO_ATTENUATION(DEPTH_LEVEL)			DIVIDE_BY_2(DEPTH_LEVEL)
#define TREMOLO_GAIN(DEPTH_LEVEL)					(INT8_MAX_PLUS_1 - (TREMOLO_ATTENUATION(DEPTH_LEVEL)))
		uint16_t const tremolo_gain = TREMOLO_GAIN(tremolo_depth_level);

#define TREMOLO_WAVE_AMPLITUDE(WAVE_AMPLITUDE, GAIN) \
	((int32_t)DIVIDE_BY_128((int64_t)(WAVE_AMPLITUDE) * (GAIN)))
		p_oscillator->mono_wave_amplitude =
				TREMOLO_WAVE_AMPLITUDE(p_oscillator->mono_wave_amplitude, tremolo_gain);

		p_oscillator->tremolo_same_index_count += 1;
		if(p_channel_controller->tremolo_same_index_number == p_oscillator->tremolo_same_index_count){
			p_oscillator->tremolo_same_index_count = 0;
			p_oscillator->tremolo_table_index = REMAINDER_OF_DIVIDE_BY_CHANNEL_CONTROLLER_LOOKUP_TABLE_LENGTH(
						p_oscillator->tremolo_table_index + 1);
		}
	} while(0);
}

/**********************************************************************************/
// Phaser low-frequency oscillation level uses 256 as full scale.
#define PHASER_LOW_FREQUENCY_OSCILLATION_LEVEL_FULL_SCALE_BIT_NUMBER	(8)
#define PHASER_ALLPASS_COEFFICIENT_RANGE_LEVEL_BIT_NUMBER				(5)
#define PHASER_LOW_FREQUENCY_OSCILLATION_LEVEL_DESCALE_BIT_NUMBER \
	(PHASER_LOW_FREQUENCY_OSCILLATION_LEVEL_FULL_SCALE_BIT_NUMBER - PHASER_ALLPASS_COEFFICIENT_RANGE_LEVEL_BIT_NUMBER)

#define DESCALE_PHASER_LOW_FREQUENCY_OSCILLATION_LEVEL(LEVEL) \
	((LEVEL) >> PHASER_LOW_FREQUENCY_OSCILLATION_LEVEL_DESCALE_BIT_NUMBER)
#define DESCALE_REMAINING_PHASER_LOW_FREQUENCY_OSCILLATION_SCALE(VALUE) \
	((VALUE) >> PHASER_ALLPASS_COEFFICIENT_RANGE_LEVEL_BIT_NUMBER)

#define SCALE_TO_PHASER_ALLPASS_COEFFICIENT_RANGE(LEVEL, RANGE) \
	DESCALE_REMAINING_PHASER_LOW_FREQUENCY_OSCILLATION_SCALE( \
		DESCALE_PHASER_LOW_FREQUENCY_OSCILLATION_LEVEL(LEVEL) * (RANGE))

static inline uint8_t calculate_phaser_allpass_coefficient(
		uint8_t const * const p_phaser_low_frequency_oscillation_lookup_table,
		uint16_t const phaser_table_index,
		int const stage_index)
{
#define PHASER_ALLPASS_MIN_COEFFICIENT				(32)
#define PHASER_ALLPASS_COEFFICIENT_RANGE			(40)
#define PHASER_ALLPASS_STAGE_COEFFICIENT_DELTA		(12)
	uint8_t const phaser_low_frequency_oscillation_level
			= p_phaser_low_frequency_oscillation_lookup_table[phaser_table_index];
	uint16_t coefficient = (uint16_t)(PHASER_ALLPASS_MIN_COEFFICIENT
									  + SCALE_TO_PHASER_ALLPASS_COEFFICIENT_RANGE(
											phaser_low_frequency_oscillation_level,
											PHASER_ALLPASS_COEFFICIENT_RANGE)
									  + stage_index * PHASER_ALLPASS_STAGE_COEFFICIENT_DELTA);
	return SATURATE_TO_INT8_MAX(coefficient);
}

/**********************************************************************************/
#define ALLPASS_FILTER_OUTPUT(INPUT, STATE, COEFFICIENT) \
	((STATE) - DIVIDE_BY_128((int64_t)(COEFFICIENT) * (INPUT)))

#define ALLPASS_FILTER_STATE(INPUT, OUTPUT, COEFFICIENT) \
	((INPUT) + DIVIDE_BY_128((int64_t)(OUTPUT) * (COEFFICIENT)))

static inline void apply_allpass_filter_to_wave_amplitude(int32_t * const p_wave_amplitude,
										int32_t * const p_filter_state,
										uint8_t const coefficient)
{
	int32_t const input = *p_wave_amplitude;
	int32_t const output = ALLPASS_FILTER_OUTPUT(input, *p_filter_state, coefficient);

	*p_filter_state = ALLPASS_FILTER_STATE(input, output, coefficient);
	*p_wave_amplitude = output;
}

/**********************************************************************************/
void process_phaser_filter(oscillator_t * const p_oscillator)
{
	do {
		if(true == is_stereo()
				&& false == is_processing_left_channel()){
			break;
		}
		if(MidiEffectPhaser != p_oscillator->midi_effect_association){
			break;
		}
		phaser_filter_state_t * const p_filter_state = get_phaser_filter_state_pointer(p_oscillator);
		if(NULL == p_filter_state){
			break;
		}
		channel_controller_t const * const p_channel_controller
				= get_channel_controller_pointer_from_index(p_oscillator->voice);
		for(int i = 0; i < PHASER_ALLPASS_STAGE_NUMBER; i++){
			uint8_t const coefficient = calculate_phaser_allpass_coefficient(
					p_channel_controller->p_phaser_low_frequency_oscillation_lookup_table,
					p_filter_state->table_index, i);
			apply_allpass_filter_to_wave_amplitude(&p_oscillator->mono_wave_amplitude,
								 &p_filter_state->allpass_stage_states[i], coefficient);
		}
		p_filter_state->same_index_count += 1;
		if(p_channel_controller->phaser_same_index_number == p_filter_state->same_index_count){
			p_filter_state->same_index_count = 0;
			p_filter_state->table_index = REMAINDER_OF_DIVIDE_BY_CHANNEL_CONTROLLER_LOOKUP_TABLE_LENGTH(
						p_filter_state->table_index + 1);
		}
	} while(0);
}

/**********************************************************************************/
#define PANNED_WAVE_AMPLITUDE(MONO_WAVE_AMPLITUDE, PANNING_WEIGHT) \
	DIVIDE_BY_128((int64_t)(MONO_WAVE_AMPLITUDE) * (PANNING_WEIGHT))

int32_t generate_panned_wave_amplitude(oscillator_t const * const p_oscillator)
{
	int32_t pannel_wave_amplitude = p_oscillator->mono_wave_amplitude;
	do {
		if(false == is_stereo()){
			break;
		}

		channel_controller_t const * const p_channel_controller
				= get_channel_controller_pointer_from_index(p_oscillator->voice);
		/*
		 * MIDI pan is [0, 127], while the panning calculation uses [0, 128].
		 *
		 * Keep the center continuous and unique:
		 *
		 *   pan 63  -> L65  / R63
		 *   pan 64  -> L64  / R64
		 *   pan 65  -> L63  / R65
		 *   :
		 *   pan 4   -> L124 / R4      <=>    pan 124 -> L4   / R124
		 *   pan 3   -> L125 / R3      <=>    pan 125 -> L3   / R125
		 *
		 * The largest even pan value is not MIDI_SEVEN_BITS_MAX_VALUE,
		 * so the right panning weight needs an offset from the largest even pan value:
		 *
		 *   (MIDI_SEVEN_BITS_MAX_VALUE / 2) * 2 = 126
		 *
		 * The left end keeps going without adjustment:
		 *
		 *   pan 2   -> L126 / R2
		 *   pan 1   -> L127 / R1
		 *   pan 0   -> L128 / R0
		 *
		 * But the right end needs the offset to reach full scale:
		 *
		 *   pan 126 -> L1   / R127
		 *   pan 127 -> L0   / R128
		 */
#define ASYMMETRIC_PANNING_THRESHOLD				((MIDI_SEVEN_BITS_MAX_VALUE / 2) * 2)
#define RIGHT_PANNING_WEIGHT_OFFSET(PAN)			(ASYMMETRIC_PANNING_THRESHOLD <= (PAN))
#define RIGHT_PANNING_WEIGHT(PAN)					((PAN) + RIGHT_PANNING_WEIGHT_OFFSET(PAN))
		uint8_t panning_weight = RIGHT_PANNING_WEIGHT(p_channel_controller->pan);
		if(true == is_processing_left_channel()){
			panning_weight = 2 * MIDI_SEVEN_BITS_CENTER_VALUE - panning_weight;
		}
		pannel_wave_amplitude
				= PANNED_WAVE_AMPLITUDE(p_oscillator->mono_wave_amplitude, panning_weight);
	} while(0);

	return pannel_wave_amplitude;
}

/**********************************************************************************/
int32_t generate_32bit_wave(void)
{
	int32_t accumulated_wave_amplitude = 0;
	int16_t oscillator_index = get_occupied_oscillator_head_index();
	int16_t const occupied_oscillator_number = get_occupied_oscillator_number();
	for(int16_t k = 0; k < occupied_oscillator_number; k++){
		oscillator_t * const p_oscillator = get_oscillator_pointer_from_index(oscillator_index);
		do {
			if(false == get_channel_controller_pointer_from_index(p_oscillator->voice)->is_output_enabled){
				break;
			}
			if(false == IS_ACTIVATED(p_oscillator->state_bits)){
				break;
			}

			perform_vibrato(p_oscillator);
			perform_melodic_envelope(p_oscillator);
			perform_percussion(p_oscillator);

			update_mono_wave_amplitude(p_oscillator);
			process_tremolo(p_oscillator);
			process_phaser_filter(p_oscillator);
			int32_t panned_wave_amplitude = generate_panned_wave_amplitude(p_oscillator);
#define MIX_WAVE_AMPLITUDE_DIVISOR					(256)
#define ZERO_ONE_TO_PLUS_MINUS_ONE(VALUE)			(1 - MULTIPLY_BY_2(VALUE))
#define GET_POLARITY_BIT(STATE_BITS)				(((STATE_BITS) >> STATE_INVERTED_POLARITY_BIT) & 0x01)
#define POLARITY(BIT)								ZERO_ONE_TO_PLUS_MINUS_ONE(BIT)
			int32_t mix_wave_amplitude = panned_wave_amplitude/MIX_WAVE_AMPLITUDE_DIVISOR;
			mix_wave_amplitude *= POLARITY(GET_POLARITY_BIT(p_oscillator->state_bits));
#ifdef _DEBUG
			int64_t const accumulated_wave_amplitude_64bit =
				(int64_t)accumulated_wave_amplitude + mix_wave_amplitude;
			if(INT32_MAX < accumulated_wave_amplitude_64bit  || INT32_MIN > accumulated_wave_amplitude_64bit){
				CHIPTUNE_PRINTF(cDeveloping, "mix wave amplitude overflow\r\n");
			}
#endif
			accumulated_wave_amplitude += mix_wave_amplitude;
		} while(0);
		oscillator_index = get_occupied_oscillator_next_index(oscillator_index);
	}

	return accumulated_wave_amplitude;
}
