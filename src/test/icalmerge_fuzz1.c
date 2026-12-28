/*======================================================================
 *
 * SPDX-FileCopyrightText: Allen Winter <winter@kde.org>
 * SPDX-License-Identifier: LGPL-2.1-only OR MPL-2.0
 *
 * Based on the original code by Gabe Sherman in
 * https://github.com/libical/libical/issues/1305
 * ======================================================================*/

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#if defined(NDEBUG)
#undef NDEBUG
#endif

#include <stdlib.h>

#include "libical/ical.h"

int main(int argc, const char *argv[])
{
    FILE *fp;
    int fd, r;
    const char *fname;
#if defined(HAVE__FSTAT64)
    struct _stat64 sbuf;
#else
    struct stat sbuf;
#endif
    size_t filesize;
    void *data = NULL;

    if (argc != 2) {
        fname = TEST_DATADIR "/poc-01";
    } else {
        fname = argv[1];
    }

    fp = fopen(fname, "rb");
    if (fp == (FILE *)NULL) {
        fprintf(stderr, "Error: unable to open %s\n", fname);
        return 1;
    }

    fd = fileno(fp);
    if (fstat(fd, &sbuf) != 0) {
        fprintf(stderr, "Error: unable to fstat %s\n", fname);
        fclose(fp);
        return 1;
    }
    filesize = (size_t)sbuf.st_size;
    data = malloc(filesize + 1);
    if (!data) {
        fprintf(stderr, "Error: unable to allocate memory\n");
        free(data);
        fclose(fp);
        return 1;
    }
    memset(data, 0, filesize + 1);
    r = read(fd, data, filesize);
    fclose(fp);

    if (r < 0) {
        fprintf(stderr, "Error: Failed to read data\n");
        free(data);
        return 1;
    }

    int status = 0;
    icalcomponent *c1 = icalcomponent_new_from_string(data);
    if (c1) {
        icalcomponent *c2 = icalcomponent_clone(c1);
        if (c2) {
            icalcomponent_merge_component(c1, c2);
            icalcomponent_free(c1);
            //icalcomponent_free(c2);
        } else {
            fprintf(stderr, "Error: Unable to clone the component\n");
            status = 1;
        }
    } else {
        fprintf(stderr, "Error: unable to create a component from the data\n");
        status = 1;
    }

    free(data);
    return status;
}
