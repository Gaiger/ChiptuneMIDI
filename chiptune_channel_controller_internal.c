#include <stddef.h>
#include <float.h>

#include "chiptune_common_internal.h"
#include "chiptune_printf_internal.h"

#include "chiptune_channel_controller_internal.h"

static channel_controller_t s_channel_controllers[MIDI_MAX_CHANNEL_NUMBER];

static int8_t s_vibrato_lookup_table[CHANNEL_CONTROLLER_LOOKUP_TABLE_LENGTH] = {0};
static uint8_t s_tremolo_lookup_table[CHANNEL_CONTROLLER_LOOKUP_TABLE_LENGTH] = {0};
static uint8_t s_phaser_low_frequency_oscillation_lookup_table[CHANNEL_CONTROLLER_LOOKUP_TABLE_LENGTH] = {0};

static int8_t s_linear_decline_table[CHANNEL_CONTROLLER_LOOKUP_TABLE_LENGTH] = {0};
static int8_t s_linear_growth_table[CHANNEL_CONTROLLER_LOOKUP_TABLE_LENGTH] = {0};

static int8_t s_exponential_decline_table[CHANNEL_CONTROLLER_LOOKUP_TABLE_LENGTH] = {0};
static int8_t s_exponential_growth_table[CHANNEL_CONTROLLER_LOOKUP_TABLE_LENGTH] = {0};

static int8_t s_gaussian_decline_table[CHANNEL_CONTROLLER_LOOKUP_TABLE_LENGTH] = {0};
static int8_t s_gaussian_growth_table[CHANNEL_CONTROLLER_LOOKUP_TABLE_LENGTH] = {0};

static int8_t s_fermi_decline_table[CHANNEL_CONTROLLER_LOOKUP_TABLE_LENGTH] = {0};
static int8_t s_fermi_growth_table[CHANNEL_CONTROLLER_LOOKUP_TABLE_LENGTH]  = {0};

channel_controller_t * get_channel_controller_pointer_from_index(int8_t const channel_index)
{
	if(false == (channel_index >= 0 && channel_index < MIDI_MAX_CHANNEL_NUMBER) ){
		CHIPTUNE_PRINTF(cDeveloping, "channel_controller = %d, out of range\r\n", channel_index);
		return NULL;
	}
	return &s_channel_controllers[channel_index];
}

/**********************************************************************************/

void reset_channel_controller_to_midi_defaults(int8_t const channel_index)
{
	channel_controller_t * const p_channel_controller = &s_channel_controllers[channel_index];
	p_channel_controller->modulation_wheel = NORMALIZE_MIDI_LEVEL(0);

	p_channel_controller->breath = (normalized_midi_level_t)NORMALIZE_MIDI_LEVEL(0);
	p_channel_controller->volume = (normalized_midi_level_t)NORMALIZE_MIDI_LEVEL(MIDI_SEVEN_BITS_CENTER_VALUE);
	p_channel_controller->pan = (midi_value_t)MIDI_SEVEN_BITS_CENTER_VALUE;
	p_channel_controller->expression = (normalized_midi_level_t)NORMALIZE_MIDI_LEVEL(INT8_MAX);

	p_channel_controller->is_damper_pedal_on = false;
	p_channel_controller->is_sostenuto_pedal_on = false;
	p_channel_controller->is_soft_pedal_on = false;

	p_channel_controller->reverb = (normalized_midi_level_t)NORMALIZE_MIDI_LEVEL(0);
	p_channel_controller->tremolo = (normalized_midi_level_t)NORMALIZE_MIDI_LEVEL(0);
	p_channel_controller->chorus = (normalized_midi_level_t)NORMALIZE_MIDI_LEVEL(0);
	p_channel_controller->detune = (normalized_midi_level_t)NORMALIZE_MIDI_LEVEL(0);
	p_channel_controller->phaser = (normalized_midi_level_t)NORMALIZE_MIDI_LEVEL(0);

	p_channel_controller->coarse_tuning_value = (midi_value_t)MIDI_SEVEN_BITS_CENTER_VALUE;
	p_channel_controller->fine_tuning_value = MIDI_FOURTEEN_BITS_CENTER_VALUE;
	p_channel_controller->tuning_in_semitones
			= (float)(p_channel_controller->coarse_tuning_value - MIDI_SEVEN_BITS_CENTER_VALUE)
			+ (p_channel_controller->fine_tuning_value - MIDI_FOURTEEN_BITS_CENTER_VALUE)/(float)MIDI_FOURTEEN_BITS_CENTER_VALUE;

	p_channel_controller->pressure = (normalized_midi_level_t)NORMALIZE_MIDI_LEVEL(0);

	p_channel_controller->pitch_wheel_bend_range_in_semitones
			= (midi_value_t)MIDI_DEFAULT_PITCH_WHEEL_BEND_RANGE_IN_SEMITONES;
	p_channel_controller->pitch_wheel_bend_in_semitones = 0.0f;
}

/**********************************************************************************/

static void update_channel_controller_envelope_timing_for_playing_tempo(int8_t const channel_index)
{
	uint32_t const resolution = get_resolution();
	float const playing_tempo = get_playing_tempo();
	channel_controller_t * const p_channel_controller = &s_channel_controllers[channel_index];

	p_channel_controller->envelope_release_tick_number
		= (uint16_t)ENSURE_RELEASE_TICK_NUMBER_SUFFICIENT(
				p_channel_controller->envelope_release_duration_in_seconds * resolution * playing_tempo/60.0f);
}

/**********************************************************************************/

void synchronize_channel_controllers_to_playing_tempo(void)
{
	for(int8_t channel_index = 0; channel_index < MIDI_MAX_CHANNEL_NUMBER; channel_index++){
		update_channel_controller_envelope_timing_for_playing_tempo(channel_index);
	}
}

/**********************************************************************************/

static void set_growth_curve(int8_t const ** pp_phase_table, int8_t const curve)
{
	switch(curve)
	{
	case EnvelopeCurveLinear:
		*pp_phase_table = &s_linear_growth_table[0];
		break;
	case EnvelopeCurveExponential:
		*pp_phase_table = &s_exponential_growth_table[0];
		break;
	case EnvelopeCurveGaussian:
		*pp_phase_table = &s_gaussian_growth_table[0];
		break;
	case EnvelopeCurveFermi:
		*pp_phase_table = &s_fermi_growth_table[0];
		break;
	}
}

/**********************************************************************************/

static void set_decline_curve(int8_t const ** pp_phase_table, int8_t const curve)
{
	switch(curve)
	{
	case EnvelopeCurveLinear:
		*pp_phase_table = &s_linear_decline_table[0];
		break;
	case EnvelopeCurveExponential:
		*pp_phase_table = &s_exponential_decline_table[0];
		break;
	case EnvelopeCurveGaussian:
		*pp_phase_table = &s_gaussian_decline_table[0];
		break;
	case EnvelopeCurveFermi:
		*pp_phase_table = &s_fermi_decline_table[0];
		break;
	}
}

/**********************************************************************************/
int set_melodic_channel_timbre(int8_t const channel_index, int8_t const waveform, uint16_t const dutycycle_critical_phase,
									   int8_t const envelope_attack_curve, float const envelope_attack_duration_in_seconds,
									   int8_t const envelope_decay_curve, float const envelope_decay_duration_in_seconds,
									   uint8_t const envelope_note_on_sustain_level,
									   int8_t const envelope_release_curve, float const envelope_release_duration_in_seconds,
									   uint8_t const envelope_note_off_hold_sustain_level,
									   int8_t const envelope_note_off_hold_sustain_curve,
									   float const envelope_note_off_hold_sustain_duration_in_seconds)
{
	if(MIDI_PERCUSSION_CHANNEL == channel_index){
		return 1;
	}

	int ret = 0;
	uint32_t const sampling_rate = get_sampling_rate();

	channel_controller_t * const p_channel_controller = &s_channel_controllers[channel_index];
	p_channel_controller->waveform = waveform;
	p_channel_controller->duty_cycle_critical_phase = dutycycle_critical_phase;

	int8_t const ** pp_phase_table = NULL;

	pp_phase_table = &p_channel_controller->p_envelope_attack_table;
	set_growth_curve(pp_phase_table, envelope_attack_curve);
	p_channel_controller->envelope_attack_same_index_number
		= (uint16_t)((sampling_rate * envelope_attack_duration_in_seconds)
					 / (float)CHANNEL_CONTROLLER_LOOKUP_TABLE_LENGTH + 0.5);
	if(0 == p_channel_controller->envelope_attack_same_index_number){
		CHIPTUNE_PRINTF(cDeveloping, "WARNING :: envelope_attack_same_index_number is zero\r\n");
		ret = 0x01 << 0;
	}

	pp_phase_table = &p_channel_controller->p_envelope_decay_table;
	set_decline_curve(pp_phase_table, envelope_decay_curve);
	p_channel_controller->envelope_decay_same_index_number
		= (uint16_t)((sampling_rate * envelope_decay_duration_in_seconds)
					 / (float)CHANNEL_CONTROLLER_LOOKUP_TABLE_LENGTH + 0.5);

	p_channel_controller->envelope_note_on_sustain_level
			= (normalized_midi_level_t)NORMALIZE_MIDI_LEVEL(envelope_note_on_sustain_level);

	if(0 == p_channel_controller->envelope_decay_same_index_number){
		if(INT8_MAX_PLUS_1 != p_channel_controller->envelope_note_on_sustain_level){
			CHIPTUNE_PRINTF(cDeveloping, "WARNING :: envelope_decay_same_index_number is zero; "
										 "force envelope_note_on_sustain_level to INT8_MAX_PLUS_1\r\n");
			p_channel_controller->envelope_note_on_sustain_level = INT8_MAX_PLUS_1;
			ret |= 0x01 << 1;
		}
	}

	pp_phase_table = &p_channel_controller->p_envelope_release_table;
	set_decline_curve(pp_phase_table, envelope_release_curve);
	p_channel_controller->envelope_release_duration_in_seconds = envelope_release_duration_in_seconds;
	p_channel_controller->envelope_release_same_index_number
		= (uint16_t)((sampling_rate * envelope_release_duration_in_seconds)
					 / (float)CHANNEL_CONTROLLER_LOOKUP_TABLE_LENGTH + 0.5);
	if(0 == p_channel_controller->envelope_release_duration_in_seconds){
		CHIPTUNE_PRINTF(cDeveloping, "WARNING :: envelope_release_same_index_number is zero\r\n");
		ret |= 0x01 << 2;
	}

	pp_phase_table = &p_channel_controller->p_envelope_note_off_hold_sustain_table;
	set_decline_curve(pp_phase_table, envelope_note_off_hold_sustain_curve);
	p_channel_controller->envelope_note_off_hold_sustain_level
			= (normalized_midi_level_t)NORMALIZE_MIDI_LEVEL(envelope_note_off_hold_sustain_level);
	if(p_channel_controller->envelope_note_off_hold_sustain_level
			> p_channel_controller->envelope_note_on_sustain_level){
		CHIPTUNE_PRINTF(cDeveloping, "WARNING :: envelope_note_off_hold_sustain_level is greater than "
									 "envelope_note_on_sustain_level; clamp to envelope_note_on_sustain_level\r\n");
		p_channel_controller->envelope_note_off_hold_sustain_level
				= p_channel_controller->envelope_note_on_sustain_level;
		ret |= 0x01 << 3;
	}

	do {
		if(FLT_MAX == envelope_note_off_hold_sustain_duration_in_seconds){
			p_channel_controller->envelope_note_off_hold_sustain_same_index_number = UINT16_MAX;
			break;
		}
		uint32_t envelope_note_off_hold_sustain_same_index_number
				= (uint32_t)((sampling_rate * envelope_note_off_hold_sustain_duration_in_seconds)
					 / (float)CHANNEL_CONTROLLER_LOOKUP_TABLE_LENGTH + 0.5);

		p_channel_controller->envelope_note_off_hold_sustain_same_index_number
				= (uint16_t)envelope_note_off_hold_sustain_same_index_number;
	} while(0);
#if(0)
	if(FLT_MAX == p_channel_controller->envelope_note_off_hold_sustain_same_index_number){
		CHIPTUNE_PRINTF(cDeveloping, "WARNING :: envelope_note_off_hold_sustain_duration_in_seconds is forever\r\n");
		ret |= 0x01 << 3;
	}
#endif
	update_channel_controller_envelope_timing_for_playing_tempo(channel_index);
	return ret;
}

/**********************************************************************************/
static void reset_melodic_channel_to_defaults(int8_t const channel_index,
											  bool is_instrument_to_be_not_specified)
{
	if(MIDI_PERCUSSION_CHANNEL == channel_index){
		CHIPTUNE_PRINTF(cMidiControlChange, "WARNING :: channel_index = %d is MIDI_PERCUSSION_CHANNEL, ignored in %s\r\n",
						channel_index, __func__);
		return ;
	}
#define DEFAULT_WAVEFORM							(WaveformTriangle)
#define DEFAULT_WAVEFORM_DUTYCYCLE					(WaveformDutyCycle50)
#define DEFAULT_ENVELOPE_ATTACK_CURVE				(EnvelopeCurveLinear)
#define DEFAULT_ENVELOPE_ATTACK_DURATION_IN_SECOND	(0.02f)
#define DEFAULT_ENVELOPE_DECAY_CURVE				(EnvelopeCurveFermi)
#define DEFAULT_ENVELOPE_DECAY_DURATION_IN_SECOND	(0.01f)
#define DEFAULT_ENVELOPE_NOTE_ON_SUSTAIN_LEVEL		(96)
#define DEFAULT_ENVELOPE_RELEASE_CURVE				(EnvelopeCurveExponential)
#define DEFAULT_ENVELOPE_RELEASE_DURATION_IN_SECOND	(0.03f)
#define DEFAULT_ENVELOPE_NOTE_OFF_HOLD_SUSTAIN_LEVEL	(72)
#define DEFAULT_ENVELOPE_NOTE_OFF_HOLD_CURVE			(EnvelopeCurveLinear)
#define DEFAULT_ENVELOPE_NOTE_OFF_HOLD_SUSTAIN_DURATION_IN_SECOND (8.0f)

	set_melodic_channel_timbre(channel_index, DEFAULT_WAVEFORM, DEFAULT_WAVEFORM_DUTYCYCLE,
									  DEFAULT_ENVELOPE_ATTACK_CURVE, DEFAULT_ENVELOPE_ATTACK_DURATION_IN_SECOND,
									  DEFAULT_ENVELOPE_DECAY_CURVE, DEFAULT_ENVELOPE_DECAY_DURATION_IN_SECOND,
									  DEFAULT_ENVELOPE_NOTE_ON_SUSTAIN_LEVEL,
									  DEFAULT_ENVELOPE_RELEASE_CURVE, DEFAULT_ENVELOPE_RELEASE_DURATION_IN_SECOND,
									  DEFAULT_ENVELOPE_NOTE_OFF_HOLD_SUSTAIN_LEVEL, DEFAULT_ENVELOPE_NOTE_OFF_HOLD_CURVE,
									  DEFAULT_ENVELOPE_NOTE_OFF_HOLD_SUSTAIN_DURATION_IN_SECOND);

	channel_controller_t * const p_channel_controller = &s_channel_controllers[channel_index];
	midi_value_t instrument_code = CHANNEL_CONTROLLER_INSTRUMENT_NOT_SPECIFIED;
	if(false == is_instrument_to_be_not_specified){
		instrument_code = AcousticGrandPiano;
	}
	p_channel_controller->instrument_code = instrument_code;
	p_channel_controller->is_output_enabled = true;
	reset_channel_controller_to_midi_defaults(channel_index);
}

/**********************************************************************************/

static void reset_percussion_timbre_from_index(int8_t const channel_index);

static void reset_percussion_channel_to_defaults(void)
{
#define DEFAULT_PERCUSSION_RELEASE_TIME_SECONDS		(0.005f)
	channel_controller_t * const p_channel_controller = &s_channel_controllers[MIDI_PERCUSSION_CHANNEL];
	int8_t const ** pp_phase_table = NULL;
	pp_phase_table = &p_channel_controller->p_envelope_release_table;
	set_decline_curve(pp_phase_table, EnvelopeCurveExponential);
	p_channel_controller->envelope_release_duration_in_seconds = DEFAULT_PERCUSSION_RELEASE_TIME_SECONDS;
	p_channel_controller->envelope_release_same_index_number
		= (uint16_t)((get_sampling_rate() * DEFAULT_PERCUSSION_RELEASE_TIME_SECONDS)
					 / (float)CHANNEL_CONTROLLER_LOOKUP_TABLE_LENGTH + 0.5);
	update_channel_controller_envelope_timing_for_playing_tempo(MIDI_PERCUSSION_CHANNEL);
	p_channel_controller->instrument_code = CHANNEL_CONTROLLER_INSTRUMENT_NOT_SPECIFIED;
	p_channel_controller->is_output_enabled = true;
	for(int8_t i = MIDI_PERCUSSION_KEY_MAP_MIN; i <= MIDI_PERCUSSION_KEY_MAP_MAX; i++){
		reset_percussion_timbre_from_index(i);
	}

	reset_channel_controller_to_midi_defaults(MIDI_PERCUSSION_CHANNEL);
}

/**********************************************************************************/

void reset_all_channels_to_defaults(bool is_instrument_to_be_not_specified)
{
	for(int8_t channel_index = 0; channel_index < MIDI_MAX_CHANNEL_NUMBER; channel_index++){
		if(MIDI_PERCUSSION_CHANNEL == channel_index){
			continue;
		}
		reset_melodic_channel_to_defaults(channel_index, is_instrument_to_be_not_specified);
	}

	reset_percussion_channel_to_defaults();
}

/**********************************************************************************/

static void initialize_envelope_tables(void)
{
	for(int16_t i = 0; i < CHANNEL_CONTROLLER_LOOKUP_TABLE_LENGTH; i++){
		int ii = (CHANNEL_CONTROLLER_LOOKUP_TABLE_LENGTH  - i);
		s_linear_decline_table[i] = (int8_t)(INT8_MAX * (ii/(float)CHANNEL_CONTROLLER_LOOKUP_TABLE_LENGTH));
	}
	for(int16_t i = 0; i < CHANNEL_CONTROLLER_LOOKUP_TABLE_LENGTH; i++){
		s_linear_growth_table[i]
				= s_linear_decline_table[(CHANNEL_CONTROLLER_LOOKUP_TABLE_LENGTH - 1) - i];
	}

	/*
	 * exponential :
	 *  INT8_MAX * exp(-alpha * (TABLE_LENGTH -1)) = 1 -> alpha = -ln(1/INT8_MAX)/(TABLE_LENGTH -1)
	*/
	const float alpha = -logf(1/(float)INT8_MAX)/(CHANNEL_CONTROLLER_LOOKUP_TABLE_LENGTH - 1);
	for(int16_t i = 0; i < CHANNEL_CONTROLLER_LOOKUP_TABLE_LENGTH; i++){
		s_exponential_decline_table[i] = (int8_t)(INT8_MAX * expf( -alpha * i) + 0.5);
	}
	for(int16_t i = 0; i < CHANNEL_CONTROLLER_LOOKUP_TABLE_LENGTH; i++){
		s_exponential_growth_table[i]
				= s_exponential_decline_table[(CHANNEL_CONTROLLER_LOOKUP_TABLE_LENGTH - 1) - i];
	}

	/*
	 * gaussian
	 *  INT8_MAX * exp(-beta * (TABLE_LENGTH -1)**2) = 1 -> beta = ln(INT8_MAX)/(TABLE_LENGTH -1)**2
	*/
	const float beta = logf(INT8_MAX)/powf((float)(CHANNEL_CONTROLLER_LOOKUP_TABLE_LENGTH - 1), 2.0f);
	for(int16_t i = 0; i < CHANNEL_CONTROLLER_LOOKUP_TABLE_LENGTH; i++){
		s_gaussian_decline_table[i] = (int8_t)(INT8_MAX * expf(-beta * i * i) + 0.5);
	}
	for(int16_t i = 0; i < CHANNEL_CONTROLLER_LOOKUP_TABLE_LENGTH; i++){
		s_gaussian_growth_table[i] = s_gaussian_decline_table[(CHANNEL_CONTROLLER_LOOKUP_TABLE_LENGTH - 1) - i];
	}

	/*
	 *  fermi
	 *  A * 1/(exp( -gamma*((TABLE_LENGTH - 1) - TABLE_LENGTH/2)) + 1) = 1  -> constraint A
	 *  A * 1/(exp( -gamma*((0) - TABLE_LENGTH/2)) + 1) = INT8_MAX  -> -> constraint A
	 *   -> gamma = -ln(A - 1)/((TABLE_LENGTH -1) - TABLE_LENGTH/2)
	 *   -> A = INT8_MAX*(1 + (A - 1)**(-TABLE_LENGTH/(TABLE_LENGTH - 2)) -> SCF solving (start A = 128) → A ≈ 127.85633
	 *
	 * For TABLE_LENGTH = 64 :
	 * SCF solving (start A = 128) → A ~ 127.85633
	 * Here uses A = INT8_MAX + 1
	 *
	 *《論語．子罕》：「有鄙夫問於我，空空如也。我叩其兩端而竭焉。」  -> taking the two extremes:
	 * As TABLE_LENGTH = 1 or 2 : degenerate, meaningless
	 * As TABLE_LENGTH -> infinity :
	 * A/INT8_MAX = 1 + 1/(A - 1)
	 * -> A*(A - 1) = ((A - 1) + 1)*INT8_MAX
	 * -> A*(A - (INT8_MAX + 1)) = 0
	 * thus A = INT8_MAX + 1
	 *
	 * => In practice always set A = INT8_MAX + 1
	*/
	const float gamma = -logf((INT8_MAX + 1) - 1)
			/ ((CHANNEL_CONTROLLER_LOOKUP_TABLE_LENGTH - 1) - CHANNEL_CONTROLLER_LOOKUP_TABLE_LENGTH/2);
	for(int16_t i = 0; i < CHANNEL_CONTROLLER_LOOKUP_TABLE_LENGTH; i++){
		float exp_x = expf(-gamma * (i - CHANNEL_CONTROLLER_LOOKUP_TABLE_LENGTH/2));
		s_fermi_decline_table[i] = (int8_t)((INT8_MAX + 1) * 1.0f/(exp_x + 1.0f) + 0.5);
	}

	for(int16_t i = 0; i < CHANNEL_CONTROLLER_LOOKUP_TABLE_LENGTH; i++){
		s_fermi_growth_table[i] = s_fermi_decline_table[(CHANNEL_CONTROLLER_LOOKUP_TABLE_LENGTH - 1) - i];
	}

}

/**********************************************************************************/
void initialize_channel_controllers(void)
{
	for(int16_t i = 0; i < CHANNEL_CONTROLLER_LOOKUP_TABLE_LENGTH; i++){
		s_vibrato_lookup_table[i]
				= (int8_t)(INT8_MAX * sinf( 2.0f * (float)M_PI * i / (float)CHANNEL_CONTROLLER_LOOKUP_TABLE_LENGTH));
	}
	for(int16_t i = 0; i < CHANNEL_CONTROLLER_LOOKUP_TABLE_LENGTH; i++){
		s_tremolo_lookup_table[i]
				= (uint8_t)((INT8_MAX * sinf( 2.0f * (float)M_PI * i / (float)CHANNEL_CONTROLLER_LOOKUP_TABLE_LENGTH))
							+ INT8_MAX);
	}
	for(int16_t i = 0; i < CHANNEL_CONTROLLER_LOOKUP_TABLE_LENGTH; i++){
		s_phaser_low_frequency_oscillation_lookup_table[i]
				= (uint8_t)((INT8_MAX * sinf( 2.0f * (float)M_PI * i / (float)CHANNEL_CONTROLLER_LOOKUP_TABLE_LENGTH))
							+ INT8_MAX);
	}
	initialize_envelope_tables();

	for(int8_t channel_index = 0; channel_index < MIDI_MAX_CHANNEL_NUMBER; channel_index++){
		if(MIDI_PERCUSSION_CHANNEL == channel_index){
			continue;
		}
		channel_controller_t * const p_channel_controller = &s_channel_controllers[channel_index];
#define DEFAULT_VIBRATO_DEPTH_IN_SEMITONES			(1)
#define DEFAULT_VIBRATO_RATE_IN_HZ					(4)
		p_channel_controller->vibrato_depth_in_semitones = DEFAULT_VIBRATO_DEPTH_IN_SEMITONES;
		p_channel_controller->p_vibrato_phase_table = &s_vibrato_lookup_table[0];
		p_channel_controller->vibrato_same_index_number
				= (uint16_t)(get_sampling_rate()/CHANNEL_CONTROLLER_LOOKUP_TABLE_LENGTH/(float)DEFAULT_VIBRATO_RATE_IN_HZ);
#define DEFAULT_TREMOLO_RATE_IN_HZ					(6)
		p_channel_controller->p_tremolo_lookup_table = &s_tremolo_lookup_table[0];
		p_channel_controller->tremolo_same_index_number
				= (uint16_t)(get_sampling_rate()/CHANNEL_CONTROLLER_LOOKUP_TABLE_LENGTH/(float)DEFAULT_TREMOLO_RATE_IN_HZ);
#define DEFAULT_PHASER_RATE_IN_HZ					(1)
		p_channel_controller->p_phaser_low_frequency_oscillation_lookup_table
				= &s_phaser_low_frequency_oscillation_lookup_table[0];
		p_channel_controller->phaser_same_index_number
				= (uint16_t)(get_sampling_rate()/CHANNEL_CONTROLLER_LOOKUP_TABLE_LENGTH/(float)DEFAULT_PHASER_RATE_IN_HZ);
	}
	reset_all_channels_to_defaults(false);
}

/**********************************************************************************/

percussion_t s_percussion[MIDI_PERCUSSION_KEY_MAP_MAX - MIDI_PERCUSSION_KEY_MAP_MIN + 1];

percussion_t const * get_percussion_pointer_from_key(int8_t const percussion_key)
{
	if(false == (MIDI_PERCUSSION_KEY_MAP_MIN <= percussion_key && MIDI_PERCUSSION_KEY_MAP_MAX >= percussion_key)){
		return NULL;
	}
	return &s_percussion[percussion_key - MIDI_PERCUSSION_KEY_MAP_MIN];
}

/**********************************************************************************/

static void reset_percussion_timbre_from_index(int8_t const percussion_key)
{
	if(false == (MIDI_PERCUSSION_KEY_MAP_MIN <= percussion_key && MIDI_PERCUSSION_KEY_MAP_MAX >= percussion_key)){
		CHIPTUNE_PRINTF(cDeveloping, "percussion = %d, out of range\r\n", percussion_key);
		return;
	}

	float start_frequency = 0.0;
	float end_frequency = 0.0;
	float total_druation_time_in_second = 0.0;
	float waveform_duration_time_in_second[MAX_PERCUSSION_WAVEFORM_SEGMENT_NUMBER - 1] = {0.0};

	percussion_t * const p_percussion = (percussion_t*)get_percussion_pointer_from_key(percussion_key);
	p_percussion->p_phase_sweep_table = s_linear_decline_table;
	p_percussion->p_amplitude_envelope_table = s_exponential_decline_table;
	p_percussion->is_implemented = false;

	//http://kometbomb.net/2011/10/11/chiptune-drums/
	int last_waveform_segment_index = 0;
	switch(percussion_key){
	case AcousticBassDrum:
	case BassDrum1:
		start_frequency = 80;
		end_frequency = 50;
		total_druation_time_in_second = 1.2f;
		p_percussion->waveform[last_waveform_segment_index] = WaveformNoise;
		waveform_duration_time_in_second[last_waveform_segment_index] = 0.04f; last_waveform_segment_index += 1;
		p_percussion->waveform[last_waveform_segment_index] = WaveformTriangle;
		waveform_duration_time_in_second[last_waveform_segment_index] = 0.3f; last_waveform_segment_index += 1;
		p_percussion->waveform[last_waveform_segment_index] = WaveformNoise;
		waveform_duration_time_in_second[last_waveform_segment_index] = 0.05f; last_waveform_segment_index += 1;
		p_percussion->waveform[last_waveform_segment_index] = WaveformSquare;
		p_percussion->is_implemented = true;
		break;
	case SideStick:
		start_frequency = 1250;
		end_frequency = 620;
		total_druation_time_in_second = 0.06f;
		p_percussion->waveform[last_waveform_segment_index] = WaveformNoise;
		waveform_duration_time_in_second[last_waveform_segment_index] = 0.003f; last_waveform_segment_index += 1;
		p_percussion->waveform[last_waveform_segment_index] = WaveformTriangle;
		waveform_duration_time_in_second[last_waveform_segment_index] = 0.010f; last_waveform_segment_index += 1;
		p_percussion->waveform[last_waveform_segment_index] = WaveformNoise;
		p_percussion->is_implemented = true;
		break;
	case AcousticSnare:
	case ElectricSnare:
		start_frequency = 180;
		end_frequency = 165;
		total_druation_time_in_second = 0.35f;
		p_percussion->waveform[last_waveform_segment_index] = WaveformNoise;
		waveform_duration_time_in_second[last_waveform_segment_index] = 0.015f; last_waveform_segment_index += 1;
		p_percussion->waveform[last_waveform_segment_index] = WaveformTriangle;
		waveform_duration_time_in_second[last_waveform_segment_index] = 0.15f; last_waveform_segment_index += 1;
		p_percussion->waveform[last_waveform_segment_index] = WaveformNoise;
		p_percussion->is_implemented = true;
		break;
	case HandClap: /*looser snare*/
		start_frequency = 170;
		end_frequency = 150;
		total_druation_time_in_second = 0.45f;
		p_percussion->waveform[last_waveform_segment_index] = WaveformNoise;
		waveform_duration_time_in_second[last_waveform_segment_index] = 0.02f; last_waveform_segment_index += 1;
		p_percussion->waveform[last_waveform_segment_index] = WaveformTriangle;
		waveform_duration_time_in_second[last_waveform_segment_index] = 0.12f; last_waveform_segment_index += 1;
		p_percussion->waveform[last_waveform_segment_index] = WaveformNoise;
		p_percussion->is_implemented = true;
		break;
	case LowFloorTom:
		start_frequency = 150;
		end_frequency = 130;
		total_druation_time_in_second = 0.55f;
		p_percussion->waveform[last_waveform_segment_index] = WaveformNoise;
		waveform_duration_time_in_second[last_waveform_segment_index] = 0.02f; last_waveform_segment_index += 1;
		p_percussion->waveform[last_waveform_segment_index] = WaveformTriangle;
		waveform_duration_time_in_second[last_waveform_segment_index] = 0.28f; last_waveform_segment_index += 1;
		p_percussion->waveform[last_waveform_segment_index] = WaveformNoise;
		p_percussion->is_implemented = true;
		break;
	case ClosedHiHat:
		start_frequency = 6800;
		end_frequency = 6700;
		total_druation_time_in_second = 0.25f;
		p_percussion->waveform[last_waveform_segment_index] = WaveformNoise;
		waveform_duration_time_in_second[last_waveform_segment_index] = 0.015f; last_waveform_segment_index += 1;
		p_percussion->waveform[last_waveform_segment_index] = WaveformTriangle;
		waveform_duration_time_in_second[last_waveform_segment_index] = 0.025f; last_waveform_segment_index += 1;
		p_percussion->waveform[last_waveform_segment_index] = WaveformNoise;
		p_percussion->is_implemented = true;
		break;
	case HighFloorTom:
		start_frequency = 170;
		end_frequency = 160;
		total_druation_time_in_second = 0.5f;
		p_percussion->waveform[last_waveform_segment_index] = WaveformNoise;
		waveform_duration_time_in_second[last_waveform_segment_index] = 0.02f; last_waveform_segment_index += 1;
		p_percussion->waveform[last_waveform_segment_index] = WaveformTriangle;
		waveform_duration_time_in_second[last_waveform_segment_index] = 0.25f; last_waveform_segment_index += 1;
		p_percussion->waveform[last_waveform_segment_index] = WaveformNoise;
		p_percussion->is_implemented = true;
		break;
	case PedalHiHat:
		start_frequency = 6400;
		end_frequency = 6300;
		total_druation_time_in_second = 0.16f;
		p_percussion->waveform[last_waveform_segment_index] = WaveformNoise;
		waveform_duration_time_in_second[last_waveform_segment_index] = 0.008f; last_waveform_segment_index += 1;
		p_percussion->waveform[last_waveform_segment_index] = WaveformTriangle;
		waveform_duration_time_in_second[last_waveform_segment_index] = 0.03f; last_waveform_segment_index += 1;
		p_percussion->waveform[last_waveform_segment_index] = WaveformNoise;
		p_percussion->is_implemented = true;
		break;
	case LowTom:
		start_frequency = 185;
		end_frequency = 170;
		total_druation_time_in_second = 0.4f;
		p_percussion->waveform[last_waveform_segment_index] = WaveformNoise;
		waveform_duration_time_in_second[last_waveform_segment_index] = 0.02f; last_waveform_segment_index += 1;
		p_percussion->waveform[last_waveform_segment_index] = WaveformTriangle;
		waveform_duration_time_in_second[last_waveform_segment_index] = 0.20f; last_waveform_segment_index += 1;
		p_percussion->waveform[last_waveform_segment_index] = WaveformNoise;
		p_percussion->is_implemented = true;
		break;
	case OpenHiHat:
		start_frequency = 7300;
		end_frequency = 7100;
		total_druation_time_in_second = 0.3f;
		p_percussion->waveform[last_waveform_segment_index] = WaveformNoise;
		waveform_duration_time_in_second[last_waveform_segment_index] = 0.02f; last_waveform_segment_index += 1;
		p_percussion->waveform[last_waveform_segment_index] = WaveformTriangle;
		waveform_duration_time_in_second[last_waveform_segment_index] = 0.012f; last_waveform_segment_index += 1;
		p_percussion->waveform[last_waveform_segment_index] = WaveformNoise;
		p_percussion->is_implemented = true;
		break;
	case LowMidTom:
		start_frequency = 205;
		end_frequency = 195;
		total_druation_time_in_second = 0.40f;
		p_percussion->waveform[last_waveform_segment_index] = WaveformNoise;
		waveform_duration_time_in_second[last_waveform_segment_index] = 0.02f; last_waveform_segment_index += 1;
		p_percussion->waveform[last_waveform_segment_index] = WaveformTriangle;
		waveform_duration_time_in_second[last_waveform_segment_index] = 0.18f; last_waveform_segment_index += 1;
		p_percussion->waveform[last_waveform_segment_index] = WaveformNoise;
		p_percussion->is_implemented = true;
		break;
	case HighMidTom:
		start_frequency = 225;
		end_frequency = 210;
		total_druation_time_in_second = 0.35f;
		p_percussion->waveform[last_waveform_segment_index] = WaveformNoise;
		waveform_duration_time_in_second[last_waveform_segment_index] = 0.02f; last_waveform_segment_index += 1;
		p_percussion->waveform[last_waveform_segment_index] = WaveformTriangle;
		waveform_duration_time_in_second[last_waveform_segment_index] = 0.15f; last_waveform_segment_index += 1;
		p_percussion->waveform[last_waveform_segment_index] = WaveformNoise;
		p_percussion->is_implemented = true;
		break;
	case CrashCymbal1:
	case CrashCymbal2:
		start_frequency = 8400;
		end_frequency = 8200;
		total_druation_time_in_second = 0.8f;
		p_percussion->waveform[last_waveform_segment_index] = WaveformNoise;
		waveform_duration_time_in_second[last_waveform_segment_index] = 0.02f; last_waveform_segment_index += 1;
		p_percussion->waveform[last_waveform_segment_index] = WaveformTriangle;
		waveform_duration_time_in_second[last_waveform_segment_index] = 0.30f; last_waveform_segment_index += 1;
		p_percussion->waveform[last_waveform_segment_index] = WaveformNoise;
		p_percussion->is_implemented = true;
		break;
	case HighTom:
		start_frequency = 245;
		end_frequency = 225;
		total_druation_time_in_second = 0.3f;
		p_percussion->waveform[last_waveform_segment_index] = WaveformNoise;
		waveform_duration_time_in_second[last_waveform_segment_index] = 0.02f; last_waveform_segment_index += 1;
		p_percussion->waveform[last_waveform_segment_index] = WaveformTriangle;
		waveform_duration_time_in_second[last_waveform_segment_index] = 0.15f; last_waveform_segment_index += 1;
		p_percussion->waveform[last_waveform_segment_index] = WaveformNoise;
		p_percussion->is_implemented = true;
		break;
	case RideCymbal1:
	case RideCymbal2:
		start_frequency = 8000;
		end_frequency = 7800;
		total_druation_time_in_second = 1.2f;
		p_percussion->waveform[last_waveform_segment_index] = WaveformNoise;
		waveform_duration_time_in_second[last_waveform_segment_index] = 0.02f; last_waveform_segment_index += 1;
		p_percussion->waveform[last_waveform_segment_index] = WaveformTriangle;
		waveform_duration_time_in_second[last_waveform_segment_index] = 0.33f; last_waveform_segment_index += 1;
		p_percussion->waveform[last_waveform_segment_index] = WaveformNoise;
		p_percussion->is_implemented = true;
		break;
	case ChineseCymbal:
		start_frequency = 7500;
		end_frequency = 7300;
		total_druation_time_in_second = 1.0f;
		p_percussion->waveform[last_waveform_segment_index] = WaveformNoise;
		waveform_duration_time_in_second[last_waveform_segment_index] = 0.02f; last_waveform_segment_index += 1;
		p_percussion->waveform[last_waveform_segment_index] = WaveformTriangle;
		waveform_duration_time_in_second[last_waveform_segment_index] = 0.40f; last_waveform_segment_index += 1;
		p_percussion->waveform[last_waveform_segment_index] = WaveformNoise;
		p_percussion->is_implemented = true;
		break;
	case RideBell:
		start_frequency = 8300;
		end_frequency = 8400;
		total_druation_time_in_second = 0.65f;
		p_percussion->p_phase_sweep_table = s_exponential_growth_table;
		p_percussion->waveform[last_waveform_segment_index] = WaveformNoise;
		waveform_duration_time_in_second[last_waveform_segment_index] = 0.01f; last_waveform_segment_index += 1;
		p_percussion->waveform[last_waveform_segment_index] = WaveformTriangle;
		waveform_duration_time_in_second[last_waveform_segment_index] = 0.35f; last_waveform_segment_index += 1;
		p_percussion->waveform[last_waveform_segment_index] = WaveformNoise;
		p_percussion->is_implemented = true;
		break;
	case Tambourine:
		start_frequency = 7000;
		end_frequency = 6850;
		total_druation_time_in_second = 0.25f;
		p_percussion->p_amplitude_envelope_table = s_linear_decline_table;
		p_percussion->waveform[last_waveform_segment_index] = WaveformNoise;
		waveform_duration_time_in_second[last_waveform_segment_index] = 0.05f; last_waveform_segment_index += 1;
		p_percussion->waveform[last_waveform_segment_index] = WaveformTriangle;
		waveform_duration_time_in_second[last_waveform_segment_index] = 0.10f; last_waveform_segment_index += 1;
		p_percussion->waveform[last_waveform_segment_index] = WaveformNoise;
		p_percussion->is_implemented = true;
		break;
	case SplashCymbal:
		start_frequency = 8600;
		end_frequency = 8500;
		total_druation_time_in_second = 0.5f;
		p_percussion->waveform[last_waveform_segment_index] = WaveformNoise;
		waveform_duration_time_in_second[last_waveform_segment_index] = 0.02f; last_waveform_segment_index += 1;
		p_percussion->waveform[last_waveform_segment_index] = WaveformTriangle;
		waveform_duration_time_in_second[last_waveform_segment_index] = 0.23f; last_waveform_segment_index += 1;
		p_percussion->waveform[last_waveform_segment_index] = WaveformNoise;
		p_percussion->is_implemented = true;
		break;
	case Cowbell:
		start_frequency = 700;
		end_frequency = 705;
		total_druation_time_in_second = 0.25f;
		p_percussion->p_phase_sweep_table = s_exponential_growth_table;
		p_percussion->waveform[last_waveform_segment_index] = WaveformNoise;
		waveform_duration_time_in_second[last_waveform_segment_index] = 0.01f; last_waveform_segment_index += 1;
		p_percussion->waveform[last_waveform_segment_index] = WaveformTriangle;
		waveform_duration_time_in_second[last_waveform_segment_index] = 0.22f; last_waveform_segment_index += 1;
		p_percussion->waveform[last_waveform_segment_index] = WaveformNoise;
		p_percussion->is_implemented = true;
		break;
	case Vibraslap:
		start_frequency = 200;
		end_frequency   = 100;
		total_druation_time_in_second = 1.40f;
		//p_percussion->p_amplitude_envelope_table = s_linear_decline_table;
		p_percussion->p_amplitude_envelope_table = s_fermi_decline_table;
		p_percussion->p_phase_sweep_table = s_exponential_growth_table;
		p_percussion->waveform[last_waveform_segment_index] = WaveformNoise;
		waveform_duration_time_in_second[last_waveform_segment_index] = 0.015f; last_waveform_segment_index += 1;
		p_percussion->waveform[last_waveform_segment_index] = WaveformSquare;
		waveform_duration_time_in_second[last_waveform_segment_index] = 0.90f; last_waveform_segment_index += 1;
		p_percussion->waveform[last_waveform_segment_index] = WaveformNoise; p_percussion->is_implemented = true;
		break;
	case HighBongo:
		start_frequency = 260;
		end_frequency   = 340;
		p_percussion->p_phase_sweep_table = s_fermi_decline_table;
		total_druation_time_in_second = 0.10f;
		p_percussion->waveform[last_waveform_segment_index] = WaveformNoise;
		waveform_duration_time_in_second[last_waveform_segment_index] = 0.004f;
		last_waveform_segment_index += 1;
		p_percussion->waveform[last_waveform_segment_index] = WaveformTriangle;
		p_percussion->is_implemented = true;
		break;
	case LowBongo:
		start_frequency = 180;
		end_frequency = 250;
		p_percussion->p_phase_sweep_table = s_fermi_decline_table;
		total_druation_time_in_second = 0.12f;
		p_percussion->waveform[last_waveform_segment_index] = WaveformNoise;
		waveform_duration_time_in_second[last_waveform_segment_index] = 0.005f; last_waveform_segment_index += 1;
		p_percussion->waveform[last_waveform_segment_index] = WaveformTriangle;
		p_percussion->is_implemented = true;
		break;
	case MuteHighConga:
		start_frequency = 230;
		end_frequency   = 220;
		total_druation_time_in_second = 0.25f;
		p_percussion->waveform[last_waveform_segment_index] = WaveformNoise;
		waveform_duration_time_in_second[last_waveform_segment_index] = 0.003f;
		last_waveform_segment_index += 1;
		p_percussion->waveform[last_waveform_segment_index] = WaveformTriangle;
		waveform_duration_time_in_second[last_waveform_segment_index] = 0.14f;
		last_waveform_segment_index += 1;
		p_percussion->waveform[last_waveform_segment_index] = WaveformNoise;
		p_percussion->is_implemented = true;
		break;
	case OpenHighConga:
		start_frequency = 230;
		end_frequency = 220;
		total_druation_time_in_second = 0.7f;
		p_percussion->waveform[last_waveform_segment_index] = WaveformNoise;
		waveform_duration_time_in_second[last_waveform_segment_index] = 0.008f; last_waveform_segment_index += 1;
		p_percussion->waveform[last_waveform_segment_index] = WaveformTriangle;
		waveform_duration_time_in_second[last_waveform_segment_index] = 0.45f; last_waveform_segment_index += 1;
		p_percussion->waveform[last_waveform_segment_index] = WaveformNoise;
		p_percussion->is_implemented = true;
		break;
	case LowConga:
		start_frequency = 180;
		end_frequency   = 165;
		total_druation_time_in_second = 0.8f;
		p_percussion->waveform[last_waveform_segment_index] = WaveformNoise;
		waveform_duration_time_in_second[last_waveform_segment_index] = 0.010f;
		last_waveform_segment_index += 1;
		p_percussion->waveform[last_waveform_segment_index] = WaveformTriangle;
		waveform_duration_time_in_second[last_waveform_segment_index] = 0.50f;
		last_waveform_segment_index += 1;
		p_percussion->waveform[last_waveform_segment_index] = WaveformNoise;
		p_percussion->is_implemented = true;
		break;
	case Cabasa:
		total_druation_time_in_second = 0.07f;
		p_percussion->p_amplitude_envelope_table = s_linear_decline_table;
		p_percussion->waveform[last_waveform_segment_index] = WaveformNoise;
		p_percussion->is_implemented = true;
		break;
	case Maracas:
		total_druation_time_in_second = 0.03f;
		p_percussion->waveform[last_waveform_segment_index] = WaveformNoise;
		p_percussion->is_implemented = true;
		break;
	case Claves:
		/*
		total_druation_time_in_second = 0.035f;
		start_frequency = 3000;
		end_frequency   = 2600;
		p_percussion->waveform[last_waveform_segment_index] = WaveformTriangle;
		waveform_duration_time_in_second[last_waveform_segment_index] = 0.018f;
		last_waveform_segment_index += 1;
		p_percussion->waveform[last_waveform_segment_index] = WaveformNoise;
		p_percussion->is_implemented = true;
		*/
		total_druation_time_in_second = 0.040f;
		start_frequency = 2400;
		end_frequency   = 2000;
		p_percussion->waveform[last_waveform_segment_index] = WaveformTriangle;
		waveform_duration_time_in_second[last_waveform_segment_index] = 0.020f; last_waveform_segment_index += 1;
		p_percussion->waveform[last_waveform_segment_index] = WaveformNoise;
		p_percussion->is_implemented = true;
		break;
	case HighWoodBlock:
		/*
		total_druation_time_in_second = 0.035f;
		start_frequency = 2600;
		end_frequency   = 2200;
		p_percussion->waveform[last_waveform_segment_index] = WaveformTriangle;
		waveform_duration_time_in_second[last_waveform_segment_index] = 0.015f; last_waveform_segment_index += 1;
		p_percussion->waveform[last_waveform_segment_index] = WaveformNoise;
		p_percussion->is_implemented = true;
		*/
		total_druation_time_in_second = 0.05f;
		start_frequency = 1000;
		end_frequency   = 930;
		p_percussion->waveform[last_waveform_segment_index] = WaveformTriangle;
		waveform_duration_time_in_second[last_waveform_segment_index] = 0.035f; last_waveform_segment_index += 1;
		p_percussion->waveform[last_waveform_segment_index] = WaveformNoise;
		p_percussion->is_implemented = true;
		break;
	case LowWoodBlock:
		/*
		total_druation_time_in_second = 0.045f;
		start_frequency = 1600;
		end_frequency   = 1200;
		p_percussion->waveform[last_waveform_segment_index] = WaveformTriangle;
		waveform_duration_time_in_second[last_waveform_segment_index] = 0.02f; last_waveform_segment_index += 1;

		p_percussion->waveform[last_waveform_segment_index] = WaveformNoise;
		p_percussion->is_implemented = true;
		break;
		*/
		total_druation_time_in_second = 0.06f;
		start_frequency = 700;
		end_frequency   = 650;
		p_percussion->waveform[last_waveform_segment_index] = WaveformTriangle;
		waveform_duration_time_in_second[last_waveform_segment_index] = 0.038f; last_waveform_segment_index += 1;
		p_percussion->waveform[last_waveform_segment_index] = WaveformNoise;
		p_percussion->is_implemented = true;
		break;
	case MuteTriangle:
		start_frequency = 3800;
		end_frequency = 4000;
		total_druation_time_in_second = 0.2f;
		p_percussion->p_phase_sweep_table = s_fermi_decline_table;
		p_percussion->waveform[last_waveform_segment_index] = WaveformTriangle;
		waveform_duration_time_in_second[last_waveform_segment_index] = 0.1f; last_waveform_segment_index += 1;
		p_percussion->waveform[last_waveform_segment_index] = WaveformNoise;
		p_percussion->is_implemented = true;
		break;
	case OpenTriangle:
		start_frequency = 3800;
		end_frequency = 4000;
		total_druation_time_in_second = 0.7f;
		p_percussion->p_phase_sweep_table = s_fermi_decline_table;
		p_percussion->waveform[last_waveform_segment_index] = WaveformNoise;
		waveform_duration_time_in_second[last_waveform_segment_index] = 0.001f; last_waveform_segment_index += 1;
		p_percussion->waveform[last_waveform_segment_index] = WaveformTriangle;
		p_percussion->is_implemented = true;
		break;
	/*GM2*/
	case Slap:
		start_frequency = 600;
		end_frequency   = 580;
		total_druation_time_in_second = 0.04f;
		p_percussion->p_phase_sweep_table = s_exponential_decline_table;
		p_percussion->p_amplitude_envelope_table = s_linear_decline_table;
		p_percussion->waveform[last_waveform_segment_index] = WaveformNoise;
		waveform_duration_time_in_second[last_waveform_segment_index] = 0.004f; last_waveform_segment_index += 1;
		p_percussion->waveform[last_waveform_segment_index] = WaveformTriangle;
		waveform_duration_time_in_second[last_waveform_segment_index] = 0.03f; last_waveform_segment_index += 1;
		p_percussion->waveform[last_waveform_segment_index] = WaveformNoise;
		p_percussion->is_implemented = true;
		break;
	case ScratchPull:
		start_frequency = 300;
		end_frequency   = 500;
		total_druation_time_in_second = 0.20f;
		p_percussion->p_phase_sweep_table = s_linear_growth_table;
		p_percussion->waveform[last_waveform_segment_index] = WaveformNoise;
		waveform_duration_time_in_second[last_waveform_segment_index] = 0.04f; last_waveform_segment_index += 1;
		p_percussion->waveform[last_waveform_segment_index] = WaveformTriangle;
		waveform_duration_time_in_second[last_waveform_segment_index] = 0.06f; last_waveform_segment_index += 1;
		p_percussion->waveform[last_waveform_segment_index] = WaveformNoise;
		waveform_duration_time_in_second[last_waveform_segment_index] = 0.04f; last_waveform_segment_index += 1;
		p_percussion->waveform[last_waveform_segment_index] = WaveformTriangle;
		p_percussion->is_implemented = true;
		break;
	case Sticks:
		start_frequency = 2600;
		end_frequency = 2450;
		total_druation_time_in_second = 0.040f;
		p_percussion->waveform[last_waveform_segment_index] = WaveformTriangle;
		waveform_duration_time_in_second[last_waveform_segment_index] = 0.020f; last_waveform_segment_index += 1;
		p_percussion->waveform[last_waveform_segment_index] = WaveformNoise;
		p_percussion->is_implemented = true;
		break;
	case MetronomeClick:
		start_frequency = 1000;
		end_frequency = 950;
		total_druation_time_in_second = 0.07f;
		p_percussion->waveform[last_waveform_segment_index] = WaveformNoise;
		waveform_duration_time_in_second[last_waveform_segment_index] = 0.01f; last_waveform_segment_index += 1;
		p_percussion->waveform[last_waveform_segment_index] = WaveformTriangle;
		waveform_duration_time_in_second[last_waveform_segment_index] = 0.04f; last_waveform_segment_index += 1;
		p_percussion->waveform[last_waveform_segment_index] = WaveformNoise;
		p_percussion->is_implemented = true;
		break;
	case MetronomeBell:
		start_frequency = 7200;
		end_frequency = 7150;
		total_druation_time_in_second = 0.80f;
		p_percussion->p_phase_sweep_table = s_gaussian_decline_table;
		p_percussion->waveform[last_waveform_segment_index] = WaveformNoise;
		waveform_duration_time_in_second[last_waveform_segment_index] = 0.015f; last_waveform_segment_index += 1;
		p_percussion->waveform[last_waveform_segment_index] = WaveformTriangle;
		waveform_duration_time_in_second[last_waveform_segment_index] = 0.60f; last_waveform_segment_index += 1;
		p_percussion->waveform[last_waveform_segment_index] = WaveformNoise;
		p_percussion->is_implemented = true;
		break;
	case Shaker:
		total_druation_time_in_second = 0.06f;
		p_percussion->p_amplitude_envelope_table = s_fermi_decline_table;
		p_percussion->waveform[last_waveform_segment_index] = WaveformNoise;
		p_percussion->is_implemented = true;
		break;
	case JingleBell:
		start_frequency = 5400;
		end_frequency   = 5500;
		total_druation_time_in_second = 0.30f;
		p_percussion->p_phase_sweep_table = s_exponential_growth_table;
		p_percussion->waveform[last_waveform_segment_index] = WaveformNoise;
		waveform_duration_time_in_second[last_waveform_segment_index] = 0.01f;
		last_waveform_segment_index += 1;
		p_percussion->waveform[last_waveform_segment_index] = WaveformTriangle;
		waveform_duration_time_in_second[last_waveform_segment_index] = 0.18f;
		last_waveform_segment_index += 1;
		p_percussion->waveform[last_waveform_segment_index] = WaveformNoise;
		p_percussion->is_implemented = true;
		break;
	case Belltree:
		start_frequency = 5000;
		end_frequency	= 6200;
		total_druation_time_in_second = 0.8f;
		p_percussion->p_phase_sweep_table = s_exponential_growth_table;
		p_percussion->p_amplitude_envelope_table = s_gaussian_decline_table;
		p_percussion->waveform[last_waveform_segment_index] = WaveformNoise;
		waveform_duration_time_in_second[last_waveform_segment_index] = 0.02f;
		last_waveform_segment_index += 1;
		p_percussion->waveform[last_waveform_segment_index] = WaveformTriangle;
		waveform_duration_time_in_second[last_waveform_segment_index] = 0.60f; last_waveform_segment_index += 1;
		p_percussion->waveform[last_waveform_segment_index] = WaveformNoise;
		p_percussion->is_implemented = true;
		break;
	case Castanets:
		start_frequency = 2600;
		end_frequency = 2200;
		total_druation_time_in_second = 0.045f;
		p_percussion->waveform[last_waveform_segment_index] = WaveformNoise;
		waveform_duration_time_in_second[last_waveform_segment_index] = 0.007f;
		last_waveform_segment_index += 1;
		p_percussion->waveform[last_waveform_segment_index] = WaveformTriangle;
		waveform_duration_time_in_second[last_waveform_segment_index] = 0.03f; last_waveform_segment_index += 1;
		p_percussion->waveform[last_waveform_segment_index] = WaveformNoise;
		p_percussion->is_implemented = true;
		break;
	case MuteSurdo:
		start_frequency = 130;
		end_frequency   = 110;
		total_druation_time_in_second = 0.20f;
		p_percussion->waveform[last_waveform_segment_index] = WaveformNoise;
		waveform_duration_time_in_second[last_waveform_segment_index] = 0.005f; last_waveform_segment_index += 1;
		p_percussion->waveform[last_waveform_segment_index] = WaveformTriangle;
		p_percussion->is_implemented = true;
		break;
	case OpenSurdo:
		start_frequency = 130;
		end_frequency   = 110;
		total_druation_time_in_second = 0.55f;
		p_percussion->waveform[last_waveform_segment_index] = WaveformNoise;
		waveform_duration_time_in_second[last_waveform_segment_index] = 0.015f; last_waveform_segment_index += 1;
		p_percussion->waveform[last_waveform_segment_index] = WaveformTriangle;
		waveform_duration_time_in_second[last_waveform_segment_index] = 0.40f; last_waveform_segment_index += 1;
		p_percussion->waveform[last_waveform_segment_index] = WaveformNoise;
		p_percussion->is_implemented = true;
		break;
	case HighQ:
	case ScratchPush:
	case SquareClick:
	case HighTimbale:
	case LowTimbale:
	case HighAgogo:
	case LowAgogo:
	case ShortWhistle:
	case LongWhistle:
	case ShortGuiro:
	case LongGuiro:
	case MuteCuica:
	case OpenCuica:
	default:
		//CHIPTUNE_PRINTF(cMidiNote, "percussion note = %d NOT IMPLEMENT YET\r\n", index);
		start_frequency = 150;
		end_frequency = 120;
		total_druation_time_in_second = 0.3f;
		p_percussion->waveform[last_waveform_segment_index] = WaveformNoise;
		waveform_duration_time_in_second[last_waveform_segment_index] = 0.02f; last_waveform_segment_index += 1;
		p_percussion->waveform[last_waveform_segment_index] = WaveformTriangle;
		waveform_duration_time_in_second[last_waveform_segment_index] = 0.15f; last_waveform_segment_index += 1;
		p_percussion->waveform[last_waveform_segment_index] = WaveformNoise;
		break;
	}
	if(MAX_PERCUSSION_WAVEFORM_SEGMENT_NUMBER - 1 < last_waveform_segment_index){
		CHIPTUNE_PRINTF(cDeveloping, "ERROR :: last_waveform_segment_index = %d >"
									 " MAX_PERCUSSION_WAVEFORM_SEGMENT_NUMBER - 1 in %s",
						last_waveform_segment_index, __func__);
		last_waveform_segment_index = MAX_PERCUSSION_WAVEFORM_SEGMENT_NUMBER - 1;
	}

	p_percussion->base_phase_increment = (uint16_t)((UINT16_MAX + 1) * start_frequency / get_sampling_rate());
	p_percussion->max_phase_sweep_delta =
			(int16_t)((UINT16_MAX + 1) * end_frequency / get_sampling_rate()) - p_percussion->base_phase_increment;

	float remain_duration_time_in_second = total_druation_time_in_second;
	for(int i = 0; i < last_waveform_segment_index; i++){
		p_percussion->waveform_segment_duration_sample_number[i]
				= (uint32_t)(waveform_duration_time_in_second[i] * get_sampling_rate() + 0.5f);
		remain_duration_time_in_second -= waveform_duration_time_in_second[i];
	}
	if(remain_duration_time_in_second < 0.0){
		CHIPTUNE_PRINTF(cDeveloping, "ERROR :: remain_duration_time_in_second < 0.0 in %s",
						__func__);
		remain_duration_time_in_second = 0.0;
	}
	p_percussion->waveform_segment_duration_sample_number[last_waveform_segment_index]
			= (uint32_t)(remain_duration_time_in_second * get_sampling_rate() + 0.5);

	p_percussion->envelope_same_index_number =
			(uint32_t)((total_druation_time_in_second * get_sampling_rate())/(CHANNEL_CONTROLLER_LOOKUP_TABLE_LENGTH) + 0.5);
}
