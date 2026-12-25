// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

/*
==============================================================================

    What every source of edit/ and cli/ includes first.

    idlib turns names of the C library into macros, `snprintf` and others.
    These headers of the standard library use them, so they come before it.

==============================================================================
*/

#include <charconv>
#include <chrono>
#include <cmath>
#include <deque>
#include <expected>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <iostream>
#include <iterator>
#include <optional>
#include <random>
#include <sstream>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "../idlib/precompiled.h"
