#include "ir_nec.h"

#include <stdbool.h>

enum {
    NEC_BITS = 32,
    LEADER_US = 9000,
    LEADER_SPACE_US = 4500,
    REPEAT_SPACE_US = 2250,
    MARK_US = 560,
    ONE_SPACE_US = 1690,
};

static bool matches_duration(unsigned actual, unsigned expected, unsigned tolerance)
{
    return actual >= expected - tolerance && actual <= expected + tolerance;
}

ir_nec_frame_t ir_nec_decode(const rmt_symbol_word_t *symbols, size_t count, uint32_t *code)
{
    if (count != NEC_BITS + 2 && count != 2) {
        return IR_NEC_INVALID;
    }
    if (symbols[0].level0 != 0 || symbols[0].level1 != 1 ||
        !matches_duration(symbols[0].duration0, LEADER_US, 800) ||
        symbols[count - 1].level0 != 0 ||
        !matches_duration(symbols[count - 1].duration0, MARK_US, 230)) {
        return IR_NEC_INVALID;
    }
    if (count == 2) {
        return matches_duration(symbols[0].duration1, REPEAT_SPACE_US, 450) ? IR_NEC_REPEAT : IR_NEC_INVALID;
    }
    if (!matches_duration(symbols[0].duration1, LEADER_SPACE_US, 650)) {
        return IR_NEC_INVALID;
    }

    uint32_t bits = 0;
    for (unsigned i = 0; i < NEC_BITS; ++i) {
        rmt_symbol_word_t symbol = symbols[i + 1];
        if (symbol.level0 != 0 || symbol.level1 != 1 ||
            !matches_duration(symbol.duration0, MARK_US, 230)) {
            return IR_NEC_INVALID;
        }
        if (matches_duration(symbol.duration1, ONE_SPACE_US, 340)) {
            bits |= UINT32_C(1) << i;
        } else if (!matches_duration(symbol.duration1, MARK_US, 240)) {
            return IR_NEC_INVALID;
        }
    }
    // Both standard and extended NEC include the inverse of the command byte.
    uint8_t command = (uint8_t)(bits >> 16);
    uint8_t inverse = (uint8_t)(bits >> 24);
    if ((command ^ inverse) != UINT8_MAX) {
        return IR_NEC_INVALID;
    }
    *code = bits;
    return IR_NEC_PRESS;
}
