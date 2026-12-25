// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <set>
#include <string>

#include "../toolkit/KitLists.h"
#include "EditorLevel.h"

/*
==============================================================================

    The outliner

    All entities below their classes, with a search in names and classes.
    Brushes of the world are not in it: nobody looks for number 2311.

==============================================================================
*/

class idEditorOutliner {
public:
	// Returns what the user wants to be selected instead, and whether to look
	// at it
	struct choice_t {
		std::vector<editorItem_t> items;
		bool                      isAimed = false;
	};
	std::optional<choice_t> Describe( idKit &ui, const idEditorLevel &level,
		const idEditorSelection &selection );

private:
	struct row_t {
		std::string  text;
		std::string  value; // how many there are of a class
		editorItem_t item;  // of an entity
		int          first = 0;
		int          num = 0; // rows below a class
	};

	struct entity_t {
		std::string  name;
		std::string  className;
		editorItem_t item;

		bool operator==( const entity_t & ) const = default;
	};

	std::vector<entity_t> entities; // of the level, in its order
	std::string           search;
	std::string           searched;
	int                   level = -1; // revisions
	int                   selected = -1;
	std::vector<row_t>    rows;
	idKitOutline          outline;
	std::set<std::string> open;       // classes, when nothing is searched
	int                   anchor = 0; // of a range

	bool ReadEntities( const idEditorLevel &from );
	void MakeRows();
	int FindRow( const idEditorSelection &selection );
	choice_t Choose(
		const kitListEvent_t &event, const idEditorSelection &selection );
};
