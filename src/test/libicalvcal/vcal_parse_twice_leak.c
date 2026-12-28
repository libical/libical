/*======================================================================
 *
 * SPDX-FileCopyrightText: 2026 Contributors to the libical project <git@github.com:libical/libical>
 * SPDX-License-Identifier: LGPL-2.1-only OR MPL-2.0
 *
 * ======================================================================*/

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#if defined(NDEBUG)
#undef NDEBUG
#endif

#include "ical.h"
#include "icalvcal.h"
#include "vcc.h"
#include "vobject.h"

#include <stdlib.h>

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
        fname = TEST_DATADIR "/leaktest.vcf";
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

    for (int rep = 0; rep < 2; ++rep) {
        VObject *v = Parse_MIME(data, (unsigned long)filesize);
        if (v != NULL) {
            icalcomponent *c = icalvcal_convert(v);
            if (c != NULL) {
                icalcomponent_free(c);
            }
            cleanVObjects(v);
        }
    }
    free(data);
    return 0;
}
