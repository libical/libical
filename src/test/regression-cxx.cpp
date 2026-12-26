/*
 SPDX-FileCopyrightText: 2001, Critical Path
 SPDX-License-Identifier: LGPL-2.1-only OR MPL-2.0
 */

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

extern "C" {
#include "regression.h"
#include "libical/icalerror.h"
#include "libical/icalparser.h"
}

#include "icalproperty_cxx.hpp"
#include "vcomponent_cxx.hpp"
using namespace LibICal;

#include <cstdio>
#include <string>
using namespace std;

const char content[] =
    "BEGIN:VCALENDAR\n"
    "VERSION:2.1\n"
    "BEGIN:VEVENT\n"
    "UID:abcd12345\n"
    "DTSTART:20020307T180000Z\n"
    "DTEND:20020307T190000Z\n"
    "SUMMARY:Important Meeting\n"
    "END:VEVENT\n"
    "END:VCALENDAR";

void test_cxx(void)
{
    ICalProperty *summProp = new ICalProperty(ICAL_SUMMARY_PROPERTY);
    ICalProperty *startProp = new ICalProperty(ICAL_DTSTART_PROPERTY);
    ICalProperty *endProp = new ICalProperty(ICAL_DTEND_PROPERTY);
    ICalProperty *locationProp = new ICalProperty(ICAL_LOCATION_PROPERTY);
    ICalProperty *descProp = new ICalProperty(ICAL_DESCRIPTION_PROPERTY);

    ok("Valid SUMMARY     Property", (summProp != 0));
    ok("Valid DTSTART     Property", (startProp != 0));
    ok("Valid DTEND       Property", (endProp != 0));
    ok("Valid LOCATION    Property", (locationProp != 0));
    ok("Valid DESCRIPTION Property", (descProp != 0));

    const struct icaltimetype starttime = icaltime_from_string("20011221T180000Z"); // UTC time ends in Z
    const struct icaltimetype endtime = icaltime_from_string("20020101T080000Z");   // UTC time ends in Z

    summProp->set_summary(
        string("jon said: change dir to c:\\rest\\test\\nest to get the file "
               "called <foo.dat>\nthis should be in the next line."));
    startProp->set_dtstart(starttime);
    endProp->set_dtend(endtime);
    locationProp->set_location(string("SF, California; Seattle, Washington"));
    descProp->set_description(string("The best cities on the west coast, "
                                     "hit 'NO' if you don't agree!\n"));

    VEvent *vEvent = new VEvent();

    ok("Create a new VEvent", (vEvent != 0));

    vEvent->add_property(summProp);
    vEvent->add_property(startProp);
    vEvent->add_property(endProp);
    vEvent->add_property(locationProp);
    vEvent->add_property(descProp);

    //
    str_is("vEvent->get_summary()",
           vEvent->get_summary().c_str(),
           "jon said: change dir to c:\\rest\\test\\nest to get the file "
           "called <foo.dat>\nthis should be in the next line.");

    str_is("vEvent->get_dtstart()",
           icaltime_as_ical_string(vEvent->get_dtstart()),
           "20011221T180000Z");

    str_is("vEvent->get_dtend()",
           icaltime_as_ical_string(vEvent->get_dtend()),
           "20020101T080000Z");

    ok("vEvent->as_ical_string()",
       (vEvent->as_ical_string().c_str() != 0));

    if (VERBOSE != 0) {
        printf("Summary: %s\n", vEvent->get_summary().c_str());
        printf("DTSTART: %s\n", icaltime_as_ical_string(vEvent->get_dtstart()));
        printf("DTEND: %s\n", icaltime_as_ical_string(vEvent->get_dtend()));
        printf("LOCATION: %s\n", vEvent->get_location().c_str());
        printf("DESCRIPTION: %s\n", vEvent->get_description().c_str());

        printf("vcomponent: %s", vEvent->as_ical_string().c_str());
    }

    delete descProp;
    delete locationProp;
    delete endProp;
    delete startProp;
    delete summProp;
    delete vEvent;

    VComponent ic(icalparser_parse_string(const_cast<const char *>(content)));
    ok("Parsing component", (ic.is_valid()));

    if (VERBOSE != 0) {
        printf("%s\n", ic.as_ical_string().c_str());
    }

    // component is wrapped within BEGIN:VCALENDAR END:VCALENDAR
    // we need to unwrap it.

    VEvent *sub_ic = dynamic_cast<VEvent *>(ic.get_first_component(ICAL_VEVENT_COMPONENT));
    if (sub_ic != NULL) {
        int_is("Getting VEvent subcomponent",
               sub_ic->isa(),
               ICAL_VEVENT_COMPONENT);
        while (sub_ic != NULL) {
            if (VERBOSE != 0) {
                printf("subcomponent: %s\n", sub_ic->as_ical_string().c_str());
            }
            delete sub_ic;
            sub_ic = dynamic_cast<VEvent *>(ic.get_next_component(ICAL_VEVENT_COMPONENT));
        }
    }

    VCalendar *cal = new VCalendar();
    VAgenda *vAgenda = new VAgenda();

    ok("Create a new VCalendar object", (cal != 0));
    ok("Create a new VAgenda object", (vAgenda != 0));

    ICalProperty *prop = new ICalProperty(ICAL_OWNER_PROPERTY);
    prop->set_owner(string("fred@flintstone.net"));
    vAgenda->add_property(prop);
    delete prop;

    prop = new ICalProperty(ICAL_SUMMARY_PROPERTY);
    prop->set_summary(string("CPMain"));
    vAgenda->add_property(prop);
    delete prop;

    prop = new ICalProperty(ICAL_TZID_PROPERTY);
    prop->set_tzid(string("America/Los_Angeles"));
    vAgenda->add_property(prop);
    delete prop;

    cal->add_component(vAgenda);

    ok("Complex VCALENDAR/VAGENDA", (cal->as_ical_string().c_str() != 0));

    if (VERBOSE != 0) {
        printf("vAgenda: %s\n", cal->as_ical_string().c_str());
    }

    delete vAgenda;
    delete cal;

    VEvent updated;
    VEvent added;
    updated.set_summary("Original");
    {
        VEvent source;
        source.set_summary("Meeting");
        source.set_location("Office");
        VAlarm alarm;
        source.add_component(&alarm);

        ok("Update an event", updated.update(source, false));
        ok("Add event contents", added.add(source));
        source.set_summary("Changed");
    }
    str_is("Update replaces the summary", updated.get_summary().c_str(), "Meeting");
    str_is("Update copies a new property", updated.get_location().c_str(), "Office");
    str_is("Add copies the summary", added.get_summary().c_str(), "Meeting");
    int_is("Update adds an alarm", updated.count_components(ICAL_VALARM_COMPONENT), 1);
    int_is("Add copies the alarm kind", added.count_components(ICAL_VALARM_COMPONENT), 1);
    VToDo todo;
    ok("Reject update from a different kind", !updated.update(todo, false));
    ok("Reject addition from a different kind", !added.add(todo));

    // Unset string properties: the C getters return NULL, so the C++
    // wrappers must return an empty string instead of constructing a
    // std::string from NULL (issue #1578).
    {
        const bool estate = icalerror_get_errors_are_fatal();
        icalerror_set_errors_are_fatal(false);
        ICalProperty unsetTzid(ICAL_TZID_PROPERTY);
        str_is("Unset TZID is empty", unsetTzid.get_tzid().c_str(), "");
        unsetTzid.set_tzid(string("America/Los_Angeles"));
        str_is("Set TZID round-trips", unsetTzid.get_tzid().c_str(), "America/Los_Angeles");

        ICalProperty unsetSummary(ICAL_SUMMARY_PROPERTY);
        str_is("Unset SUMMARY is empty", unsetSummary.get_summary().c_str(), "");
        ICalProperty unsetUid(ICAL_UID_PROPERTY);
        str_is("Unset UID is empty", unsetUid.get_uid().c_str(), "");
        icalerror_set_errors_are_fatal(estate);
        icalerror_clear_errno();
    }

    int caughtException = 0;
    try {
        icalerrno = ICAL_NO_ERROR;
        const VComponent v = VComponent(string("HFHFHFHF"));
    }
    catch (const exception &e) {
        if (strcmp(e.what(), icalerror_strerror(ICAL_BADARG_ERROR)) == 0) {
            caughtException = 1;
        }
    }
    int_is("Testing exception handling", caughtException, 1);
}
