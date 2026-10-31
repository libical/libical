/*======================================================================
 *
 * SPDX-FileCopyrightText: 2022 Contributors to the libical project <git@github.com:libical/libical>
 * SPDX-License-Identifier: LGPL-2.1-only OR MPL-2.0
 *
 * Based on the original code by vtronco in
 * https://github.com/libical/libical/pull/627
 * ======================================================================*/

#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#if defined(NDEBUG)
#undef NDEBUG
#endif

#include <future>
#include <fstream>
#include <sstream>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "vcc.h"
#include "vobject.h"

int main()
{
    std::string content;
    {
        std::ifstream myfile(TEST_DATADIR "/test.vcf");
        std::stringstream ss;
        ss << myfile.rdbuf();
        content = ss.str();
    }

    using vcardptr = std::unique_ptr<VObject, decltype(&deleteVObject)>;
    std::vector<std::future<vcardptr>> results;
    for (int i = 0; i < 100; ++i) {
        const std::string &src = content;
        results.push_back(std::async(std::launch::async, [=] {
            // comment these 2 lines to crash
            static std::mutex mut;
            std::unique_lock<std::mutex> _{mut};

            vcardptr ptr(Parse_MIME((char *)src.c_str(), src.size()), deleteVObject);
            return ptr;
        }));
    }

    for (auto &f : results) {
        f.get();
    }

    return 0;
}
