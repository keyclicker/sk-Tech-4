// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <functional>

#include "../edit/EditSession.h"
#include "EditorLevel.h"

/*
==============================================================================

    Surfaces, as an operation on them is told

    The faces that are selected, or all of the brushes and patches that are, by
    themselves or with their entity.

==============================================================================
*/

// Operations as one step, by its name in the history
using editorDo_t =
	std::function<void( std::string step, std::vector<editCall_t> calls )>;

struct editorSurfaces_t {
	enum kind_t {
		ALL,
		SIDES, // of brushes
		PATCHES
	};
	struct brush_t {
		std::string      entity; // its address
		int              primitive;
		bool             isPatch;
		std::vector<int> sides; // none are all of them
	};

	std::string          map;
	std::vector<brush_t> brushes;

	bool IsEmpty() const { return brushes.empty(); }
	bool Has( kind_t kind ) const;
	std::string Name() const; // `a face`, `3 surfaces`

	std::vector<editCall_t> Calls( std::string_view operation,
		const idJson &parms, kind_t kind = ALL ) const;
};

editorSurfaces_t EditorSurfaces(
	const idEditorLevel &level, const idEditorSelection &selection );
