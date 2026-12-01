#pragma once

#include <ctype.h>

static inline int linenoise_printable_byte(int value)
{
    unsigned char byte = (unsigned char)value;
    return byte >= 0x80 || (byte >= 0x20 && byte < 0x7f);
}

#undef isprint
#define isprint(value) linenoise_printable_byte(value)
