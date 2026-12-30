/*======================================================================
 FILE: vcard_test.c
 CREATOR: Ken Murchison 24 Aug 2022 <murch@fastmailteam.com>

 SPDX-FileCopyrightText: 2022, Fastmail Pty. Ltd. (https://fastmail.com)
 SPDX-License-Identifier: LGPL-2.1-only OR MPL-2.0
 ======================================================================*/

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#if defined(NDEBUG)
#undef NDEBUG
#endif

#include "vcard.h"
#include "icallimits.h"
#include "icalmemory.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <stdlib.h>
#include <fcntl.h>

#ifdef HAVE_UNISTD_H
#include <unistd.h>
#endif

#define assert_str_equals(want, have)                                                            \
    {                                                                                            \
        const char *_w = (want);                                                                 \
        const char *_h = (have);                                                                 \
        int _v = strcmp(_w, _h);                                                                 \
        if (_v) {                                                                                \
            fprintf(stderr, "line %d: string mismatch\n want=%s\n have=%s\n", __LINE__, _w, _h); \
            assert(0);                                                                           \
        }                                                                                        \
    }

static void strip_errors(vcardcomponent *comp)
{
    vcardproperty *prop, *next;

    for (prop = vcardcomponent_get_first_property(comp, VCARD_XLICERROR_PROPERTY);
         prop; prop = next) {
        next = vcardcomponent_get_next_property(comp, VCARD_XLICERROR_PROPERTY);
        vcardcomponent_remove_property(comp, prop);
        vcardproperty_free(prop);
    }
}

static bool test_parse_file(const char *fname)
{
    FILE *fp;
    int fd, r;
#if defined(HAVE__FSTAT64)
    struct _stat64 sbuf;
#else
    struct stat sbuf;
#endif
    size_t filesize;
    void *data = NULL;
    vcardcomponent *card;
    //krazy:cond=insecurenet
    const char *want =
        "BEGIN:VCARD\r\n"
        "VERSION:4.0\r\n"
        "FN:Simon Perreault\r\n"
        "N:Perreault;Simon;;;ing. jr,M.Sc.\r\n"
        "BDAY:--0203\r\n"
        "BDAY:0000\r\n"
        "ANNIVERSARY:20090808T143000-0500\r\n"
        "GENDER:M;manly\r\n"
        "ADR;TYPE=WORK:;Suite D2-630;2875 Laurier;Quebec;QC;G1V 2M2;Canada\r\n"
        "TEL;VALUE=URI;TYPE=WORK,TEXT,VOICE,CELL,VIDEO,bar,foo:tel:+1-418-262-6501\r\n"
        "TEL;VALUE=URI:tel:+1-418-656-9254;ext=102\r\n"
        "EMAIL;TYPE=WORK:simon.perreault@viagenie.ca\r\n"
        "LANG;PREF=2:en\r\n"
        "LANG;PREF=1:fr\r\n"
        "TZ;VALUE=UTC-OFFSET:-05\r\n"
        "GEO;TYPE=WORK:geo:46.772673,-71.282945\r\n"
        "ORG;TYPE=WORK:Viagenie;Foo\r\n"
        "CATEGORIES:bar,foo\r\n"
        "NOTE;LANGUAGE=en;PID=1.0,3:Test vCard\r\n"
        "URL;TYPE=HOME:http://nomis80.org\r\n"
        "KEY;TYPE=WORK:http://www.viagenie.ca/simon.perreault/simon.asc\r\n"
        "X-LIC-ERROR;X-LIC-ERRORTYPE=RESTRICTION-CHECK:Failed restrictions for \r\n"
        " BDAY property. Expected zero or one instances of the property and got 2\r\n"
        "END:VCARD\r\n"
        "BEGIN:VCARD\r\n"
        "FN:Mickey Mouse\r\n"
        "X-LIC-ERROR;X-LIC-ERRORTYPE=RESTRICTION-CHECK:Failed restrictions for N \r\n"
        " property. Expected 1 instances of the property and got 0\r\n"
        "X-LIC-ERROR;X-LIC-ERRORTYPE=RESTRICTION-CHECK:Failed restrictions for \r\n"
        " VERSION property. Expected 1 instances of the property and got 0\r\n"
        "END:VCARD\r\n";
    //krazy:endcond=insecurenet
    fp = fopen(fname, "rb"); //on Windows, must open in binary mode
    if (fp == (FILE *)NULL) {
        fprintf(stderr, "Error: unable to open %s\n", fname);
        return false;
    }
    fd = fileno(fp);
    if (fstat(fd, &sbuf) != 0) {
        fprintf(stderr, "Error: unable to stat %s\n", fname);
        fclose(fp);
        return false;
    }
    filesize = (size_t)sbuf.st_size;
    data = malloc(filesize + 1);
    if (!data) {
        fprintf(stderr, "Error: unable to allocate memory\n");
        free(data);
        fclose(fp);
        return false;
    }
    memset(data, 0, filesize + 1);

    r = read(fd, data, filesize);
    fclose(fp);

    if (r < 0) {
        fprintf(stderr, "Error: Failed to read vCard\n");
        free(data);
        return false;
    }

    card = vcardparser_parse_string(data);
    free(data);

    if (card == NULL) {
        fprintf(stderr, "Error: Failed to parse vCard\n");
        return false;
    }

    vcardrestriction_check(card);
    vcardcomponent_normalize(card);
    assert_str_equals(want, vcardcomponent_as_vcard_string(card));
    vcardcomponent_free(card);

    return true;
}

static vcardcomponent *test_comp_vanew(void)
{
    vcardcomponent *card;
    const char *want =
        "BEGIN:VCARD\r\n"
        "VERSION:4.0\r\n"
        "X-LIC-ERROR;X-LIC-ERRORTYPE=RESTRICTION-CHECK:Failed restrictions for FN \r\n"
        " property. Expected one or more instances of the property and got 0\r\n"
        "END:VCARD\r\n";

    card = vcardcomponent_vanew(VCARD_VCARD_COMPONENT,
                                vcardproperty_new_version(VCARD_VERSION_40),
                                vcardproperty_new_kind(VCARD_KIND_INDIVIDUAL),
                                (void *)0);

    if (card == NULL) {
        fprintf(stderr, "Failed to create vCard\n");
        return 0;
    }

    vcardrestriction_check(card);
    vcardcomponent_normalize(card);
    assert_str_equals(want, vcardcomponent_as_vcard_string(card));
    strip_errors(card);

    return card;
}

static void test_add_props(vcardcomponent *card)
{
    const char *want =
        "BEGIN:VCARD\r\n"
        "VERSION:4.0\r\n"
        "FN:Mickey Mouse\r\n"
        "N:Mouse;Mickey;;;;;\r\n"
        "PHOTO:data:image/jpeg;base64,ABCDEF\r\n"
        "BDAY:--1118T03\r\n"
        "ADR:;;123 Main Street,Disney World;Orlando;FL;32836;USA;;;;;;;;;;;\r\n"
        "TEL;VALUE=URI:tel:+1-888-555-1212\r\n"
        "LANG;PREF=1:en\r\n"
        "LANG;PREF=2:fr\r\n"
        "TZ;VALUE=UTC-OFFSET:-0230\r\n"
        "GEO:geo:46.772673,-71.282945\r\n"
        "LOGO;MEDIATYPE=image/png:https://example.com/logo.png\r\n"
        "CATEGORIES:aaa,zzz\r\n"
        "group1.NOTE;LANGUAGE=en;PID=1,3;SORT-AS=bar,foo;TYPE=WORK:Test vCard\r\n"
        "UID;VALUE=TEXT:foo-bar\r\n"
        "END:VCARD\r\n";

    /* Create and add NOTE property */
    vcardstrarray *sa = vcardstrarray_new(10);
    vcardstrarray_append(sa, "1");
    vcardstrarray_append(sa, "2");
    vcardstrarray_append(sa, "3");
    vcardstrarray_add(sa, "3");
    vcardstrarray_remove_element_at(sa, 1);

    vcardproperty *prop =
        vcardproperty_vanew_note("Test vCard",
                                 vcardparameter_new_language("en"),
                                 vcardparameter_new_pid_list(sa),
                                 (void *)0);
    vcardcomponent_add_property(card, prop);
    vcardproperty_set_group(prop, "group1");

    vcardparameter *param = vcardparameter_new(VCARD_TYPE_PARAMETER);
    vcardenumarray_element e = {VCARD_TYPE_WORK, NULL};
    vcardparameter_add_type(param, &e);
    vcardproperty_add_parameter(prop, param);

    param = vcardparameter_new(VCARD_SORTAS_PARAMETER);
    vcardparameter_add_sortas(param, "foo");
    vcardparameter_add_sortas(param, "bar");
    vcardproperty_add_parameter(prop, param);

    /* Create and add FN property */
    prop = vcardproperty_new_fn("Mickey Mouse");
    vcardcomponent_add_property(card, prop);

    /* Create and add N property */
    vcardstructuredtype *name = vcardstructured_new(VCARD_NUM_N_FIELDS);
    sa = vcardstrarray_new(1);
    vcardstrarray_append(sa, "Mouse");
    vcardstructured_set_field_at(name, VCARD_N_FAMILY, sa);
    sa = vcardstrarray_new(1);
    vcardstrarray_append(sa, "Mickey");
    vcardstructured_set_field_at(name, VCARD_N_GIVEN, sa);
    prop = vcardproperty_new_n(name);
    vcardcomponent_add_property(card, prop);
    vcardstructured_unref(name);

    /* Create and add ADR property */
    vcardstructuredtype *address = vcardstructured_new(VCARD_NUM_ADR_FIELDS);
    sa = vcardstrarray_new(1);
    vcardstrarray_append(sa, "123 Main Street");
    vcardstrarray_append(sa, "Disney World");
    vcardstructured_set_field_at(address, VCARD_ADR_STREET, sa);
    sa = vcardstrarray_new(1);
    vcardstrarray_append(sa, "Orlando");
    vcardstructured_set_field_at(address, VCARD_ADR_LOCALITY, sa);
    sa = vcardstrarray_new(1);
    vcardstrarray_append(sa, "FL");
    vcardstructured_set_field_at(address, VCARD_ADR_REGION, sa);
    sa = vcardstrarray_new(1);
    vcardstrarray_append(sa, "32836");
    vcardstructured_set_field_at(address, VCARD_ADR_POSTAL_CODE, sa);
    sa = vcardstrarray_new(1);
    vcardstrarray_append(sa, "USA");
    vcardstructured_set_field_at(address, VCARD_ADR_COUNTRY, sa);
    prop = vcardproperty_new_adr(address);
    vcardcomponent_add_property(card, prop);
    vcardstructured_unref(address);

    /* Create and add CATEGORIES property */
    sa = vcardstrarray_new(2);
    vcardstrarray_append(sa, "zzz");
    vcardstrarray_append(sa, "aaa");
    prop = vcardproperty_new_categories(sa);
    vcardcomponent_add_property(card, prop);

    /* Create and add BDAY property */
    vcardtimetype t = vcardtime_null_date();
    t.month = 11;
    t.day = 18;
    t.hour = 3;
    prop = vcardproperty_new_bday(t);
    vcardcomponent_add_property(card, prop);

    /* Create and add TZ property */
    vcardtztype tz = {.utcoffset = -9000};
    prop = vcardproperty_new_tz(tz);
    vcardcomponent_add_property(card, prop);

    /* Create and add GEO property */
    vcardgeotype geo = {.uri = "geo:46.772673,-71.282945"};
    prop = vcardproperty_new_geo(geo);
    vcardcomponent_add_property(card, prop);

    /* Create and add PHOTO property */
    prop = vcardproperty_new_photo("data:image/jpeg;base64,ABCDEF");
    vcardcomponent_add_property(card, prop);

    /* Create and add LOGO property */
    prop = vcardproperty_vanew_logo("https://example.com/logo.png",
                                    vcardparameter_new_mediatype("image/png"),
                                    (void *)0);
    vcardcomponent_add_property(card, prop);

    /* Create and add UID property */
    prop = vcardproperty_vanew_uid("foo-bar",
                                   vcardparameter_new_value(VCARD_VALUE_TEXT),
                                   (void *)0);
    vcardcomponent_add_property(card, prop);

    /* Create and add TEL property */
    prop = vcardproperty_vanew_tel("tel:+1-888-555-1212",
                                   vcardparameter_new_value(VCARD_VALUE_URI),
                                   (void *)0);
    vcardcomponent_add_property(card, prop);

    /* Create and add LANG properties */
    prop = vcardproperty_vanew_lang("fr",
                                    vcardparameter_new_pref(2),
                                    (void *)0);
    vcardcomponent_add_property(card, prop);

    prop = vcardproperty_vanew_lang("en",
                                    vcardparameter_new_pref(1),
                                    (void *)0);
    vcardcomponent_add_property(card, prop);

    vcardrestriction_check(card);
    vcardcomponent_normalize(card);
    assert_str_equals(want, vcardcomponent_as_vcard_string(card));
}

static void test_n_restriction(vcardcomponent *card)
{
    vcardproperty *prop;
    const char *want =
        "BEGIN:VCARD\r\n"
        "VERSION:3.0\r\n"
        "FN:Mickey Mouse\r\n"
        "PHOTO;ENCODING=B;TYPE=JPEG:ABCDEF\r\n"
        "BDAY;X-APPLE-OMIT-YEAR=1604:16041118T030000\r\n"
        "ADR:;;123 Main Street,Disney World;Orlando;FL;32836;USA;;;;;;;;;;;\r\n"
        "TEL:+1-888-555-1212\r\n"
        "LANG;PREF=1;TYPE=PREF:en\r\n"
        "LANG;PREF=2:fr\r\n"
        "TZ:-02:30\r\n"
        "GEO:46.772673;-71.282945\r\n"
        "LOGO;VALUE=URI;TYPE=PNG:https://example.com/logo.png\r\n"
        "CATEGORIES:aaa,zzz\r\n"
        "group1.NOTE;LANGUAGE=en;PID=1,3;SORT-AS=bar,foo;TYPE=WORK:Test vCard\r\n"
        "UID:foo-bar\r\n"
        "X-LIC-ERROR;X-LIC-ERRORTYPE=RESTRICTION-CHECK:Failed restrictions for N \r\n"
        " property. Expected 1 instances of the property and got 0\r\n"
        "END:VCARD\r\n";

    /* Remove N property */
    prop = vcardcomponent_get_first_property(card, VCARD_N_PROPERTY);
    vcardcomponent_remove_property(card, prop);
    vcardproperty_free(prop);

    vcardcomponent_transform(card, VCARD_VERSION_30);

    vcardrestriction_check(card);
    assert_str_equals(want, vcardcomponent_as_vcard_string(card));
    strip_errors(card);
}

static void test_v3_to_v4(vcardcomponent *card)
{
    const char *want =
        "BEGIN:VCARD\r\n"
        "VERSION:4.0\r\n"
        "FN:Mickey Mouse\r\n"
        "PHOTO:data:image/jpeg;base64,ABCDEF\r\n"
        "BDAY:--1118T030000\r\n"
        "ADR:;;123 Main Street,Disney World;Orlando;FL;32836;USA;;;;;;;;;;;\r\n"
        "TEL:+1-888-555-1212\r\n"
        "LANG;PREF=1:en\r\n"
        "LANG;PREF=2:fr\r\n"
        "TZ;VALUE=UTC-OFFSET:-0230\r\n"
        "GEO:geo:46.772673,-71.282945\r\n"
        "LOGO;MEDIATYPE=image/png:https://example.com/logo.png\r\n"
        "CATEGORIES:aaa,zzz\r\n"
        "group1.NOTE;LANGUAGE=en;PID=1,3;SORT-AS=bar,foo;TYPE=WORK:Test vCard\r\n"
        "UID;VALUE=TEXT:foo-bar\r\n"
        "END:VCARD\r\n";

    vcardcomponent_transform(card, VCARD_VERSION_40);

    assert_str_equals(want, vcardcomponent_as_vcard_string(card));
}

static void test_v4_to_v3_pref_member(void)
{
    /* MEMBER and KIND with PREF used to cause a heap-use-after-free */
    const char *str =
        "BEGIN:VCARD\r\n"
        "VERSION:4.0\r\n"
        "UID:1\r\n"
        "FN:t\r\n"
        "KIND;PREF=1:group\r\n"
        "MEMBER;PREF=1:urn:uuid:1234\r\n"
        "EMAIL;PREF=2:a@example.com\r\n"
        "EMAIL;PREF=1:b@example.com\r\n"
        "END:VCARD\r\n";

    vcardcomponent *vcard = vcardcomponent_new_from_string(str);
    assert(vcard);

    vcardcomponent_transform(vcard, VCARD_VERSION_30);

    assert(!vcardcomponent_get_first_property(vcard, VCARD_KIND_PROPERTY));
    assert(!vcardcomponent_get_first_property(vcard, VCARD_MEMBER_PROPERTY));

    vcardproperty *prop =
        vcardcomponent_get_first_property(vcard, VCARD_EMAIL_PROPERTY);
    assert(!vcardproperty_get_first_parameter(prop, VCARD_TYPE_PARAMETER));
    prop = vcardcomponent_get_next_property(vcard, VCARD_EMAIL_PROPERTY);
    assert(vcardproperty_get_first_parameter(prop, VCARD_TYPE_PARAMETER));

    vcardcomponent_free(vcard);
}

static void test_ignore_backslash_at_eol(void)
{
    const char *str =
        "BEGIN:VCARD\r\n"
        "VERSION:3.0\r\n"
        "FN:foo\r\n"
        // unescaped backslash before CRLF
        "NOTE:test1\\\r\n"
        // unescaped backslash followed by line folds before CRLF
        "NOTE:test2\\\r\n\t\r\n \r\n"
        // escaped backslash before CRLF
        "NOTE:test3\\\\\r\n"
        // escaped backslash, separated by line folds before CRLF
        "NOTE:test4\\\r\n\t\r\n \\\r\n"
        // escaped newline, separated by line folds before CRLF
        "NOTE:test5\\\r\n\t\r\n n\r\n"
        "END:VCARD\r\n";

    vcardcomponent *vcard = vcardcomponent_new_from_string(str);
    assert(vcard);
    vcardproperty *prop;

    prop = vcardcomponent_get_first_property(vcard, VCARD_NOTE_PROPERTY);
    assert_str_equals("test1",
                      vcardvalue_as_vcard_string(vcardproperty_get_value(prop)));

    prop = vcardcomponent_get_next_property(vcard, VCARD_NOTE_PROPERTY);
    assert_str_equals("test2",
                      vcardvalue_as_vcard_string(vcardproperty_get_value(prop)));

    prop = vcardcomponent_get_next_property(vcard, VCARD_NOTE_PROPERTY);
    assert_str_equals("test3\\\\",
                      vcardvalue_as_vcard_string(vcardproperty_get_value(prop)));

    prop = vcardcomponent_get_next_property(vcard, VCARD_NOTE_PROPERTY);
    assert_str_equals("test4\\\\",
                      vcardvalue_as_vcard_string(vcardproperty_get_value(prop)));

    prop = vcardcomponent_get_next_property(vcard, VCARD_NOTE_PROPERTY);
    assert_str_equals("test5\\n",
                      vcardvalue_as_vcard_string(vcardproperty_get_value(prop)));

    vcardcomponent_free(vcard);
}

static void test_parse_no_nested(void)
{
    const char *str =
        "BEGIN:VCARD\r\n"
        "VERSION:3.0\r\n"
        "FN:foo\r\n"
        "BEGIN:VCARD\r\n"
        "VERSION:3.0\r\n"
        "FN:bar\r\n"
        "END:VCARD\r\n"
        "END:VCARD\r\n";

    const vcardcomponent *vcard = vcardparser_parse_string(str);
    assert(!vcard);
}

static void test_parse_multi(void)
{
    const char *str =
        "BEGIN:VCARD\r\n"
        "VERSION:3.0\r\n"
        "FN:foo\r\n"
        "END:VCARD\r\n"
        "BEGIN:VCARD\r\n"
        "VERSION:3.0\r\n"
        "FN:bar\r\n"
        "END:VCARD\r\n";

    vcardcomponent *xroot = vcardparser_parse_string(str);
    assert(VCARD_XROOT_COMPONENT == vcardcomponent_isa(xroot));

    vcardcomponent *comp;

    comp = vcardcomponent_get_first_component(xroot, VCARD_ANY_COMPONENT);
    assert(VCARD_VCARD_COMPONENT == vcardcomponent_isa(comp));

    comp = vcardcomponent_get_next_component(xroot, VCARD_ANY_COMPONENT);
    assert(VCARD_VCARD_COMPONENT == vcardcomponent_isa(comp));

    comp = vcardcomponent_get_next_component(xroot, VCARD_ANY_COMPONENT);
    assert(NULL == comp);

    vcardcomponent_free(xroot);
}

static void test_clone_subcomponents(void)
{
    const char *str =
        "BEGIN:VCARD\r\n"
        "VERSION:4.0\r\n"
        "FN:John Doe\r\n"
        "END:VCARD\r\n"
        "BEGIN:VCARD\r\n"
        "VERSION:4.0\r\n"
        "FN:Jane Doe\r\n"
        "END:VCARD\r\n";

    vcardcomponent *root = vcardparser_parse_string(str);
    assert(root);
    char *want = vcardcomponent_as_vcard_string_r(root);

    vcardcomponent *clone = vcardcomponent_clone(root);
    vcardcomponent_free(root);

    assert(vcardcomponent_count_components(clone, VCARD_ANY_COMPONENT) == 2);
    assert_str_equals(want, vcardcomponent_as_vcard_string(clone));

    icalmemory_free_buffer(want);
    vcardcomponent_free(clone);
}

static void test_clone_textlist(void)
{
    const char *str =
        "BEGIN:VCARD\r\n"
        "VERSION:4.0\r\n"
        "FN:foo\r\n"
        "item1.NICKNAME:a,b\r\n"
        "END:VCARD\r\n";

    vcardcomponent *card = vcardparser_parse_string(str);
    assert(card);
    vcardcomponent *clone = vcardcomponent_clone(card);
    assert(clone);

    vcardproperty *prop =
        vcardcomponent_get_first_property(card, VCARD_NICKNAME_PROPERTY);
    vcardproperty *cprop =
        vcardcomponent_get_first_property(clone, VCARD_NICKNAME_PROPERTY);
    vcardstrarray *list = vcardvalue_get_textlist(vcardproperty_get_value(prop));
    vcardstrarray *clist = vcardvalue_get_textlist(vcardproperty_get_value(cprop));

    /* The clone must own its own copy of the list */
    assert(list && clist);
    assert(list != clist);
    assert(vcardstrarray_size(clist) == 2);
    assert(!strcmp(vcardstrarray_element_at(clist, 1), "b"));

    /* The cloned value belongs to the cloned property, which keeps its group */
    assert(vcardvalue_get_parent(vcardproperty_get_value(cprop)) == cprop);
    assert(!strcmp(vcardproperty_get_group(cprop), "item1"));

    vcardcomponent_free(card);
    assert(!strcmp(vcardproperty_get_value_as_string(cprop), "a,b"));
    vcardcomponent_free(clone);
}

static void test_clone_structured_param(void)
{
    const char *str =
        "BEGIN:VCARD\r\n"
        "VERSION:4.0\r\n"
        "FN:foo\r\n"
        "N;JSCOMPS=\";0;1\":Doe;John;;;\r\n"
        "END:VCARD\r\n";

    vcardcomponent *card = vcardparser_parse_string(str);
    assert(card);
    vcardcomponent *clone = vcardcomponent_clone(card);
    assert(clone);

    vcardproperty *prop =
        vcardcomponent_get_first_property(card, VCARD_N_PROPERTY);
    vcardproperty *cprop =
        vcardcomponent_get_first_property(clone, VCARD_N_PROPERTY);
    vcardparameter *param =
        vcardproperty_get_first_parameter(prop, VCARD_JSCOMPS_PARAMETER);
    vcardparameter *cparam =
        vcardproperty_get_first_parameter(cprop, VCARD_JSCOMPS_PARAMETER);

    /* The clone must own its own copy of the structured value */
    assert(vcardparameter_get_jscomps(param));
    assert(vcardparameter_get_jscomps(cparam));
    assert(vcardparameter_get_jscomps(param) != vcardparameter_get_jscomps(cparam));

    vcardcomponent_free(card);
    assert(vcardstructured_num_fields(vcardparameter_get_jscomps(cparam)) == 3);
    vcardcomponent_free(clone);
}

static void test_independent_text_list_limit(void)
{
    const size_t properties = icallimit_get(ICAL_LIMIT_PROPERTIES);
    const size_t text_list_length = icallimit_get(ICAL_LIMIT_TEXT_LIST_LENGTH);
    vcardproperty *prop;
    vcardstrarray *list;

    icallimit_set(ICAL_LIMIT_PROPERTIES, 0);
    prop = vcardproperty_new_from_string("NICKNAME:a,b,c");
    assert(prop);
    list = vcardvalue_get_textlist(vcardproperty_get_value(prop));
    assert(vcardstrarray_size(list) == 3);
    assert_str_equals("c", vcardstrarray_element_at(list, 2));
    vcardproperty_free(prop);

    /* Retain the existing inclusive counter behavior when lowering this limit. */
    icallimit_set(ICAL_LIMIT_TEXT_LIST_LENGTH, 0);
    prop = vcardproperty_new_from_string("NICKNAME:a,b,c");
    assert(prop);
    list = vcardvalue_get_textlist(vcardproperty_get_value(prop));
    assert(vcardstrarray_size(list) == 1);
    assert_str_equals("a", vcardstrarray_element_at(list, 0));
    vcardproperty_free(prop);

    icallimit_set(ICAL_LIMIT_TEXT_LIST_LENGTH, SIZE_MAX);
    prop = vcardproperty_new_from_string("NICKNAME:a,b,c");
    assert(prop);
    list = vcardvalue_get_textlist(vcardproperty_get_value(prop));
    assert(vcardstrarray_size(list) == 3);
    vcardproperty_free(prop);
    icallimit_set(ICAL_LIMIT_PROPERTIES, properties);
    icallimit_set(ICAL_LIMIT_TEXT_LIST_LENGTH, text_list_length);
}

static void test_integer_value_range(void)
{
    /* INTEGER values outside the int range must be rejected, not truncated */
    vcardvalue *v = vcardvalue_new_from_string(VCARD_INTEGER_VALUE, "2147483647");
    assert(v);
    assert(vcardvalue_get_integer(v) == 2147483647);
    vcardvalue_free(v);
    assert(vcardvalue_new_from_string(VCARD_INTEGER_VALUE, "2147483648") == NULL);
    assert(vcardvalue_new_from_string(VCARD_INTEGER_VALUE, "4294967297") == NULL);
    assert(vcardvalue_new_from_string(VCARD_INTEGER_VALUE, "-2147483649") == NULL);
    assert(vcardvalue_new_from_string(VCARD_INTEGER_VALUE, "99999999999999999999") == NULL);
}

static void test_time_from_string(void)
{
    /* The fields of a date or time are two or four digits, without a sign */
    static const char *const malformed[] = {
        "2026-01--5",
        "2026-01-+5",
        "2026-01-5",
        "2026-01- 5",
        "2026-0105",
        "20260105T10:-5:-5",
        "20260105T10:+5:05",
        "20260105T10:05:5",
        "20260105T10:05:05.",
        "20260105T10:05:05.-5",
    };
    static const struct {
        const char *str;
        const char *want;
    } valid[] = {
        {"20260105", "20260105"},
        {"2026-01-05", "20260105"},
        {"2026-01", "2026-01"},
        {"2026", "2026"},
        {"--0105", "--0105"},
        {"--01", "--01"},
        {"---05", "---05"},
        {"20260105T10", "20260105T10"},
        {"20260105T1006", "20260105T100600"},
        {"2026-01-05T10:06:07.123456789012Z", "20260105T100607Z"},
        {"20260105T100607-0130", "20260105T100607-0130"},
        {"T-0607", "T-0607"},
        {"T--07", "T--07"},
    };

    for (size_t i = 0; i < sizeof(malformed) / sizeof(malformed[0]); i++) {
        const vcardtimetype t = vcardtime_from_string(malformed[i], 0);

        assert(vcardtime_is_null_datetime(t));
    }
    for (size_t i = 0; i < sizeof(valid) / sizeof(valid[0]); i++) {
        const vcardtimetype t = vcardtime_from_string(valid[i].str, 0);

        assert_str_equals(valid[i].want, vcardtime_as_vcard_string(t, VCARDTIME_AS_V4));
    }
}

static void test_non_ascii_ctype(void)
{
    /* Bytes >= 0x80 must not reach the ctype functions as negative values */
    const char *str =
        "BEGIN:VCARD\r\n"
        "VERSION:4.0\r\n"
        "FN:J\xc3\xa9r\xc3\xb4me\r\n"
        "PHOTO;MEDIATYPE=image/x-\xc3\xa9:http://example.com/a\r\n"
        "END:VCARD\r\n";
    const char *want_v3 =
        "BEGIN:VCARD\r\n"
        "VERSION:3.0\r\n"
        "FN:J\xc3\xa9r\xc3\xb4me\r\n"
        "PHOTO;VALUE=URI;TYPE=X-\xc3\xa9:http://example.com/a\r\n"
        "END:VCARD\r\n";
    vcardcomponent *card = vcardparser_parse_string(str);
    vcardvalue *geo;

    geo = vcardvalue_new_from_string(VCARD_GEO_VALUE, "\302\2401.5;2.5");
    assert(geo == NULL);
    geo = vcardvalue_new_from_string(VCARD_GEO_VALUE, "1.5; 2.5");
    assert(geo != NULL);
    vcardvalue_free(geo);

    assert(card);
    vcardcomponent_transform(card, VCARD_VERSION_30);
    assert_str_equals(want_v3, vcardcomponent_as_vcard_string(card));
    vcardcomponent_transform(card, VCARD_VERSION_40);
    assert_str_equals(str, vcardcomponent_as_vcard_string(card));
    vcardcomponent_free(card);
}

static void test_unrepresentable_param_value(void)
{
    /* RFC 6350 requires PREF in 1..100; RFC 6715 disallows INDEX 0.
       PREF=0, INDEX=0, and a non-digit INTEGER such as PREF=. are all
       rejected and the whole property is removed. A valid PREF=1 and
       INDEX=1;LANGUAGE=en still exercise printing and normalize with
       two parameters. Use the non-_r getters so the test does not leak. */
    const char *str =
        "BEGIN:VCARD\r\n"
        "VERSION:4.0\r\n"
        "FN:foo\r\n"
        "TEL;PREF=1;TYPE=work:tel:+1-555-0100\r\n"
        "TEL;PREF=0;TYPE=home:tel:+1-555-0101\r\n"
        "EMAIL;TYPE=home;PREF=.:foo@example.com\r\n"
        "NOTE;INDEX=1;LANGUAGE=en:hello\r\n"
        "NOTE;INDEX=0;LANGUAGE=fr:bye\r\n"
        "END:VCARD\r\n";
    vcardcomponent *card = vcardparser_parse_string(str);
    vcardproperty *prop;

    assert(card);

    /* PREF=0, PREF=., and INDEX=0 are rejected at parse time. eatline
       keeps each to a single X-LIC-ERROR (no leftover empty-name
       property parse error after INDEX=0;LANGUAGE=fr). */
    assert(vcardcomponent_get_first_property(card, VCARD_EMAIL_PROPERTY) == NULL);
    {
        int nerr = 0;
        int ntel = 0;
        int nnote = 0;

        for (prop = vcardcomponent_get_first_property(card, VCARD_XLICERROR_PROPERTY);
             prop;
             prop = vcardcomponent_get_next_property(card, VCARD_XLICERROR_PROPERTY)) {
            vcardparameter *errtype =
                vcardproperty_get_first_parameter(prop, VCARD_XLICERRORTYPE_PARAMETER);

            nerr++;
            assert(errtype);
            assert(vcardparameter_get_xlicerrortype(errtype) ==
                   VCARD_XLICERRORTYPE_PARAMETERVALUEPARSEERROR);
        }
        assert(nerr == 3);

        for (prop = vcardcomponent_get_first_property(card, VCARD_TEL_PROPERTY);
             prop;
             prop = vcardcomponent_get_next_property(card, VCARD_TEL_PROPERTY)) {
            ntel++;
            assert_str_equals("1", vcardproperty_get_parameter_as_string(prop, "PREF"));
        }
        assert(ntel == 1);

        for (prop = vcardcomponent_get_first_property(card, VCARD_NOTE_PROPERTY);
             prop;
             prop = vcardcomponent_get_next_property(card, VCARD_NOTE_PROPERTY)) {
            nnote++;
            assert_str_equals("1", vcardproperty_get_parameter_as_string(prop, "INDEX"));
            assert(vcardproperty_get_first_parameter(prop, VCARD_LANGUAGE_PARAMETER));
        }
        assert(nnote == 1);
    }

    vcardcomponent_normalize(card);

    assert(vcardcomponent_get_first_property(card, VCARD_EMAIL_PROPERTY) == NULL);

    prop = vcardcomponent_get_first_property(card, VCARD_NOTE_PROPERTY);
    assert(prop);
    assert(vcardcomponent_get_next_property(card, VCARD_NOTE_PROPERTY) == NULL);
    assert_str_equals("1", vcardproperty_get_parameter_as_string(prop, "INDEX"));
    assert(vcardproperty_get_first_parameter(prop, VCARD_LANGUAGE_PARAMETER));

    prop = vcardcomponent_get_first_property(card, VCARD_TEL_PROPERTY);
    assert(prop);
    assert(vcardcomponent_get_next_property(card, VCARD_TEL_PROPERTY) == NULL);
    assert_str_equals("1", vcardproperty_get_parameter_as_string(prop, "PREF"));

    vcardcomponent_free(card);

    /* Programmatic constructor rejects a non-digit or zero INTEGER value. */
    {
        vcardparameter *param = vcardparameter_new_from_value_string(VCARD_PREF_PARAMETER, ".");

        assert(param == NULL);
        param = vcardparameter_new_from_value_string(VCARD_PREF_PARAMETER, "0");
        assert(param == NULL);
        param = vcardparameter_new_from_value_string(VCARD_INDEX_PARAMETER, "0");
        assert(param == NULL);
        param = vcardparameter_new_from_value_string(VCARD_PREF_PARAMETER, "1");
        assert(param);
        assert_str_equals("PREF=1", vcardparameter_as_vcard_string(param));
        vcardparameter_free(param);
        param = vcardparameter_new_from_value_string(VCARD_INDEX_PARAMETER, "1");
        assert(param);
        assert_str_equals("INDEX=1", vcardparameter_as_vcard_string(param));
        vcardparameter_free(param);
    }
}

static void test_count_properties_altid_scope(void)
{
    /* ALTID is scoped to properties of the same name (RFC 6350), so
       FN;ALTID=1 and N;ALTID=1 are not alternatives of each other,
       while the two TITLE;ALTID=2 properties are. */
    const char *str =
        "BEGIN:VCARD\r\n"
        "FN;ALTID=1:John Doe\r\n"
        "N;ALTID=1:Doe;John;;;\r\n"
        "TITLE;ALTID=2:Manager\r\n"
        "TITLE;ALTID=2:Director\r\n"
        "END:VCARD\r\n";

    vcardcomponent *card = vcardparser_parse_string(str);
    assert(card);
    assert(vcardcomponent_count_properties(card, VCARD_ANY_PROPERTY, 1) == 3);
    assert(vcardcomponent_count_properties(card, VCARD_TITLE_PROPERTY, 1) == 1);
    assert(vcardcomponent_count_properties(card, VCARD_ANY_PROPERTY, 0) == 4);
    vcardcomponent_free(card);
}

int main(int argc, const char **argv)
{
    vcardcomponent *card;
    const char *file;

    if (argc != 2) {
        file = TEST_DATADIR "/test.vcf";
    } else {
        file = argv[1];
    }

    if (!test_parse_file(file)) {
        return 1;
    }
    card = test_comp_vanew();
    if (!card) {
        return 1;
    }
    test_add_props(card);
    test_n_restriction(card);
    test_v3_to_v4(card);
    test_v4_to_v3_pref_member();
    test_ignore_backslash_at_eol();
    test_parse_no_nested();
    test_parse_multi();
    test_clone_subcomponents();
    test_clone_structured_param();
    test_clone_textlist();
    test_independent_text_list_limit();
    test_integer_value_range();
    test_time_from_string();
    test_non_ascii_ctype();
    test_unrepresentable_param_value();
    test_count_properties_altid_scope();

    vcardcomponent_free(card);

    return 0;
}
