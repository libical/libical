# Announcing Libical 4.0.9

Announcing Libical 4.0.9

Version 4.0.9 is a patch release.
This release is binary and source compatible with version 4.0.0.

The 4.0.x series may have another few releases as progress on the 4.1 branch continues.

[Note: the libicalvcard is a released as a _Technical Preview_. As such,
its API is not finalized and no source or binary compatibility is guaranteed
with that library in the 4.0.x series.]

Highlights of this Release:

- libical:
  - [REVERT from v4.0.8] A UID can no longer contain non-printable characters.
    Reason: PerRFC 5545. UIDs are TEXT, which can contain both whitespace and UTF8 chars,
    both of which are outside of `isgraph()`.
  - Overflow durations (the number of seconds in the duration is larger than the maximum signed
    integer, i.e. INT_MAX) are considered errors.
  - Preserve leading and trailing whitespace in iCalendar TEXT property values, including
    whitespace at folded-line boundaries.
  - Fix `icalrecur_iterator_set_start()` and `icalrecur_iterator_set_range()` start every BY*
    rule over at its first value. Moving an iterator that already returned occurrences skipped
    occurrences in the first period after the new start, and with BYSETPOS returned days at the
    wrong position.
  - Fix `icalrecur_iterator_set_start()` and `icalrecur_iterator_set_range()` count the INTERVAL
    of an HOURLY, MINUTELY or SECONDLY rule from DTSTART. Moving to another day returned times that
    are not occurrences when the INTERVAL does not divide a day (e.g. `FREQ=HOURLY;INTERVAL=5`).
  - Fix `icalrecur_iterator_next()` no longer returns the first occurrence after creating or
    moving the iterator when it is at or after the end set by `icalrecur_iterator_set_end()` or
    by a forward range of `icalrecur_iterator_set_range()`.
  - Fix a forward range set by `icalrecur_iterator_set_range()` now includes 'to', as documented.
    An occurrence at 'to' was not returned.
  - Fix a reverse range set by `icalrecur_iterator_set_range()` no longer depends on an end left
    by an earlier range or `icalrecur_iterator_set_end()` on the same iterator. Before 4.0.7 such
    a reverse range never returned; since then it skipped the last occurrence before 'from'.

- libical, libvcal, libicalvcard:
  - Fix Bytes >= 0x80 in iCalendar, vCalendar and vCard data were passed to the `<ctype.h>`
    functions as negative values, which is undefined behavior and fails a CRT assertion in
    MSVC debug builds. They are now converted to `unsigned char` first.

- libical, libicalvcard:
  - Fix FLOAT values are parsed and written with a `.` decimal point separator whatever the
    current locale. Parsing used `strtof()`, so `1.5` became 1.0 under e.g. a German locale,
    and writing a FLOAT switched the whole process to the C locale with `setlocale()`, which
    is not thread safe and could leave other threads (or the process) formatting numbers in
    the wrong locale.

- libicalss:
  - Fix `icalfileset_commit()` with `safe_saves` wrote the `.bak` backup with `fopen()`,
    so a calendar opened with mode 0600 got a backup readable by other users, and a symlink already
    at the backup path was followed and its target overwritten with the calendar data. The backup now
    gets no more permissions than the calendar file and replaces whatever was at that path.

- libicalvcal:
  - Fix the BYDAY list when converting a vCalendar weekly or monthly-by-position RRULE/EXRULE.
    A weekly rule such as `W1 MO TU #3` became `BYDAY=MO,TU,,,,...` with 362 empty entries, which
    expanded to the wrong dates and could not be parsed back, and a rule such as `MP1 1+ 2+ MO #3`
    kept only the last position/weekday pair (`BYDAY=2MO`).

- libicalvcard:
  - Fix the parser rejects an INTEGER parameter whose value is 0 or a non-digit (for example `PREF=0`,
    `INDEX=0`, or `PREF=.`) and removes that property without leaving a second empty-name parse
    error for the rest of the line. RFC 6350 requires PREF to be an integer between 1 and 100, and
    RFC 6715 says INDEX values must be strictly positive (zero is not allowed).
    `vcardparameter_as_vcard_string_r()` still writes `0` for a zero-valued INTEGER parameter in
    memory instead of treating `data==0` as unset, which previously made it return NULL and crashed
    `vcardcomponent_normalize()` and `vcardproperty_get_parameter_as_string_r()`.

- Buildsystem changes:
  - CMakeList.txt files were modified to fix all `-Wauthor` and `-Wnon-target-directive` warnings
    using CMake version 4.5.0.
  - Windows - Building vzic using the CMake option `-DLIBICAL_BUILD_VZIC=ON` is explicitly disabled
    as the `vzic` program does not currently build on Windows.

The source code can be found on GitHub at: <https://github.com/libical/libical>

Tarballs and zipballs for v4.0.9 are available from: <https://github.com/libical/libical/releases/tag/v4.0.9>

"Libical is an Open Source implementation of the iCalendar protocols and protocol data units.
The iCalendar specification describes how calendar clients can communicate with calendar servers
so users can store their calendar data and arrange meetings with other users."

Libical implements
(see [RFC calendar standards support](https://github.com/libical/libical/blob/4.0/docs/rfcs.md)):

- RFC5545, RFC5546, RFC7529
- New Properties for iCalendar (RFC7986)
- Event Publishing Extensions to iCalendar (RFC9073)
- VALARM Extensions for iCalendar (RFC9074)
- Support for iCalendar Relationships (RFC9253)
- iCalendar Message-Based Interoperability Protocol (iMIP) (RFC6047)
- Scheduling Extensions to CalDAV (RFC6638)

For more information about Libical, please visit <http://libical.github.io/libical/book>
