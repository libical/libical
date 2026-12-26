/*
 * Authors :
 *  Chenthill Palanisamy <pchenthill@novell.com>
 *
 * SPDX-FileCopyrightText: 2007, Novell, Inc.
 * SPDX-License-Identifier: LGPL-2.1-only OR MPL-2.0
 */

#ifndef ICALTIMEZONE_P_H
#define ICALTIMEZONE_P_H

#include "libical_ical_export.h"
#include "icalcomponent.h"

#include <stdbool.h>

#define ZONES_TAB_SYSTEM_FILENAME "zone.tab"

/**
 * Returns a pointer to a timezone icalcomponent corresponding to the specified location
 * (a file residing in the zoneinfo).
 *
 * @param location is a string containing the name of a location with a timezone file
 *        found under the zoneinfo data.
 *
 * @return A NULL pointer if there is no zoneinfo file associated with the
 * specified location; otherwise a pointer to a valid timezone icalcomponent.
 *
 * @since 4.0 no longer publicly accessible
 */
LIBICAL_ICAL_NO_EXPORT icalcomponent *icaltimezone_fetch_timezone(const char *location);

/** Returns true if a timezone location would escape its zone directory. */
LIBICAL_ICAL_NO_EXPORT bool icaltimezone_location_is_unsafe(const char *location);

#endif
