// SPDX-License-Identifier: GPL-3.0-or-later

#include <algorithm>
#include <map>

#include "precompiled.h"

#include "EditMap.h"
#include "EditReferences.h"

/*
==============================================================================

    Parts that a change left alone

==============================================================================
*/

class idEditMapUnchanged final : public idEditMapCache {
public:
	idEditMapUnchanged(
		const std::vector<mapEntity_t> &entities, const editHunks_t &hunks );

	// Which of the old entities starts at an offset of the new text, or -1.
	// It is the same one as long as its first brace is
	int OldIndexAt( size_t offset ) const;

	const mapEntity_t *EntityAt( size_t offset ) override {
		return At( keptEntities, nextEntity, offset );
	}
	const mapPrimitive_t *PrimitiveAt( size_t offset ) override {
		return At( keptPrimitives, nextPrimitive, offset );
	}

private:
	// a part, and where it is in the new text
	template<class type>
	struct kept_t {
		size_t      begin;
		const type *part;
	};

	std::vector<std::pair<size_t, int>> starts; // and the old index
	std::vector<kept_t<mapEntity_t>>    keptEntities;
	std::vector<kept_t<mapPrimitive_t>> keptPrimitives; // of the others
	size_t                              nextEntity = 0;
	size_t                              nextPrimitive = 0;

	template<class type>
	static const type *At(
		const std::vector<kept_t<type>> &kept, size_t &next, size_t offset ) {
		while ( next < kept.size() && kept[next].begin < offset ) {
			next++;
		}
		return next < kept.size() && kept[next].begin == offset
			? kept[next].part
			: nullptr;
	}
};

idEditMapUnchanged::idEditMapUnchanged(
	const std::vector<mapEntity_t> &entities, const editHunks_t &hunks ) {
	size_t next = 0;     // the first hunk that is not before what we look at
	size_t inserted = 0; // by the hunks before it
	size_t removed = 0;

	const auto skipHunksBefore = [&]( size_t offset ) {
		while ( next < hunks.size() && hunks[next].End() <= offset ) {
			inserted += hunks[next].inserted.size();
			removed += hunks[next].removed.size();
			next++;
		}
	};
	const auto isUnchanged = [&]( size_t end ) {
		return next == hunks.size() || hunks[next].offset >= end;
	};

	for ( const mapEntity_t &entity : entities ) {
		const size_t begin = entity.range.begin;

		skipHunksBefore( begin );
		if ( isUnchanged( begin + 1 ) ) {
			starts.emplace_back( begin + inserted - removed,
				static_cast<int>( &entity - entities.data() ) );
		}
		if ( isUnchanged( entity.range.end ) ) {
			keptEntities.push_back( { begin + inserted - removed, &entity } );
			continue;
		}

		for ( const mapPrimitive_t &primitive : entity.primitives ) {
			skipHunksBefore( begin + primitive.range.begin );
			if ( isUnchanged( begin + primitive.range.end ) ) {
				keptPrimitives.push_back(
					{ begin + primitive.range.begin + inserted - removed,
						&primitive } );
			}
		}
	}
}

int idEditMapUnchanged::OldIndexAt( size_t offset ) const {
	const auto start = std::ranges::lower_bound(
		starts, offset, {}, &std::pair<size_t, int>::first );
	return start != starts.end() && start->first == offset ? start->second : -1;
}

/*
==============================================================================

    Reading

==============================================================================
*/

editResult_t<void> idEditMap::Parse( const editHunks_t &hunks ) {
	float                    newVersion;
	std::vector<mapEntity_t> newEntities;

	newEntities.reserve( entities.size() + 1 );

	idEditMapUnchanged unchanged( entities, hunks );
	idEditMapParser    parser( Bytes(), hunks.empty() ? nullptr : &unchanged );

	if ( !parser.ParseMap( newVersion, newEntities ) ) {
		return ErrorAt(
			parser.ErrorOffset(), EDIT_INVALID_FILE, parser.Error() );
	}

	editIds_t newIds;
	for ( const mapEntity_t &entity : newEntities ) {
		const int old = unchanged.OldIndexAt( entity.range.begin );
		newIds.push_back( old != -1 ? ids[old] : nextId++ );
	}

	version = newVersion;
	entities = std::move( newEntities );
	ids = std::move( newIds );
	return {};
}

editResult_t<std::unique_ptr<idEditMap>> idEditMap::Load(
	const std::string &path ) {
	editResult_t<idEditText> text = idEditText::Load( path );
	if ( !text ) {
		return std::unexpected( std::move( text.error() ) );
	}

	auto map = std::make_unique<idEditMap>();
	map->name = path;
	map->text = std::move( *text );

	if ( editResult_t<void> parsed = map->Parse( {} ); !parsed ) {
		return std::unexpected( std::move( parsed.error() ) );
	}
	return map;
}

editResult_t<std::unique_ptr<idEditMap>> idEditMap::FromBytes(
	std::string bytes, const std::string &name ) {
	auto map = std::make_unique<idEditMap>();
	map->name = name;
	map->text = idEditText( std::move( bytes ) );

	if ( editResult_t<void> parsed = map->Parse( {} ); !parsed ) {
		return std::unexpected( std::move( parsed.error() ) );
	}
	return map;
}

std::unique_ptr<idEditMap> idEditMap::New() {
	return std::move( *FromBytes( "Version 2\n"
								  "// entity 0\n"
								  "{\n"
								  "\"classname\" \"worldspawn\"\n"
								  "}\n" ) );
}

mapPrimitiveBody_t idEditMap::Body( std::string_view primitiveText ) const {
	mapPrimitive_t     primitive;
	mapPrimitiveBody_t body;

	[[maybe_unused]] const bool parsed =
		idEditMapParser( primitiveText ).ParsePrimitive( primitive, body );
	assert( parsed );
	return body;
}

/*
==============================================================================

    Looking

==============================================================================
*/

/*
================
Trimmed

What idStr::StripTrailingWhitespace leaves
================
*/
static std::string_view Trimmed( std::string_view value ) {
	while ( !value.empty() && value.back() <= ' ' ) {
		value.remove_suffix( 1 );
	}
	return value;
}

std::string_view idEditMap::In( int entity, const mapRange_t &range ) const {
	return Bytes().substr(
		entities[entity].range.begin + range.begin, range.Length() );
}

editResult_t<void> idEditMap::CheckEntity( int entity ) const {
	if ( entity < 0 || entity >= NumEntities() ) {
		return EditFail( EDIT_NOT_FOUND,
			"there is no entity " + std::to_string( entity ), name );
	}
	return {};
}

editResult_t<void> idEditMap::CheckPrimitive(
	int entity, int primitive ) const {
	if ( editResult_t<void> found = CheckEntity( entity ); !found ) {
		return found;
	}
	if ( primitive < 0 || primitive >= NumPrimitives( entity ) ) {
		return EditFail( EDIT_NOT_FOUND,
			"entity " + std::to_string( entity ) + " has no primitive "
				+ std::to_string( primitive ),
			name );
	}
	return {};
}

int idEditMap::NumPrimitives( int entity ) const {
	return CheckEntity( entity )
		? static_cast<int>( entities[entity].primitives.size() )
		: 0;
}

bool idEditMap::IsPatch( int entity, int primitive ) const {
	return CheckPrimitive( entity, primitive )
		&& entities[entity].primitives[primitive].type >= MAP_PATCH_DEF2;
}

const mapKey_t *idEditMap::FindKey( int entity, std::string_view key ) const {
	if ( entity < 0 || entity >= NumEntities() ) {
		return nullptr;
	}

	const std::vector<mapKey_t> &keys = entities[entity].keys;
	const auto                   last =
		std::find_if( keys.rbegin(), keys.rend(), [&]( const mapKey_t &known ) {
			return EditText_Equal(
				Trimmed( EditText_Unquoted( In( entity, known.key ) ) ), key );
		} );
	return last != keys.rend() ? &*last : nullptr;
}

std::string_view idEditMap::Value( int entity, std::string_view key ) const {
	const mapKey_t *found = FindKey( entity, key );
	return found ? Trimmed( EditText_Unquoted( In( entity, found->value ) ) )
				 : std::string_view();
}

bool idEditMap::HasKey( int entity, std::string_view key ) const {
	return FindKey( entity, key ) != nullptr;
}

editKeys_t idEditMap::Keys( int entity ) const {
	editKeys_t keys;

	if ( CheckEntity( entity ) ) {
		for ( const mapKey_t &key : entities[entity].keys ) {
			keys.emplace_back(
				Trimmed( EditText_Unquoted( In( entity, key.key ) ) ),
				Trimmed( EditText_Unquoted( In( entity, key.value ) ) ) );
		}
	}
	return keys;
}

std::string_view idEditMap::ClassName( int entity ) const {
	return Value( entity, "classname" );
}

std::string_view idEditMap::NameOf( int entity ) const {
	return Value( entity, "name" );
}

std::vector<int> idEditMap::Find( std::string_view wanted ) const {
	std::vector<int> found;

	for ( int i = 0; i < NumEntities(); i++ ) {
		if ( HasKey( i, "name" ) && EditText_Equal( NameOf( i ), wanted ) ) {
			found.push_back( i );
		}
	}
	return found;
}

int idEditMap::IdOf( int entity ) const {
	return CheckEntity( entity ) ? ids[entity] : -1;
}

int idEditMap::IndexOf( int id ) const {
	const auto found = std::ranges::find( ids, id );
	return found != ids.end() ? static_cast<int>( found - ids.begin() ) : -1;
}

/*
================
ReadIndex

The number of #<number>, or -1
================
*/
static int ReadIndex( std::string_view address ) {
	int index = -1;

	if ( address.starts_with( '#' ) ) {
		const char *const end = address.data() + address.size();
		const auto result = std::from_chars( address.data() + 1, end, index );

		if ( result.ec != std::errc() || result.ptr != end ) {
			return -1;
		}
	}
	return index;
}

std::string idEditMap::Address( int entity ) const {
	const std::string_view known = NameOf( entity );

	// a name can look like a number, and then it is none
	if ( !known.empty() && ReadIndex( known ) == -1
		&& Find( known ).size() == 1 ) {
		return std::string( known );
	}
	return "#" + std::to_string( entity );
}

editResult_t<int> idEditMap::Resolve( std::string_view address ) const {
	if ( const int index = ReadIndex( address ); index != -1 ) {
		if ( editResult_t<void> found = CheckEntity( index ); !found ) {
			return std::unexpected( std::move( found.error() ) );
		}
		return index;
	}

	const std::vector<int> found =
		address.empty() ? std::vector<int>() : Find( address );
	if ( found.empty() ) {
		return EditFail( EDIT_NOT_FOUND,
			"there is no entity \"" + std::string( address ) + "\"", name );
	}
	if ( found.size() > 1 ) {
		std::string message = std::to_string( found.size() )
			+ " entities are called \"" + std::string( address ) + "\":";
		for ( const int entity : found ) {
			message += " #" + std::to_string( entity );
		}
		return EditFail( EDIT_AMBIGUOUS, std::move( message ), name );
	}
	return found.front();
}

idVec3 idEditMap::Origin( int entity ) const {
	const mapKey_t *key = FindKey( entity, "origin" );

	if ( !key || EditText_Equal( ClassName( entity ), "worldspawn" ) ) {
		return vec3_origin;
	}

	// as idMapEntity::Parse does it
	const std::string value( Value( entity, "origin" ) );
	double            x = 0.0, y = 0.0, z = 0.0;
	sscanf( value.c_str(), "%lf %lf %lf", &x, &y, &z );
	return idVec3( x, y, z );
}

std::string_view idEditMap::EntityText( int entity ) const {
	return CheckEntity( entity ) ? entities[entity].range.In( Bytes() )
								 : std::string_view();
}

std::string_view idEditMap::PrimitiveText( int entity, int primitive ) const {
	return CheckPrimitive( entity, primitive )
		? In( entity, entities[entity].primitives[primitive].range )
		: std::string_view();
}

editPlace_t idEditMap::PlaceOf( int entity, int primitive ) const {
	if ( !CheckEntity( entity ) ) {
		return { 0, 0 };
	}

	size_t offset = entities[entity].range.begin;
	if ( CheckPrimitive( entity, primitive ) ) {
		offset += entities[entity].primitives[primitive].range.begin;
	}
	return text.PlaceOf( offset );
}

std::pair<int, int> idEditMap::EntitiesIn( size_t begin, size_t end ) const {
	const auto first = std::ranges::partition_point( entities,
		[&]( const mapEntity_t &entity ) { return entity.range.end < begin; } );
	const auto last = std::ranges::partition_point(
		entities, [&]( const mapEntity_t &entity ) {
			return entity.range.begin <= end;
		} );

	return first < last
		? std::pair( static_cast<int>( first - entities.begin() ),
			  static_cast<int>( last - entities.begin() ) - 1 )
		: std::pair( 0, -1 );
}

std::string idEditMap::MaterialName( std::string_view token ) const {
	return ( version < 2.0f ? "textures/" : "" )
		+ std::string( EditText_Unquoted( token ) );
}

/*
================
KeysOf
================
*/
static editKeys_t KeysOf(
	std::string_view text, const std::vector<mapKey_t> &keys ) {
	editKeys_t values;

	for ( const mapKey_t &key : keys ) {
		values.emplace_back( EditText_Unquoted( key.key.In( text ) ),
			EditText_Unquoted( key.value.In( text ) ) );
	}
	return values;
}

editResult_t<editBrush_t> idEditMap::Brush( int entity, int primitive ) const {
	if ( editResult_t<void> found = CheckPrimitive( entity, primitive );
		!found ) {
		return std::unexpected( std::move( found.error() ) );
	}
	if ( IsPatch( entity, primitive ) ) {
		return EditFail( EDIT_INVALID_PARAMETER,
			"primitive " + std::to_string( primitive ) + " is a patch", name );
	}

	const std::string_view   brushText = PrimitiveText( entity, primitive );
	const mapPrimitiveBody_t body = Body( brushText );
	const idVec3             origin = Origin( entity );

	editBrush_t brush;
	brush.keys = KeysOf( brushText, body.keys );

	for ( const mapFace_t &face : body.faces ) {
		editSide_t &side = brush.sides.emplace_back();

		side.material = MaterialName( face.material.In( brushText ) );

		if ( body.HasPoints() ) {
			// these are in the world, as in idMapBrush::Parse
			idVec3 points[3];
			for ( int i = 0; i < 9; i++ ) {
				points[i / 3][i % 3] = face.place[i].value;
			}
			for ( idVec3 &point : points ) {
				point -= origin;
			}
			side.plane.FromPoints( points[0], points[1], points[2] );
		} else {
			for ( int i = 0; i < 4; i++ ) {
				side.plane[i] = face.place[i].value;
			}
		}

		if ( body.HasMatrix() ) {
			for ( int i = 0; i < 6; i++ ) {
				side.texture[i / 3][i % 3] = face.matrix[i].value;
			}
		} else {
			// what idMapBrush::ParseQ3 makes of it
			side.texture[0].Set( 0.03125f, 0.0f, 0.0f );
			side.texture[1].Set( 0.0f, 0.03125f, 0.0f );
		}
	}
	return brush;
}

editResult_t<editPatch_t> idEditMap::Patch( int entity, int primitive ) const {
	if ( editResult_t<void> found = CheckPrimitive( entity, primitive );
		!found ) {
		return std::unexpected( std::move( found.error() ) );
	}
	if ( !IsPatch( entity, primitive ) ) {
		return EditFail( EDIT_INVALID_PARAMETER,
			"primitive " + std::to_string( primitive ) + " is a brush", name );
	}

	const std::string_view   patchText = PrimitiveText( entity, primitive );
	const mapPrimitiveBody_t body = Body( patchText );
	const idVec3             origin = Origin( entity );

	editPatch_t patch;
	patch.material = MaterialName( body.material.In( patchText ) );
	patch.width = body.width;
	patch.height = body.height;
	patch.keys = KeysOf( patchText, body.keys );

	if ( body.type == MAP_PATCH_DEF3 ) {
		patch.horzSubdivisions = static_cast<int>( body.info[2].value );
		patch.vertSubdivisions = static_cast<int>( body.info[3].value );
	}
	for ( size_t i = 0; i < body.points.size(); i += 5 ) {
		const mapNumber_t *numbers = &body.points[i];

		patch.points.push_back(
			{ idVec3( numbers[0].value, numbers[1].value, numbers[2].value )
					- origin,
				idVec2( numbers[3].value, numbers[4].value ) } );
	}
	return patch;
}

/*
==============================================================================

    Pieces of text

==============================================================================
*/

std::string idEditMap::WithLineEnds( std::string_view lines ) const {
	std::string converted;

	for ( size_t i = 0; i < lines.size(); i++ ) {
		if ( lines[i] == '\n' ) {
			converted += text.LineEnd();
		} else if ( lines[i] != '\r' || i + 1 == lines.size()
			|| lines[i + 1] != '\n' ) {
			converted += lines[i];
		}
	}
	return converted;
}

editHunk_t idEditMap::Hunk(
	size_t begin, size_t end, std::string inserted ) const {
	return { begin, std::string( Bytes().substr( begin, end - begin ) ),
		std::move( inserted ) };
}

/*
================
IsBlank
================
*/
static bool IsBlank( std::string_view text ) {
	return text.find_first_not_of( " \t\r" ) == std::string_view::npos;
}

/*
================
LineStart, LineEnd

The end is after the \n, if there is one
================
*/
static size_t LineStart( std::string_view text, size_t offset ) {
	return offset == 0 ? 0 : text.rfind( '\n', offset - 1 ) + 1;
}

static size_t LineEnd( std::string_view text, size_t offset ) {
	const size_t end = text.find( '\n', offset );
	return end == std::string_view::npos ? text.size() : end + 1;
}

/*
================
idEditMap::InsertLinesAfter

New lines after the line of the offset. If there is more on that line than a
comment, it goes behind the new lines
================
*/
editHunk_t idEditMap::InsertLinesAfter(
	size_t offset, std::string lines ) const {
	const size_t           end = LineEnd( Bytes(), offset );
	const std::string_view rest = Bytes().substr( offset, end - offset );
	const size_t           begins = rest.find_first_not_of( " \t\r\n" );

	if ( rest.ends_with( '\n' )
		&& ( begins == std::string_view::npos
			|| rest.substr( begins ).starts_with( "//" ) ) ) {
		return Hunk( end, end, std::move( lines ) );
	}
	return Hunk( offset, offset, std::string( text.LineEnd() ) + lines );
}

/*
================
idEditMap::InsertLinesBefore

New lines before the line of the offset, or right before it if something else
is on the line
================
*/
editHunk_t idEditMap::InsertLinesBefore(
	size_t offset, std::string lines ) const {
	const size_t start = LineStart( Bytes(), offset );

	if ( IsBlank( Bytes().substr( start, offset - start ) ) ) {
		return Hunk( start, start, std::move( lines ) );
	}
	return Hunk( offset, offset, std::string( text.LineEnd() ) + lines );
}

/*
================
IsNumberComment

The comment that id's writer puts above an entity or a primitive
================
*/
static bool IsNumberComment( std::string_view line ) {
	const size_t start = line.find_first_not_of( " \t" );
	if ( start == std::string_view::npos ) {
		return false;
	}
	line.remove_prefix( start );

	for ( const std::string_view prefix : { "// entity ", "// primitive " } ) {
		if ( line.starts_with( prefix ) ) {
			const std::string_view number =
				Trimmed( line.substr( prefix.size() ) );
			return !number.empty()
				&& number.find_first_not_of( "0123456789" )
				== std::string_view::npos;
		}
	}
	return false;
}

/*
================
idEditMap::RemoveBlock

Remove an entity or a primitive with its lines and the comment with its
number. Other comments may be about more than that, they stay
================
*/
editHunk_t idEditMap::RemoveBlock( const mapRange_t &range ) const {
	size_t begin = range.begin;
	size_t end = range.end;

	const size_t start = LineStart( Bytes(), begin );
	const size_t stop = LineEnd( Bytes(), end );

	if ( IsBlank( Bytes().substr( start, begin - start ) )
		&& Bytes().substr( end, stop - end ).find_first_not_of( " \t\r\n" )
			== std::string_view::npos ) {
		begin = start;
		end = stop;

		const size_t above = begin == 0 ? 0 : LineStart( Bytes(), begin - 1 );
		if ( IsNumberComment( Bytes().substr( above, begin - above ) ) ) {
			begin = above;
		}
	}
	return Hunk( begin, end, {} );
}

std::string idEditMap::PrimitiveComment( int primitive ) const {
	return "// primitive " + std::to_string( primitive ) + "\n";
}

/*
==============================================================================

    Keys

==============================================================================
*/

/*
================
CheckToken

The format has no way to write a quote or a line end in a string
================
*/
static editResult_t<void> CheckToken(
	std::string_view token, const char *what ) {
	if ( token.find_first_of( std::string_view( "\"\n\r\0", 4 ) )
		!= std::string_view::npos ) {
		return EditFail( EDIT_INVALID_PARAMETER,
			std::string( what ) + " can't have quotes or line ends in it" );
	}
	return {};
}

static editResult_t<void> CheckKey( std::string_view key ) {
	if ( key.empty() || Trimmed( key ) != key ) {
		return EditFail( EDIT_INVALID_PARAMETER,
			"a key can't be empty or end with a space" );
	}
	return CheckToken( key, "a key" );
}

editHunk_t idEditMap::SetTokenHunk(
	int entity, const mapRange_t &token, std::string_view value ) const {
	const size_t begin = entities[entity].range.begin;

	// a value that is the same as before keeps its spaces
	if ( Trimmed( EditText_Unquoted( In( entity, token ) ) ) == value ) {
		return Hunk( begin + token.begin, begin + token.begin, {} );
	}
	return Hunk( begin + token.begin, begin + token.end,
		"\"" + std::string( value ) + "\"" );
}

/*
================
idEditMap::AddKeyHunk

A new key comes after the last one before the primitives: idMapFile applies an
origin only to primitives that follow it
================
*/
editHunk_t idEditMap::AddKeyHunk(
	int entity, std::string_view key, std::string_view value ) const {
	const mapEntity_t &where = entities[entity];
	const size_t       begin = where.range.begin;
	const size_t       firstPrimitive = where.primitives.empty()
			  ? where.range.Length()
			  : where.primitives.front().range.begin;

	size_t           after = begin + 1; // the brace
	std::string_view indent;

	for ( const mapKey_t &known : where.keys ) {
		if ( known.key.begin > firstPrimitive ) {
			break;
		}
		after = begin + known.value.end;

		// aligned like its neighbour
		const size_t           at = begin + known.key.begin;
		const size_t           start = LineStart( Bytes(), at );
		const std::string_view before = Bytes().substr( start, at - start );
		indent = IsBlank( before ) ? before : std::string_view();
	}

	std::string line;
	EditText_AppendKey( line, key, value, indent );
	return InsertLinesAfter( after, WithLineEnds( line ) );
}

editResult_t<void> idEditMap::SetKey(
	int entity, std::string_view key, std::string_view value ) {
	for ( const editResult_t<void> &checked : { CheckEntity( entity ),
			  CheckKey( key ), CheckToken( value, "a value" ) } ) {
		if ( !checked ) {
			return checked;
		}
	}

	editHunks_t hunks;
	SetKeyHunk( entity, key, value, hunks );
	return Change( std::move( hunks ) );
}

void idEditMap::SetKeyHunk( int entity, std::string_view key,
	std::string_view value, editHunks_t &hunks ) const {
	const mapKey_t *known = FindKey( entity, key );

	hunks.push_back( known ? SetTokenHunk( entity, known->value, value )
						   : AddKeyHunk( entity, key, value ) );
}

void idEditMap::RemoveKeyHunks(
	int entity, std::string_view key, editHunks_t &hunks ) const {
	const size_t begin = entities[entity].range.begin;

	for ( const mapKey_t &known : entities[entity].keys ) {
		if ( !EditText_Equal(
				 Trimmed( EditText_Unquoted( In( entity, known.key ) ) ),
				 key ) ) {
			continue;
		}

		size_t       from = begin + known.key.begin;
		size_t       to = begin + known.value.end;
		const size_t start = LineStart( Bytes(), from );
		const size_t end = LineEnd( Bytes(), to );

		if ( IsBlank( Bytes().substr( start, from - start ) )
			&& Bytes().substr( to, end - to ).find_first_not_of( " \t\r\n" )
				== std::string_view::npos ) {
			from = start;
			to = end;
		}
		hunks.push_back( Hunk( from, to, {} ) );
	}
}

editResult_t<void> idEditMap::RemoveKey( int entity, std::string_view key ) {
	if ( editResult_t<void> found = CheckEntity( entity ); !found ) {
		return found;
	}
	if ( !HasKey( entity, key ) ) {
		return EditFail( EDIT_NOT_FOUND,
			"the entity has no key \"" + std::string( key ) + "\"", name );
	}

	editHunks_t hunks;
	RemoveKeyHunks( entity, key, hunks );
	return Change( std::move( hunks ) );
}

editResult_t<void> idEditMap::RenameKey(
	int entity, std::string_view from, std::string_view to ) {
	for ( const editResult_t<void> &checked :
		{ CheckEntity( entity ), CheckKey( to ) } ) {
		if ( !checked ) {
			return checked;
		}
	}
	if ( !EditText_Equal( from, to ) && HasKey( entity, to ) ) {
		return EditFail( EDIT_ALREADY_EXISTS,
			"the entity has a key \"" + std::string( to ) + "\" already",
			name );
	}

	editHunks_t hunks;
	for ( const mapKey_t &known : entities[entity].keys ) {
		if ( EditText_Equal(
				 Trimmed( EditText_Unquoted( In( entity, known.key ) ) ),
				 from ) ) {
			hunks.push_back( SetTokenHunk( entity, known.key, to ) );
		}
	}
	if ( hunks.empty() ) {
		return EditFail( EDIT_NOT_FOUND,
			"the entity has no key \"" + std::string( from ) + "\"", name );
	}
	return Change( std::move( hunks ) );
}

/*
==============================================================================

    Entities

==============================================================================
*/

/*
================
Lower
================
*/
static std::string Lower( std::string_view text ) {
	std::string lower( text );

	for ( char &c : lower ) {
		if ( c >= 'A' && c <= 'Z' ) {
			c += 'a' - 'A';
		}
	}
	return lower;
}

/*
================
SortedIndexes

Without doubles
================
*/
static std::vector<int> SortedIndexes( std::span<const int> which ) {
	std::vector<int> sorted( which.begin(), which.end() );

	std::ranges::sort( sorted );
	sorted.erase( std::ranges::unique( sorted ).begin(), sorted.end() );
	return sorted;
}

/*
================
idEditMap::FreeName

Map_GetUniqueEntityID of id's editor: one more than the highest number
================
*/
std::string idEditMap::FreeName( std::string_view className ) const {
	const std::string prefix = std::string( className ) + "_";
	int               highest = 0;

	for ( int i = 0; i < NumEntities(); i++ ) {
		const std::string_view known = NameOf( i );

		if ( EditText_Equal( known.substr( 0, prefix.size() ), prefix ) ) {
			const std::string number( known.substr( prefix.size() ) );
			highest = std::max( highest,
				static_cast<int>(
					std::clamp( atol( number.c_str() ), 0l, 999999999l ) ) );
		}
	}
	return prefix + std::to_string( highest + 1 );
}

editResult_t<int> idEditMap::CreateEntity(
	std::string_view className, const editKeys_t &keys ) {
	editResult_t<void> checked = CheckToken( className, "a class" );
	if ( checked && className.empty() ) {
		checked = EditFail( EDIT_INVALID_PARAMETER, "a class needs a name" );
	}
	for ( const auto &[key, value] : keys ) {
		if ( checked ) {
			checked = CheckKey( key );
		}
		if ( checked ) {
			checked = CheckToken( value, "a value" );
		}
	}
	if ( !checked ) {
		return std::unexpected( std::move( checked.error() ) );
	}

	const auto        named = std::ranges::find_if( keys,
			   []( const auto &key ) { return EditText_Equal( key.first, "name" ); } );
	const std::string entityName =
		named != keys.end() ? named->second : FreeName( className );
	if ( !Find( entityName ).empty() ) {
		return EditFail( EDIT_ALREADY_EXISTS,
			"there is an entity \"" + entityName + "\" already", name );
	}

	const int   index = NumEntities();
	std::string lines = "// entity " + std::to_string( index ) + "\n{\n";

	EditText_AppendKey( lines, "classname", className );
	EditText_AppendKey( lines, "name", entityName );
	for ( const auto &[key, value] : keys ) {
		if ( !EditText_Equal( key, "name" )
			&& !EditText_Equal( key, "classname" ) ) {
			EditText_AppendKey( lines, key, value );
		}
	}
	lines += "}\n";

	const size_t end = Bytes().size();
	if ( end > 0 && Bytes().back() != '\n' ) {
		lines.insert( 0, "\n" );
	}
	if ( editResult_t<void> changed =
			 Change( { Hunk( end, end, WithLineEnds( lines ) ) } );
		!changed ) {
		return std::unexpected( std::move( changed.error() ) );
	}
	return index;
}

editResult_t<void> idEditMap::DeleteEntities( std::span<const int> which ) {
	editHunks_t hunks;

	for ( const int entity : SortedIndexes( which ) ) {
		if ( editResult_t<void> found = CheckEntity( entity ); !found ) {
			return found;
		}
		if ( entity == 0 ) {
			return EditFail( EDIT_INVALID_PARAMETER,
				"the first entity is the world, a map needs it", name );
		}
		hunks.push_back( RemoveBlock( entities[entity].range ) );
	}
	return Change( std::move( hunks ) );
}

editResult_t<int> idEditMap::DuplicateEntities( std::span<const int> which ) {
	const std::vector<int> sources = SortedIndexes( which );
	const int              first = NumEntities();

	// a free name for each. The numbers go on from the first of its class
	std::map<std::string, std::string> newNames; // by the old one, lower case
	std::map<std::string, std::string> nextFree; // by the class
	std::vector<std::string>           names;

	for ( const int entity : sources ) {
		if ( editResult_t<void> found = CheckEntity( entity ); !found ) {
			return std::unexpected( std::move( found.error() ) );
		}
		if ( entity == 0 ) {
			return EditFail( EDIT_INVALID_PARAMETER,
				"the first entity is the world, there can be only one", name );
		}

		const std::string className( ClassName( entity ) );
		std::string      &free = nextFree[Lower( className )];
		if ( free.empty() ) {
			free = FreeName( className );
		}
		names.push_back( free );
		newNames.try_emplace( Lower( NameOf( entity ) ), free );

		// the next one
		const size_t digits = free.rfind( '_' ) + 1;
		free = free.substr( 0, digits )
			+ std::to_string( atoi( free.c_str() + digits ) + 1 );
	}

	std::string added;
	if ( !Bytes().empty() && Bytes().back() != '\n' ) {
		added += text.LineEnd();
	}

	for ( size_t i = 0; i < sources.size(); i++ ) {
		const int         entity = sources[i];
		const size_t      begin = entities[entity].range.begin;
		const std::string oldName( NameOf( entity ) );
		editHunks_t       hunks;

		for ( const mapKey_t &key : entities[entity].keys ) {
			const std::string_view keyName =
				Trimmed( EditText_Unquoted( In( entity, key.key ) ) );
			const std::string_view value =
				Trimmed( EditText_Unquoted( In( entity, key.value ) ) );

			if ( EditText_Equal( keyName, "name" )
				|| ( EditText_Equal( keyName, "model" ) && !oldName.empty()
					&& EditText_Equal( value, oldName ) ) ) {
				hunks.push_back( SetTokenHunk( entity, key.value, names[i] ) );
				continue;
			}

			const auto copied = newNames.find( Lower( value ) );
			if ( !value.empty() && copied != newNames.end()
				&& ( EditKey_IsReference( keyName )
					|| EditKey_IsModel( keyName ) ) ) {
				hunks.push_back(
					SetTokenHunk( entity, key.value, copied->second ) );
			}
		}

		if ( !HasKey( entity, "name" ) ) {
			editHunk_t hunk = AddKeyHunk( entity, "name", names[i] );
			hunks.insert( std::ranges::upper_bound(
							  hunks, hunk.offset, {}, &editHunk_t::offset ),
				std::move( hunk ) );
		}

		// the hunks are for the map, this is only the entity
		for ( editHunk_t &hunk : hunks ) {
			hunk.offset -= begin;
		}
		idEditText copy{ std::string( EntityText( entity ) ) };
		copy.Replace( hunks );

		added += WithLineEnds( "// entity "
			+ std::to_string( first + static_cast<int>( i ) ) + "\n" );
		added += copy.Bytes();
		added += text.LineEnd();
	}

	const size_t end = Bytes().size();
	if ( !sources.empty() ) {
		if ( editResult_t<void> changed =
				 Change( { Hunk( end, end, std::move( added ) ) } );
			!changed ) {
			return std::unexpected( std::move( changed.error() ) );
		}
	}
	return first;
}

editResult_t<editRename_t> idEditMap::RenameEntity(
	int entity, std::string_view newName ) {
	editResult_t<void> checked = CheckEntity( entity );
	if ( checked ) {
		checked = CheckToken( newName, "a name" );
	}
	if ( checked && Trimmed( newName ).empty() ) {
		checked = EditFail( EDIT_INVALID_PARAMETER, "a name can't be empty" );
	}
	if ( !checked ) {
		return std::unexpected( std::move( checked.error() ) );
	}
	newName = Trimmed( newName );

	const std::string oldName( NameOf( entity ) );
	const bool        hasModel =
		!oldName.empty() && EditText_Equal( Value( entity, "model" ), oldName );

	int numWithOldName = 0;
	for ( int i = 0; i < NumEntities(); i++ ) {
		const std::string_view known = NameOf( i );

		if ( i != entity && EditText_Equal( known, newName ) ) {
			return EditFail( EDIT_ALREADY_EXISTS,
				"there is an entity \"" + std::string( newName ) + "\" already",
				name );
		}
		numWithOldName += EditText_Equal( known, oldName );
	}

	// the references of a name that is there twice stay with the other one
	const bool   follow = numWithOldName == 1;
	editRename_t result;
	editHunks_t  hunks;

	for ( int i = 0; i < NumEntities(); i++ ) {
		for ( const mapKey_t &key : entities[i].keys ) {
			const std::string_view keyName =
				Trimmed( EditText_Unquoted( In( i, key.key ) ) );

			if ( i == entity && EditText_Equal( keyName, "name" ) ) {
				hunks.push_back( SetTokenHunk( i, key.value, newName ) );
				continue;
			}
			if ( oldName.empty()
				|| !EditText_Equal(
					Trimmed( EditText_Unquoted( In( i, key.value ) ) ),
					oldName ) ) {
				continue;
			}

			const bool isModel = hasModel && EditKey_IsModel( keyName );
			if ( ( i == entity && isModel )
				|| ( follow
					&& ( isModel || EditKey_IsReference( keyName ) ) ) ) {
				hunks.push_back( SetTokenHunk( i, key.value, newName ) );
				result.numReferences += i != entity || !isModel;
			} else {
				result.kept.push_back( { i, std::string( keyName ) } );
			}
		}
	}
	if ( !HasKey( entity, "name" ) ) {
		hunks.push_back( AddKeyHunk( entity, "name", newName ) );
	}

	if ( editResult_t<void> changed = Change( std::move( hunks ) ); !changed ) {
		return std::unexpected( std::move( changed.error() ) );
	}
	return result;
}

/*
==============================================================================

    Primitives

==============================================================================
*/

editResult_t<void> idEditMap::CheckPrimitiveText(
	std::string_view primitiveText ) const {
	mapPrimitive_t     primitive;
	mapPrimitiveBody_t body;
	idEditMapParser    parser( primitiveText );

	if ( parser.ParsePrimitive( primitive, body ) ) {
		return {};
	}

	const editPlace_t place = idEditText( std::string( primitiveText ) )
								  .PlaceOf( parser.ErrorOffset() );
	return std::unexpected( editError_t{
		.code = EDIT_INVALID_PARAMETER,
		.message = "the new brush or patch is damaged: " + parser.Error(),
		.line = place.line,
		.column = place.column,
	} );
}

/*
================
WithoutSpace

From the brace to the brace
================
*/
static std::string_view WithoutSpace( std::string_view text ) {
	const size_t begin = text.find_first_not_of( " \t\r\n" );
	const size_t end = text.find_last_not_of( " \t\r\n" );

	return text.substr( begin, end + 1 - begin );
}

void idEditMap::AddPrimitiveHunks(
	int entity, std::span<const std::string> texts, editHunks_t &hunks ) const {
	int         next = NumPrimitives( entity );
	std::string lines;

	if ( texts.empty() ) {
		return;
	}
	if ( next == 0 && entity != 0 && !HasKey( entity, "model" )
		&& !NameOf( entity ).empty() ) {
		hunks.push_back( AddKeyHunk( entity, "model", NameOf( entity ) ) );
	}

	for ( const std::string &primitive : texts ) {
		lines += PrimitiveComment( next++ );
		lines += WithoutSpace( primitive );
		lines += "\n";
	}
	hunks.push_back( InsertLinesBefore(
		entities[entity].range.end - 1, WithLineEnds( lines ) ) );
}

/*
================
idEditMap::ChangeUnsorted

Hunks in any order. Two that insert at one place do it in their order
================
*/
editResult_t<void> idEditMap::ChangeUnsorted( editHunks_t hunks ) {
	std::ranges::stable_sort( hunks, {}, []( const editHunk_t &hunk ) {
		return std::pair( hunk.offset, !hunk.removed.empty() );
	} );

	editHunks_t sorted;
	for ( editHunk_t &hunk : hunks ) {
		if ( !sorted.empty() && sorted.back().offset == hunk.offset
			&& sorted.back().removed.empty() ) {
			sorted.back().removed = std::move( hunk.removed );
			sorted.back().inserted += hunk.inserted;
		} else {
			sorted.push_back( std::move( hunk ) );
		}
	}
	return Change( std::move( sorted ) );
}

editResult_t<int> idEditMap::AddPrimitives(
	int entity, std::span<const std::string> texts ) {
	if ( editResult_t<void> found = CheckEntity( entity ); !found ) {
		return std::unexpected( std::move( found.error() ) );
	}
	for ( const std::string &primitive : texts ) {
		if ( editResult_t<void> checked = CheckPrimitiveText( primitive );
			!checked ) {
			return std::unexpected( std::move( checked.error() ) );
		}
	}

	const int   first = NumPrimitives( entity );
	editHunks_t hunks;
	AddPrimitiveHunks( entity, texts, hunks );

	if ( editResult_t<void> changed = ChangeUnsorted( std::move( hunks ) );
		!changed ) {
		return std::unexpected( std::move( changed.error() ) );
	}
	return first;
}

editResult_t<void> idEditMap::ReplacePrimitive(
	int entity, int primitive, std::string_view primitiveText ) {
	for ( const editResult_t<void> &checked :
		{ CheckPrimitive( entity, primitive ),
			CheckPrimitiveText( primitiveText ) } ) {
		if ( !checked ) {
			return checked;
		}
	}

	const size_t     begin = entities[entity].range.begin;
	const mapRange_t range = entities[entity].primitives[primitive].range;
	return Change( { Hunk( begin + range.begin, begin + range.end,
		WithLineEnds( WithoutSpace( primitiveText ) ) ) } );
}

editResult_t<void> idEditMap::RemovePrimitives(
	int entity, std::span<const int> which ) {
	editHunks_t hunks;

	for ( const int primitive : SortedIndexes( which ) ) {
		if ( editResult_t<void> found = CheckPrimitive( entity, primitive );
			!found ) {
			return found;
		}

		const size_t     begin = entities[entity].range.begin;
		const mapRange_t range = entities[entity].primitives[primitive].range;
		hunks.push_back(
			RemoveBlock( { begin + range.begin, begin + range.end } ) );
	}
	return Change( std::move( hunks ) );
}
