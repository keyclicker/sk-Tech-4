// SPDX-License-Identifier: GPL-3.0-or-later

#include "../../../idlib/precompiled.h"

#include "Garden.h"

/*
==============================================================================

    Shapes and kinds

==============================================================================
*/

/*
================
gardenShape_t::Blocks

In a space where it is a ball of radius one: does the line come closer to the
middle than that?
================
*/
bool gardenShape_t::Blocks( const idVec3 &from, const idVec3 &to ) const {
	const auto shrink = [&]( const idVec3 &point ) {
		const idVec3 offset = point - center;
		return idVec3(
			offset.x / radii.x, offset.y / radii.y, offset.z / radii.z );
	};
	const idVec3 start = shrink( from );
	const idVec3 way = shrink( to ) - start;

	const float closest =
		idMath::ClampFloat( 0.0f, 1.0f, -( start * way ) / ( way * way ) );
	return ( start + way * closest ).LengthSqr() < 1.0f;
}

/*
================
ParseShapes

"x y z rx ry rz, ...": the middle and the radii of each
================
*/
static std::vector<gardenShape_t> ParseShapes( const char *text ) {
	std::vector<gardenShape_t> shapes;
	idLexer                    src( text, idStr::Length( text ), "shapes" );
	idToken                    token;

	while ( src.ReadToken( &token ) ) {
		if ( token != "," ) {
			src.UnreadToken( &token );
		}

		gardenShape_t shape;
		for ( int i = 0; i < 3; i++ ) {
			shape.center[i] = src.ParseFloat();
		}
		for ( int i = 0; i < 3; i++ ) {
			shape.radii[i] = src.ParseFloat();
		}
		shapes.push_back( shape );
	}
	return shapes;
}

/*
================
gardenKind_t::FromDef
================
*/
gardenKind_t gardenKind_t::FromDef( const idDeclEntityDef &def ) {
	const idDict &dict = def.dict;
	const idStr   wish = dict.GetString( "wants" );
	const idVec2  feels = dict.GetVec2( "feels" );

	gardenKind_t kind;
	kind.name = def.GetName();
	kind.model = dict.GetString( "model" );
	kind.wish = wish == "sun" ? gardenWish_t::SUN
		: wish == "shade"     ? gardenWish_t::SHADE
							  : gardenWish_t::NONE;
	kind.isMovable = dict.GetBool( "movable" );
	kind.shapes = ParseShapes( dict.GetString( "casts" ) );
	kind.grown = ParseShapes( dict.GetString( "casts_grown" ) );
	kind.feelHeight = feels.x;
	kind.feelReach = feels.y;
	return kind;
}

bool gardenPiece_t::IsHappy() const {
	switch ( kind->wish ) {
		case gardenWish_t::SUN: return isInSun;
		case gardenWish_t::SHADE: return isInShade;
		case gardenWish_t::NONE: break;
	}
	return true;
}

/*
==============================================================================

    The board

==============================================================================
*/

const gardenKind_t *idGarden::FindKind( const char *className ) {
	for ( const auto &kind : kinds ) {
		if ( kind->name == className ) {
			return kind.get();
		}
	}

	const auto *def = static_cast<const idDeclEntityDef *>(
		declManager->FindType( DECL_ENTITYDEF, className, false ) );
	if ( !def || !def->dict.GetBool( "garden_piece" ) ) {
		return nullptr;
	}

	kinds.push_back(
		std::make_unique<gardenKind_t>( gardenKind_t::FromDef( *def ) ) );
	return kinds.back().get();
}

/*
================
idGarden::Load
================
*/
bool idGarden::Load( const char *mapName ) {
	idMapFile map;
	if ( !map.Parse( mapName ) || map.GetNumEntities() == 0 ) {
		return false;
	}

	settings = map.GetEntity( 0 )->epairs;
	size = settings.GetInt( "board" );
	sun = settings.GetFloat( "sun" );
	pieces.clear();
	steps.clear();

	for ( int i = 1; i < map.GetNumEntities(); i++ ) {
		const idDict       &args = map.GetEntity( i )->epairs;
		const gardenKind_t *kind = FindKind( args.GetString( "classname" ) );
		if ( !kind ) {
			continue;
		}

		const idVec2 place = args.GetVector( "origin" ).ToVec2() / GARDEN_CELL;

		gardenPiece_t &piece = pieces.emplace_back();
		piece.name = args.GetString( "name" );
		piece.kind = kind;
		piece.cell = CellAt( place );

		if ( !IsOnBoard( piece.cell ) ) {
			common->Warning(
				"%s: \"%s\" is not on the board", mapName, piece.name.c_str() );
			pieces.pop_back();
		}
	}

	Look();
	KeepStep();
	return size > 0;
}

idVec3 idGarden::Place( gardenCell_t cell ) const {
	const float middle = ( size - 1 ) * 0.5f;
	return idVec3( cell.x - middle, cell.y - middle, 0.0f );
}

gardenCell_t idGarden::CellAt( const idVec2 &place ) const {
	const float half = size * 0.5f;
	return { idMath::Ftoi( idMath::Floor( place.x + half ) ),
		idMath::Ftoi( idMath::Floor( place.y + half ) ) };
}

bool idGarden::IsOnBoard( gardenCell_t cell ) const {
	return cell.x >= 0 && cell.y >= 0 && cell.x < size && cell.y < size;
}

int idGarden::PieceOn( gardenCell_t cell ) const {
	for ( size_t i = 0; i < pieces.size(); i++ ) {
		if ( pieces[i].cell == cell ) {
			return static_cast<int>( i );
		}
	}
	return -1;
}

/*
================
idGarden::FindWay
================
*/
std::vector<gardenCell_t> idGarden::FindWay(
	int piece, gardenCell_t to ) const {
	const gardenCell_t from = pieces[piece].cell;
	if ( to == from || !IsOnBoard( to ) || PieceOn( to ) != -1 ) {
		return {};
	}

	// how many steps each cell is away from the end
	constexpr int    UNKNOWN = -1;
	std::vector<int> steps( size * size, UNKNOWN );
	const auto       at = [&]( gardenCell_t cell ) -> int       &{
        return steps[cell.y * size + cell.x];
	};
	constexpr gardenCell_t sides[] = { { 1, 0 }, { 0, 1 }, { -1, 0 },
		{ 0, -1 } };

	std::vector<gardenCell_t> open = { to };
	at( to ) = 0;
	for ( size_t i = 0; i < open.size() && at( from ) == UNKNOWN; i++ ) {
		const gardenCell_t cell = open[i];

		for ( const gardenCell_t &side : sides ) {
			const gardenCell_t next = { cell.x + side.x, cell.y + side.y };

			if ( IsOnBoard( next ) && at( next ) == UNKNOWN
				&& ( next == from || PieceOn( next ) == -1 ) ) {
				at( next ) = at( cell ) + 1;
				open.push_back( next );
			}
		}
	}

	std::vector<gardenCell_t> way;
	if ( at( from ) == UNKNOWN ) {
		return way;
	}
	for ( gardenCell_t cell = from; cell != to; way.push_back( cell ) ) {
		for ( const gardenCell_t &side : sides ) {
			const gardenCell_t next = { cell.x + side.x, cell.y + side.y };

			if ( IsOnBoard( next ) && at( next ) == at( cell ) - 1 ) {
				cell = next;
				break;
			}
		}
	}
	return way;
}

/*
================
idGarden::ClosestCell
================
*/
gardenCell_t idGarden::ClosestCell( int piece, const idVec2 &place ) const {
	gardenCell_t best = pieces[piece].cell;
	float        bestDistance = ( Place( best ).ToVec2() - place ).LengthSqr();

	for ( int y = 0; y < size; y++ ) {
		for ( int x = 0; x < size; x++ ) {
			const gardenCell_t cell = { x, y };
			const float        distance =
				( Place( cell ).ToVec2() - place ).LengthSqr();

			if ( distance < bestDistance && !FindWay( piece, cell ).empty() ) {
				best = cell;
				bestDistance = distance;
			}
		}
	}
	return best;
}

void idGarden::Move( int piece, gardenCell_t to ) {
	pieces[piece].cell = to;
	Look();
}

/*
==============================================================================

    Light

==============================================================================
*/

/*
================
idGarden::SunPosition

From the left over the back to the right, as the camera sees it, and the
highest at noon. It is close, so that it can be seen, and shadows spread
================
*/
idVec3 idGarden::SunPosition( float time ) const {
	constexpr float CAMERA_YAW = 45.0f;

	const float around = DEG2RAD( CAMERA_YAW + 108.0f - 216.0f * time );
	const float up =
		DEG2RAD( 17.0f + 36.0f * idMath::Sin( idMath::PI * time ) );
	const float distance = 1.7f + size * 0.76f;

	return idVec3( idMath::Cos( around ) * idMath::Cos( up ),
			   idMath::Sin( around ) * idMath::Cos( up ), idMath::Sin( up ) )
		* distance;
}

void idGarden::SetSun( float time ) {
	sun = idMath::ClampFloat( 0.0f, 1.0f, time );
	Look();
}

bool idGarden::IsLit( const idVec3 &point, size_t owner, size_t numCasters,
	const std::vector<size_t> &order ) const {
	const idVec3 light = SunPosition();

	for ( size_t i = 0; i < numCasters; i++ ) {
		const gardenPiece_t &caster = pieces[order[i]];
		if ( order[i] == owner ) {
			continue;
		}

		const idVec3 at = Place( caster.cell );
		for ( const gardenShape_t &shape :
			caster.isGrown ? caster.kind->grown : caster.kind->shapes ) {
			if ( shape.Blocks( point - at, light - at ) ) {
				return false;
			}
		}
	}
	return true;
}

/*
================
idGarden::Look

A sprout that is in the sun grows, and what has grown makes shade for others.
Shadows only go away from the sun, so the closest piece is looked at first and
nothing has to be looked at twice
================
*/
void idGarden::Look() {
	const idVec2 light = SunPosition().ToVec2();

	std::vector<size_t> order( pieces.size() );
	for ( size_t i = 0; i < order.size(); i++ ) {
		order[i] = i;
	}
	std::ranges::stable_sort( order, {}, [&]( size_t i ) {
		return ( Place( pieces[i].cell ).ToVec2() - light ).LengthSqr();
	} );

	const auto countLit = [&]( size_t index, size_t numCasters ) {
		const gardenKind_t &kind = *pieces[index].kind;
		const idVec3        middle =
			Place( pieces[index].cell ) + idVec3( 0.0f, 0.0f, kind.feelHeight );
		const float  reach = kind.feelReach;
		const idVec3 points[] = { middle, middle + idVec3( reach, 0.0f, 0.0f ),
			middle - idVec3( reach, 0.0f, 0.0f ),
			middle + idVec3( 0.0f, reach, 0.0f ),
			middle - idVec3( 0.0f, reach, 0.0f ) };

		return std::ranges::count_if( points, [&]( const idVec3 &point ) {
			return IsLit( point, index, numCasters, order );
		} );
	};

	for ( size_t i = 0; i < order.size(); i++ ) {
		gardenPiece_t &piece = pieces[order[i]];
		piece.isGrown =
			!piece.kind->grown.empty() && countLit( order[i], i ) >= 4;
	}
	for ( size_t i = 0; i < pieces.size(); i++ ) {
		const auto numLit = countLit( i, pieces.size() );
		pieces[i].isInSun = numLit >= 4;
		pieces[i].isInShade = numLit <= 1;
	}
}

int idGarden::NumWishes() const {
	return static_cast<int>(
		std::ranges::count_if( pieces, []( const gardenPiece_t &piece ) {
			return piece.kind->wish != gardenWish_t::NONE;
		} ) );
}

int idGarden::NumHappy() const {
	return static_cast<int>(
		std::ranges::count_if( pieces, []( const gardenPiece_t &piece ) {
			return piece.kind->wish != gardenWish_t::NONE && piece.IsHappy();
		} ) );
}

/*
==============================================================================

    Steps

==============================================================================
*/

idGarden::step_t idGarden::CurrentStep() const {
	step_t step = { .sun = sun, .cells = {} };

	for ( const gardenPiece_t &piece : pieces ) {
		step.cells.push_back( piece.cell );
	}
	return step;
}

void idGarden::Apply( const step_t &step ) {
	sun = step.sun;
	for ( size_t i = 0; i < pieces.size(); i++ ) {
		pieces[i].cell = step.cells[i];
	}
	Look();
}

void idGarden::KeepStep() {
	step_t now = CurrentStep();

	if ( steps.empty() || steps.back() != now ) {
		steps.push_back( std::move( now ) );
	}
}

bool idGarden::Undo() {
	if ( !CanUndo() ) {
		return false;
	}
	steps.pop_back();
	Apply( steps.back() );
	return true;
}

// it can be undone as well
bool idGarden::Restart() {
	if ( !CanUndo() ) {
		return false;
	}
	Apply( steps.front() );
	KeepStep();
	return true;
}
