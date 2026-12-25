// SPDX-License-Identifier: GPL-3.0-or-later

#include "precompiled.h"

#include "EditorJobs.h"

std::string idEditorJobs::ProgressOf( std::string_view line ) {
	constexpr size_t LONGEST = 100;

	return line.starts_with( '{' ) ? std::string()
								   : std::string( line.substr( 0, LONGEST ) );
}
