#pragma once

#include <stddef.h>
#include <stdint.h>

#include "driver/rmt_types.h"

typedef enum {
    IR_NEC_INVALID,
    IR_NEC_PRESS,
    IR_NEC_REPEAT,
} ir_nec_frame_t;

// The demodulating receiver idles high. Each RMT tick is one microsecond.
ir_nec_frame_t ir_nec_decode(const rmt_symbol_word_t *symbols, size_t count, uint32_t *code);
