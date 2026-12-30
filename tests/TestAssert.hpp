/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */

#ifndef ESTAGIBROWSER_TESTS_TESTASSERT_HPP
#define ESTAGIBROWSER_TESTS_TESTASSERT_HPP

#include <cstdlib>
#include <iostream>

#define TEST_CHECK(cond)                                                       \
    do {                                                                       \
        if (!(cond)) {                                                         \
            std::cerr << "TEST_CHECK FAILED at " << __FILE__ << ":" << __LINE__ \
                      << ": " << #cond << std::endl;                           \
            std::abort();                                                      \
        }                                                                      \
    } while (0)

#endif // ESTAGIBROWSER_TESTS_TESTASSERT_HPP
