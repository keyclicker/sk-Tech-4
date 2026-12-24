// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <string>
#include <vector>

#include "../edit/EditOperation.h"

// The help about nothing, a noun, or a noun and a verb
std::string HelpText(
	const idEditOperationTable &table, const std::vector<std::string> &words );
