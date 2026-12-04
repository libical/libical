/*======================================================================
 FILE: vcardparameter_p.h

 SPDX-FileCopyrightText: 2022, Fastmail Pty. Ltd. (https://fastmail.com)
 SPDX-License-Identifier: LGPL-2.1-only OR MPL-2.0
 ======================================================================*/

/*************************************************************************
 * WARNING: USE AT YOUR OWN RISK                                         *
 * These are library internal-only functions.                            *
 * Be warned that these functions can change at any time without notice. *
 *************************************************************************/

#ifndef VCARDPARAMETER_P_H
#define VCARDPARAMETER_P_H

#include "vcardparameter.h"

/* Internal: same work as vcardparameter_set_value_from_string(), but
   returns false when an INTEGER value is not accepted. Not exported. */
LIBICAL_VCARD_NO_EXPORT bool vcardparameter_set_value_from_string_ok(vcardparameter *param,
                                                                     const char *val);

#endif /* VCARDPARAMETER_P_H */
