/*======================================================================
 FILE: builtin_timezones.c
 CREATOR: Milan Crha 26 November 2014

 SPDX-FileCopyrightText: 2014 Milan Crha <mcrha@redhat.com>
 SPDX-License-Identifier: LGPL-2.1-only OR MPL-2.0
======================================================================*/

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include "icaltime_p.h"

#if ICAL_SYNC_MODE == ICAL_SYNC_MODE_PTHREAD
#include <pthread.h>
#include <assert.h>
#include <stdint.h>
#endif

#include "libical/ical.h"

#include <stdio.h>
#include <stdlib.h>

#if ICAL_SYNC_MODE == ICAL_SYNC_MODE_PTHREAD

#define N_THREADS 20

static pthread_mutex_t thread_comp_mutex = PTHREAD_MUTEX_INITIALIZER;
static const void *thread_comp = NULL;

static void *thread_func(void *user_data)
{
    icaltimezone *zone = user_data;
    const icalcomponent *icalcomp;

    if (!zone) {
        return NULL;
    }

    icalcomp = icaltimezone_get_component(zone);
    if (pthread_mutex_lock(&thread_comp_mutex) != 0) {
        icalerror_set_errno(ICAL_THREADING_ERROR);
        return NULL;
    }
    if (!thread_comp) {
        thread_comp = icalcomp;
    } else {
        assert(thread_comp == icalcomp);
    }
    if (pthread_mutex_unlock(&thread_comp_mutex) != 0) {
        icalerror_set_errno(ICAL_THREADING_ERROR);
        return NULL;
    }
    /* Do not call the clone, it confuses the Thread Sanitizer, which
       claims data race on the internal members of the icalcomp. */
    /* icalcomp = icalcomponent_clone(icalcomp);
       icalcomponent_free(icalcomp);
    */

    return NULL;
}

static void test_get_component_threadsafety(void)
{
    pthread_t thread[N_THREADS];
    icaltimezone *zone;
    int ii;

    zone = icaltimezone_get_builtin_timezone("Europe/London");

    for (ii = 0; ii < N_THREADS; ii++) {
        pthread_create(&thread[ii], NULL, thread_func, zone);
    }

    for (ii = 0; ii < N_THREADS; ii++) {
        pthread_join(thread[ii], NULL);
    }
}

#define N_LOADERS 2
#define N_SCANNERS 4

static pthread_mutex_t loaders_mutex = PTHREAD_MUTEX_INITIALIZER;
static int loaders_running = N_LOADERS;
static int scan_failures = 0;

static int get_loaders_running(void)
{
    int running;

    pthread_mutex_lock(&loaders_mutex);
    running = loaders_running;
    pthread_mutex_unlock(&loaders_mutex);

    return running;
}

/* Load the VTIMEZONE of each N_LOADERS-th builtin zone. */
/* cppcheck-suppress constParameterCallback */
static void *loader_func(void *user_data)
{
    icalarray *zones = icaltimezone_get_builtin_timezones();
    size_t ii;

    for (ii = (size_t)(uintptr_t)user_data; ii < zones->num_elements; ii += N_LOADERS) {
        (void)icaltimezone_get_component(icalarray_element_at(zones, ii));
    }

    pthread_mutex_lock(&loaders_mutex);
    loaders_running--;
    pthread_mutex_unlock(&loaders_mutex);

    return NULL;
}

/* Find the last zone by its location.
   Thus each search compares the locations of all other zones. */
static void *scanner_func(void *user_data)
{
    icaltimezone *expected = user_data;
    const char *location = icaltimezone_get_location(expected);

    do {
        if (icaltimezone_get_builtin_timezone(location) != expected) {
            pthread_mutex_lock(&loaders_mutex);
            scan_failures++;
            pthread_mutex_unlock(&loaders_mutex);
        }
    } while (get_loaders_running() > 0);

    return NULL;
}

/* When a thread loads a builtin zone, its location must not change.
   Other threads read the location without the builtin lock. */
static void test_load_while_lookup_threadsafety(void)
{
    pthread_t loaders[N_LOADERS], scanners[N_SCANNERS];
    icalarray *zones = icaltimezone_get_builtin_timezones();
    icaltimezone *last;
    size_t num_zones;
    uintptr_t ii;

    if (zones->num_elements < 2) {
        return;
    }

    num_zones = zones->num_elements;
    last = icalarray_element_at(zones, num_zones - 1);

    for (ii = 0; ii < N_SCANNERS; ii++) {
        pthread_create(&scanners[ii], NULL, scanner_func, last);
    }
    for (ii = 0; ii < N_LOADERS; ii++) {
        pthread_create(&loaders[ii], NULL, loader_func, (void *)ii);
    }

    for (ii = 0; ii < N_LOADERS; ii++) {
        pthread_join(loaders[ii], NULL);
    }
    for (ii = 0; ii < N_SCANNERS; ii++) {
        pthread_join(scanners[ii], NULL);
    }

    if (scan_failures != 0 || zones->num_elements != num_zones) {
        fprintf(stderr, "%d lookups of %s returned another zone, the table grew from %lu to %lu zones\n",
                scan_failures, icaltimezone_get_location(last),
                (unsigned long)num_zones, (unsigned long)zones->num_elements);
        exit(1);
    }
}
#endif

int main(void)
{
    icalarray *builtin_timezones;
    icaltimetype tt;
    int dd, hh, zz, tried = 0;
    long zz2 = -1;

    icaltimezone_set_zone_directory("../../zoneinfo");
    icaltimezone_set_tzid_prefix("/softwarestudio.org/");

#if ICAL_SYNC_MODE == ICAL_SYNC_MODE_PTHREAD
    test_load_while_lookup_threadsafety();
    test_get_component_threadsafety();
#endif

    tt = icaltime_current_time_with_zone(icaltimezone_get_builtin_timezone("America/New_York"));

    tt.year = 2038;
    (void)icaltime_as_timet_with_zone(tt, icaltimezone_get_builtin_timezone("PST"));
    tried++;

    tt.year = 2050;
    (void)icaltime_as_timet_with_zone(tt, icaltimezone_get_builtin_timezone("PST"));
    tried++;

    tt.year = 1958;
    (void)icaltime_as_timet_with_zone(tt, icaltimezone_get_builtin_timezone("PST"));
    tried++;

    builtin_timezones = icaltimezone_get_builtin_timezones();
    printf("got %lu zones\n", (unsigned long)builtin_timezones->num_elements);
    if (builtin_timezones->num_elements == 0) {
        printf("YIKES. Try running from the build/bin directory\n");
        return 1;
    }

    for (zz = -1; zz < (int)builtin_timezones->num_elements; zz++) {
        icaltimezone *zone;

        if (zz < 0) {
            zone = icaltimezone_get_utc_timezone();
        } else {
            zone = icalarray_element_at(builtin_timezones, (size_t)zz);
        }

        tt = icaltime_current_time_with_zone(zone);

        for (dd = 0; dd < 370; dd += 17) {
            for (hh = 0; hh < 60 * 60 * 24; hh += 567) {
                int zz2cnt;

                icaltime_adjust(&tt, 0, 0, 0, 1);

                for (zz2cnt = 0; zz2cnt < 15; zz2cnt++) {
                    icaltimezone *zone2;

                    if (zz2 < 0) {
                        zone2 = icaltimezone_get_utc_timezone();
                    } else {
                        zone2 = icalarray_element_at(builtin_timezones, (size_t)zz2);
                    }

                    (void)icaltime_as_timet_with_zone(tt, zone2);
                    tried++;

                    zz2++;
                    if (zz2 >= (long)builtin_timezones->num_elements) {
                        zz2 = -1;
                    }
                }
            }
        }

        printf("\r%lu %% done",
               (zz >= 0 ? (unsigned long)zz : 0) * 100 / (unsigned long)builtin_timezones->num_elements);
        fflush(stdout);
    }

    printf("\ntried %d times\n", tried);
    return 0;
}
