/*======================================================================
 FILE: icalcomponent.c
 CREATOR: eric 28 April 1999

 SPDX-FileCopyrightText: 2000, Eric Busboom <eric@civicknowledge.com>
 SPDX-License-Identifier: LGPL-2.1-only OR MPL-2.0
======================================================================*/

/**
 * @file icalcomponent.c
 * @brief Implements the data structure for iCalendar components
 */

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include "icalcomponent.h"
#include "icalerror_p.h"
#include "icalerror.h"
#include "icallimits.h"
#include "icalmemory.h"
#include "icalparser.h"
#include "icalpvl_p.h"
#include "icalrestriction.h"
#include "icaltime_p.h"
#include "icaltimezone.h"
#include "icaltypes_p.h"

#include <assert.h>
#include <stdlib.h>
#include <limits.h>

struct icalcomponent_impl {
    icalstructuretype id;
    icalcomponent_kind kind;
    char *x_name; /* also used for ICAL_IANA_COMPONENT */
    icalpvl_list properties;
    icalpvl_elem property_iterator;
    icalpvl_list components;
    icalpvl_elem component_iterator;
    struct icalcomponent_impl *parent;

    /** An array of icaltimezone structs. We use this so we can do fast
           lookup of timezones using binary searches. timezones_sorted is
           set to 0 whenever we add a timezone, so we remember to sort the
           array before doing a binary search. */
    icalarray *timezones;
    int timezones_sorted;
};

static void icalcomponent_add_children(icalcomponent *impl, va_list args);
static icalcomponent *icalcomponent_new_impl(icalcomponent_kind kind);

static bool icalcomponent_merge_vtimezone(icalcomponent *comp,
                                          icalcomponent *vtimezone, icalstrarray *tzids_to_rename);
static bool icalcomponent_handle_conflicting_vtimezones(icalcomponent *comp,
                                                        icalcomponent *vtimezone,
                                                        icalproperty *tzid_prop,
                                                        const char *tzid,
                                                        icalstrarray *tzids_to_rename);
static size_t icalcomponent_get_tzid_prefix_len(const char *tzid);
static void icalcomponent_rename_tzids(icalcomponent *comp, icalstrarray *rename_table);
static void icalcomponent_rename_tzids_callback(icalparameter *param, void *data);
static int icalcomponent_compare_vtimezones(icalcomponent *vtimezone1, icalcomponent *vtimezone2);
static int icalcomponent_compare_timezone_fn(const void *elem1, const void *elem2);

void icalcomponent_add_children(icalcomponent *impl, va_list args)
{
    void *vp;

    while ((vp = va_arg(args, void *)) != 0) {
        icalassert(icalcomponent_isa_component(vp) || icalproperty_isa_property(vp));

        if (icalcomponent_isa_component(vp)) {
            icalcomponent_add_component(impl, (icalcomponent *)vp);

        } else if (icalproperty_isa_property(vp)) {
            icalcomponent_add_property(impl, (icalproperty *)vp);
        }
    }
}

static icalcomponent *icalcomponent_new_impl(icalcomponent_kind kind)
{
    icalcomponent *comp;

    if (!icalcomponent_kind_is_valid(kind)) {
        return NULL;
    }

    if ((comp = (icalcomponent *)icalmemory_new_buffer(sizeof(icalcomponent))) == 0) {
        icalerror_set_errno(ICAL_NEWFAILED_ERROR);
        return 0;
    }

    memset(comp, 0, sizeof(icalcomponent));

    comp->id = ICAL_STRUCTURE_TYPE_COMPONENT;
    comp->kind = kind;
    comp->properties = icalpvl_newlist();
    if (!comp->properties) {
        icalmemory_free_buffer(comp);
        return 0;
    }

    comp->components = icalpvl_newlist();
    if (!comp->components) {
        icalpvl_free(comp->properties);
        icalmemory_free_buffer(comp);
        return 0;
    }

    comp->timezones_sorted = 1;

    return comp;
}

icalcomponent *icalcomponent_new(icalcomponent_kind kind)
{
    return icalcomponent_new_impl(kind);
}

icalcomponent *icalcomponent_vanew(icalcomponent_kind kind, ...)
{
    /* See https://github.com/libical/libical/issues/585. Caller must pass NULL as final argument */

    va_list args;

    icalcomponent *impl = icalcomponent_new_impl(kind);

    if (impl == 0) {
        return 0;
    }

    va_start(args, kind);
    icalcomponent_add_children(impl, args);
    va_end(args);

    return impl;
}

icalcomponent *icalcomponent_new_from_string(const char *str)
{
    return icalparser_parse_string(str);
}

icalcomponent *icalcomponent_clone(const icalcomponent *old)
{
    icalcomponent *clone;
    const icalcomponent *c;
    const icalproperty *p;
    icalpvl_elem itr;

    icalerror_check_arg_rz((old != 0), "component");

    clone = icalcomponent_new_impl(old->kind);

    if (clone == 0) {
        return 0;
    }

    if (old->x_name) {
        clone->x_name = icalmemory_strdup(old->x_name);
    }

    for (itr = icalpvl_head(old->properties); itr != 0; itr = icalpvl_next(itr)) {
        p = (icalproperty *)icalpvl_data(itr);
        icalcomponent_add_property(clone, icalproperty_clone(p));
    }

    for (itr = icalpvl_head(old->components); itr != 0; itr = icalpvl_next(itr)) {
        c = (icalcomponent *)icalpvl_data(itr);
        icalcomponent_add_component(clone, icalcomponent_clone(c));
    }

    return clone;
}

icalcomponent *icalcomponent_new_x(const char *x_name)
{
    icalcomponent *comp = icalcomponent_new_impl(ICAL_X_COMPONENT);

    if (!comp) {
        return 0;
    }
    comp->x_name = icalmemory_strdup(x_name);
    return comp;
}

icalcomponent *icalcomponent_new_iana(const char *iana_name)
{
    icalcomponent *comp = icalcomponent_new_impl(ICAL_IANA_COMPONENT);

    if (!comp) {
        return 0;
    }
    comp->x_name = icalmemory_strdup(iana_name);
    return comp;
}

void icalcomponent_free(icalcomponent *c)
{
    icalcomponent *comp;

    icalerror_check_arg_rv((c != 0), "component");

    if (c->parent != 0) {
        return;
    }

    if (c->properties != 0) {
        icalproperty *prop;
        while ((prop = icalpvl_pop(c->properties)) != 0) {
            icalproperty_set_parent(prop, 0);
            icalproperty_free(prop);
        }
        icalpvl_free(c->properties);
    }

    while ((comp = icalpvl_data(icalpvl_head(c->components))) != 0) {
        icalcomponent_remove_component(c, comp);
        icalcomponent_free(comp);
    }

    icalpvl_free(c->components);

    icalmemory_free_buffer(c->x_name);

    icaltimezone_array_free(c->timezones);
    c->timezones = 0;

    c->kind = ICAL_NO_COMPONENT;
    c->properties = 0;
    c->property_iterator = 0;
    c->components = 0;
    c->component_iterator = 0;
    c->x_name = 0;
    c->id = ICAL_STRUCTURE_TYPE_COMPONENT_EMPTY;
    c->timezones = NULL;

    icalmemory_free_buffer(c);
}

char *icalcomponent_as_ical_string(const icalcomponent *component)
{
    char *buf;

    buf = icalcomponent_as_ical_string_r(component);
    if (buf) {
        icalmemory_add_tmp_buffer(buf);
    }
    return buf;
}

char *icalcomponent_as_ical_string_r(const icalcomponent *component)
{
    char *buf;
    size_t buf_size = 1024;
    char *buf_ptr = 0;
    icalpvl_elem itr;

    /* RFC5545 explicitly says that the newline is *ALWAYS* a \r\n (CRLF)!!!! */
    const char newline[] = "\r\n";

    const icalcomponent *c;
    icalproperty *p;
    icalcomponent_kind kind = icalcomponent_isa(component);

    const char *kind_string;

    icalerror_check_arg_rz((component != 0), "component");
    icalerror_check_arg_rz((kind != ICAL_NO_COMPONENT), "component kind is ICAL_NO_COMPONENT");

    if (kind == ICAL_X_COMPONENT || kind == ICAL_IANA_COMPONENT) {
        kind_string = component->x_name;
    } else {
        kind_string = icalcomponent_kind_to_string(kind);
    }

    icalerror_check_arg_rz((kind_string != 0), "Unknown kind of component");

    buf = icalmemory_new_buffer(buf_size);
    if (buf == NULL) {
        return NULL;
    }

    buf_ptr = buf;

    icalmemory_append_string(&buf, &buf_ptr, &buf_size, "BEGIN:");
    icalmemory_append_string(&buf, &buf_ptr, &buf_size, kind_string);
    icalmemory_append_string(&buf, &buf_ptr, &buf_size, newline);

    for (itr = icalpvl_head(component->properties); itr != 0; itr = icalpvl_next(itr)) {
        char *tmp_buf;

        p = (icalproperty *)icalpvl_data(itr);

        icalerror_assert((p != 0), "Got a null property");
        tmp_buf = icalproperty_as_ical_string_r(p);

        icalmemory_append_string(&buf, &buf_ptr, &buf_size, tmp_buf);
        icalmemory_free_buffer(tmp_buf);
    }

    for (itr = icalpvl_head(component->components); itr != 0; itr = icalpvl_next(itr)) {
        char *tmp_buf;

        c = (icalcomponent *)icalpvl_data(itr);

        tmp_buf = icalcomponent_as_ical_string_r(c);
        if (tmp_buf != NULL) {
            icalmemory_append_string(&buf, &buf_ptr, &buf_size, tmp_buf);
            icalmemory_free_buffer(tmp_buf);
        }
    }

    icalmemory_append_string(&buf, &buf_ptr, &buf_size, "END:");
    icalmemory_append_string(&buf, &buf_ptr, &buf_size, kind_string);
    icalmemory_append_string(&buf, &buf_ptr, &buf_size, newline);

    return buf;
}

bool icalcomponent_is_valid(const icalcomponent *component)
{
    if (component) {
        if ((component->id == ICAL_STRUCTURE_TYPE_COMPONENT) && component->kind != ICAL_NO_COMPONENT) {
            return true;
        }
    }
    return false;
}

icalcomponent_kind icalcomponent_isa(const icalcomponent *component)
{
    icalerror_check_arg_rx((component != 0), "component", ICAL_NO_COMPONENT);

    return component->kind;
}

bool icalcomponent_isa_component(const void *component)
{
    const icalcomponent *impl = component;

    icalerror_check_arg_rz((component != 0), "component");

    return (impl->id == ICAL_STRUCTURE_TYPE_COMPONENT);
}

void icalcomponent_set_x_name(icalcomponent *comp, const char *name)
{
    icalerror_check_arg_rv((name != 0), "name");
    icalerror_check_arg_rv((comp != 0), "comp");

    free(comp->x_name);
    comp->x_name = icalmemory_strdup(name);

    if (comp->x_name == 0) {
        icalerror_set_errno(ICAL_NEWFAILED_ERROR);
    }
}

const char *icalcomponent_get_x_name(const icalcomponent *comp)
{
    icalerror_check_arg_rz((comp != 0), "comp");

    return comp->x_name;
}

void icalcomponent_set_iana_name(icalcomponent *comp, const char *name)
{
    icalerror_check_arg_rv((name != 0), "name");
    icalerror_check_arg_rv((comp != 0), "comp");
    icalerror_check_arg_rv((comp->kind == ICAL_IANA_COMPONENT), "comp->kind");

    icalmemory_free_buffer(comp->x_name);
    comp->x_name = icalmemory_strdup(name);

    if (comp->x_name == 0) {
        icalerror_set_errno(ICAL_NEWFAILED_ERROR);
    }
}

const char *icalcomponent_get_iana_name(const icalcomponent *comp)
{
    icalerror_check_arg_rz((comp != 0), "comp");
    icalerror_check_arg_rz((comp->kind == ICAL_IANA_COMPONENT), "comp->kind");

    return comp->x_name;
}

const char *icalcomponent_get_component_name(const icalcomponent *comp)
{
    char *buf;

    buf = icalcomponent_get_component_name_r(comp);
    icalmemory_add_tmp_buffer(buf);
    return buf;
}

char *icalcomponent_get_component_name_r(const icalcomponent *comp)
{
    const char *component_name = 0;
    size_t buf_size = 256;
    char *buf;
    char *buf_ptr;

    icalerror_check_arg_rz((comp != 0), "comp");

    buf = icalmemory_new_buffer(buf_size);
    buf_ptr = buf;

    if ((comp->kind == ICAL_X_COMPONENT || comp->kind == ICAL_IANA_COMPONENT) &&
        comp->x_name != 0) {
        component_name = comp->x_name;
    } else {
        component_name = icalcomponent_kind_to_string(comp->kind);
    }

    if (component_name == 0) {
        icalerror_set_errno(ICAL_MALFORMEDDATA_ERROR);
        icalmemory_free_buffer(buf);
        return 0;

    } else {
        /* _append_string will automatically grow the buffer if
           component_name is longer than the initial buffer size */
        icalmemory_append_string(&buf, &buf_ptr, &buf_size, component_name);
    }

    return buf;
}

void icalcomponent_add_property(icalcomponent *component, icalproperty *property)
{
    icalerror_check_arg_rv((component != 0), "component");
    icalerror_check_arg_rv((property != 0), "property");

    icalerror_assert((!icalproperty_get_parent(property)),
                     "The property has already been added to a component. "
                     "Remove the property with icalcomponent_remove_property "
                     "before calling icalcomponent_add_property");

    icalproperty_set_parent(property, component);

    icalpvl_push(component->properties, property);
}

void icalcomponent_remove_property(icalcomponent *component, icalproperty *property)
{
    icalpvl_elem itr, next_itr;

    icalerror_check_arg_rv((component != 0), "component");
    icalerror_check_arg_rv((property != 0), "property");

    if (icalproperty_get_parent(property) == 0) {
        return;
    }

    for (itr = icalpvl_head(component->properties); itr != 0; itr = next_itr) {
        next_itr = icalpvl_next(itr);

        if (icalpvl_data(itr) == (void *)property) {
            if (component->property_iterator == itr) {
                component->property_iterator = icalpvl_next(itr);
            }

            (void)icalpvl_remove(component->properties, itr);
            icalproperty_set_parent(property, 0);
        }
    }
}

void icalcomponent_remove_property_by_kind(icalcomponent *component, icalproperty_kind kind)
{
    icalpvl_elem itr, next_itr;

    icalerror_check_arg_rv((component != 0), "component");

    for (itr = icalpvl_head(component->properties); itr != 0; itr = next_itr) {
        next_itr = icalpvl_next(itr);

        icalproperty *property = icalpvl_data(itr);
        if (kind == ICAL_ANY_PROPERTY || icalproperty_isa(property) == kind) {
            if (component->property_iterator == itr) {
                component->property_iterator = icalpvl_next(itr);
            }

            (void)icalpvl_remove(component->properties, itr);
            icalproperty_set_parent(property, 0);
            icalproperty_free(property);
        }
    }
}

int icalcomponent_count_properties(icalcomponent *component, icalproperty_kind kind)
{
    int count = 0;
    icalpvl_elem itr;

    icalerror_check_arg_rz((component != 0), "component");

    for (itr = icalpvl_head(component->properties); itr != 0; itr = icalpvl_next(itr)) {
        if (kind == icalproperty_isa((icalproperty *)icalpvl_data(itr)) || kind == ICAL_ANY_PROPERTY) {
            count++;
        }
    }

    return count;
}

icalproperty *icalcomponent_get_current_property(icalcomponent *component)
{
    icalerror_check_arg_rz((component != 0), "component");

    if (component->property_iterator == 0) {
        return 0;
    }

    return (icalproperty *)icalpvl_data(component->property_iterator);
}

icalproperty *icalcomponent_get_first_property(icalcomponent *c, icalproperty_kind kind)
{
    icalerror_check_arg_rz((c != 0), "component");

    for (c->property_iterator = icalpvl_head(c->properties);
         c->property_iterator != 0; c->property_iterator = icalpvl_next(c->property_iterator)) {
        icalproperty *p = (icalproperty *)icalpvl_data(c->property_iterator);

        if (icalproperty_isa(p) == kind || kind == ICAL_ANY_PROPERTY) {
            return p;
        }
    }
    return 0;
}

icalproperty *icalcomponent_get_next_property(icalcomponent *c, icalproperty_kind kind)
{
    icalerror_check_arg_rz((c != 0), "component");

    if (c->property_iterator == 0) {
        return 0;
    }

    for (c->property_iterator = icalpvl_next(c->property_iterator);
         c->property_iterator != 0; c->property_iterator = icalpvl_next(c->property_iterator)) {
        icalproperty *p = (icalproperty *)icalpvl_data(c->property_iterator);

        if (icalproperty_isa(p) == kind || kind == ICAL_ANY_PROPERTY) {
            return p;
        }
    }

    return 0;
}

void icalcomponent_add_component(icalcomponent *parent, icalcomponent *child)
{
    icalerror_check_arg_rv((parent != 0), "parent");
    icalerror_check_arg_rv((child != 0), "child");

    if (child->parent != 0) {
        icalerror_set_errno(ICAL_USAGE_ERROR);
    }

    child->parent = parent;

    /* Fix for Mozilla - bug 327602 */
    if (child->kind != ICAL_VTIMEZONE_COMPONENT) {
        icalpvl_push(parent->components, child);
    } else {
        /* VTIMEZONES should be first in the resulting VCALENDAR. */
        icalpvl_unshift(parent->components, child);

        /* Add the VTIMEZONE to our array. */
        /* FIXME: Currently we are also creating this array when loading in
           a builtin VTIMEZONE, when we don't need it. */
        if (!parent->timezones) {
            parent->timezones = icaltimezone_array_new();
        }

        if (parent->timezones) {
            icaltimezone_array_append_from_vtimezone(parent->timezones, child);
        }

        /* Flag that we need to sort it before doing any binary searches. */
        parent->timezones_sorted = 0;
    }
}

void icalcomponent_remove_component(icalcomponent *parent, icalcomponent *child)
{
    icalpvl_elem itr, next_itr;

    icalerror_check_arg_rv((parent != 0), "parent");
    icalerror_check_arg_rv((child != 0), "child");

    /* If the component is a VTIMEZONE, remove it from our array as well. */
    if (child->kind == ICAL_VTIMEZONE_COMPONENT) {
        icaltimezone *zone;
        size_t i, num_elements;

        num_elements = parent->timezones ? parent->timezones->num_elements : 0;
        for (i = 0; i < num_elements; i++) {
            zone = icalarray_element_at(parent->timezones, i);
            if (icaltimezone_get_component(zone) == child) {
                icaltimezone_free(zone, 0);
                icalarray_remove_element_at(parent->timezones, i);
                break;
            }
        }
    }

    for (itr = icalpvl_head(parent->components); itr != 0; itr = next_itr) {
        next_itr = icalpvl_next(itr);

        if (icalpvl_data(itr) == (void *)child) {
            if (parent->component_iterator == itr) {
                /* Don't let the current iterator become invalid */

                /* HACK. The semantics for this are troubling. */
                parent->component_iterator = icalpvl_next(parent->component_iterator);
            }
            (void)icalpvl_remove(parent->components, itr);
            child->parent = 0;
            break;
        }
    }
}

int icalcomponent_count_components(icalcomponent *component, icalcomponent_kind kind)
{
    int count = 0;
    icalpvl_elem itr;

    icalerror_check_arg_rz((component != 0), "component");

    for (itr = icalpvl_head(component->components); itr != 0; itr = icalpvl_next(itr)) {
        if (kind == icalcomponent_isa((icalcomponent *)icalpvl_data(itr)) ||
            kind == ICAL_ANY_COMPONENT) {
            count++;
        }
    }

    return count;
}

icalcomponent *icalcomponent_get_current_component(icalcomponent *component)
{
    icalerror_check_arg_rz((component != 0), "component");

    if (component->component_iterator == 0) {
        return 0;
    }

    return (icalcomponent *)icalpvl_data(component->component_iterator);
}

icalcomponent *icalcomponent_get_first_component(icalcomponent *c, icalcomponent_kind kind)
{
    icalerror_check_arg_rz((c != 0), "component");

    for (c->component_iterator = icalpvl_head(c->components);
         c->component_iterator != 0; c->component_iterator = icalpvl_next(c->component_iterator)) {
        icalcomponent *p = (icalcomponent *)icalpvl_data(c->component_iterator);

        if (icalcomponent_isa(p) == kind || kind == ICAL_ANY_COMPONENT) {
            return p;
        }
    }

    return 0;
}

icalcomponent *icalcomponent_get_next_component(icalcomponent *c, icalcomponent_kind kind)
{
    icalerror_check_arg_rz((c != 0), "component");

    if (c->component_iterator == 0) {
        return 0;
    }

    for (c->component_iterator = icalpvl_next(c->component_iterator);
         c->component_iterator != 0; c->component_iterator = icalpvl_next(c->component_iterator)) {
        icalcomponent *p = (icalcomponent *)icalpvl_data(c->component_iterator);

        if (icalcomponent_isa(p) == kind || kind == ICAL_ANY_COMPONENT) {
            return p;
        }
    }

    return 0;
}

icalcomponent *icalcomponent_get_first_real_component(const icalcomponent *c)
{
    icalcomponent *comp;
    icalcomponent *cin = (icalcomponent *)c;

    for (comp = icalcomponent_get_first_component(cin, ICAL_ANY_COMPONENT);
         comp != 0; comp = icalcomponent_get_next_component(cin, ICAL_ANY_COMPONENT)) {
        icalcomponent_kind kind = icalcomponent_isa(comp);

        if (kind == ICAL_VEVENT_COMPONENT ||
            kind == ICAL_VTODO_COMPONENT ||
            kind == ICAL_VJOURNAL_COMPONENT ||
            kind == ICAL_VFREEBUSY_COMPONENT ||
            kind == ICAL_VAVAILABILITY_COMPONENT ||
            kind == ICAL_VPOLL_COMPONENT ||
            kind == ICAL_VPATCH_COMPONENT ||
            kind == ICAL_VQUERY_COMPONENT || kind == ICAL_VAGENDA_COMPONENT) {
            return comp;
        }
    }
    return 0;
}

icaltime_span icalcomponent_get_span(icalcomponent *comp)
{
    const icalcomponent *inner;
    icalcomponent_kind kind;
    icaltime_span span;
    struct icaltimetype start, end;

    span.start = 0;
    span.end = 0;
    span.is_busy = 1;

    /* initial Error checking */
    if (comp == NULL) {
        return span;
    }

    /* FIXME this might go away */
    kind = icalcomponent_isa(comp);
    if (kind == ICAL_VCALENDAR_COMPONENT) {
        inner = icalcomponent_get_first_real_component(comp);

        /* Maybe there is a VTIMEZONE in there */
        if (inner == 0) {
            inner = icalcomponent_get_first_component(comp, ICAL_VTIMEZONE_COMPONENT);
        }

    } else {
        inner = comp;
    }

    if (inner == 0) {
        icalerror_set_errno(ICAL_MALFORMEDDATA_ERROR);
        /*icalerror_warn("icalcomponent_get_span: no component specified, \
or empty VCALENDAR component"); */
        return span;
    }

    kind = icalcomponent_isa(inner);

    if (!(kind == ICAL_VEVENT_COMPONENT ||
          kind == ICAL_VJOURNAL_COMPONENT ||
          kind == ICAL_VTODO_COMPONENT || kind == ICAL_VFREEBUSY_COMPONENT)) {
        icalerror_set_errno(ICAL_MALFORMEDDATA_ERROR);
        /*icalerror_warn("icalcomponent_get_span: no component specified, \
or empty VCALENDAR component"); */
        return span;
    }

    /* Get to work. starting with DTSTART */
    start = icalcomponent_get_dtstart(comp);
    if (icaltime_is_null_time(start)) {
        return span;
    }
    span.start = icaltime_as_timet_with_zone(start, icaltimezone_get_utc_timezone());

    /* The end time could be specified as either a DTEND, a DURATION, or be missing */
    /* icalcomponent_get_dtend takes care of these cases. */
    end = icalcomponent_get_dtend(comp);

    span.end = icaltime_as_timet_with_zone(end, icaltimezone_get_utc_timezone());
    if (icaltime_is_date(start)) {
        /* Until the end of the day */
        span.end -= 1;
    }

    return span;
}

/*
 * Exclusion checker with persistent EXRULE iterators.
 *
 * icalproperty_recurrence_is_excluded() used to create a fresh EXRULE
 * iterator for every occurrence and walk it from DTSTART up to the
 * occurrence being tested.  When icalcomponent_foreach_recurrence()
 * expands N occurrences of a component that also carries an EXRULE,
 * that makes the expansion O(N^2): a ~250 byte VEVENT with
 * RRULE:FREQ=DAILY;COUNT=4000 and a non-matching daily EXRULE took
 * ~16.6s, while the same event without the EXRULE took ~0.02s.
 *
 * The occurrences handed to the checker by foreach_recurrence() are
 * in non-decreasing time order (the RRULE stream and the sorted RDATE
 * stream are merged by start time), so each EXRULE iterator only ever
 * needs to move forward.  Keeping one iterator per EXRULE for the
 * whole expansion makes the total EXRULE work linear in the number of
 * EXRULE occurrences actually passed.  The public single-shot API
 * keeps its exact semantics by building a throwaway checker.
 */
struct icalexrule_state {
    icalrecur_iterator *itr;
    struct icaltimetype next; /* next unconsumed EXRULE time, or null */
};

struct icalexclusion_checker {
    icalcomponent *comp;
    struct icalexrule_state *exrules;
    size_t num_exrules;
};

static void icalexclusion_checker_free(struct icalexclusion_checker *checker)
{
    size_t i;

    if (checker == NULL) {
        return;
    }
    for (i = 0; i < checker->num_exrules; i++) {
        if (checker->exrules[i].itr != NULL) {
            icalrecur_iterator_free(checker->exrules[i].itr);
        }
    }
    free(checker->exrules);
    free(checker);
}

static struct icalexclusion_checker *icalexclusion_checker_new(icalcomponent *comp,
                                                               struct icaltimetype *dtstart)
{
    struct icalexclusion_checker *checker;
    icalproperty *exrule;
    icalpvl_elem property_iterator = comp->property_iterator;
    size_t count = 0;

    checker = calloc(1, sizeof(*checker));
    if (checker == NULL) {
        icalerror_set_errno(ICAL_ALLOCATION_ERROR);
        return NULL;
    }
    checker->comp = comp;

    for (exrule = icalcomponent_get_first_property(comp, ICAL_EXRULE_PROPERTY);
         exrule != NULL; exrule = icalcomponent_get_next_property(comp, ICAL_EXRULE_PROPERTY)) {
        if (icalproperty_get_exrule(exrule) != NULL) {
            count++;
        }
    }
    if (count > 0) {
        checker->exrules = calloc(count, sizeof(*checker->exrules));
        if (checker->exrules == NULL) {
            icalerror_set_errno(ICAL_ALLOCATION_ERROR);
            free(checker);
            comp->property_iterator = property_iterator;
            return NULL;
        }
    }

    for (exrule = icalcomponent_get_first_property(comp, ICAL_EXRULE_PROPERTY);
         exrule != NULL; exrule = icalcomponent_get_next_property(comp, ICAL_EXRULE_PROPERTY)) {
        struct icalrecurrencetype *recur = icalproperty_get_exrule(exrule);

        if (recur != NULL) {
            struct icalexrule_state *state = &checker->exrules[checker->num_exrules++];

            state->itr = icalrecur_iterator_new(recur, *dtstart);
            state->next = (state->itr != NULL) ? icalrecur_iterator_next(state->itr)
                                               : icaltime_null_time();
        }
    }
    comp->property_iterator = property_iterator;
    return checker;
}

/*
 * Test one occurrence.  Successive calls on the same checker must use
 * non-decreasing recurtime values; a single call (the public API) is
 * trivially satisfied.
 */
static bool icalexclusion_checker_is_excluded(struct icalexclusion_checker *checker,
                                              struct icaltimetype *recurtime)
{
    icalcomponent *comp = checker->comp;
    icalproperty *exdate;
    icalpvl_elem property_iterator = comp->property_iterator;
    size_t i;

    /** first test against the exdate values **/
    for (exdate = icalcomponent_get_first_property(comp, ICAL_EXDATE_PROPERTY);
         exdate != NULL; exdate = icalcomponent_get_next_property(comp, ICAL_EXDATE_PROPERTY)) {
        struct icaltimetype exdatetime = icalproperty_get_datetime_with_component(exdate, comp);

        if ((icaltime_is_date(exdatetime) &&
             icaltime_compare_date_only(*recurtime, exdatetime) == 0) ||
            (icaltime_compare(*recurtime, exdatetime) == 0)) {
            /** MATCHED **/
            comp->property_iterator = property_iterator;
            return true;
        }
    }

    /** Now test against the EXRULEs, advancing each iterator only
        as far as this occurrence. **/
    for (i = 0; i < checker->num_exrules; i++) {
        struct icalexrule_state *state = &checker->exrules[i];

        while (!icaltime_is_null_time(state->next) &&
               icaltime_compare(state->next, *recurtime) < 0) {
            state->next = icalrecur_iterator_next(state->itr);
        }
        if (!icaltime_is_null_time(state->next) &&
            icaltime_compare(state->next, *recurtime) == 0) {
            comp->property_iterator = property_iterator;
            return true;
            /** MATCH **/
        }
    }
    comp->property_iterator = property_iterator;

    return false; /* no matches */
}

bool icalproperty_recurrence_is_excluded(icalcomponent *comp,
                                         struct icaltimetype *dtstart,
                                         struct icaltimetype *recurtime)
{
    struct icalexclusion_checker *checker;
    bool excluded;

    if (comp == NULL || dtstart == NULL || recurtime == NULL || icaltime_is_null_time(*recurtime)) {
        /* BAD DATA */
        return true;
    }

    checker = icalexclusion_checker_new(comp, dtstart);
    if (checker == NULL) {
        return true;
    }
    excluded = icalexclusion_checker_is_excluded(checker, recurtime);
    icalexclusion_checker_free(checker);
    return excluded;
}

/**
 * @brief Returns the busy status based on the TRANSP property.
 *
 * @param comp   A valid icalcomponent.
 *
 * @return true if the event is a busy item, false if it is not.
 */
static bool icalcomponent_is_busy(icalcomponent *comp)
{
    const icalproperty *transp;
    enum icalproperty_status status;
    bool ret = true;

    /** @todo check access control here, converting busy->free if the
     permissions do not allow access... */

    /* Is this a busy time?  Check the TRANSP property */
    transp = icalcomponent_get_first_property(comp, ICAL_TRANSP_PROPERTY);

    if (transp) {
        icalvalue *transp_val = icalproperty_get_value(transp);

        switch (icalvalue_get_transp(transp_val)) {
        case ICAL_TRANSP_OPAQUE:
        case ICAL_TRANSP_OPAQUENOCONFLICT:
        case ICAL_TRANSP_NONE:
            ret = true;
            break;
        case ICAL_TRANSP_TRANSPARENT:
        case ICAL_TRANSP_TRANSPARENTNOCONFLICT:
            ret = false;
            break;
        default:
            ret = false;
            break;
        }
    }
    status = icalcomponent_get_status(comp);
    if (ret && status != ICAL_STATUS_NONE) {
        switch (status) {
        case ICAL_STATUS_CANCELLED:
        case ICAL_STATUS_TENTATIVE:
            ret = false;
            break;
        default:
            break;
        }
    }
    return ret;
}

static struct icaltimetype icaltime_with_time(const struct icaltimetype t, int hour, int minutes, int seconds)
{
    struct icaltimetype ret = t;
    ret.hour = hour;
    ret.minute = minutes;
    ret.second = seconds;
    ret.is_date = 0;
    return ret;
}

static struct icaltimetype icaltime_at_midnight(const struct icaltimetype t)
{
    return icaltime_with_time(t, 0, 0, 0);
}

static icaltime_span icaltime_span_from_time(const struct icaltimetype t, const struct icaldurationtype d)
{
    icaltime_span ret = {0};

    ret.start =
        icaltime_as_timet_with_zone(t,
                                    t.zone ? t.zone : icaltimezone_get_utc_timezone());
    ret.end =
        icaltime_as_timet_with_zone(
            icalduration_extend(t, d),
            t.zone ? t.zone : icaltimezone_get_utc_timezone());
    return ret;
}

static icaltime_span icaltime_span_from_datetimeperiod(const struct icaldatetimeperiodtype p, const struct icaldurationtype d)
{
    struct icaltimetype start = p.time;
    struct icaldurationtype dur = icaldurationtype_null_duration();

    icaltime_span ret = {0};
    if (icaltime_is_null_time(start)) {
        start = p.period.start;

        if (icaltime_is_null_time(p.period.end)) {
            dur = p.period.duration;
        } else {
            ret.end =
                icaltime_as_timet_with_zone(
                    p.period.end,
                    start.zone ? start.zone : icaltimezone_get_utc_timezone());
        }
    } else {
        dur = d;
    }

    ret.start =
        icaltime_as_timet_with_zone(
            start,
            start.zone ? start.zone : icaltimezone_get_utc_timezone());

    if (!icaldurationtype_is_null_duration(dur)) {
        ret.end = icaltime_as_timet_with_zone(
            icalduration_extend(start, dur),
            start.zone ? start.zone : icaltimezone_get_utc_timezone());
    }
    return ret;
}

static int icaldatetimeperiod_start_compare(const void *a, const void *b)
{
    const struct icaldatetimeperiodtype *adtp = a, *bdtp = b;
    const struct icaltimetype
        at = (!icaltime_is_null_time(adtp->time) ? adtp->time : adtp->period.start),
        bt = (!icaltime_is_null_time(bdtp->time) ? bdtp->time : bdtp->period.start);
    return icaltime_compare(at, bt);
}

void icalcomponent_foreach_recurrence(icalcomponent *comp,
                                      struct icaltimetype start,
                                      struct icaltimetype end,
                                      void (*callback)(icalcomponent *comp,
                                                       const struct icaltime_span *span,
                                                       void *data),
                                      void *callback_data)
{
    struct icaltimetype dtstart, dtend, recur_time;
    icaltime_span recurspan, basespan, limit_span,
        rrule_span, rdate_span;
    icaltime_t limit_start, limit_end, last_start;
    struct icaldurationtype dtduration;
    time_t end_timet = icaltime_as_timet_with_zone(
        end, end.zone ? end.zone : icaltimezone_get_utc_timezone());
    icalarray *rdates;
    size_t rdate_idx = 0;

    icalproperty *rrule, *rdate;
    icalpvl_elem property_iterator; /* for saving the iterator */
    struct icalexclusion_checker *exclusion_checker = NULL;

    if (comp == NULL || callback == NULL) {
        return;
    }

    dtstart = icalcomponent_get_dtstart(comp);

    if (icaltime_is_null_time(dtstart) &&
        icalcomponent_isa(comp) == ICAL_VTODO_COMPONENT) {
        /* VTODO with no DTSTART - use DUE */
        dtstart = icalcomponent_get_due(comp);
    }
    if (icaltime_is_null_time(dtstart)) {
        return;
    }

    /* The end time could be specified as either a DTEND, a DURATION or be missing */
    /* icalcomponent_get_dtend takes care of these cases. */
    dtend = icalcomponent_get_dtend(comp);
    /* Our duration may similarly be derived from DTSTART and DTEND */
    dtduration = icalcomponent_get_duration(comp);

    /* Now set up the base span for this item, corresponding to the
       base DTSTART and DTEND */
    basespan = icaltime_span_new(dtstart, dtend, true);

    basespan.is_busy = (int)icalcomponent_is_busy(comp);

    if (start.is_date) {
        /* We always treat start as date-time, because we do arithmetic calculations later
           on that wouldn't work on date-only. As date-only values shouldn't have a timezone set,
           we shouldn't have any issues with potential DST changes. */
        start = icaltime_at_midnight(start);
    }

    /* Calculate the ceiling and floor values.. */
    limit_start = icaltime_as_timet_with_zone(start,
                                              icaltimezone_get_utc_timezone());
    if (!icaltime_is_null_time(end)) {
        if (end.is_date) {
            /* Same as with start, treat as date-time to allow for arithmetic operations. */
            end = icaltime_at_midnight(end);
        }

        limit_end = icaltime_as_timet_with_zone(end,
                                                icaltimezone_get_utc_timezone());
    } else {
#if (SIZEOF_ICALTIME_T > 4)
        limit_end = (icaltime_t)LONG_MAX;
#else
        limit_end = (icaltime_t)INT_MAX;
#endif
    }
    limit_span.start = limit_start;
    limit_span.end = limit_end;

    rrule_span.start = rdate_span.start =
        last_start = end_timet + 1;

    /* Do the callback for the DTSTART entry, ONLY if there is no RRULE.
       Otherwise, the initial occurrence will be handled by the RRULE. */
    exclusion_checker = icalexclusion_checker_new(comp, &dtstart);

    rrule = icalcomponent_get_first_property(comp, ICAL_RRULE_PROPERTY);
    if ((rrule == NULL) && exclusion_checker != NULL &&
        !icalexclusion_checker_is_excluded(exclusion_checker, &dtstart)) {
        last_start = basespan.start;
        /* call callback action */
        if (icaltime_span_overlaps(&basespan, &limit_span)) {
            (*callback)(comp, &basespan, callback_data);
        }
    }

    /* Now cycle through the rrule and rdate entries */

    struct icaltimetype rrule_time = icaltime_null_time();
    icalrecur_iterator *rrule_itr = NULL;
    if (rrule != NULL) {
        struct icalrecurrencetype *recur = icalproperty_get_rrule(rrule);
        if (recur) {
            rrule_itr = icalrecur_iterator_new(recur, dtstart);

            if (rrule_itr) {
                if (recur->count == 0) {
                    icaltimetype mystart = start;

                    /* make sure we include any recurrence that ends in timespan */
                    /* duration should be positive */
                    dtduration.is_neg = 1;
                    mystart = icalduration_extend(mystart, dtduration);
                    dtduration.is_neg = 0;

                    icalrecur_iterator_set_start(rrule_itr, mystart);
                }
                rrule_time = icalrecur_iterator_next(rrule_itr);
                if (!icaltime_is_null_time(rrule_time)) {
                    rrule_span = icaltime_span_from_time(rrule_time, dtduration);
                }
            }
        }
    }

    struct icaldatetimeperiodtype rdate_period;
    rdates = icalarray_new(sizeof(struct icaldatetimeperiodtype), 16);
    if (!rdates) {
        icalerror_set_errno(ICAL_ALLOCATION_ERROR);
    } else {
        for (rdate = icalcomponent_get_first_property(comp, ICAL_RDATE_PROPERTY);
             rdate != NULL;
             rdate = icalcomponent_get_next_property(comp, ICAL_RDATE_PROPERTY)) {
            rdate_period = icalproperty_get_rdate(rdate);
            icalarray_append(rdates, &rdate_period);
        }
        if (rdates->num_elements > 0) {
            icalarray_sort(rdates, icaldatetimeperiod_start_compare);
            rdate_period = *((struct icaldatetimeperiodtype *)icalarray_element_at(rdates, rdate_idx));
            rdate_span = icaltime_span_from_datetimeperiod(rdate_period, dtduration);
        }

        while (rdate_idx < rdates->num_elements || !icaltime_is_null_time(rrule_time)) {
            if (rdate_idx >= rdates->num_elements ||
                (!icaltime_is_null_time(rrule_time) &&
                 rrule_span.start < rdate_span.start)) {
                /* use rrule time */
                recurspan = rrule_span;
                recur_time = rrule_time;

                rrule_time = icalrecur_iterator_next(rrule_itr);
                if (!icaltime_is_null_time(rrule_time)) {
                    rrule_span = icaltime_span_from_time(rrule_time, dtduration);
                }
            } else {
                /* use rdate time */
                recurspan = rdate_span;
                recur_time = rdate_period.time;
                if (icaltime_is_null_time(recur_time)) {
                    recur_time = rdate_period.period.start;
                }

                rdate_idx++;
                if (rdate_idx < rdates->num_elements) {
                    rdate_period = *((struct icaldatetimeperiodtype *)icalarray_element_at(rdates, rdate_idx));
                    rdate_span = icaltime_span_from_datetimeperiod(rdate_period, dtduration);
                }
            }

            if (recurspan.start > end_timet) {
                break;
            }

            if (last_start == recurspan.start) {
                continue;
            }
            last_start = recurspan.start;

            /* save the iterator ICK! */
            property_iterator = comp->property_iterator;

            if (exclusion_checker != NULL &&
                !icalexclusion_checker_is_excluded(exclusion_checker, &recur_time)) {
                /* call callback action */
                if (icaltime_span_overlaps(&recurspan, &limit_span)) {
                    recurspan.is_busy = basespan.is_busy;
                    (*callback)(comp, &recurspan, callback_data);
                }
            }
            comp->property_iterator = property_iterator;
        }

        icalarray_free(rdates);
    }

    if (rrule_itr != NULL) {
        icalrecur_iterator_free(rrule_itr);
    }
    icalexclusion_checker_free(exclusion_checker);
}

bool icalcomponent_check_restrictions(icalcomponent *comp)
{
    icalerror_check_arg_rz(comp != 0, "comp");
    return icalrestriction_check(comp);
}

int icalcomponent_count_errors(icalcomponent *component)
{
    int errors = 0;
    icalpvl_elem itr;

    icalerror_check_arg_rz((component != 0), "component");

    for (itr = icalpvl_head(component->properties); itr != 0; itr = icalpvl_next(itr)) {
        const icalproperty *p = (icalproperty *)icalpvl_data(itr);
        if (icalproperty_isa(p) == ICAL_XLICERROR_PROPERTY) {
            errors++;
        }
    }

    for (itr = icalpvl_head(component->components); itr != 0; itr = icalpvl_next(itr)) {
        icalcomponent *c = (icalcomponent *)icalpvl_data(itr);
        errors += icalcomponent_count_errors(c);
    }

    return errors;
}

void icalcomponent_strip_errors(icalcomponent *component)
{
    icalpvl_elem itr, next_itr;

    icalerror_check_arg_rv((component != 0), "component");

    for (itr = icalpvl_head(component->properties); itr != 0; itr = next_itr) {
        icalproperty *p = (icalproperty *)icalpvl_data(itr);
        next_itr = icalpvl_next(itr);

        if (icalproperty_isa(p) == ICAL_XLICERROR_PROPERTY) {
            icalcomponent_remove_property(component, p);
            icalproperty_free(p);
        }
    }

    for (itr = icalpvl_head(component->components); itr != 0; itr = icalpvl_next(itr)) {
        icalcomponent *c = (icalcomponent *)icalpvl_data(itr);
        icalcomponent_strip_errors(c);
    }
}

/* Hack. This will change the state of the iterators */
void icalcomponent_convert_errors(icalcomponent *component)
{
    icalproperty *p, *next_p;
    icalcomponent *c;

    for (p = icalcomponent_get_first_property(component, ICAL_ANY_PROPERTY); p != 0; p = next_p) {
        next_p = icalcomponent_get_next_property(component, ICAL_ANY_PROPERTY);

        if (icalproperty_isa(p) == ICAL_XLICERROR_PROPERTY) {
            struct icalreqstattype rst;
            icalparameter *param =
                icalproperty_get_first_parameter(p, ICAL_XLICERRORTYPE_PARAMETER);

            rst.code = ICAL_UNKNOWN_STATUS;
            rst.desc = 0;

            switch (icalparameter_get_xlicerrortype(param)) {
            case ICAL_XLICERRORTYPE_PARAMETERNAMEPARSEERROR: {
                rst.code = ICAL_3_2_INVPARAM_STATUS;
                break;
            }
            case ICAL_XLICERRORTYPE_PARAMETERVALUEPARSEERROR: {
                rst.code = ICAL_3_3_INVPARAMVAL_STATUS;
                break;
            }
            case ICAL_XLICERRORTYPE_PROPERTYPARSEERROR: {
                rst.code = ICAL_3_0_INVPROPNAME_STATUS;
                break;
            }
            case ICAL_XLICERRORTYPE_VALUEPARSEERROR: {
                rst.code = ICAL_3_1_INVPROPVAL_STATUS;
                break;
            }
            case ICAL_XLICERRORTYPE_COMPONENTPARSEERROR: {
                rst.code = ICAL_3_4_INVCOMP_STATUS;
                break;
            }

            default: {
                break;
            }
            }
            if (rst.code != ICAL_UNKNOWN_STATUS) {
                rst.debug = icalproperty_get_xlicerror(p);
                icalcomponent_add_property(component, icalproperty_new_requeststatus(rst));

                icalcomponent_remove_property(component, p);
                icalproperty_free(p);
            }
        }
    }

    for (c = icalcomponent_get_first_component(component, ICAL_ANY_COMPONENT);
         c != 0; c = icalcomponent_get_next_component(component, ICAL_ANY_COMPONENT)) {
        icalcomponent_convert_errors(c);
    }
}

/// @cond PRIVATE
icalcomponent *icalcomponent_get_parent(const icalcomponent *component)
{
    return component->parent;
}

void icalcomponent_set_parent(icalcomponent *component, icalcomponent *parent)
{
    component->parent = parent;
}
/// @endcond

static const icalcompiter icalcompiter_null = {ICAL_NO_COMPONENT, 0};

static const icalpropiter icalpropiter_null = {ICAL_NO_PROPERTY, 0};

struct icalcomponent_kind_map {
    icalcomponent_kind kind;
    char name[20];
};

static const struct icalcomponent_kind_map component_map[] = {
    {ICAL_VEVENT_COMPONENT, "VEVENT"},
    {ICAL_VTODO_COMPONENT, "VTODO"},
    {ICAL_VJOURNAL_COMPONENT, "VJOURNAL"},
    {ICAL_VCALENDAR_COMPONENT, "VCALENDAR"},
    {ICAL_VAGENDA_COMPONENT, "VAGENDA"},
    {ICAL_VFREEBUSY_COMPONENT, "VFREEBUSY"},
    {ICAL_VTIMEZONE_COMPONENT, "VTIMEZONE"},
    {ICAL_VALARM_COMPONENT, "VALARM"},
    {ICAL_XSTANDARD_COMPONENT, "STANDARD"}, /*These are part of RFC5545 */
    {ICAL_XDAYLIGHT_COMPONENT, "DAYLIGHT"}, /*but are not really components */
    {ICAL_X_COMPONENT, "X"},
    {ICAL_VSCHEDULE_COMPONENT, "SCHEDULE"},

    /* CAP components */
    {ICAL_VCAR_COMPONENT, "VCAR"},
    {ICAL_VCOMMAND_COMPONENT, "VCOMMAND"},
    {ICAL_VQUERY_COMPONENT, "VQUERY"},
    {ICAL_VREPLY_COMPONENT, "VREPLY"},

    /* libical private components */
    {ICAL_XLICINVALID_COMPONENT, "X-LIC-UNKNOWN"},
    {ICAL_XLICMIMEPART_COMPONENT, "X-LIC-MIME-PART"},
    {ICAL_ANY_COMPONENT, "ANY"},
    {ICAL_XROOT_COMPONENT, "XROOT"},

    /* Calendar Availability components */
    {ICAL_VAVAILABILITY_COMPONENT, "VAVAILABILITY"},
    {ICAL_XAVAILABLE_COMPONENT, "AVAILABLE"},

    /* Consensus Scheduling components */
    {ICAL_VPOLL_COMPONENT, "VPOLL"},
    {ICAL_VVOTER_COMPONENT, "VVOTER"},
    {ICAL_XVOTE_COMPONENT, "VOTE"},

    /* VPATCH components */
    {ICAL_VPATCH_COMPONENT, "VPATCH"},
    {ICAL_XPATCH_COMPONENT, "PATCH"},

    /* Event Publishing components */
    {ICAL_PARTICIPANT_COMPONENT, "PARTICIPANT"},
    {ICAL_VLOCATION_COMPONENT, "VLOCATION"},
    {ICAL_VRESOURCE_COMPONENT, "VRESOURCE"},

    /* IANA components (unknown but valid IANA token) */
    {ICAL_IANA_COMPONENT, "IANA"},

    /* End of list */
    {ICAL_NO_COMPONENT, ""},
};

bool icalcomponent_kind_is_valid(const icalcomponent_kind kind)
{
    int i = 0;

    if (kind == ICAL_NO_COMPONENT) {
        return false;
    }

    do {
        if (component_map[i].kind == kind) {
            return true;
        }
    } while (component_map[i++].kind != ICAL_NO_COMPONENT);

    return false;
}

const char *icalcomponent_kind_to_string(icalcomponent_kind kind)
{
    int i;

    for (i = 0; component_map[i].kind != ICAL_NO_COMPONENT; i++) {
        if (component_map[i].kind == kind) {
            return component_map[i].name;
        }
    }

    return 0;
}

icalcomponent_kind icalcomponent_string_to_kind(const char *string)
{
    int i;

    if (string == 0) {
        return ICAL_NO_COMPONENT;
    }

    for (i = 0; component_map[i].kind != ICAL_NO_COMPONENT; i++) {
        // ignore IANA component kind, we'll fall back to using it later.
        if (component_map[i].kind == ICAL_IANA_COMPONENT) {
            continue;
        }
        if (strncasecmp(string, component_map[i].name, strlen(component_map[i].name)) == 0) {
            return component_map[i].kind;
        }
    }

    if (strncasecmp(string, "X-", 2) == 0) {
        return ICAL_X_COMPONENT;
    }

    return ICAL_IANA_COMPONENT;
}

bool icalcompiter_is_valid(const icalcompiter *i)
{
    if (!i) {
        return false;
    }
    /* compare to icalcompiter_null */
    if (i->kind == ICAL_NO_COMPONENT && i->iter == 0) {
        return false;
    }
    return true;
}

icalcompiter icalcomponent_begin_component(icalcomponent *component, icalcomponent_kind kind)
{
    icalcompiter itr;
    icalpvl_elem i;

    itr.kind = kind;
    itr.iter = NULL;

    icalerror_check_arg_re(component != 0, "component", icalcompiter_null);

    for (i = icalpvl_head(component->components); i != 0; i = icalpvl_next(i)) {
        const icalcomponent *c = (icalcomponent *)icalpvl_data(i);

        if (icalcomponent_isa(c) == kind || kind == ICAL_ANY_COMPONENT) {
            itr.iter = i;

            return itr;
        }
    }

    return icalcompiter_null;
}

icalcompiter icalcomponent_end_component(icalcomponent *component, icalcomponent_kind kind)
{
    icalcompiter itr;
    icalpvl_elem i;

    itr.kind = kind;

    icalerror_check_arg_re(component != 0, "component", icalcompiter_null);

    for (i = icalpvl_tail(component->components); i != 0; i = icalpvl_prior(i)) {
        const icalcomponent *c = (icalcomponent *)icalpvl_data(i);

        if (icalcomponent_isa(c) == kind || kind == ICAL_ANY_COMPONENT) {
            itr.iter = icalpvl_next(i);

            return itr;
        }
    }

    return icalcompiter_null;
}

icalcomponent *icalcompiter_next(icalcompiter *i)
{
    icalerror_check_arg_rz((i != 0), "i");

    if (i->iter == 0) {
        return 0;
    }

    for (i->iter = icalpvl_next(i->iter); i->iter != 0; i->iter = icalpvl_next(i->iter)) {
        const icalcomponent *c = (icalcomponent *)icalpvl_data(i->iter);

        if (icalcomponent_isa(c) == i->kind || i->kind == ICAL_ANY_COMPONENT) {
            return icalcompiter_deref(i);
        }
    }

    return 0;
}

icalcomponent *icalcompiter_prior(icalcompiter *i)
{
    icalerror_check_arg_rz((i != 0), "i");

    if (i->iter == 0) {
        return 0;
    }

    for (i->iter = icalpvl_prior(i->iter); i->iter != 0; i->iter = icalpvl_prior(i->iter)) {
        const icalcomponent *c = (icalcomponent *)icalpvl_data(i->iter);

        if (icalcomponent_isa(c) == i->kind || i->kind == ICAL_ANY_COMPONENT) {
            return icalcompiter_deref(i);
        }
    }

    return 0;
}

icalcomponent *icalcompiter_deref(icalcompiter *i)
{
    icalerror_check_arg_rz((i != 0), "i");

    if (i->iter == 0) {
        return 0;
    }

    return icalpvl_data(i->iter);
}

icalpropiter icalcomponent_begin_property(icalcomponent *component, icalproperty_kind kind)
{
    icalerror_check_arg_re(component != 0, "component", icalpropiter_null);

    icalpvl_elem i;

    for (i = icalpvl_head(component->properties); i != 0; i = icalpvl_next(i)) {
        const icalproperty *p = (icalproperty *)icalpvl_data(i);

        if (icalproperty_isa(p) == kind || kind == ICAL_ANY_PROPERTY) {
            icalpropiter itr = {kind, i};
            return itr;
        }
    }

    return icalpropiter_null;
}

bool icalpropiter_is_valid(const icalpropiter *i)
{
    if (!i) {
        return false;
    }
    /* compare to icalpropiter_null */
    if ((i->kind == ICAL_NO_PROPERTY) && (i->iter == 0)) {
        return false;
    }
    return true;
}

icalproperty *icalpropiter_next(icalpropiter *i)
{
    icalerror_check_arg_rz((i != 0), "i");

    if (i->iter == 0) {
        return 0;
    }

    for (i->iter = icalpvl_next(i->iter); i->iter != 0; i->iter = icalpvl_next(i->iter)) {
        const icalproperty *p = (icalproperty *)icalpvl_data(i->iter);

        if (icalproperty_isa(p) == i->kind || i->kind == ICAL_ANY_PROPERTY) {
            return icalpropiter_deref(i);
        }
    }

    return 0;
}

icalproperty *icalpropiter_deref(icalpropiter *i)
{
    icalerror_check_arg_rz((i != 0), "i");

    if (i->iter == 0) {
        return 0;
    }

    return icalpvl_data(i->iter);
}

icalcomponent *icalcomponent_get_inner(icalcomponent *comp)
{
    if (icalcomponent_isa(comp) == ICAL_VCALENDAR_COMPONENT) {
        return icalcomponent_get_first_real_component(comp);
    } else {
        return comp;
    }
}

void icalcomponent_set_method(icalcomponent *comp, icalproperty_method method)
{
    icalproperty *prop = icalcomponent_get_first_property(comp, ICAL_METHOD_PROPERTY);

    if (prop == 0) {
        prop = icalproperty_new_method(method);
        icalcomponent_add_property(comp, prop);
    }

    icalproperty_set_method(prop, method);
}

icalproperty_method icalcomponent_get_method(icalcomponent *comp)
{
    icalproperty *prop = icalcomponent_get_first_property(comp, ICAL_METHOD_PROPERTY);

    if (prop == 0) {
        return ICAL_METHOD_NONE;
    }

    return icalproperty_get_method(prop);
}

/// @cond PRIVATE
#define ICALSETUPSET(p_kind)                           \
    icalcomponent *inner;                              \
    icalproperty *prop;                                \
    icalerror_check_arg_rv(comp != 0, "comp");         \
    inner = icalcomponent_get_inner(comp);             \
    if (inner == 0) {                                  \
        icalerror_set_errno(ICAL_MALFORMEDDATA_ERROR); \
        return;                                        \
    }                                                  \
    prop = icalcomponent_get_first_property(inner, p_kind);
/// @endcond

void icalcomponent_set_dtstart(icalcomponent *comp, struct icaltimetype v)
{
    const char *tzid;

    ICALSETUPSET(ICAL_DTSTART_PROPERTY);

    if (prop == 0) {
        prop = icalproperty_new_dtstart(v);
        icalcomponent_add_property(inner, prop);
    } else {
        icalproperty_remove_parameter_by_kind(prop, ICAL_TZID_PARAMETER);
    }

    icalproperty_set_dtstart(prop, v);

    if ((tzid = icaltime_get_tzid(v)) != NULL && !icaltime_is_utc(v)) {
        icalproperty_add_parameter(prop, icalparameter_new_tzid(tzid));
    }
}

struct icaltimetype icalcomponent_get_dtstart(icalcomponent *comp)
{
    icalcomponent *inner = icalcomponent_get_inner(comp);
    icalproperty *prop;

    prop = icalcomponent_get_first_property(inner, ICAL_DTSTART_PROPERTY);
    if (prop == 0) {
        return icaltime_null_time();
    }

    return icalproperty_get_datetime_with_component(prop, comp);
}

struct icaltimetype icalcomponent_get_dtend(icalcomponent *comp)
{
    icalcomponent *inner = icalcomponent_get_inner(comp);
    const icalcomponent_kind kind = icalcomponent_isa(inner);
    icalproperty *end_prop, *dur_prop;
    struct icaltimetype ret;

    switch (kind) {
    case ICAL_VAVAILABILITY_COMPONENT:
    case ICAL_VEVENT_COMPONENT:
    case ICAL_VFREEBUSY_COMPONENT:
    case ICAL_XAVAILABLE_COMPONENT:
        break;
    default:
        return icaltime_null_time();
    }

    end_prop = icalcomponent_get_first_property(inner, ICAL_DTEND_PROPERTY);
    dur_prop = icalcomponent_get_first_property(inner, ICAL_DURATION_PROPERTY);

    if (end_prop != 0 && dur_prop == 0) {
        ret = icalproperty_get_datetime_with_component(end_prop, comp);
    } else if (end_prop == 0 && dur_prop != 0) {
        struct icaltimetype start = icalcomponent_get_dtstart(inner);
        struct icaldurationtype duration;

        //extra check to prevent empty durations from crashing
        if (icalproperty_get_value(dur_prop)) {
            duration = icalproperty_get_duration(dur_prop);
        } else {
            duration = icaldurationtype_null_duration();
        }

        ret = icalduration_extend(start, duration);
    } else if (end_prop == 0 && dur_prop == 0) {
        if (kind == ICAL_VEVENT_COMPONENT) {
            struct icaltimetype start = icalcomponent_get_dtstart(inner);
            if (icaltime_is_date(start)) {
                struct icaldurationtype duration = icaldurationtype_null_duration();
                duration.days = 1;
                ret = icalduration_extend(start, duration);
            } else {
                ret = start;
            }
        } else {
            ret = icaltime_null_time();
        }
    } else {
        /* Error, both duration and dtend have been specified */
        icalerror_set_errno(ICAL_MALFORMEDDATA_ERROR);
        ret = icaltime_null_time();
    }

    return ret;
}

void icalcomponent_set_dtend(icalcomponent *comp, struct icaltimetype v)
{
    const char *tzid;

    ICALSETUPSET(ICAL_DTEND_PROPERTY);

    if (icalcomponent_get_first_property(inner, ICAL_DURATION_PROPERTY) != NULL) {
        icalerror_set_errno(ICAL_MALFORMEDDATA_ERROR);
        return;
    }

    if (prop == 0) {
        prop = icalproperty_new_dtend(v);
        icalcomponent_add_property(inner, prop);
    } else {
        icalproperty_remove_parameter_by_kind(prop, ICAL_TZID_PARAMETER);
    }

    icalproperty_set_dtend(prop, v);

    if ((tzid = icaltime_get_tzid(v)) != NULL && !icaltime_is_utc(v)) {
        icalproperty_add_parameter(prop, icalparameter_new_tzid(tzid));
    }
}

void icalcomponent_set_duration(icalcomponent *comp, struct icaldurationtype v)
{
    ICALSETUPSET(ICAL_DURATION_PROPERTY);

    if (icalcomponent_get_first_property(inner, ICAL_DTEND_PROPERTY) != NULL) {
        icalerror_set_errno(ICAL_MALFORMEDDATA_ERROR);
        return;
    }

    if (prop == 0) {
        prop = icalproperty_new_duration(v);
        icalcomponent_add_property(inner, prop);
    } else {
        icalproperty_set_duration(prop, v);
    }
}

struct icaldurationtype icalcomponent_get_duration(icalcomponent *comp)
{
    icalcomponent *inner = icalcomponent_get_inner(comp);
    const icalcomponent_kind kind = icalcomponent_isa(inner);
    icalproperty *end_prop, *dur_prop;
    struct icaldurationtype ret;

    switch (kind) {
    case ICAL_VAVAILABILITY_COMPONENT:
    case ICAL_VEVENT_COMPONENT:
    case ICAL_XAVAILABLE_COMPONENT:
        end_prop = icalcomponent_get_first_property(inner, ICAL_DTEND_PROPERTY);
        break;
    case ICAL_VTODO_COMPONENT:
        end_prop = icalcomponent_get_first_property(inner, ICAL_DUE_PROPERTY);
        break;
    default:
        /* The libical API is used incorrectly */
        return icaldurationtype_null_duration();
    }

    dur_prop = icalcomponent_get_first_property(inner, ICAL_DURATION_PROPERTY);

    if (dur_prop != 0 && end_prop == 0) {
        ret = icalproperty_get_duration(dur_prop);

    } else if (end_prop != 0 && dur_prop == 0) {
        /* Get exact duration */
        struct icaltimetype start = icalcomponent_get_dtstart(inner);
        struct icaltimetype end = icalproperty_get_datetime_with_component(end_prop, comp);

        ret = icalduration_from_times(end, start);
    } else if (end_prop == 0 && dur_prop == 0) {
        struct icaltimetype start = icalcomponent_get_dtstart(inner);
        ret = icaldurationtype_null_duration();
        if (kind == ICAL_VEVENT_COMPONENT && icaltime_is_date(start)) {
            ret.days = 1;
        }
    } else {
        ret = icaldurationtype_null_duration();
        /* Error, both duration and dtend have been specified */
        icalerror_set_errno(ICAL_MALFORMEDDATA_ERROR);
    }
    return ret;
}

void icalcomponent_set_dtstamp(icalcomponent *comp, struct icaltimetype v)
{
    ICALSETUPSET(ICAL_DTSTAMP_PROPERTY);

    if (prop == 0) {
        prop = icalproperty_new_dtstamp(v);
        icalcomponent_add_property(inner, prop);
    }

    icalproperty_set_dtstamp(prop, v);
}

struct icaltimetype icalcomponent_get_dtstamp(icalcomponent *comp)
{
    icalcomponent *inner = icalcomponent_get_inner(comp);
    icalproperty *prop = icalcomponent_get_first_property(inner, ICAL_DTSTAMP_PROPERTY);

    if (prop == 0) {
        return icaltime_null_time();
    }

    return icalproperty_get_dtstamp(prop);
}

void icalcomponent_set_summary(icalcomponent *comp, const char *v)
{
    ICALSETUPSET(ICAL_SUMMARY_PROPERTY)

    if (prop == 0) {
        prop = icalproperty_new_summary(v);
        icalcomponent_add_property(inner, prop);
    }

    icalproperty_set_summary(prop, v);
}

const char *icalcomponent_get_summary(icalcomponent *comp)
{
    icalcomponent *inner;
    icalproperty *prop;

    icalerror_check_arg_rz(comp != 0, "comp");

    inner = icalcomponent_get_inner(comp);

    if (inner == 0) {
        icalerror_set_errno(ICAL_MALFORMEDDATA_ERROR);
        return 0;
    }

    prop = icalcomponent_get_first_property(inner, ICAL_SUMMARY_PROPERTY);

    if (prop == 0) {
        return 0;
    }

    return icalproperty_get_summary(prop);
}

void icalcomponent_set_comment(icalcomponent *comp, const char *v)
{
    ICALSETUPSET(ICAL_COMMENT_PROPERTY);

    if (prop == 0) {
        prop = icalproperty_new_comment(v);
        icalcomponent_add_property(inner, prop);
    }

    icalproperty_set_comment(prop, v);
}

const char *icalcomponent_get_comment(icalcomponent *comp)
{
    icalcomponent *inner;
    icalproperty *prop;

    icalerror_check_arg_rz(comp != 0, "comp");

    inner = icalcomponent_get_inner(comp);

    if (inner == 0) {
        icalerror_set_errno(ICAL_MALFORMEDDATA_ERROR);
        return 0;
    }

    prop = icalcomponent_get_first_property(inner, ICAL_COMMENT_PROPERTY);

    if (prop == 0) {
        return 0;
    }

    return icalproperty_get_comment(prop);
}

void icalcomponent_set_uid(icalcomponent *comp, const char *v)
{
    ICALSETUPSET(ICAL_UID_PROPERTY);

    if (prop == 0) {
        prop = icalproperty_new_uid(v);
        icalcomponent_add_property(inner, prop);
    }

    icalproperty_set_uid(prop, v);
}

const char *icalcomponent_get_uid(icalcomponent *comp)
{
    icalcomponent *inner;
    icalproperty *prop;

    icalerror_check_arg_rz(comp != 0, "comp");

    inner = icalcomponent_get_inner(comp);

    if (inner == 0) {
        icalerror_set_errno(ICAL_MALFORMEDDATA_ERROR);
        return 0;
    }

    prop = icalcomponent_get_first_property(inner, ICAL_UID_PROPERTY);

    if (prop == 0) {
        return 0;
    }

    return icalproperty_get_uid(prop);
}

void icalcomponent_set_recurrenceid(icalcomponent *comp, struct icaltimetype v)
{
    const char *tzid;

    ICALSETUPSET(ICAL_RECURRENCEID_PROPERTY);

    if (prop == 0) {
        prop = icalproperty_new_recurrenceid(v);
        icalcomponent_add_property(inner, prop);
    } else {
        icalproperty_remove_parameter_by_kind(prop, ICAL_TZID_PARAMETER);
    }

    icalproperty_set_recurrenceid(prop, v);

    if ((tzid = icaltime_get_tzid(v)) != NULL && !icaltime_is_utc(v)) {
        icalproperty_add_parameter(prop, icalparameter_new_tzid(tzid));
    }
}

struct icaltimetype icalcomponent_get_recurrenceid(icalcomponent *comp)
{
    icalcomponent *inner;
    icalproperty *prop;

    if (comp == 0) {
        icalerror_set_errno(ICAL_BADARG_ERROR);
        return icaltime_null_time();
    }

    inner = icalcomponent_get_inner(comp);

    if (inner == 0) {
        icalerror_set_errno(ICAL_MALFORMEDDATA_ERROR);
        return icaltime_null_time();
    }

    prop = icalcomponent_get_first_property(inner, ICAL_RECURRENCEID_PROPERTY);

    if (prop == 0) {
        return icaltime_null_time();
    }

    return icalproperty_get_datetime_with_component(prop, comp);
}

void icalcomponent_set_description(icalcomponent *comp, const char *v)
{
    ICALSETUPSET(ICAL_DESCRIPTION_PROPERTY);

    if (prop == 0) {
        prop = icalproperty_new_description(v);
        icalcomponent_add_property(inner, prop);
    }

    icalproperty_set_description(prop, v);
}

const char *icalcomponent_get_description(icalcomponent *comp)
{
    icalcomponent *inner;
    icalproperty *prop;

    icalerror_check_arg_rz(comp != 0, "comp");

    inner = icalcomponent_get_inner(comp);

    if (inner == 0) {
        icalerror_set_errno(ICAL_MALFORMEDDATA_ERROR);
        return 0;
    }

    prop = icalcomponent_get_first_property(inner, ICAL_DESCRIPTION_PROPERTY);

    if (prop == 0) {
        return 0;
    }

    return icalproperty_get_description(prop);
}

void icalcomponent_set_location(icalcomponent *comp, const char *v)
{
    ICALSETUPSET(ICAL_LOCATION_PROPERTY)

    if (prop == 0) {
        prop = icalproperty_new_location(v);
        icalcomponent_add_property(inner, prop);
    }

    icalproperty_set_location(prop, v);
}

const char *icalcomponent_get_location(icalcomponent *comp)
{
    icalcomponent *inner;
    icalproperty *prop;

    icalerror_check_arg_rz(comp != 0, "comp");

    inner = icalcomponent_get_inner(comp);

    if (inner == 0) {
        icalerror_set_errno(ICAL_MALFORMEDDATA_ERROR);
        return 0;
    }

    prop = icalcomponent_get_first_property(inner, ICAL_LOCATION_PROPERTY);

    if (prop == 0) {
        return 0;
    }

    return icalproperty_get_location(prop);
}

void icalcomponent_set_sequence(icalcomponent *comp, int v)
{
    ICALSETUPSET(ICAL_SEQUENCE_PROPERTY);

    if (prop == 0) {
        prop = icalproperty_new_sequence(v);
        icalcomponent_add_property(inner, prop);
    }

    icalproperty_set_sequence(prop, v);
}

int icalcomponent_get_sequence(icalcomponent *comp)
{
    icalcomponent *inner;
    icalproperty *prop;

    icalerror_check_arg_rz(comp != 0, "comp");

    inner = icalcomponent_get_inner(comp);

    if (inner == 0) {
        icalerror_set_errno(ICAL_MALFORMEDDATA_ERROR);
        return 0;
    }

    prop = icalcomponent_get_first_property(inner, ICAL_SEQUENCE_PROPERTY);

    if (prop == 0) {
        return 0;
    }

    return icalproperty_get_sequence(prop);
}

void icalcomponent_set_status(icalcomponent *comp, enum icalproperty_status v)
{
    ICALSETUPSET(ICAL_STATUS_PROPERTY);

    if (prop == 0) {
        prop = icalproperty_new_status(v);
        icalcomponent_add_property(inner, prop);
    }

    icalproperty_set_status(prop, v);
}

enum icalproperty_status icalcomponent_get_status(icalcomponent *comp)
{
    icalcomponent *inner;
    icalproperty *prop;

    icalerror_check_arg_rz(comp != 0, "comp");

    inner = icalcomponent_get_inner(comp);

    if (inner == 0) {
        icalerror_set_errno(ICAL_MALFORMEDDATA_ERROR);
        return ICAL_STATUS_NONE;
    }

    prop = icalcomponent_get_first_property(inner, ICAL_STATUS_PROPERTY);

    if (prop == 0) {
        return ICAL_STATUS_NONE;
    }

    return icalproperty_get_status(prop);
}

icalcomponent *icalcomponent_new_vcalendar(void)
{
    return icalcomponent_new(ICAL_VCALENDAR_COMPONENT);
}

icalcomponent *icalcomponent_new_vevent(void)
{
    return icalcomponent_new(ICAL_VEVENT_COMPONENT);
}

icalcomponent *icalcomponent_new_vtodo(void)
{
    return icalcomponent_new(ICAL_VTODO_COMPONENT);
}

icalcomponent *icalcomponent_new_vjournal(void)
{
    return icalcomponent_new(ICAL_VJOURNAL_COMPONENT);
}

icalcomponent *icalcomponent_new_valarm(void)
{
    return icalcomponent_new(ICAL_VALARM_COMPONENT);
}

icalcomponent *icalcomponent_new_vfreebusy(void)
{
    return icalcomponent_new(ICAL_VFREEBUSY_COMPONENT);
}

icalcomponent *icalcomponent_new_vtimezone(void)
{
    return icalcomponent_new(ICAL_VTIMEZONE_COMPONENT);
}

icalcomponent *icalcomponent_new_xstandard(void)
{
    return icalcomponent_new(ICAL_XSTANDARD_COMPONENT);
}

icalcomponent *icalcomponent_new_xdaylight(void)
{
    return icalcomponent_new(ICAL_XDAYLIGHT_COMPONENT);
}

icalcomponent *icalcomponent_new_vagenda(void)
{
    return icalcomponent_new(ICAL_VAGENDA_COMPONENT);
}

icalcomponent *icalcomponent_new_vquery(void)
{
    return icalcomponent_new(ICAL_VQUERY_COMPONENT);
}

icalcomponent *icalcomponent_new_vreply(void)
{
    return icalcomponent_new(ICAL_VREPLY_COMPONENT);
}

icalcomponent *icalcomponent_new_vavailability(void)
{
    return icalcomponent_new(ICAL_VAVAILABILITY_COMPONENT);
}

icalcomponent *icalcomponent_new_xavailable(void)
{
    return icalcomponent_new(ICAL_XAVAILABLE_COMPONENT);
}

icalcomponent *icalcomponent_new_vpoll(void)
{
    return icalcomponent_new(ICAL_VPOLL_COMPONENT);
}

icalcomponent *icalcomponent_new_vvoter(void)
{
    return icalcomponent_new(ICAL_VVOTER_COMPONENT);
}

icalcomponent *icalcomponent_new_xvote(void)
{
    return icalcomponent_new(ICAL_XVOTE_COMPONENT);
}

icalcomponent *icalcomponent_new_vpatch(void)
{
    return icalcomponent_new(ICAL_VPATCH_COMPONENT);
}

icalcomponent *icalcomponent_new_xpatch(void)
{
    return icalcomponent_new(ICAL_XPATCH_COMPONENT);
}

icalcomponent *icalcomponent_new_participant(void)
{
    return icalcomponent_new(ICAL_PARTICIPANT_COMPONENT);
}

icalcomponent *icalcomponent_new_vlocation(void)
{
    return icalcomponent_new(ICAL_VLOCATION_COMPONENT);
}

icalcomponent *icalcomponent_new_vresource(void)
{
    return icalcomponent_new(ICAL_VRESOURCE_COMPONENT);
}

/*
 * Timezone stuff.
 */

void icalcomponent_merge_component(icalcomponent *comp, icalcomponent *comp_to_merge)
{
    icalcomponent *subcomp, *next_subcomp;
    icalstrarray *tzids_to_rename;

    /* Check that both components are VCALENDAR components. */
    icalassert(icalcomponent_isa(comp) == ICAL_VCALENDAR_COMPONENT);
    icalassert(icalcomponent_isa(comp_to_merge) == ICAL_VCALENDAR_COMPONENT);

    /* Step through each subcomponent of comp_to_merge, looking for VTIMEZONEs.
       For each VTIMEZONE found, check if we need to add it to comp and if we
       need to rename it and all TZID references to it. */
    tzids_to_rename = icalstrarray_new(16);
    if (!tzids_to_rename) {
        return;
    }

    subcomp = icalcomponent_get_first_component(comp_to_merge, ICAL_VTIMEZONE_COMPONENT);
    while (subcomp) {
        next_subcomp = icalcomponent_get_next_component(comp_to_merge, ICAL_VTIMEZONE_COMPONENT);
        /* This will add the VTIMEZONE to comp, if necessary, and also update
           the array of TZIDs we need to rename. */
        if (!icalcomponent_merge_vtimezone(comp, subcomp, tzids_to_rename)) {
            break;
        }
        subcomp = next_subcomp;
    }

    /* If we need to do any renaming of TZIDs, do it now. */
    if (icalstrarray_size(tzids_to_rename) != 0) {
        icalcomponent_rename_tzids(comp_to_merge, tzids_to_rename);
    }
    icalstrarray_free(tzids_to_rename);
    tzids_to_rename = 0;
    /* Now move all the components from comp_to_merge to comp, excluding
       VTIMEZONE components. */
    subcomp = icalcomponent_get_first_component(comp_to_merge, ICAL_ANY_COMPONENT);
    while (subcomp) {
        next_subcomp = icalcomponent_get_next_component(comp_to_merge, ICAL_ANY_COMPONENT);
        if (icalcomponent_isa(subcomp) != ICAL_VTIMEZONE_COMPONENT) {
            icalcomponent_remove_component(comp_to_merge, subcomp);
            icalcomponent_add_component(comp, subcomp);
        }
        subcomp = next_subcomp;
    }

    /* Free comp_to_merge. We have moved most of the subcomponents over to
       comp now. */
    icalcomponent_free(comp_to_merge);
}

static bool icalcomponent_merge_vtimezone(icalcomponent *comp,
                                          icalcomponent *vtimezone, icalstrarray *tzids_to_rename)
{
    icalproperty *tzid_prop;
    const char *tzid;
    char *tzid_copy;
    icaltimezone *existing_vtimezone;

    /* Get the TZID of the VTIMEZONE. A VTIMEZONE without one is skipped. */
    tzid_prop = icalcomponent_get_first_property(vtimezone, ICAL_TZID_PROPERTY);
    if (!tzid_prop) {
        return true;
    }

    tzid = icalproperty_get_tzid(tzid_prop);
    if (!tzid) {
        return true;
    }

    /* See if there is already a VTIMEZONE in comp with the same TZID. */
    existing_vtimezone = icalcomponent_get_timezone(comp, tzid);

    /* If there is no existing VTIMEZONE with the same TZID, we can just move
       the VTIMEZONE to comp and return. */
    if (!existing_vtimezone) {
        icalcomponent_remove_component(icalcomponent_get_parent(vtimezone), vtimezone);
        icalcomponent_add_component(comp, vtimezone);
        return true;
    }

    /* If the TZID has a '/' prefix, then we don't have to worry about the
       clashing TZIDs, as they are supposed to be exactly the same VTIMEZONE. */
    if (tzid[0] == '/') {
        return true;
    }

    /* Now we have two VTIMEZONEs with the same TZID (which isn't a globally
       unique one), so we compare the VTIMEZONE components to see if they are
       the same. If they are, we don't need to do anything. We make a copy of
       the tzid, since the parameter may get modified in these calls. */
    tzid_copy = icalmemory_strdup(tzid);
    if (!tzid_copy) {
        icalerror_set_errno(ICAL_NEWFAILED_ERROR);
        return false;
    }

    const int match =
        icalcomponent_compare_vtimezones(icaltimezone_get_component(existing_vtimezone), vtimezone);
    bool merged = (match != -1);
    if (match == 0) {
        /* Now we have two different VTIMEZONEs with the same TZID. */
        merged = icalcomponent_handle_conflicting_vtimezones(comp, vtimezone, tzid_prop,
                                                             tzid_copy, tzids_to_rename);
    }
    icalmemory_free_buffer(tzid_copy);
    return merged;
}

static bool icalcomponent_handle_conflicting_vtimezones(icalcomponent *comp,
                                                        icalcomponent *vtimezone,
                                                        icalproperty *tzid_prop,
                                                        const char *tzid,
                                                        icalstrarray *tzids_to_rename)
{
    int max_suffix = 0;
    size_t i, num_elements, tzid_len;
    char *new_tzid, suffix_buf[32];

    /* Find the length of the TZID without any trailing digits. */
    tzid_len = icalcomponent_get_tzid_prefix_len(tzid);

    /* Step through each of the VTIMEZONEs in comp. We may already have the
       clashing VTIMEZONE in the calendar, but it may have been renamed
       (i.e. a unique number added on the end of the TZID, e.g. 'London2').
       So we compare the new VTIMEZONE with any VTIMEZONEs that have the
       same prefix (e.g. 'London'). If it matches any of those, we have to
       rename the TZIDs to that TZID, else we rename to a new TZID, using
       the biggest numeric suffix found + 1. */
    num_elements = comp->timezones ? comp->timezones->num_elements : 0;
    for (i = 0; i < num_elements; i++) {
        icaltimezone *zone;
        const char *existing_tzid;
        size_t existing_tzid_len;

        zone = icalarray_element_at(comp->timezones, i);
        existing_tzid = icaltimezone_get_tzid(zone);

        /* Find the length of the TZID without any trailing digits. */
        existing_tzid_len = icalcomponent_get_tzid_prefix_len(existing_tzid);

        /* Check if we have the same prefix. */
        if (tzid_len == existing_tzid_len && strncmp(tzid, existing_tzid, tzid_len) == 0) {
            /* Compare the VTIMEZONEs. */
            const int match = icalcomponent_compare_vtimezones(icaltimezone_get_component(zone), vtimezone);
            if (match == -1) {
                return false;
            }
            if (match == 1) {
                /* The VTIMEZONEs match, so we can use the existing VTIMEZONE. But
                   we have to rename TZIDs to this TZID. */
                icalstrarray_append(tzids_to_rename, tzid);
                icalstrarray_append(tzids_to_rename, existing_tzid);
                return true;
            }

            /* Convert the suffix to an integer and remember the maximum numeric suffix found. */
            char *t_end;
            const char *t = existing_tzid + existing_tzid_len;
            const long suffix = strtol(t, &t_end, 10);
            if (t != t_end && suffix > max_suffix && suffix < INT_MAX) {
                max_suffix = (int)suffix;
            }
        }
    }

    /* We didn't find a VTIMEZONE that matched, so we have to rename the TZID,
       using the maximum numerical suffix found + 1. */
    snprintf(suffix_buf, sizeof(suffix_buf), "%i", max_suffix + 1);
    const size_t len_new_tzid = tzid_len + strlen(suffix_buf) + 1;
    new_tzid = icalmemory_new_buffer(len_new_tzid);
    if (!new_tzid) {
        icalerror_set_errno(ICAL_NEWFAILED_ERROR);
        return false;
    }
    strncpy(new_tzid, tzid, tzid_len);
    new_tzid[tzid_len] = '\0';
    strncat(new_tzid, suffix_buf, len_new_tzid);
    new_tzid[len_new_tzid - 1] = '\0';
    icalstrarray_append(tzids_to_rename, tzid);
    icalstrarray_append(tzids_to_rename, new_tzid);

    /* Add the VTIMEZONE to comp under its new TZID. */
    icalproperty_set_tzid(tzid_prop, new_tzid);
    icalcomponent_remove_component(icalcomponent_get_parent(vtimezone), vtimezone);
    icalcomponent_add_component(comp, vtimezone);

    icalmemory_free_buffer(new_tzid);
    return true;
}

/* Returns the length of the TZID, without any trailing digits. */
static size_t icalcomponent_get_tzid_prefix_len(const char *tzid)
{
    size_t len;
    const char *p;

    len = strlen(tzid);
    p = tzid + len - 1;
    while (len > 0 && *p >= '0' && *p <= '9') {
        p--;
        len--;
    }

    return len;
}

/**
 * Renames all references to the given TZIDs to a new name. rename_table
 * contains pairs of strings - a current TZID, and the new TZID to rename it
 * to.
 */
static void icalcomponent_rename_tzids(icalcomponent *comp, icalstrarray *rename_table)
{
    icalcomponent_foreach_tzid(comp, icalcomponent_rename_tzids_callback, rename_table);
}

static void icalcomponent_rename_tzids_callback(icalparameter *param, void *data)
{
    icalstrarray *rename_table = data;
    const char *tzid;
    size_t i;

    tzid = icalparameter_get_tzid(param);
    if (!tzid) {
        return;
    }

    /* Step through the rename table to see if the current TZID matches
       any of the ones we want to rename. */
    for (i = 0; i + 1 < icalstrarray_size(rename_table); i += 2) {
        const char *from = icalstrarray_element_at(rename_table, i);
        const char *to = icalstrarray_element_at(rename_table, i + 1);
        if (from && to && !strcmp(tzid, from)) {
            icalparameter_set_tzid(param, to);
            break;
        }
    }
}

void icalcomponent_foreach_tzid(icalcomponent *comp,
                                void (*callback)(icalparameter *param, void *data),
                                void *callback_data)
{
    icalproperty *prop;
    icalcomponent *subcomp;

    /* First look for any TZID parameters used in this component itself. */
    prop = icalcomponent_get_first_property(comp, ICAL_ANY_PROPERTY);
    while (prop) {
        icalproperty_kind kind = icalproperty_isa(prop);

        /* These are the only properties that can have a TZID. Note that
           COMPLETED, CREATED, DTSTAMP & LASTMODIFIED must be in UTC. */
        if (kind == ICAL_DTSTART_PROPERTY ||
            kind == ICAL_DTEND_PROPERTY ||
            kind == ICAL_DUE_PROPERTY ||
            kind == ICAL_EXDATE_PROPERTY ||
            kind == ICAL_RDATE_PROPERTY) {
            icalparameter *param = icalproperty_get_first_parameter(prop, ICAL_TZID_PARAMETER);
            if (param) {
                (*callback)(param, callback_data);
            }
        }

        prop = icalcomponent_get_next_property(comp, ICAL_ANY_PROPERTY);
    }

    /* Now recursively check child components. */
    subcomp = icalcomponent_get_first_component(comp, ICAL_ANY_COMPONENT);
    while (subcomp) {
        icalcomponent_foreach_tzid(subcomp, callback, callback_data);
        subcomp = icalcomponent_get_next_component(comp, ICAL_ANY_COMPONENT);
    }
}

icaltimezone *icalcomponent_get_timezone(icalcomponent *comp, const char *tzid)
{
    icaltimezone *zone;
    size_t lower, upper;

    if (!comp->timezones) {
        return NULL;
    }

    /* Sort the array if necessary (by the TZID string). */
    if (!comp->timezones_sorted) {
        icalarray_sort(comp->timezones, icalcomponent_compare_timezone_fn);
        comp->timezones_sorted = 1;
    }

    /* Do a simple binary search. */
    lower = 0;
    upper = comp->timezones->num_elements;

    while (lower < upper) {
        size_t middle = (lower + upper) >> 1;
        zone = icalarray_element_at(comp->timezones, middle);
        const char *zone_tzid = icaltimezone_get_tzid(zone);
        if (zone_tzid != NULL) {
            int cmp = strcmp(tzid, zone_tzid);
            if (cmp == 0) {
                return zone;
            } else if (cmp < 0) {
                upper = middle;
            } else {
                lower = middle + 1;
            }
        }
    }

    return NULL;
}

/**
 * A function to compare 2 icaltimezone elements, used for qsort().
 */
static int icalcomponent_compare_timezone_fn(const void *elem1, const void *elem2)
{
    bool zone1_is_valid = false, zone2_is_valid = false;
    const char *zone1_tzid = 0, *zone2_tzid = 0;

    icaltimezone *zone1 = (icaltimezone *)elem1;
    icaltimezone *zone2 = (icaltimezone *)elem2;

    if (zone1) {
        zone1_tzid = icaltimezone_get_tzid(zone1);
        if (zone1_tzid) {
            zone1_is_valid = true;
        }
    }
    if (zone2) {
        zone2_tzid = icaltimezone_get_tzid(zone2);
        if (zone2_tzid) {
            zone2_is_valid = true;
        }
    }

    if (zone1_is_valid && !zone2_is_valid) {
        return 1;
    }
    if (!zone1_is_valid) {
        if (zone2_is_valid) {
            return -1;
        } else {
            return 0;
        }
    }

    return strcmp(zone1_tzid, zone2_tzid);
}

/**
 * Compares 2 VTIMEZONE components to see if they match, ignoring their TZIDs.
 * It returns 1 if they match, 0 if they don't, or -1 on error.
 */
static int icalcomponent_compare_vtimezones(icalcomponent *vtimezone1, icalcomponent *vtimezone2)
{
    icalproperty *prop1, *prop2;
    const char *tzid1, *tzid2;
    char *tzid2_copy, *string1, *string2;
    int cmp;

    /* Get the TZID property of the first VTIMEZONE. */
    prop1 = icalcomponent_get_first_property(vtimezone1, ICAL_TZID_PROPERTY);
    if (!prop1) {
        return -1;
    }

    tzid1 = icalproperty_get_tzid(prop1);
    if (!tzid1) {
        return -1;
    }

    /* Get the TZID property of the second VTIMEZONE. */
    prop2 = icalcomponent_get_first_property(vtimezone2, ICAL_TZID_PROPERTY);
    if (!prop2) {
        return -1;
    }

    tzid2 = icalproperty_get_tzid(prop2);
    if (!tzid2) {
        return -1;
    }

    /* Copy the second TZID, and set the property to the same as the first
       TZID, since we don't care if these match of not. */
    tzid2_copy = icalmemory_strdup(tzid2);
    if (!tzid2_copy) {
        icalerror_set_errno(ICAL_NEWFAILED_ERROR);
        return 0;
    }

    icalproperty_set_tzid(prop2, tzid1);

    /* Now convert both VTIMEZONEs to strings and compare them. */
    string1 = icalcomponent_as_ical_string_r(vtimezone1);
    if (!string1) {
        icalmemory_free_buffer(tzid2_copy);
        return -1;
    }

    string2 = icalcomponent_as_ical_string_r(vtimezone2);
    if (!string2) {
        icalmemory_free_buffer(string1);
        icalmemory_free_buffer(tzid2_copy);
        return -1;
    }

    cmp = strcmp(string1, string2);

    icalmemory_free_buffer(string1);
    icalmemory_free_buffer(string2);

    /* Now reset the second TZID. */
    icalproperty_set_tzid(prop2, tzid2_copy);
    icalmemory_free_buffer(tzid2_copy);

    return (cmp == 0) ? 1 : 0;
}

void icalcomponent_set_relcalid(icalcomponent *comp, const char *v)
{
    ICALSETUPSET(ICAL_RELCALID_PROPERTY);

    if (prop == 0) {
        prop = icalproperty_new_relcalid(v);
        icalcomponent_add_property(inner, prop);
    }

    icalproperty_set_relcalid(prop, v);
}

const char *icalcomponent_get_relcalid(icalcomponent *comp)
{
    icalcomponent *inner;
    icalproperty *prop;

    icalerror_check_arg_rz(comp != 0, "comp");

    inner = icalcomponent_get_inner(comp);

    if (inner == 0) {
        return 0;
    }

    prop = icalcomponent_get_first_property(inner, ICAL_RELCALID_PROPERTY);

    if (prop == 0) {
        return 0;
    }

    return icalproperty_get_relcalid(prop);
}

struct icaltimetype icalcomponent_get_due(icalcomponent *comp)
{
    icalcomponent *inner = icalcomponent_get_inner(comp);

    icalproperty *due_prop = icalcomponent_get_first_property(inner, ICAL_DUE_PROPERTY);

    icalproperty *dur_prop = icalcomponent_get_first_property(inner, ICAL_DURATION_PROPERTY);

    if (due_prop != 0) {
        return icalproperty_get_datetime_with_component(due_prop, comp);
    } else if (dur_prop != 0) {
        struct icaltimetype start = icalcomponent_get_dtstart(inner);
        struct icaldurationtype duration = icalproperty_get_duration(dur_prop);

        struct icaltimetype due = icalduration_extend(start, duration);

        return due;
    }
    return icaltime_null_time();
}

void icalcomponent_set_due(icalcomponent *comp, struct icaltimetype v)
{
    const char *tzid;

    icalcomponent *inner = icalcomponent_get_inner(comp);

    icalproperty *due_prop = icalcomponent_get_first_property(inner, ICAL_DUE_PROPERTY);

    icalproperty *dur_prop = icalcomponent_get_first_property(inner, ICAL_DURATION_PROPERTY);

    if (due_prop == 0 && dur_prop == 0) {
        due_prop = icalproperty_new_due(v);
        icalcomponent_add_property(inner, due_prop);
    } else if (due_prop != 0) {
        icalproperty_set_due(due_prop, v);
        icalproperty_remove_parameter_by_kind(due_prop, ICAL_TZID_PARAMETER);
    } else if (dur_prop != 0) {
        struct icaltimetype start = icalcomponent_get_dtstart(inner);

        struct icaldurationtype dur = icalduration_from_times(v, start);

        if (!icaldurationtype_is_bad_duration(dur)) {
            icalproperty_set_duration(dur_prop, dur);
        }
    }

    if (due_prop && (tzid = icaltime_get_tzid(v)) != NULL && !icaltime_is_utc(v)) {
        icalproperty_set_parameter(due_prop, icalparameter_new_tzid(tzid));
    }
}

static int strcmpsafe(const char *a, const char *b)
{
    return strcmp((a == NULL ? "" : a),
                  (b == NULL ? "" : b));
}

static int prop_compare(void *a, void *b)
{
    const icalproperty *p1 = (icalproperty *)a;
    const icalproperty *p2 = (icalproperty *)b;
    icalproperty_kind k1 = icalproperty_isa(p1);
    icalproperty_kind k2 = icalproperty_isa(p2);
    int r = (int)k1 - (int)k2;

    if (r == 0) {
        if (k1 == ICAL_X_PROPERTY) {
            r = strcmp(icalproperty_get_x_name(p1),
                       icalproperty_get_x_name(p2));
        }

        if (r == 0) {
            r = strcmpsafe(icalproperty_get_value_as_string(p1),
                           icalproperty_get_value_as_string(p2));
        }
    }

    return r;
}

static inline int compare_nullptr(const void *a, const void *b)
{
    if (!a == !b) {
        return 0;
    }

    // non-NULL sorts before NULL
    return a ? -1 : 1;
}

static int comp_compare(void *a, void *b)
{
    icalcomponent *c1 = (icalcomponent *)a;
    icalcomponent *c2 = (icalcomponent *)b;
    icalcomponent_kind k1 = icalcomponent_isa(c1);
    icalcomponent_kind k2 = icalcomponent_isa(c2);
    int r = (int)k1 - (int)k2;

    if (r == 0) {
        if ((k1 == ICAL_X_COMPONENT || k1 == ICAL_IANA_COMPONENT) &&
            (c1->x_name && c2->x_name)) {
            r = strcmp(c1->x_name, c2->x_name);
        }

        if (r == 0) {
            const char *u1 = icalcomponent_get_uid(c1);
            const char *u2 = icalcomponent_get_uid(c2);

            if (u1 && u2) {
                r = strcmp(u1, u2);

                if (r == 0) {
                    r = icaltime_compare(icalcomponent_get_recurrenceid(c1),
                                         icalcomponent_get_recurrenceid(c2));
                }
            } else {
                const icalproperty *p1, *p2;

                switch (k1) {
                case ICAL_VALARM_COMPONENT:
                    p1 = icalcomponent_get_first_property(c1,
                                                          ICAL_TRIGGER_PROPERTY);
                    p2 = icalcomponent_get_first_property(c2,
                                                          ICAL_TRIGGER_PROPERTY);
                    if (p1 && p2) {
                        r = strcmp(icalproperty_get_value_as_string(p1),
                                   icalproperty_get_value_as_string(p2));
                        if (r == 0) {
                            p1 = icalcomponent_get_first_property(c1,
                                                                  ICAL_ACTION_PROPERTY);
                            p2 = icalcomponent_get_first_property(c2,
                                                                  ICAL_ACTION_PROPERTY);
                            if (p1 && p2) {
                                r = strcmp(icalproperty_get_value_as_string(p1),
                                           icalproperty_get_value_as_string(p2));
                            } else {
                                r = compare_nullptr(p1, p2);
                            }
                        }
                    } else {
                        r = compare_nullptr(p1, p2);
                    }

                    break;

                case ICAL_VTIMEZONE_COMPONENT:
                    p1 = icalcomponent_get_first_property(c1,
                                                          ICAL_TZID_PROPERTY);
                    p2 = icalcomponent_get_first_property(c2,
                                                          ICAL_TZID_PROPERTY);
                    if (p1 && p2) {
                        r = strcmp(icalproperty_get_value_as_string(p1),
                                   icalproperty_get_value_as_string(p2));
                    } else {
                        r = compare_nullptr(p1, p2);
                    }
                    break;

                case ICAL_XSTANDARD_COMPONENT:
                case ICAL_XDAYLIGHT_COMPONENT:
                    p1 = icalcomponent_get_first_property(c1,
                                                          ICAL_DTSTART_PROPERTY);
                    p2 = icalcomponent_get_first_property(c2,
                                                          ICAL_DTSTART_PROPERTY);

                    if (p1 && p2) {
                        r = strcmp(icalproperty_get_value_as_string(p1),
                                   icalproperty_get_value_as_string(p2));
                    } else {
                        r = compare_nullptr(p1, p2);
                    }
                    break;

                case ICAL_VVOTER_COMPONENT:
                    p1 = icalcomponent_get_first_property(c1,
                                                          ICAL_VOTER_PROPERTY);
                    p2 = icalcomponent_get_first_property(c2,
                                                          ICAL_VOTER_PROPERTY);

                    if (p1 && p2) {
                        r = strcmp(icalproperty_get_value_as_string(p1),
                                   icalproperty_get_value_as_string(p2));
                    } else {
                        r = compare_nullptr(p1, p2);
                    }
                    break;

                case ICAL_XVOTE_COMPONENT:
                    p1 = icalcomponent_get_first_property(c1,
                                                          ICAL_POLLITEMID_PROPERTY);
                    p2 = icalcomponent_get_first_property(c2,
                                                          ICAL_POLLITEMID_PROPERTY);

                    if (p1 && p2) {
                        r = strcmp(icalproperty_get_value_as_string(p1),
                                   icalproperty_get_value_as_string(p2));
                    } else {
                        r = compare_nullptr(p1, p2);
                    }
                    break;

                default:
                    /* XXX  Anything better? */
                    r = icaltime_compare(icalcomponent_get_dtstamp(c1),
                                         icalcomponent_get_dtstamp(c2));
                    break;
                }
            }
        }
        /* Always sort VTIMEZONEs first */
    } else if (k1 == ICAL_VTIMEZONE_COMPONENT) {
        return -1;
    } else if (k2 == ICAL_VTIMEZONE_COMPONENT) {
        return 1;
    }

    return r;
}

void icalcomponent_normalize(icalcomponent *comp)
{
    icalproperty *prop;
    icalcomponent *sub;
    icalpvl_list sorted_props;
    icalpvl_list sorted_comps;
    size_t cnt = 0; //track properties

    icalerror_check_arg(comp != 0, "comp");
    if (!comp) {
        return;
    }

    sorted_props = icalpvl_newlist();
    if (!sorted_props) {
        return;
    }

    sorted_comps = icalpvl_newlist();
    if (!sorted_comps) {
        icalpvl_free(sorted_props);
        return;
    }

    /* oss-fuzz sets the cpu timeout at 60 seconds.
     * In order to meet that requirement we need to cap the number of properties.
     */
    const size_t max_properties = icallimit_get(ICAL_LIMIT_PROPERTIES);
    /* Normalize properties into sorted list */
    while ((++cnt < max_properties) && ((prop = icalpvl_pop(comp->properties)) != 0)) {
        int nparams, remove = 0;

        icalproperty_normalize(prop);

        nparams = icalproperty_count_parameters(prop);

        /* Remove un-parameterized properties having default values */
        if (nparams == 0) {
            switch (icalproperty_isa(prop)) {
            case ICAL_CALSCALE_PROPERTY:
                if (strcmp("GREGORIAN", icalproperty_get_calscale(prop)) == 0) {
                    remove = 1;
                }
                break;

            case ICAL_CLASS_PROPERTY:
                if (icalproperty_get_class(prop) == ICAL_CLASS_PUBLIC) {
                    remove = 1;
                }
                break;

            case ICAL_PRIORITY_PROPERTY:
                if (icalproperty_get_priority(prop) == 0) {
                    remove = 1;
                }
                break;

            case ICAL_TRANSP_PROPERTY:
                if (icalproperty_get_transp(prop) == ICAL_TRANSP_OPAQUE) {
                    remove = 1;
                }
                break;

            case ICAL_REPEAT_PROPERTY:
                if (icalproperty_get_repeat(prop) == 0) {
                    remove = 1;
                }
                break;

            case ICAL_SEQUENCE_PROPERTY:
                if (icalproperty_get_sequence(prop) == 0) {
                    remove = 1;
                }
                break;

            default:
                break;
            }
        }

        if (remove) {
            icalproperty_set_parent(prop, 0); // MUST NOT have a parent to free
            icalproperty_free(prop);
        } else {
            /* Collect in document order; sorted below in O(n log n). */
            icalpvl_unshift(sorted_props, prop);
        }
    }

    /* Drain the remaining properties */
    if (cnt == max_properties) {
        while ((prop = icalpvl_pop(comp->properties)) != 0) {
            icalproperty_set_parent(prop, 0); // MUST NOT have a parent to free
            icalproperty_free(prop);
        }
    }

    icalpvl_sort(sorted_props, prop_compare);
    icalpvl_free(comp->properties);
    comp->properties = sorted_props;

    /* Normalize sub-components into sorted list */
    while ((sub = icalpvl_pop(comp->components)) != 0) {
        icalcomponent_normalize(sub);
        icalpvl_unshift(sorted_comps, sub);
    }

    icalpvl_sort(sorted_comps, comp_compare);
    icalpvl_free(comp->components);
    comp->components = sorted_comps;
}
