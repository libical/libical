/*======================================================================
 FILE: icaldigits_p.h

 SPDX-FileCopyrightText: 2026 Contributors to the libical project <git@github.com:libical/libical>
 SPDX-License-Identifier: LGPL-2.1-only OR MPL-2.0
======================================================================*/

/*************************************************************************
 * WARNING: USE AT YOUR OWN RISK                                         *
 * These are library internal-only functions.                            *
 * Be warned that these functions can change at any time without notice. *
 *************************************************************************/

#ifndef ICALDIGITS_P_H
#define ICALDIGITS_P_H

#include <stddef.h>

/*
 * Readers for the fixed-width fields of a date or time. Unlike the sscanf()
 * conversions, they don't accept whitespace, a sign or a field that is too short.
 *
 * Each function returns the position after the text it has read, or NULL if the
 * text doesn't match. A NULL position is passed through, so that a caller can read
 * all the fields and check the result once.
 */

/* Reads exactly num_digits (at most 9) ASCII digits. value is only set on success. */
static inline const char *icaldigits_read(const char *pos, int num_digits, int *value)
{
    int result = 0;

    if (!pos) {
        return NULL;
    }

    for (int i = 0; i < num_digits; i++, pos++) {
        if (*pos < '0' || *pos > '9') {
            return NULL;
        }
        result = result * 10 + (*pos - '0');
    }

    *value = result;
    return pos;
}

/* Reads the character c. */
static inline const char *icaldigits_skip(const char *pos, char c)
{
    return (pos && *pos == c) ? pos + 1 : NULL;
}

#endif
