// SPDX-License-Identifier: GPL-3.0-or-later

#include "KitTree.h"

#include <array>
#include <cstring>
#include <format>
#include <iterator>
#include <utility>

constexpr size_t BLOCK_SIZE = 64 * 1024;
constexpr size_t MIN_SLOTS = 1024;

const char *KitRole_Name( kitRole_t role ) {
	static constexpr std::array NAMES = {
		"window",
		"group",
		"label",
		"heading",
		"image",
		"separator",
		"button",
		"toggle",
		"checkbox",
		"number",
		"text-field",
		"dropdown",
		"swatch",
		"menu-bar",
		"menu",
		"menu-item",
		"tooltip",
		"tab-list",
		"tab",
		"section",
		"list",
		"row",
		"scroll-area",
		"scroll-bar",
		"area",
		"splitter",
	};
	static_assert( NAMES.size() == static_cast<size_t>( kitRole_t::COUNT ) );

	return NAMES[static_cast<size_t>( role )];
}

/*
==============================================================================

    Nodes and their ids

==============================================================================
*/

static uint64_t Mix( uint64_t hash, uint64_t value ) {
	hash = ( hash ^ value ) * 0x9e3779b97f4a7c15;
	return hash ^ hash >> 32;
}

static uint64_t Hash( uint64_t seed, std::string_view text ) {
	uint64_t hash = Mix( seed, text.size() );

	while ( text.size() >= sizeof( uint64_t ) ) {
		uint64_t word;
		memcpy( &word, text.data(), sizeof( word ) );
		hash = Mix( hash, word );
		text.remove_prefix( sizeof( word ) );
	}
	if ( !text.empty() ) {
		uint64_t word = 0;
		memcpy( &word, text.data(), text.size() );
		hash = Mix( hash, word );
	}
	return hash;
}

void idKitTree::Clear() {
	nodes.clear();
	std::ranges::fill( slots, KIT_NO_NODE );
	caret = {};

	block = 0;
	used = 0;
	large.clear();
}

// the slot of an id, or the empty one where it belongs
size_t idKitTree::Slot( kitId_t id ) const {
	const size_t mask = slots.size() - 1;
	size_t       slot = id & mask;

	while ( slots[slot] != KIT_NO_NODE && nodes[slots[slot]].id != id ) {
		slot = ( slot + 1 ) & mask;
	}
	return slot;
}

void idKitTree::Grow() {
	slots.assign( std::max( MIN_SLOTS, slots.size() * 2 ), KIT_NO_NODE );

	for ( int i = 0; i < Num(); i++ ) {
		slots[Slot( nodes[i].id )] = i;
	}
}

int idKitTree::Add( int parent, kitRole_t role, std::string_view key ) {
	const int index = Num();
	if ( nodes.size() * 2 >= slots.size() ) {
		Grow();
	}

	// an area stays itself when the areas around it change
	const bool    isAlone = parent == KIT_NO_NODE || role == kitRole_t::AREA;
	const kitId_t parentId = isAlone ? KIT_NO_ID : nodes[parent].id;
	kitId_t id = Hash( Mix( parentId, static_cast<uint64_t>( role ) ), key );

	// the second and third of the same get the next numbers
	size_t slot = Slot( id );
	while ( id == KIT_NO_ID || slots[slot] != KIT_NO_NODE ) {
		id = Mix( id, 1 );
		slot = Slot( id );
	}
	slots[slot] = index;

	kitNode_t &node = nodes.emplace_back();
	node.id = id;
	node.role = role;
	node.parent = parent;

	if ( parent != KIT_NO_NODE ) {
		kitNode_t &owner = nodes[parent];
		node.layer = owner.layer;

		if ( owner.lastChild == KIT_NO_NODE ) {
			owner.firstChild = index;
		} else {
			nodes[owner.lastChild].next = index;
		}
		owner.lastChild = index;
	}
	return index;
}

std::string_view idKitTree::Keep( std::string_view text ) {
	if ( text.empty() ) {
		return {};
	}

	char *copy;
	if ( text.size() > BLOCK_SIZE ) {
		copy =
			large.emplace_back( std::make_unique<char[]>( text.size() ) ).get();
	} else {
		if ( used + text.size() > BLOCK_SIZE ) {
			block++;
			used = 0;
		}
		if ( block == blocks.size() ) {
			blocks.push_back( std::make_unique<char[]>( BLOCK_SIZE ) );
		}
		copy = blocks[block].get() + used;
		used += text.size();
	}

	memcpy( copy, text.data(), text.size() );
	return { copy, text.size() };
}

/*
==============================================================================

    Looking for one

==============================================================================
*/

int idKitTree::Find( kitId_t id ) const {
	if ( id == KIT_NO_ID || slots.empty() ) {
		return KIT_NO_NODE;
	}
	return slots[Slot( id )];
}

bool idKitTree::IsInside( int node, int ancestor ) const {
	while ( node > ancestor ) {
		node = nodes[node].parent;
	}
	return node == ancestor;
}

static std::string_view Trim( std::string_view text ) {
	while ( text.starts_with( ' ' ) ) {
		text.remove_prefix( 1 );
	}
	while ( text.ends_with( ' ' ) ) {
		text.remove_suffix( 1 );
	}
	return text;
}

// One step of a path, "number:X" or "X". A label may have a colon in it.
// What only stands beside a widget or around it has no name without a role
static bool Matches(
	const kitNode_t &node, std::string_view step, bool isLast ) {
	if ( node.label == step ) {
		return node.role != kitRole_t::LABEL
			&& !( isLast && node.role == kitRole_t::GROUP );
	}

	const std::string_view role = KitRole_Name( node.role );
	return step.size() > role.size() && step.starts_with( role )
		&& step[role.size()] == ':'
		&& node.label == step.substr( role.size() + 1 );
}

int idKitTree::Find( std::string_view path ) const {
	std::vector<std::string_view> steps;
	while ( true ) {
		const size_t end = path.find( " > " );
		steps.push_back( Trim( path.substr( 0, end ) ) );
		if ( end == std::string_view::npos ) {
			break;
		}
		path.remove_prefix( end + 3 );
	}

	int best = KIT_NO_NODE;
	for ( int i = 0; i < Num(); i++ ) {
		if ( !Matches( nodes[i], steps.back(), true ) ) {
			continue;
		}

		// the other steps, from the last to the first, on the way up
		size_t left = steps.size() - 1;
		for ( int up = nodes[i].parent; up != KIT_NO_NODE && left > 0;
			up = nodes[up].parent ) {
			if ( Matches( nodes[up], steps[left - 1], false ) ) {
				left--;
			}
		}

		if ( left == 0
			&& ( best == KIT_NO_NODE || nodes[i].layer > nodes[best].layer ) ) {
			best = i;
		}
	}
	return best;
}

/*
==============================================================================

    JSON

==============================================================================
*/

static void AppendJson( std::string &json, std::string_view text ) {
	json += '"';
	for ( const char c : text ) {
		if ( c == '"' || c == '\\' ) {
			json += '\\';
			json += c;
		} else if ( static_cast<unsigned char>( c ) < 0x20 ) {
			std::format_to( std::back_inserter( json ), "\\u{:04x}",
				static_cast<unsigned>( c ) );
		} else {
			json += c;
		}
	}
	json += '"';
}

static void AppendState( std::string &json, const kitNode_t &node ) {
	static constexpr std::pair<uint32_t, const char *> STATES[] = {
		{ KIT_DISABLED, "disabled" },
		{ KIT_CHECKED, "checked" },
		{ KIT_SELECTED, "selected" },
		{ KIT_EXPANDED, "expanded" },
		{ KIT_FOCUSED, "focused" },
	};

	const char *separator = ",\"state\":[";
	for ( const auto &[flag, name] : STATES ) {
		if ( node.Has( flag ) ) {
			json += separator;
			AppendJson( json, name );
			separator = ",";
		}
	}
	if ( *separator == ',' && separator[1] == '\0' ) {
		json += ']';
	}
}

std::string idKitTree::ToJson() const {
	std::string json;

	const auto isMeant = [&]( const kitNode_t &node ) {
		return node.role != kitRole_t::GROUP || !node.label.empty();
	};

	const auto append = [&]( auto &self, int index, bool &first ) -> void {
		const kitNode_t &node = nodes[index];
		const bool       meant = isMeant( node );
		bool             firstChild = true;

		if ( meant ) {
			json += first ? "{" : ",{";
			first = false;

			json += "\"role\":";
			AppendJson( json, KitRole_Name( node.role ) );
			json += ",\"label\":";
			AppendJson( json, node.label );
			if ( !node.value.empty() ) {
				json += ",\"value\":";
				AppendJson( json, node.value );
			}
			if ( !node.tip.empty() ) {
				json += ",\"tip\":";
				AppendJson( json, node.tip );
			}
			std::format_to( std::back_inserter( json ),
				",\"rect\":[{},{},{},{}]", node.rect.x, node.rect.y,
				node.rect.w, node.rect.h );
			AppendState( json, node );

			if ( node.firstChild != KIT_NO_NODE ) {
				json += ",\"children\":[";
			}
		}

		for ( int child = node.firstChild; child != KIT_NO_NODE;
			child = nodes[child].next ) {
			self( self, child, meant ? firstChild : first );
		}

		if ( meant ) {
			json += node.firstChild != KIT_NO_NODE ? "]}" : "}";
		}
	};

	if ( !nodes.empty() ) {
		bool first = true;
		append( append, 0, first );
	}
	return json;
}
