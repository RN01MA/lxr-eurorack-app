/*
 * masterDrive.h
 *
 * LXRE_MX master drive: the voices + FX are summed in 32 bit (no clipping on
 * a pile-up), then one stereo saturation stage per output pair converts the
 * true sum to the 16 bit DAC data.
 *
 * Curve: 5th order polynomial soft clip with a fixed bias (asymmetry ->
 * even + odd harmonics, a warm tube-like colour), 1st order ADAA against
 * aliasing, a DC blocker after it, automatic make-up gain (the knob changes
 * the colour, not the level). Drive 0 = bypass: the 32 bit sum is only
 * saturated to 16 bit, exactly as without the stage.
 *
 * GPLv3, part of LXRE_MX.
 */

#ifndef MASTERDRIVE_H_
#define MASTERDRIVE_H_

#include <stdint.h>

// acc: one output pair, interleaved L R L R ... (size = frames * 2), 32 bit sum
// out: the DMA buffer of that pair (16 bit, same layout)
// pair: 0 or 1 (own filter state per output pair)
// drive: 0..127 (0 = bypass)
void masterDrive_process(const int32_t* acc, int16_t* out, uint32_t frames, uint8_t pair, uint8_t drive);

#endif /* MASTERDRIVE_H_ */
