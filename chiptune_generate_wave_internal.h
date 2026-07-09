#ifndef _CHIPTUNE_GENERATE_WAVE_INTERNAL_H_
#define _CHIPTUNE_GENERATE_WAVE_INTERNAL_H_

#include <stdint.h>

#ifdef _ENABLE_SINE_WAVEFORM
void initialize_sine_wave_table(void);
#endif
int32_t generate_32bit_wave(void);

#endif // _CHIPTUNE_GENERATE_WAVE_INTERNAL_H_
