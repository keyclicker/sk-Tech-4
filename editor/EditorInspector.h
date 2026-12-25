// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <functional>
#include <map>
#include <string>

#include "../edit/EditSession.h"
#include "../toolkit/KitWidgets.h"
#include "EditorLevel.h"
#include "EditorPatch.h"
#include "EditorTexture.h"
#include "EditorTool.h"

/*
==============================================================================

    The inspector

    The keys of what is selected: first those that the entity has, then those
    that its class knows, with help and the value that counts until somebody
    sets one. With several entities a change is for all of them.

==============================================================================
*/

class idEditorInspector {
public:
	idEditorInspector( idEditSession &session, editorDo_t change )
		: session( session ), change( std::move( change ) ) {}

	// The value that the asset browser has for a key of a type, as class.show
	// tells it. Nothing if what is chosen there doesn't fit
	using offer_t = std::function<std::optional<std::string>(
		const std::string &key, const std::string &type )>;

	// Returns an entity to select, if one was pressed that this one names
	std::optional<editorItem_t> Describe( idKit &ui, const idEditorLevel &level,
		const idEditorSelection &selection, idEditorTexture &texture,
		idEditorPatch &patch, const offer_t &offerOf );

	// Classes may be others now
	void ForgetClasses() { classes.clear(); }

private:
	// as class.show tells it, all text is UTF-8 here
	struct classKey_t {
		std::string key;
		std::string type;
		std::string help;
		std::string value;
		std::string from;
	};
	struct class_t {
		std::string             usage;
		std::vector<classKey_t> keys;
	};

	struct field_t {
		classKey_t  known;
		std::string value;
		bool        isMixed = false; // not the same in all of them
	};
	struct link_t {
		std::string  text;
		editorItem_t item;
	};

	idEditSession                 &session;
	editorDo_t                     change;
	std::map<std::string, class_t> classes;

	// what is shown
	const idEditorLevel     *shown = nullptr;
	int                      levelRevision = -1;
	int                      selectionRevision = -1;
	std::string              title;
	std::string              className; // empty if they have several
	std::string              usage;
	std::vector<std::string> entities; // addresses
	std::vector<field_t>     own;
	std::vector<field_t>     inherited;
	std::vector<link_t>      links;
	std::string              brushes; // about those of the world, or faces
	std::vector<std::string> materials;

	// where it is and how large, numbers to type
	editorSubject_t subject;
	double          position[3] = {};
	double          size[3] = {};

	std::string newKey;
	std::string newValue;

	const class_t &Class( const std::string &name );
	void Read( const idEditorLevel &level, const idEditorSelection &selection );
	void ReadEntities( const idEditMap &map, const std::vector<int> &ids );
	void ReadBrushes( const idEditMap &map, const std::vector<int> &indexes );
	void ReadFaces(
		const idEditorLevel &level, const idEditorSelection &selection );
	void ReadLinks( const idEditMap &map, int entity );

	void SetKey( const std::string &key, const std::string &value );
	void RemoveKey( const std::string &key );
	void DescribeField(
		idKit &ui, field_t &field, bool isOwn, const offer_t &offerOf );
	void DescribeNewKey( idKit &ui );
	void DescribePlace( idKit &ui );
	std::optional<editorItem_t> DescribeLinks( idKit &ui );
};
