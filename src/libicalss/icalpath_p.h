/*======================================================================
 FILE: icalpath_p.h

 SPDX-FileCopyrightText: Copyright Contributors to the libical project
 SPDX-License-Identifier: LGPL-2.1-only OR MPL-2.0
======================================================================*/

/*************************************************************************
 * WARNING: USE AT YOUR OWN RISK                                         *
 * These are library internal-only functions.                            *
 * Be warned that these functions can change at any time without notice. *
 *************************************************************************/

#ifndef ICALPATH_P_H
#define ICALPATH_P_H

#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>

#if defined(__GNUC__) || defined(__clang__)
#define ICALPATH_PRINTF_FORMAT __attribute__((format(printf, 3, 4)))
#else
#define ICALPATH_PRINTF_FORMAT
#endif

/**
 * @brief Formats a file name into a fixed-size buffer.
 * @param path The buffer to write the file name to
 * @param size The size of @a path in bytes
 * @param fmt A printf-style format string, followed by its arguments
 * @return true if the whole name, including its terminating NUL, fits in
 * @a path; false otherwise, in which case @a path is set to the empty string.
 *
 * Use this rather than strncpy()/strncat() or a bare snprintf() to build
 * file names, so that a name that is too long is reported to the caller
 * rather than being silently truncated into the name of another file.
 */
ICALPATH_PRINTF_FORMAT
static inline bool icalpath_format(char *path, size_t size, const char *fmt, ...)
{
    va_list args;
    int len;

    va_start(args, fmt);
    len = vsnprintf(path, size, fmt, args);
    va_end(args);

    if (len < 0 || (size_t)len >= size) {
        if (size > 0) {
            path[0] = '\0';
        }
        return false;
    }

    return true;
}

#endif /* ICALPATH_P_H */
