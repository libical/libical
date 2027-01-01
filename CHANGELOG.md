# Changelog

All notable changes to this project will be documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [4.1.0] - Unreleased

- libical:
  - Include installed `Etc/*` time zones and their aliases in `icaltimezone_get_builtin_timezones()`
    when using system time zone data, even if they are missing from `zone.tab`.
  - Install all time zone files listed in `zones.tab` when using bundled time zone data.
    Previously, zones such as `Etc/UTC` and `US/Eastern` were listed but could not be loaded.

- libical, libicalss:
  - C++ bindings now throw strings rather than int exceptions.

- libical, libicalvcard:
  - Add independent runtime limits for vCard text lists, calendar component nesting and
    multi-valued parameters through `icallimit_get()` and `icallimit_set()`, preserving
    the existing defaults and boundary behavior.

- libicalvcal:
  - Now supports UTF8, as long as the libiconv functions are available. Note that the `iconv()`
    functions might be provided in the standard C library or externally in an additional library
    (Windows: for example, by using vcpkg to install libiconv).

## [4.0.10] - Unreleased

- libical:
  - `icalrecur_iterator_prev()` no longer loops forever when a BYSECOND, BYMINUTE or BYHOUR
    value never lines up with the INTERVAL (e.g. `FREQ=SECONDLY;INTERVAL=30;BYSECOND=6`);
    the search is bounded like `icalrecur_iterator_next()`.
  - Fix the first BYHOUR value of an HOURLY rule (BYMINUTE of a MINUTELY rule, BYSECOND of a
    SECONDLY rule) after a DTSTART that matches none of the values is no longer skipped:
    `FREQ=HOURLY;BYHOUR=3` with DTSTART 20040311T000000 started at 20040312T030000 instead of
    20040311T030000.
  - MINUTELY and SECONDLY rules no longer lose occurrences at the start of the iteration. With
    `FREQ=MINUTELY;INTERVAL=15;BYHOUR=9` and DTSTART 20260105T083000 the first occurrence was 09:30
    instead of 09:00. `icalrecur_iterator_set_start()` and `icalcomponent_foreach_recurrence()` left
    out the occurrences of a later day that are before the time of day of DTSTART.
  - `icalrecur_iterator_next()` returns a null time when it gives up searching for the next
    occurrence (time standing still or `ICAL_LIMIT_RECURRENCE_SEARCH` reached), instead of a
    time that doesn't match the rule (e.g. `FREQ=DAILY;BYMONTH=2;BYMONTHDAY=30` returned dates
    in 2299 and 2573, and `FREQ=HOURLY;INTERVAL=2;BYHOUR=9` returned 2582-01-01 forever).
  - Limit yearly `BYYEARDAY` occurrences to explicit `BYMONTHDAY` values, including negative
    month-day values, so leap-day and other yearly intersections produce the expected occurrences.
  - Fix `icaltimezone_get_builtin_timezone()` from several threads for a zone that zone.tab
    does not list (e.g. `Etc/GMT+1`). Such a lookup appends to the builtin timezone table, and it
    did so without the builtin lock: lookups could crash, return another zone, or add a zone twice.
  - Fix a heap-use-after-free when one thread loads a builtin timezone (for example with
    `icaltimezone_get_component()`) while another thread calls `icaltimezone_get_builtin_timezone()`
    or `icaltimezone_get_location()`. Loading no longer frees and replaces the zone's location.
  - `icalduration_from_times()` returns a negative duration when both times are DATEs and the
    first is the earlier one. 20261216 minus 20261218 was `P49708D` instead of `-P2D`.
  - `icalperiodtype_from_string()` rejects a period whose end is neither a valid time nor a valid
    duration. `FREEBUSY:19970308T160000Z/garbage` was read as `19970308T160000Z/PT0S`.
  - `icalcomponent_set_due()` uses the new due time when the component has a DURATION instead of
    a DUE. It recalculated the DURATION from the old due time, so the due time never changed.
  - Size TZif transition tables for the dummy entry used when a file has no
    transitions, so a v2 footer with DST rules cannot write past the allocation.

- libicalss:
  - Fix a NULL pointer dereference in `icalgauge_new_from_sql()` when the WHERE keyword is not
    followed by a condition (e.g. `SELECT * FROM VEVENT WHERE`).

- libicalvcal:
  - Fix memory leaks in `Parse_MIME()` when the input has syntax errors.
  - `Parse_MIME()` accepts parameter values that start with a digit, such as `PREF=1`, and
    parameter values in double quotes, such as `SORT-AS="Harten,Rene"` (RFC 6350).
    A parameter value with `;`, `:`, `=` or whitespace in it is written out in double quotes.
  - `writeVObject()` and `writeMemVObject()` write a value with a line break in QUOTED-PRINTABLE
    and escape a `;` in a field of a compound value such as `N` or `ADR` as `\;`, which
    `Parse_MIME()` now reads back as `;`. A value read with `ENCODING=QUOTED-PRINTABLE` is
    written out encoded again.

- Buildsystem changes:
  - Fix: targets always being executed, regardless of file modifications.
    This was a regression introduced in v4.0.9 to fix the -Wauthor warnings.

## [4.0.9] - 2026-12-07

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

## [4.0.8] - 2026-11-14

- Built-in timezones updated to tzdata2026f.

- libicalvcard:
  - BDAY, ANNIVERSARY and DEATHDATE with a timestamp value, such as `19531015T231000Z`, were written
    with `VALUE=TIMESTAMP`. RFC 6350 does not allow TIMESTAMP for these properties, but a TIMESTAMP
    is a valid DATE-TIME value. The VALUE parameter is now omitted.
  - Various fixes for fuzzer issues (OOM and cpu time).

- libicalvcal:
  - Fix an out-of-bounds write when decoding a BASE64 value whose padding contains more than
    two `=` characters. The decoder computed the output length as `3 - pad`, which wrapped
    to a huge value when `pad` exceeded 3 and was then used as the size of a `memcpy`.
  - Reject a vCalendar RRULE/EXRULE interval of 0 or one that does not fit in a short.
    Such an interval was converted into an iCalendar RRULE that never advances, so expanding it
    (e.g. with `icalcomponent_foreach_recurrence()`) looped forever.
  - Fix an out-of-bounds read in the lexer. When a value folded across lines put a newline at the
    last slot of the lookahead ring buffer, `lexLookahead()` peeked at the next character with
    `lexBuf.buf[lexBuf.getPtr+1]` without wrapping the index, reading one element
    past the buffer. The sibling carriage-return branch already wrapped with `% MAX_LEX_LOOKAHEAD`.
  - Fix an endless loop with unbounded memory growth when parsing a QUOTED-PRINTABLE value with
    an `=` that is not followed by two hex digits, or a BASE64 or QUOTED-PRINTABLE value that runs
    to the end of the input. A bare `=` is now kept as is.

- libical:
  - A UID can no longer contain non-printable characters.
  - Fix unbounded recursion when parsing too many (100 or more) nested components
  - Reject a timezone location containing a `..` path component or an absolute path when resolving
    a VTIMEZONE TZID to a file under the zone directory (builds that read on-disk zoneinfo rather
    than the builtin data). A crafted TZID such as `../../some/file` could otherwise make
    `icaltimezone_fetch_timezone()` open a file outside the configured zone directory.
  - Drop CR and LF when writing values that are output without escaping (URI, CAL-ADDRESS, ATTACH URLs
    and enum x-values). A vCal quoted-printable value could decode to a line break that
    was written out verbatim, ending the content line early and injecting another property.
  - In builds with ICU, recurrences with a DAILY or longer frequency no longer move to a later time
    of day after an occurrence or DTSTART falls in a DST gap. For example, a weekly 02:30 Europe/Berlin
    event returned 03:30 for the week after the spring change too.
  - Fix `BYWEEKNO` with `BYDAY` at the ends of the week-numbering year. The last days of the last
    week were dropped when week 1 starts after January 1, days of the next year's week 1 were added
    (e.g. a 53rd week in a 52-week year), and with a WKST other than Monday the number of weeks in the
    year, and so negative `BYWEEKNO` values, followed ISO weeks.
  - Fix `RSCALE SKIP:` dates moved into another month are dropped when BYDAY is present. Also covers
    dates moved backward across a month boundary.
  - Fix heap-buffer-overflow read in `icalrecur_iterator_prev()` after the iteration of an HOURLY,
    MINUTELY or SECONDLY rule with a matching BYHOUR, BYMINUTE or BYSECOND reached the last supported
    year, which left the BY index past the end of the BY data.
  - `icalrecur_iterator_new()` rejects a SECONDLY, MINUTELY or HOURLY rule with a DATE DTSTART.
    Such a rule never advanced past DTSTART, so `icalcomponent_foreach_recurrence()` looped
    forever on e.g. `DTSTART;VALUE=DATE:20260101` with `RRULE:FREQ=HOURLY`, and
    `icalrecur_iterator_prev()` hung.
  - `FREQ=WEEKLY` recurrences with `INTERVAL` greater than 1 and a WKST other than Sunday (including
    the default Monday) now count weeks from the week that contains DTSTART when DTSTART is not the
    first BYDAY day of its week. For example, `FREQ=WEEKLY;INTERVAL=2;BYDAY=SU` with a Tuesday DTSTART
    used to skip the first Sunday and put every occurrence in the other weeks.
  - Various fixes for fuzzer issues (OOM and cputime).

- libicalss:
  - `icaldirset_fetch()` and `icaldirset_has_uid()` no longer match an unrelated component. The UID
    was put in a double-quoted icalgauge query that never parsed, so the lookup ran without a filter
    and returned the first stored component for any UID (and a crafted UID could change the query).
    The UID is now compared directly.

- Buildsystem changes:
  - Generate export headers with CMake, fixing Windows static linking without requiring consumers
    to define `LIBICAL_*_STATIC_DEFINE`.
  - Give ical_cxx and ical_glib and icalss_cxx their own export macros to distinguish their symbols
    from those imported from the underlying libraries.

## [4.0.7] - 2026-10-18

- libicalvcard:
  - `vcardcomponent_clone()` and friends now deep-copy TEXTLIST values (e.g. NICKNAME, CATEGORIES)
    and structured parameters (JSCOMPS), and keep the property group. Previously the clone shared
    them with the original, so freeing both freed the same memory twice.
  - Fixed a use-after-free and a memory leak when converting a vCalendar procedure alarm (PALARM)
    whose attachment is a plain path name.

- libical:
  - Fix busy status of recurring events in `icalcomponent_foreach_recurrence()`.
  - Fix `icalvalue_decode_ical_string()` and `icallangbind_property_eval_string()` reading past
    the end of a string that ends in a backslash or a newline.
  - `icaltimezone_truncate_vtimezone()` no longer reads the RRULE after freeing it when the new
    DTSTART is within a year of UNTIL (RSCALE rules), and no longer uses an uninitialized onset
    when no RRULE occurrence falls before the window close.
  - Fix IMAGE and STRUCTURED-DATA given by URI (with or without VALUE=URI) parsing to a URI value,
    whose string `icalproperty_get_image()` and `icalproperty_get_structureddata()` then read as
    an icalattach pointer.
  - Fix use-after-free and double free in `icalcomponent_merge_component()` when both calendars
    have a VTIMEZONE with the same TZID. Every VTIMEZONE of the merged calendar is now merged,
    and a conflicting VTIMEZONE is added under a renamed TZID (e.g. "Zone1") that its events use.
  - Fix out-of-bounds access to the year days bitmask in the recurrence iterator when an RSCALE
    date falls outside the year (e.g. BYWEEKNO with a DTSTART before the calendar's epoch).
  - Fix `icalrecur_iterator_set_range()` for a reverse range on a rule without UNTIL, which
    started the iteration at year 0 instead of at 'from'.
  - Fix `icalparser_clean()` for proper reuse by resetting internal structure values and clearing
    the root component to avoid a use-after-free.
  - Behavior change: The typed icalvalue getters now check that the value type of the icalvalue
    uses the same union member as the expected value type of the getter, as the vcardvalue getters
    have done since version 4.0.6. If the type mismatches, then they return the zero value for the
    expected value type. The typed setters error with ICAL_BADARG_ERROR instead of overwriting a
    value held in another union member.

- libicalss:
  - Fix heap-buffer-overflow in `icalspanlist_as_freebusy_matrix()` for busy spans that start
    before or end after the spanlist. `icalspanlist_from_vfreebusy()` now sets the spanlist
    start/end from DTSTART/DTEND and marks FBTYPE=FREE periods as free (all others as busy).

- Buildsystem changes:
  - Fix CMake command target_link_libraries() to use all-keywords as required since CMake v4.4.4.
  - When cross-compiling, don't build/install ical-glib-src-generator w/o existing binary

## [4.0.6] - 2026-10-03

- Built-in timezones updated to tzdata2026e.

- libical:
  - CVE: Fix UBSAN issue "bsearch comparator through an incompatible function pointer"
  - RFC5545 section 3.3.5 Date-Time fixes:
    - Resolve local times in a fall-back overlap to the first occurrence
    - Fix explicit local time in a DST gap resolves using the post-transition offset
  - RFC5545 section 3.3.10 Recurrence Rule fixes:
    - FREQ=WEEKLY with BYMONTH and BYSETPOS loses occurrences in the week straddling month boundary
  - Remove ancient hack (since 2012) to support malformed TZID parameters

- libicalvcard: the typed vcardvalue getters now check that the value type of the property
  uses the same union member as the expected value type of the getter. If the type mismatches,
  then they return the zero value for the expected value type. The typed setters error with
  ICAL_BADARG_ERROR instead of overwriting a value held in another union member.

- libicalvcal: Fixed a memory leak in vobject.c

- Buildsystem changes:
  - Fix build paths in installed cmake files (esp. for cross-compiling)
  - Install the libicalversion.h header
  - Fix building libical as a submodule in a larger CMake project
  - Fix "now" linker support check in the hardening compiler options
  - Fix the DESTINATION path for libical.jar
  - Use private linkage for 3rdparty libraries (icu, glib, ..)
- Build and test validated with clang 23.1.1
- Build and test validated with gcc (GCC) 17.0.0 20260920 (experimental)

## [4.0.5] - 2026-08-15

- Fix 32-bit time_t upper bound off by two days.
- Buildsystem: fix libical_deprecated_option() writing the wrong cache value.
- Bogus TZIDs no longer cause an error.
- DTEND, DURATION, DUE property types and values are now validated per
  RFC 5545 Sections 3.8.2.2 - 3.8.2.5.
- Built-in timezones updated to tzdata2026c.

## [4.0.4] - 2026-07-25

- Fix an uninitialized memory issue reading zoneinfo geo coordinates.

## [4.0.3] - 2026-06-14

- Built-in timezones updated to tzdata2026b.
- Fixes line folding where a line fold could mix with a line ending.

## [4.0.2] - 2026-05-30

- Fix a heap-buffer-overflow in `icalcomponent_merge_component()`.
- Remove "-Wl,-z,nodlopen" from gcc/clang compile options.
- icaltime: Prefer passed-in time's timezone in `icaltime_compare_date_only()`.
- icaltime: Check for month out-of-range in `icaltime_day_of_year()`.

## [4.0.1] - 2026-05-14

- Increase the ICAL_LIMIT_RRULE_SEARCH limit from 100 to 500.
- Fix an unsafe exec() in the `vzic` tool when compiled with the CREATE_SYMLINK option.

## [4.0.0] - 2026-04-30

This is a major release and is **not** source or binary compatible with version 3.x.

Please see [Version 4 Migration Guide](https://github.com/libical/libical/blob/4.0/docs/MigrationGuide_to_4.md)
for details about API changes since libical 3.x.

Included in this release is a **Technical Preview (TP)** of our new library libicalvcard
for handling VCARD formatted data. We encourage users to try-out this new library
and provide feedback to our issue tracker at <https://github.com/libical/libical/issues>.
Note that the libicalvcard API is not finalized and no source or binary compatibility
is guaranteed until sometime later in 4.x release cycle. Additionally, there are currently
no C++ bindings available for libicalvcard (volunteers wanted).

Please **do not** use libicalvcard for production or other non-experimental purposes
until the Technical Preview phase is completed.

### Added

- REUSE compliant licensing
- Supports multi-valued parameters (DELEGATED-FROM, DELEGATED-TO, MEMBER, DISPLAY, FEATURE, etc)
- Adds java bindings
- (TP) Brand new icalvcard library that follows the libical API.
- draft-ietf-calext-eventpub-extensions-19 (RFC 9073) support added
- draft-ietf-calext-valarm-extensions-07 (RFC 9074) support added
- Added support for Event Publishing (RFC 9073) and VALARM (RFC 9074) Extensions
- New CMake option "LIBICAL_ENABLE_64BIT_ICALTIME_T" to use 64-bit time_t implementations
  on 32-bit systems (where available and supported. Windows-only so far)
- GEO property has arbitrary precision (values are internally stored as strings, not doubles)
- Allow previous recurrence iteration
- icalparser_ctrl setting defines how to handle invalid CONTROL characters during parsing
- Full support for `BYSETPOS`, i.e. remove the limitation to MONTHLY and YEARLY frequencies
- An API for setting/getting internal library limits (`icallimit_set` and `icallimit_get`)

### Changed

- Built-in timezones updated to tzdata2026a to include historical data
- Requires MSVC 2013 or higher (when building on Windows with MSVC)
- Requires CMake v3.20.0 or higher
- For the C++ bindings, requires a C++11 compliant C++ compiler
- libical-glib requires glib 2.38 or higher
- libical-glib requires a C11 compliant C compiler
- Replace gtk-doc with gi-docgen to produce libical-glib developer documentation
- libical-glib API is considered stable; no longer need to define LIBICAL_GLIB_UNSTABLE_API=1
  before including <libical-glib/libical-glib.h>
- By default, only shared libraries are built; to get static libraries one must invoke
  separate build using the CMake `-DLIBICAL_STATIC=True` option.
- CMake option -DGOBJECT_INTROSPECTION=True by default.
- `icaltzutil_get_zone_directory()` can use the TZDIR environment to find system zoneinfo
- `icaltimezone_set_tzid_prefix()` now allows setting an empty tzid prefix.
- `icaldurationtype_from_int` and `icaldurationtype_as_int` have been renamed to
  `icaldurationtype_from_seconds` and `icaldurationtype_as_seconds`, respectively.
- Components and properties with arbitrary iana-token names now are parsed with kind
  ICAL_IANA_COMPONENT and ICAL_IANA_PROPERTY if the `ical_unknown_token_handling`
  setting is ICAL_ASSUME_IANA_TOKEN. Otherwise, they are handled as error.
- Property and parameter names that start with "x-" (lowercase) now also
  are parsed as X kind.
- The `icalproperty_remove_parameter_by_(kind|name)` functions now remove all matching parameters.
  Before, they only removed the first matching parameter contrary to their documentation.
- `icalrecurrencetype_new_from_string()` is more strict against overflows and empty rule parts.
  E.g. it now rejects RRULE parts like `BYDAY=255SU` (which used to be interpreted as `BYDAY=-1SU`).

### Deprecated

- Several CMake options are renamed in favor of a "namespaced" equivalent.
  Please port your buildscripts to the new CMake option names.
  A complete list is provided in this "CMake options" section of the
  [Version 4 Migration Guide](https://github.com/libical/libical/blob/4.0/docs/MigrationGuide_to_4.md).

### Removed

- The old src/python code is removed in favor of the glib-introspection generated
  Python bindings. Requires building with -DGOBJECT_INTROSPECTION=True

### Fixed

- Fixed `icalcomponent_get_duration()` to account for DTEND/DUE TZID
- Improved performance of recurrence iterators
- Improved handling of BYWEEKNO when BYDAY is not present
- Fixed `icalcomponent_get_dtend()` and `icalcomponent_foreach_recurrence()`
  to correctly handle nominal durations
- Fixed `icalcomponent_foreach_recurrence` to filter out duplicate
  instances

## [3.0.21] - Unreleased

- Fix some scenarios with RRULEs and EXRULE (#754)
- Fix 32-bit time_t upper bound off by two days
- Fix an uninitialized memory issue reading zoneinfo geo coordinates.
- Various minor fixes to follow modern compilers and tools

## [3.0.20] - 2025-05-10

- Clean up the byte-swapping macros
- Fix a testcase in libical-glib when using 64-bit on a 32-bit system
- Fix regression introduced in v3.0.19 ignoring non-empty REQUEST-STATUS extdata
- Fix regression introduced in v3.0.19 error reporting for END before BEGIN
- Fix a CMake problem in libical-glib

## [3.0.19] - 2024-12-23

- Fix for changes to the libicu 75 API
- Add vcpkg manifest-mode support
- Improved berkeley-db discovery on Mac with homebrew
- Improved libicu discrovery on Mac with homebrew
- Properly set DYLD_LIBRARY_PATH on Mac for libical-ical tests
- Resolved known limitation: Negative values are now also supported for `BYMONTHDAY` and `BYYEARDAY`.
- Add support for RDATE;VALUE=PERIOD
- Fix time conversion to time_t for times before epoch
- Allow `icalcomponent_foreach_recurrence` to receive `DATE`-only `start` and `end` params.
- Fix the calculation of an event's duration if `DTSTART` is a `DATE`-only value.
- Fix `icaltime_span_new()` - ignore the case where DTEND is unset and require it to be
  set by the caller instead.
- Various fixes for fuzzer issues

## [3.0.18] - 2024-03-24

- Requires CMake v3.5.0 or higher
- Escape ^ (U+005E) character in parameter values according to RFC 6868
- New CMake option LIBICAL_BUILD_EXAMPLES to disable building the examples
- Should be able to use the project as a submodule
- Built-in timezones updated to tzdata2024a

## [3.0.17] - 2023-10-14

- Improved Android support
- Escape commas in x-property TEXT values
- Built-in timezones updated to tzdata2023c
- icalparser_ctrl setting defines how to handle invalid CONTROL characters during parsing
- New publicly available functions:
  - get_zone_directory
  - icalparser_get_ctrl
  - icalparser_set_ctrl

## [3.0.16] - 2022-10-17

- Fix regressions in 3.0.15 due to improperly tested fuzz fixes
- Fix argument guards in icaltime_as_timet to match documentation and tests

## [3.0.15] - 2022-10-06

- Add missing property parameters into libical-glib
- Fix CMake option USE_32BIT_TIME_T actually uses a 32-bit time_t value
- Fix icaltime_as_timet, which returned incorrect results for years >= 2100,
  to work properly between years 1902 and 10k.
- Fix x-property comma handling and escaping
- Built-in timezones updated to tzdata2022d (now with a VTIMEZONE for each time zone alias)
- Fix a fuzzer issue
- Handle unreachable-code compile warnings with clang
- Ensure all vanew_foo() calls finish with (void*)0 (not 0)

## [3.0.14] - 2022-02-15

- icalvalue: Reset non-UTC icaltimetype::zone on set
- Fix icalcomponent_set_due not removing TZID when necessary

## [3.0.13] - 2022-01-17

- `icalcomponent_get_dtend()` returns `icaltime_null_time()` unless called on VEVENT, VAVAILABILITY
  or VFREEBUSY
- `icalcomponent_get_duration()` for VTODO calculate with DUE instead of DTEND
- Replace CMake FindBDB with FindBerleyDB (<https://github.com/sum01/FindBerkeleyDB>)
- Fix finding ICU and BerkeleyDB on Mac (look for homebrew installs first)

## [3.0.12] - 2021-12-08

- Fix a libicalval crash in cleanVObject
- METHOD:DECLINECOUNTER must have DTEND or DURATION
- Handle if DTEND and DURATION are both missing
- Improved FindICU (copied from official CMake. see files in cmake/Kitware)
- Buildsystem fixes (especially for the Ninja generator)
- Built-in timezones updated to tzdata2021e

## [3.0.11] - 2021-10-09

- Fix `icalrecur_iterator_set_start()` for hourly, minutely, and secondly recurrences
- Fix build for Berkeley DB version greater than 5
- Fix vcal for some architectures (like aarch64, ppc64le and s390x)
- Fix memory leaks in vcal
- Prevent crash when looking for tzid in initialize_rscale
- Adjust libdir and includedir in generated pkgconfig files
- Built-in timezones updated to tzdata2021c

## [3.0.10] - 2021-04-17

- Fix building -DSTATIC_ONLY=True with Ninja
- Fix generating wrong recurrence rules (#478)
- Fix a bug computing transitions in tzfiles
- Fix reading TZif files to use TZ string in the footer as the last (non-terminating) transitions
- Fix reading TZif files to use more RRULEs and/or RDATEs whevever possible
- Built-in timezones updated to tzdata2021a

## [3.0.9] - 2021-01-16

- Add support for empty parameters, e.g. CN=""
- Accept VTIMEZONE with more than one X- property
- Several fixes for recurrences containing BYWEEKNO
- `icalrecurrencetype_from_string()` will reject any RRULE that contains a rule-part that
  occurs more than once
- Improve thread safety
- Fix compiled-in path for the built-in timezone data
- Fix reading TZif files with empty v1 data (use v2+ whenever possible)
- Add backwards compatibility for previous TZIDs
- Built-in timezones updated to tzdata2020d
- `icalrecurrencetype_from_string()` will reject any RRULE that contains a rule-part that
  occurs more than once
- Fix build with newer libicu
- Fix cross-compile support in libical-glib

## [3.0.8] - 2020-03-07

- Fix for `icalattach_new_from_data()` and the 'free_fn' argument
- Fix if recurrencetype contains both COUNT and UNTIL (only output UNTIL in the RRULE)

## [3.0.7] - 2019-12-15

- libical-glib: Fix ICalAttach handling of the icalattach native structure
- Let `icalattach_new_from_data()` use the 'free_fn' argument again
- Fix memory leaks in attachment handling and elsewhere
- Fix a multithreading race condition
- More fuzzification fixes

## [3.0.6] - 2019-09-14

- Handle both COUNT and UNTIL in RRULEs
- Fix RRULE BYDAY with INTERVAL=2 conflict
- Various fuzzification fixes
- New publicly available function:
  - icaltimezone_truncate_vtimezone
- Add option to disable building the test suite
- Built-in timezones updated to tzdata2019c

## [3.0.5] - 2019-05-14

- New publicly available function:
  - icalproperty_get_datetime_with_component
- Allow reset DATE/DATE-TIME VALUE parameter for all-day events
- `icalproperty_get_datetime_with_component()` will use location as TZID fallback.
- New CMake option ENABLE_GTK_DOC for disabling the libical-glib developer documentation
- GObject Introspection - use $MAJOR-0 versioning
- libical-glib API is considered unstable, define LIBICAL_GLIB_UNSTABLE_API=1 before
  including <libical-glib/libical-glib.h> to be able to use it.
- Built-in timezones updated to tzdata2019a
- De-fuzzifications and Coverity fixes

## [3.0.4] - 2018-08-14

- Silently fail RSCALE recurrence clauses when RSCALE is disabled
- Fixed `icalcomponent_set_comment()` and `icalcomponent_set_uid()`
- fix FREQ=MONTHLY;BYMONTH
- Skip UTF-8 marker when parsing
- Fix parsing "<CR>?<LF>" in VCF files produced by Outlook
- Fix TZID on DATE-TIME value can override time specified in UTC
- CMake discovery module for ICU uses pkg-config now
- New publicly available function:
  - icalparameter_kind_is_valid
- Built-in timezones updated to tzdata2018e

## [3.0.3] - 2018-02-27

- VTODO COMPLETED property can be a DATE-TIME or DATE (for backward compatibility)
- Improved recurrence iteration

## [3.0.2] - 2018-02-17

- No longer attempt to detect the need for -DUSE_32BIT_TIME_T with MSVC
- New CMake option ICAL_BUILD_DOCS which can be used to disable the docs target
- Fix threading hang in BSD type systems (OpenBSD, MacOS,...)
- Build with Ninja improvements

## [3.0.1] - 2017-11-18

- Built-in timezones updated to tzdata2017c
- Fix a multi-threaded deadlock in `icaltimezone_load_builtin_timezone()`
- Fix a CMake problem with parallel builds

## [3.0.0] - 2017-10-28

- Relicense from MPL 1.0 to MPL 2.0 (keep dual license for LGPL v2.1)
- Requires CMake v3.1.0 or higher along with various CMake and buildsystem fixes
- Added a 'make uninstall'
- Fixed use-after-free issues and some memory leaks
- Built-in timezones updated to tzdata2017b
- More accurate VTIMEZONE generation when using the system time zone data (when USE_BUILTIN_TZDATA=False)
- `icalvalue_as_ical_string()` returns "TRUE" (non-zero) or "FALSE" (zero) values only.
- New icalvalue.h convenience macros: ICAL_BOOLEAN_TRUE and ICAL_BOOLEAN_FALSE
- Better value type checking of property values when parsing
- icalvalue_new/set_date and icalvalue_new/set_datetime now enforce DATE and DATE-TIME values respectively
- draft-ietf-calext-extensions (RFC 7986) support added
- Parameter values are now en/decoded per RFC 6868
- Removed is_utc from icaltimetype struct
  - Set icaltimetype.zone to `icaltimezone_get_utc_timezone()` to change a time to UTC
  - Use `icaltime_is_utc()` to check if a time is in UTC
- Added support for VPATCH component
- New publicly available functions:
  - icalproperty_set_parent (icalproperty_get_parent was already public)
  - icalvalue_get_parent (icalvalue_set_parent was already public)
  - icalparameter_set_parent
  - icalparameter_get_parent
  - icalvalue_new_datetimedate (DATE or DATE-TIME)
  - icalvalue_set_datetimedate
  - icalvalue_get_datetimedate
  - icalrecur_iterator_set_start
  - icalcomponent_normalize
  - icalproperty_normalize
- Removed deprecated functions:
  - icaltime_from_timet (use icaltime_from_timet_with_zone)
  - icaltime_start_day_of_week (use icaltime_start_day_week)
  - icalproperty_remove_parameter (use icalproperty_remove_parameter_by_kind)
  - icalproperty_string_to_enum (use icalproperty_kind_and_string_to_enum)
- Signature changed for functions:
  - Parse_MIME_FromFileName
  - icalgauge *icalgauge_new_from_sql
  - const char *icallangbind_property_eval_string
  - const char *icallangbind_property_eval_string_r
  - void set_zone_directory
  - icalcalendar *icalcalendar_new
  - int icalrecur_expand_recurrence

## [2.0.0] - 2015-12-28

- WARNING: Version 2 IS NOT Binary Compatible with Older Versions
- Version 2 is Source Compatible with Older Versions
- Lots of source code scrubbing
- [New] RSCALE support (requires libicu from <https://icu.unicode.org>)
- [New] CalDAV attachment support (draft-ietf-calext-caldav-attachments)
- [New] Resurrect the Berkeley DB storage support
- [Bug] issue83: Incorrect recurrence generation for weekly pattern
- Handle RRULEs better
- Handle threading better

## [1.0.1] - 2014-10-11

- [Bug] issue74: Do not escape double quote character
- [Bug] issue80,issue92: fix crashes using `icaltimezone_load_builtin_timezone()` recursively
- [Bug] Fix `icalcomponent_foreach_recurrence()` and large durations between recurrences (e.g. FREQ=YEARLY)
- [Bug] Properly handle UTCOFFSETs of the form +/-00mmss
- [Bug] Properly skip bogus dates (e.g. 2/30, 4/31) in RRULE:FREQ=MONTHLY
- [Bug] Properly handle RRULE:FREQ=MONTHLY;BYDAY;BYMONTHDAY when DTSTART isn't on BYDAY
- [Bug] Fix RRULE:FREQ=YEARLY;BYDAY;BYWEEKNO - MUST use ISO weeks

<!-- markdownlint-disable MD052 -->

- [Bug] Properly skip bogus dates (e.g. 2/29) in RRULE:FREQ=YEARLY[;BYMONTH][;BYMONTHDAY]

- [New] Update tzdata to version 2014g
- [New] Support added for schedule params: agent, status, force-send
- [New] Added a UID to the VFREEBUSY component
- [New] Allow dates > 2038 if sizeof(time_t) > 4
- [New] Add properties from draft-ietf-tzdist-service
- [New] Add support for RRULE:FREQ=YEARLY;BYDAY;BYYEARDAY
- [New] Fixed RRULE:FREQ=YEARLY;BYYEARDAY for negative days

- [Build] Autotools build system is removed
- [Build] CMake version 2.8.9 (or higher) is required (was CMake version 2.4.0)
- [Build] Add new -DSHARED_ONLY and -DSTATIC_ONLY CMake options
- [Build] Remove -DSTATIC_LIBRARY CMake option
- [Build] MSYS2 builds (fixed instructions)
- [Build/Doc] Now can build api documentation with make docs

- [Quality] More regression tests added, in particular for recurrence
- [Quality] Almost all compile warnings silenced
- [Quality] A bunch of Coverity Scan warnings silenced

## [1.0.0] - 2014-06-28

- Reborn
