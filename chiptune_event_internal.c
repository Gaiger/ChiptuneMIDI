// NOLINTBEGIN(clang-analyzer-security.insecureAPI.DeprecatedOrUnsafeBufferHandling)
#include <stdio.h>
#include  <string.h>

#include "chiptune_common_internal.h"
#include "chiptune_printf_internal.h"
#include "chiptune_channel_controller_internal.h"
#include "chiptune_oscillator_internal.h"
#include "chiptune_envelope_internal.h"

#include "chiptune_event_internal.h"

#if (EVENT_POOL_CAPACITY > INT16_MAX)
	#error EVENT_POOL_CAPACITY must not exceed INT16_MAX
#endif

#ifndef _USE_STATIC_RESOURCE_ALLOCATION
	#if (MAX_EVENT_CAPACITY > INT16_MAX)
		#error MAX_EVENT_CAPACITY must not exceed INT16_MAX
	#endif
#endif

#ifdef _DEBUG
#define _ENABLE_CHECK_EVENT_LIST
#endif

/**********************************************************************************/
/**********************************************************************************/

enum // EventType private extensions
{
	EventTypeUnqueued = -1,
	EventTypeDiscard = EventTypeMax + 1,
};

typedef struct _event
{
	int8_t	type;
	uint8_t : 8;
	int16_t oscillator_index;
	uint32_t triggering_tick;
	int16_t next_event_index;
} event_t;

#ifndef EVENT_POOL_CAPACITY
	#define EVENT_POOL_CAPACITY						(1024)
#endif

typedef struct _event_pool
{
	event_t events[EVENT_POOL_CAPACITY];
} event_pool_t;

#ifdef _USE_STATIC_RESOURCE_ALLOCATION
static event_pool_t		s_event_pool;

static event_pool_t *	const s_event_pool_pointer_table[1] = {&s_event_pool};
static int16_t const	s_number_of_event_pool = 1;
#else
#ifndef MAX_EVENT_CAPACITY
	#define MAX_EVENT_CAPACITY						(INT16_MAX)
#endif
static event_pool_t *	s_event_pool_pointer_table[(MAX_EVENT_CAPACITY + EVENT_POOL_CAPACITY - 1)
												   / EVENT_POOL_CAPACITY] = {NULL};
static int16_t			s_number_of_event_pool = 0;
#endif

#define NO_EVENT									(-1)
int16_t s_queued_event_number = 0;
int16_t s_queued_event_head_index = NO_EVENT;

/**********************************************************************************/

static inline int16_t const get_event_capacity()
{
	return s_number_of_event_pool * EVENT_POOL_CAPACITY;
}

/**********************************************************************************/

static event_t * const get_event_pointer_from_index(int16_t const event_index)
{
	return &s_event_pool_pointer_table[event_index / EVENT_POOL_CAPACITY]
				->events[event_index % EVENT_POOL_CAPACITY];
}

#ifdef _USE_STATIC_RESOURCE_ALLOCATION
/**********************************************************************************/

static inline bool is_to_append_event_pool_successfully(void){ return false; }

#else
/**********************************************************************************/

static int allocate_and_append_event_pool(void)
{
	int ret = 0;
	do
	{
		event_pool_t * const p_new_appending_event_pool
			= (event_pool_t*)chiptune_malloc(1 * sizeof(event_pool_t));

		if(NULL == p_new_appending_event_pool){
			CHIPTUNE_PRINTF(cDeveloping, "ERROR :: allocate event_pool_t fail\r\n");
			ret = -1;
			break;
		}
		for(int16_t i = 0; i < EVENT_POOL_CAPACITY; i++){
			p_new_appending_event_pool->events[i].type = EventTypeUnqueued;
		}

		s_event_pool_pointer_table[s_number_of_event_pool] = p_new_appending_event_pool;
		s_number_of_event_pool += 1;
	}while(0);

	return ret;
}

/**********************************************************************************/
static inline bool is_to_append_event_pool_successfully(void)
{
	int ret = true;
	do
	{
		if(MAX_EVENT_CAPACITY == s_queued_event_number){
			CHIPTUNE_PRINTF(cDeveloping, "ERROR :: s_queued_event_number = %d"
										 " reaches MAX_EVENT_CAPACITY\r\n",
							s_queued_event_number);
			ret = false;
			break;
		}
		if(0 > allocate_and_append_event_pool()){
			ret = false;
			break;
		}
	}while(0);
	return ret;
}
#endif

/**********************************************************************************/

static bool is_unqueued_event_available()
{
	bool ret = true;
	if(get_event_capacity() == s_queued_event_number){
		ret = is_to_append_event_pool_successfully();
	}
	return ret;
}

/**********************************************************************************/

static void mark_all_events_unused(void)
{
	for(int16_t j = 0; j < s_number_of_event_pool; j++){
		event_pool_t * const p_event_pool = s_event_pool_pointer_table[j];
		for(int16_t i = 0; i < EVENT_POOL_CAPACITY; i++){
			p_event_pool->events[i].type = EventTypeUnqueued;
		}
	}
	s_queued_event_number = 0;
	s_queued_event_head_index = NO_EVENT;
}

/**********************************************************************************/

static void release_all_events(void)
{
#ifdef _USE_STATIC_RESOURCE_ALLOCATION
	mark_all_events_unused();
#else
	for(int16_t j = 0; j < s_number_of_event_pool; j++){
		chiptune_free(s_event_pool_pointer_table[j]);
		s_event_pool_pointer_table[j] = NULL;
	}
	s_number_of_event_pool = 0;
	s_queued_event_number = 0;
	s_queued_event_head_index = NO_EVENT;
#endif
}

#ifdef _ENABLE_CHECK_EVENT_LIST
/**********************************************************************************/

static int check_queued_event_list(uint32_t const tick)
{
	int ret = 0;
	int16_t event_index = s_queued_event_head_index;
	do {
		if(NO_EVENT != s_queued_event_head_index){
			break;
		}
		if(0 != s_queued_event_number){
			CHIPTUNE_PRINTF(cDeveloping, "ERROR :: tick = %u,"
										 " event head is NO_EVENT but s_queued_event_number = %d\r\n",
										tick, s_queued_event_number);
			ret = -1;
			break;
		}
	} while(0);

	bool is_listing_error_occur = false;
	do {
		if(-1 == ret){
			break;
		}
		uint32_t previous_tick = 0;
		for(int16_t i = 0; i < s_queued_event_number; i++){
			event_t * const p_event = get_event_pointer_from_index(event_index);
			if(EventTypeUnqueued == p_event->type){
				CHIPTUNE_PRINTF(cDeveloping, "ERROR:: event %d is EventTypeUnqueued but on the list\r\n", event_index);
				is_listing_error_occur = true;
			}
			if(previous_tick > p_event->triggering_tick){
				CHIPTUNE_PRINTF(cDeveloping, "ERROR:: event is not in time order\r\n");
				is_listing_error_occur = true;
			}
			if(UNOCCUPIED_OSCILLATOR == p_event->oscillator_index){
				CHIPTUNE_PRINTF(cDeveloping, "ERROR:: event %d oscillator is UNOCCUPIED_OSCILLATOR\r\n", event_index);
				is_listing_error_occur = true;
			}
			if(UNOCCUPIED_OSCILLATOR == get_oscillator_pointer_from_index(p_event->oscillator_index)->voice){
				CHIPTUNE_PRINTF(cDeveloping, "ERROR:: oscillator %d is UNOCCUPIED_OSCILLATOR\r\n",
								p_event->oscillator_index);
				is_listing_error_occur = true;
			}

			if(true == is_listing_error_occur){
				break;
			}
			previous_tick = p_event->triggering_tick;
			event_index = p_event->next_event_index;
		}
	} while(0);

	do {
		if(false == is_listing_error_occur){
			break;
		}
		CHIPTUNE_PRINTF(cDeveloping, "tick = %u\r\n", tick);
		event_index = s_queued_event_head_index;
		for(int16_t i = 0; i < s_queued_event_number; i++){
			event_t * const p_event = get_event_pointer_from_index(event_index);
			CHIPTUNE_PRINTF(cDeveloping, "event = %d, type = %d, oscillator = %d, triggering_tick = %u\r\n",
							event_index, p_event->type, p_event->oscillator_index, p_event->triggering_tick);
			event_index = p_event->next_event_index;
		}
		CHIPTUNE_PRINTF(cDeveloping, "-------------------------------------------------\r\n");
		CHIPTUNE_PRINTF(cDeveloping, "-------------------------------------------------\r\n");
		ret = -2;
	} while(0);

	return ret;
}
#endif

/**********************************************************************************/

int put_event(int8_t const type, int16_t const oscillator_index, uint32_t const triggering_tick)
{
	if(false == is_unqueued_event_available()){
		CHIPTUNE_PRINTF(cDeveloping, "No unused event is available\r\n");
		return -1;
	}

	if(UNOCCUPIED_OSCILLATOR == oscillator_index){
		return 1;
	}

	do {
		int16_t current_index;
		for(current_index = 0; current_index < get_event_capacity(); current_index++){
			if(EventTypeUnqueued == get_event_pointer_from_index(current_index)->type){
				break;
			}
		}
		if(get_event_capacity() == current_index){
			CHIPTUNE_PRINTF(cDeveloping, "No available event is found\r\n");
			return -2;
		}

		event_t * const p_current_event = get_event_pointer_from_index(current_index);
		p_current_event->type = type;
		p_current_event->oscillator_index = oscillator_index;
		p_current_event->triggering_tick = triggering_tick;
		p_current_event->next_event_index = NO_EVENT;

		if(0 == s_queued_event_number){
			s_queued_event_head_index = current_index;
			break;
		}

		if(p_current_event->triggering_tick < get_event_pointer_from_index(s_queued_event_head_index)->triggering_tick){
			p_current_event->next_event_index = s_queued_event_head_index;
			s_queued_event_head_index = current_index;
			break;
		}

		int16_t previous_index = s_queued_event_head_index;
		int16_t kk;
		for(kk = 1; kk < s_queued_event_number; kk++){
			int16_t next_index = get_event_pointer_from_index(previous_index)->next_event_index;
			if(p_current_event->triggering_tick < get_event_pointer_from_index(next_index)->triggering_tick){
				get_event_pointer_from_index(previous_index)->next_event_index = current_index;
				p_current_event->next_event_index = next_index;
				break;
			}
			previous_index = next_index;
		}

		if(s_queued_event_number == kk){
			get_event_pointer_from_index(previous_index)->next_event_index = current_index;
		}
	} while(0);
	s_queued_event_number += 1;

	oscillator_t * const p_oscillator = get_oscillator_pointer_from_index(oscillator_index);
	switch(type)
	{
	case EventTypeFree:
		SET_PREPARE_TO_FREE(p_oscillator->state_bits);
		break;
	case EventTypeRest:
		SET_PREPARE_TO_REST(p_oscillator->state_bits);
		break;
	default:
		break;
	}

#ifdef _ENABLE_CHECK_EVENT_LIST
	check_queued_event_list(get_event_pointer_from_index(s_queued_event_head_index)->triggering_tick);
#endif
	return 0;
}

/**********************************************************************************/

static char s_event_additional_string[32];

static inline char const * get_event_additional_string(int16_t const event_index)
{
	oscillator_t const * const p_oscillator
		= get_oscillator_pointer_from_index(get_event_pointer_from_index(event_index)->oscillator_index);
	memset(s_event_additional_string, 0, sizeof(s_event_additional_string));
	bool is_empty_string = false;
	do {
		if(false == IS_PRIMARY_OSCILLATOR(p_oscillator)){
			break;
		}
		if((true == IS_NOTE_OFF_HOLD(p_oscillator))
				&& false == IS_NOTE_ON(p_oscillator->state_bits)){
			break;
		}
		is_empty_string = true;
	} while(0);

	do {
		if(true == is_empty_string){
			break;
		}

		snprintf(&s_event_additional_string[0], sizeof(s_event_additional_string), "(");
		bool is_empty_content = true;

		if(/*true == IS_REVERB_ASSOCIATE(p_oscillator->state_bits)*/ MidiEffectReverb == p_oscillator->midi_effect_association){
			size_t event_addition_string_length = strlen(&s_event_additional_string[0]);
			snprintf(&s_event_additional_string[event_addition_string_length], sizeof(s_event_additional_string)
					 - event_addition_string_length, "reverb");
			is_empty_content = false;
		}

		if(/*true == IS_CHORUS_ASSOCIATE(p_oscillator->state_bits)*/ MidiEffectChorus == p_oscillator->midi_effect_association){
			if(false == is_empty_content){
				size_t event_addition_string_length = strlen(&s_event_additional_string[0]);
				snprintf(&s_event_additional_string[event_addition_string_length],
						 sizeof(s_event_additional_string) - event_addition_string_length, "|");
			}
			size_t event_addition_string_length = strlen(&s_event_additional_string[0]);
			snprintf(&s_event_additional_string[event_addition_string_length], sizeof(s_event_additional_string)
					 - event_addition_string_length, "chorus");
			is_empty_content = false;
		}

		if(MidiEffectPhaser == p_oscillator->midi_effect_association){
			if(false == is_empty_content){
				size_t event_addition_string_length = strlen(&s_event_additional_string[0]);
				snprintf(&s_event_additional_string[event_addition_string_length],
						 sizeof(s_event_additional_string) - event_addition_string_length, "|");
			}
			size_t event_addition_string_length = strlen(&s_event_additional_string[0]);
			snprintf(&s_event_additional_string[event_addition_string_length], sizeof(s_event_additional_string)
					 - event_addition_string_length, "phaser");
			is_empty_content = false;
		}

		if((true == IS_NOTE_OFF_HOLD(p_oscillator))
				&& false == IS_NOTE_ON(p_oscillator->state_bits)){
			if(false == is_empty_content){
				size_t event_addition_string_length = strlen(&s_event_additional_string[0]);
				snprintf(&s_event_additional_string[event_addition_string_length],
						 sizeof(s_event_additional_string) - event_addition_string_length, "|");
			}
			size_t event_addition_string_length = strlen(&s_event_additional_string[0]);
			snprintf(&s_event_additional_string[event_addition_string_length],
					 sizeof(s_event_additional_string) - event_addition_string_length,"note_off_hold");
		}

		{
			size_t event_addition_string_length = strlen(&s_event_additional_string[0]);
			snprintf(&s_event_additional_string[event_addition_string_length],
				 sizeof(s_event_additional_string) - event_addition_string_length,")");
		}
	} while(0);
	return &s_event_additional_string[0];
}

/**********************************************************************************/

static inline bool is_amplitude_to_loudness_percentage_over_threshold(
		oscillator_t const * const p_oscillator, float const threshold)
{
	if((100.0f * p_oscillator->amplitude/(float)p_oscillator->loudness) > threshold){
		return true;
	}
	return false;
}

/**********************************************************************************/
static void remove_oscillator_remaining_activate_and_rest_events(int16_t const oscillator_index)
{
	event_t * const p_head_event = get_event_pointer_from_index(s_queued_event_head_index);
	int16_t *p_next_event_index = &p_head_event->next_event_index;
	while(NO_EVENT != *p_next_event_index){
		event_t * const p_event = get_event_pointer_from_index(*p_next_event_index);
		if(oscillator_index == p_event->oscillator_index){
			switch(p_event->type){
			case EventTypeActivate:
			case EventTypeRest:
				*p_next_event_index = p_event->next_event_index;
				p_event->type = EventTypeUnqueued;
				s_queued_event_number -= 1;
				continue;
			}
		}
		p_next_event_index = &p_event->next_event_index;
	}
}

/**********************************************************************************/
int process_events(uint32_t const tick)
{
	while(NO_EVENT != s_queued_event_head_index)
	{
		event_t * const p_head_event = get_event_pointer_from_index(s_queued_event_head_index);
		if(p_head_event->triggering_tick > tick){
			break;
		}
		uint32_t const event_tick = p_head_event->triggering_tick;

		oscillator_t * const p_oscillator
			= get_oscillator_pointer_from_index(p_head_event->oscillator_index);
		channel_controller_t const * const p_channel_controller =
				get_channel_controller_pointer_from_index(p_oscillator->voice);

		int8_t const event_type = p_head_event->type;
		switch(event_type)
		{
		case EventTypeActivate:
			CHIPTUNE_PRINTF(cEventTriggering,
							"tick = %u, ACTIVATE oscillator = %d, voice = %d, note = %d, loudness = 0x%04x %s\r\n",
							event_tick, p_head_event->oscillator_index,
							p_oscillator->voice, p_oscillator->note, p_oscillator->loudness,
							get_event_additional_string(s_queued_event_head_index));
			if(true == IS_ACTIVATED(p_oscillator->state_bits)){
				CHIPTUNE_PRINTF(cDeveloping, "ERROR :: oscillator = %d, ACTIVATE rejected, already activated\r\n",
								p_head_event->oscillator_index);
				return -1;
			}
			SET_ACTIVATED(p_oscillator->state_bits);
			switch_melodic_envelope_state(p_oscillator, EnvelopeStateAttack);
			break;

		case EventTypeFree:
			CHIPTUNE_PRINTF(cEventTriggering,
							"tick = %u, FREE oscillator = %d, voice = %d, note = %d, amplitude = %2.1f%% of loudness %s\r\n",
							event_tick, p_head_event->oscillator_index,
							p_oscillator->voice, p_oscillator->note,
							100.0f * p_oscillator->amplitude/(float)p_oscillator->loudness,
							get_event_additional_string(s_queued_event_head_index));
			if(true == IS_FREEING(p_oscillator->state_bits)) {
				CHIPTUNE_PRINTF(cDeveloping, "ERROR :: oscillator = %d, FREE rejected, already being freed\r\n",
							p_head_event->oscillator_index);
				return -1;
			}
			do {
				if(true == IS_ACTIVATED(p_oscillator->state_bits)){
					if(false == IS_PREPARE_TO_REST(p_oscillator->state_bits)){
						break;
					}
				}
				if(true == IS_RESTING(p_oscillator->state_bits)){
					break;
				}
				remove_oscillator_remaining_activate_and_rest_events(
						p_head_event->oscillator_index);
			} while(0);
			SET_FREEING(p_oscillator->state_bits);
			do {
#if(0)
				if(true == IS_PERCUSSION_OSCILLATOR(p_oscillator)){
					put_event(EventTypeDiscard, p_head_event->oscillator_index, event_tick);
					break;
				}
#endif
				/*It does not a matter there is a postponement to discard the resting oscillator*/
				switch_melodic_envelope_state(p_oscillator, EnvelopeStateFreeRelease);
				put_event(EventTypeDiscard, p_head_event->oscillator_index,
					event_tick + p_channel_controller->envelope_release_tick_number);
			} while(0);
			break;

		case EventTypeRest:
			CHIPTUNE_PRINTF(cEventTriggering,
							"tick = %u, REST oscillator = %d, voice = %d, note = %d, amplitude = %2.1f%% of loudness %s\r\n",
							event_tick, p_head_event->oscillator_index,
							p_oscillator->voice, p_oscillator->note,
							100.0f * p_oscillator->amplitude/(float)p_oscillator->loudness,
							get_event_additional_string(s_queued_event_head_index));
			if(true == IS_FREEING(p_oscillator->state_bits)){
				CHIPTUNE_PRINTF(cDeveloping, "WARNING :: oscillator = %d, REST ignored, already being freed\r\n",
							p_head_event->oscillator_index);
				break;
			}
			if(true == IS_RESTING(p_oscillator->state_bits)){
				CHIPTUNE_PRINTF(cDeveloping, "WARNING :: oscillator = %d, REST ignored, already resting\r\n",
							p_head_event->oscillator_index);
				break;
			}
			remove_oscillator_remaining_activate_and_rest_events(
					p_head_event->oscillator_index);
			SET_RESTING(p_oscillator->state_bits);
			switch_melodic_envelope_state(p_oscillator, EnvelopeStateFreeRelease);
			break;
		case EventTypeDeactivate:
			CHIPTUNE_PRINTF(cEventTriggering,
							"tick = %u, DEACTIVATE oscillator = %d, voice = %d, note = %d, loudness = 0x%04x %s\r\n",
							event_tick, p_head_event->oscillator_index,
							p_oscillator->voice, p_oscillator->note, p_oscillator->loudness,
							get_event_additional_string(s_queued_event_head_index));
			SET_DEACTIVATED(p_oscillator->state_bits);
			break;
		case EventTypeDiscard:
			CHIPTUNE_PRINTF(cEventTriggering,
							"tick = %u, DISCARD oscillator = %d, voice = %d, note = %d, amplitude = %1.2f%% of loudness %s\r\n",
							event_tick, p_head_event->oscillator_index,
							p_oscillator->voice, p_oscillator->note,
							100.0f * p_oscillator->amplitude/(float)p_oscillator->loudness,
							get_event_additional_string(s_queued_event_head_index));
			do
			{
				if(true == IS_PERCUSSION_OSCILLATOR(p_oscillator)){
					break;
				}
				if(false == IS_ACTIVATED(p_oscillator->state_bits)){
					break;
				}
				if(CHANNEL_CONTROLLER_LOOKUP_TABLE_LENGTH - 1 == p_oscillator->envelope_table_index){
					break;
				}
				if(false == is_amplitude_to_loudness_percentage_over_threshold(p_oscillator, 1.0f)){
					break;
				}
				if(false == get_channel_controller_pointer_from_index(p_oscillator->voice)->is_output_enabled){
					break;
				}
				CHIPTUNE_PRINTF(cDeveloping, "WARNING :: amplitude = %1.2f%% of loudness as discard\r\n",
								100.0f * p_oscillator->amplitude/(float)p_oscillator->loudness);
				CHIPTUNE_PRINTF(cDeveloping, "voice = %d, note = %d, envelope_table_index = %d\r\n",
								p_oscillator->voice, p_oscillator->note, p_oscillator->envelope_table_index);
			} while(0);
			discard_oscillator(p_head_event->oscillator_index);
			break;
		default:
			CHIPTUNE_PRINTF(cDeveloping, "ERROR :: UNKOWN event type = %d\r\n");
			break;
		}
		p_head_event->type = EventTypeUnqueued;
		s_queued_event_head_index = p_head_event->next_event_index;
		s_queued_event_number -= 1;
	}
#ifdef _ENABLE_CHECK_EVENT_LIST
	check_queued_event_list(tick);
#endif
	return 0;
}

/**********************************************************************************/
bool is_any_event_pending(void) { return (0 != s_queued_event_number) ? true : false; }

/**********************************************************************************/
#define FLOAT_TOLERANCE								(1e-5f)
#define IS_FLOAT_EQUAL(A, B)						\
	((fabsf(((A) - (B))/(B)) < FLOAT_TOLERANCE) ? true : false)

int adjust_event_triggering_tick_by_playing_tempo(uint32_t const tick, float const new_playing_tempo)
{
	float tempo_ratio = new_playing_tempo/get_playing_tempo();
	if(true == IS_FLOAT_EQUAL(tempo_ratio, 1.0f)){
		return 1;
	}

	uint16_t event_index = s_queued_event_head_index;
	bool is_reported = false;
	for(int16_t i = 0; i < s_queued_event_number; i++){
		event_t * const p_event = get_event_pointer_from_index(event_index);
		do
		{
			if(tick >= p_event->triggering_tick){
				break;
			}

			uint32_t const triggering_tick
					= (uint32_t)ENSURE_RELEASE_TICK_NUMBER_SUFFICIENT(
						(p_event->triggering_tick - tick) * tempo_ratio) + tick;
			if(triggering_tick == p_event->triggering_tick){
				break;
			}
			if(false == is_reported){
				CHIPTUNE_PRINTF(cEventTriggering, "tick = %u, tempo change from %3.1f to %3.1f\r\n",
								tick, get_playing_tempo(), new_playing_tempo);
			}
			is_reported = true;
			CHIPTUNE_PRINTF(cEventTriggering, "event = %d, oscillator = %d, triggering_tick %u ->%u\r\n",
							event_index, p_event->oscillator_index,
							p_event->triggering_tick, triggering_tick);
			p_event->triggering_tick = triggering_tick;
		} while(0);
		event_index = p_event->next_event_index;
	}

	if(true == is_reported){
		CHIPTUNE_PRINTF(cEventTriggering, "-------------------------------------------------\r\n");
		CHIPTUNE_PRINTF(cEventTriggering, "-------------------------------------------------\r\n");
	}

	return 0;
}

/**********************************************************************************/

void clear_all_events(void) { mark_all_events_unused(); }

/**********************************************************************************/

void destroy_all_events(void) { release_all_events(); }

// NOLINTEND(clang-analyzer-security.insecureAPI.DeprecatedOrUnsafeBufferHandling)
