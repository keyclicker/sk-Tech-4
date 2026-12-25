// SPDX-License-Identifier: GPL-3.0-or-later

#include <algorithm>
#include <ranges>

#include "precompiled.h"

#include "EditShape.h"
#include "EditTexture.h"

// how far a corner may be beside a plane and still be on it
static constexpr double ON_PLANE = 0.01;
// corners that are nearer than that are one
static constexpr double SAME_CORNER = 0.1;

static editVector_t Difference( const editVector_t &a, const editVector_t &b ) {
	return EditVector_Add( a, EditVector_Multiply( b, -1.0 ) );
}

static double Length( const editVector_t &vector ) {
	return std::sqrt( EditVector_Dot( vector, vector ) );
}

static double Distance( const idPlane &plane, const editVector_t &point ) {
	return EditVector_Dot( EditVector( plane.Normal() ), point ) + plane[3];
}

/*
==============================================================================

    Corners

==============================================================================
*/

int editCorners_t::Find( const editVector_t &place, double epsilon ) const {
	int nearest = -1;

	for ( int i = 0; i < static_cast<int>( places.size() ); i++ ) {
		const double distance = Length( Difference( places[i], place ) );
		if ( distance <= epsilon ) {
			nearest = i;
			epsilon = distance;
		}
	}
	return nearest;
}

/*
================
MeetingPoint

Of three planes, those with the best angles. Nothing if they are all alike
================
*/
static std::optional<editVector_t> MeetingPoint(
	const std::vector<idPlane> &planes ) {
	std::optional<editVector_t> best;
	double                      bestVolume = 0.01;

	for ( size_t i = 0; i < planes.size(); i++ ) {
		for ( size_t j = i + 1; j < planes.size(); j++ ) {
			for ( size_t k = j + 1; k < planes.size(); k++ ) {
				const editVector_t a = EditVector( planes[i].Normal() );
				const editVector_t b = EditVector( planes[j].Normal() );
				const editVector_t c = EditVector( planes[k].Normal() );
				const editVector_t across = EditVector_Cross( b, c );
				const double       volume = EditVector_Dot( a, across );

				if ( std::fabs( volume ) <= bestVolume ) {
					continue;
				}
				const editVector_t sum = EditVector_Add(
					EditVector_Add(
						EditVector_Multiply( across, -planes[i][3] ),
						EditVector_Multiply(
							EditVector_Cross( c, a ), -planes[j][3] ) ),
					EditVector_Multiply(
						EditVector_Cross( a, b ), -planes[k][3] ) );

				best = EditVector_Multiply( sum, 1.0 / volume );
				bestVolume = std::fabs( volume );
			}
		}
	}
	return best;
}

/*
================
Sharpen

From a point of a winding to the corner. Between flat angles it can be far off,
so look for planes nearby and then farther away. A corner at a whole number is
one again
================
*/
static editVector_t Sharpen(
	const editVector_t &rough, const editBrush_t &brush ) {
	std::optional<editVector_t> corner;

	for ( const double distance : { 0.01, 0.05, 0.25 } ) {
		std::vector<idPlane> planes;
		for ( const editSide_t &side : brush.sides ) {
			if ( std::fabs( Distance( side.plane, rough ) ) < distance ) {
				planes.push_back( side.plane );
			}
		}
		corner = MeetingPoint( planes );
		if ( corner ) {
			break;
		}
	}

	editVector_t place = corner.value_or( rough );
	for ( double &number : place ) {
		const double whole = std::round( number * 8.0 ) / 8.0;
		if ( std::fabs( number - whole ) < 1e-3 ) {
			number = whole;
		}
	}
	return place;
}

std::vector<idFixedWinding> EditBrush_SharpWindings(
	const editBrush_t &brush ) {
	std::vector<idFixedWinding> windings = EditBrush_Windings( brush );

	const auto isStraight = []( const editSide_t &side ) {
		return side.plane.Type() < PLANETYPE_TRUEAXIAL;
	};
	if ( std::ranges::all_of( brush.sides, isStraight ) ) {
		return windings; // they are sharp
	}
	for ( idFixedWinding &winding : windings ) {
		for ( int i = 0; i < winding.GetNumPoints(); i++ ) {
			const editVector_t place =
				Sharpen( EditVector( winding[i].ToVec3() ), brush );
			for ( int axis = 0; axis < 3; axis++ ) {
				winding[i][axis] = static_cast<float>( place[axis] );
			}
		}
	}
	return windings;
}

editCorners_t EditBrush_Corners( const editBrush_t &brush ) {
	const std::vector<idFixedWinding> windings = EditBrush_Windings( brush );
	editCorners_t                     corners;

	for ( const idFixedWinding &winding : windings ) {
		std::vector<int> &side = corners.sides.emplace_back();

		for ( int i = 0; i < winding.GetNumPoints(); i++ ) {
			const editVector_t place =
				Sharpen( EditVector( winding[i].ToVec3() ), brush );

			int corner = corners.Find( place, SAME_CORNER );
			if ( corner == -1 ) {
				corner = static_cast<int>( corners.places.size() );
				corners.places.push_back( place );
			}
			if ( !std::ranges::contains( side, corner ) ) {
				side.push_back( corner );
			}
		}
	}
	return corners;
}

/*
==============================================================================

    Moving them

==============================================================================
*/

static std::unexpected<editError_t> NotConvex() {
	return EditFail( EDIT_INVALID_PARAMETER,
		"a corner would lie inside of the brush, or between others: brushes "
		"have no dents" );
}

/*
================
PlaneThrough

Out of the brush, away from a point inside. Nothing if they are on one line
================
*/
static std::optional<idPlane> PlaneThrough( const editVector_t &a,
	const editVector_t &b, const editVector_t &c, const editVector_t &inside ) {
	editVector_t normal =
		EditVector_Cross( Difference( b, a ), Difference( c, a ) );
	const double length = Length( normal );
	if ( length < ON_PLANE ) {
		return std::nullopt;
	}

	const bool isInwards =
		EditVector_Dot( normal, Difference( inside, a ) ) > 0.0;
	normal = EditVector_Multiply( normal, ( isInwards ? -1.0 : 1.0 ) / length );
	return idPlane( static_cast<float>( normal[0] ),
		static_cast<float>( normal[1] ), static_cast<float>( normal[2] ),
		static_cast<float>( -EditVector_Dot( normal, a ) ) );
}

/*
================
idBrushReshape

New planes for the sides whose corners have moved
================
*/
class idBrushReshape {
public:
	idBrushReshape( const editBrush_t &brush, const idVec3 &origin,
		const std::vector<int> &moved, const editVector_t &by );

	editResult_t<editBrush_t> Run();

private:
	const editBrush_t        &brush;
	const idVec3              origin;
	editCorners_t             before;
	std::vector<bool>         isMoved;
	const editVector_t        by;
	std::vector<editVector_t> places; // of the same corners, afterwards
	editVector_t              inside = {};
	editBrush_t               result;

	bool IsBehind( const idPlane &plane ) const;
	void AddSide( int from, const idPlane &plane );
	bool AddPlanes( int side );
	bool HasSameCorners() const;
};

idBrushReshape::idBrushReshape( const editBrush_t &brush, const idVec3 &origin,
	const std::vector<int> &moved, const editVector_t &by )
	: brush( brush ),
	  origin( origin ),
	  before( EditBrush_Corners( brush ) ),
	  isMoved( before.places.size(), false ),
	  by( by ),
	  places( before.places ) {
	for ( const int corner : moved ) {
		isMoved[corner] = true;
		places[corner] = EditVector_Add( before.places[corner], by );
	}
	for ( const editVector_t &place : places ) {
		inside = EditVector_Add( inside,
			EditVector_Multiply(
				place, 1.0 / static_cast<double>( places.size() ) ) );
	}
	result.keys = brush.keys;
}

bool idBrushReshape::IsBehind( const idPlane &plane ) const {
	return std::ranges::all_of( places, [&]( const editVector_t &place ) {
		return Distance( plane, place ) <= ON_PLANE;
	} );
}

void idBrushReshape::AddSide( int from, const idPlane &plane ) {
	const bool isKnown =
		std::ranges::any_of( result.sides, [&]( const editSide_t &side ) {
			return side.plane.Compare( plane, 0.001f, 0.01f );
		} );
	if ( isKnown ) {
		return;
	}

	const editSide_t &old = brush.sides[from];
	editSide_t       &side = result.sides.emplace_back( old );

	side.plane = plane;
	if ( !EditTexture_IsFlat( old ) ) {
		EditTexture_Continue(
			side, origin, EditTexture_Source( old, origin, vec3_origin ) );
	}
}

/*
================
idBrushReshape::AddPlanes

False if no plane through corners of the side has the brush behind it
================
*/
bool idBrushReshape::AddPlanes( int side ) {
	const std::vector<int> &corners = before.sides[side];
	const editSide_t       &old = brush.sides[side];

	const auto moves = [&]( int corner ) { return isMoved[corner]; };
	if ( std::ranges::none_of( corners, moves ) ) {
		result.sides.push_back( old );
		return true;
	}
	if ( std::ranges::all_of( corners, moves ) ) {
		idPlane      plane = old.plane;
		const double way = EditVector_Dot( EditVector( plane.Normal() ), by );
		plane[3] = static_cast<float>( plane[3] - way );
		AddSide( side, plane );
		return true;
	}

	// The largest triangle says best where the plane is, and if the side is
	// still flat all others are the same
	struct candidate_t {
		idPlane plane;
		double  area;
	};
	std::vector<candidate_t> candidates;
	bool                     isLine = true;

	const size_t num = corners.size();
	for ( size_t i = 0; i < num; i++ ) {
		for ( size_t j = i + 1; j < num; j++ ) {
			for ( size_t k = j + 1; k < num; k++ ) {
				const editVector_t &a = places[corners[i]];
				const editVector_t &b = places[corners[j]];
				const editVector_t &c = places[corners[k]];

				const auto plane = PlaneThrough( a, b, c, inside );
				isLine &= !plane;
				if ( plane && IsBehind( *plane ) ) {
					candidates.push_back( { *plane,
						Length( EditVector_Cross(
							Difference( b, a ), Difference( c, a ) ) ) } );
				}
			}
		}
	}

	std::ranges::stable_sort(
		candidates, std::ranges::greater(), &candidate_t::area );
	for ( const candidate_t &candidate : candidates ) {
		// where it was, or nearly: then exactly there
		const bool isOld =
			candidate.plane.Compare( old.plane, 0.0001f, 0.005f );
		AddSide( side, isOld ? old.plane : candidate.plane );
	}
	return isLine || !candidates.empty();
}

/*
================
idBrushReshape::HasSameCorners

Nothing new between the planes, and no corner that is lost inside
================
*/
bool idBrushReshape::HasSameCorners() const {
	const editCorners_t after = EditBrush_Corners( result );

	const bool hasNew =
		std::ranges::any_of( after.places, [&]( const editVector_t &corner ) {
			return std::ranges::none_of(
				places, [&]( const editVector_t &place ) {
					return Length( Difference( corner, place ) )
						< SAME_CORNER * 0.5;
				} );
		} );
	const bool hasLost =
		std::ranges::any_of( places, [&]( const editVector_t &place ) {
			return std::ranges::none_of(
				result.sides, [&]( const editSide_t &side ) {
					return std::fabs( Distance( side.plane, place ) )
						< ON_PLANE * 2.0;
				} );
		} );
	return !hasNew && !hasLost;
}

editResult_t<editBrush_t> idBrushReshape::Run() {
	for ( int i = 0; i < static_cast<int>( brush.sides.size() ); i++ ) {
		// one that nothing is left of was none before
		if ( !before.sides[i].empty() && !AddPlanes( i ) ) {
			return NotConvex();
		}
	}

	for ( const editDefect_t &defect : EditBrush_Check( result ) ) {
		if ( defect.code == std::string_view( "empty-brush" ) ) {
			return EditFail(
				EDIT_INVALID_PARAMETER, "nothing would be left of the brush" );
		}
		return NotConvex();
	}
	if ( !HasSameCorners() ) {
		return NotConvex();
	}
	return std::move( result );
}

editResult_t<editBrush_t> EditBrush_MoveCorners( const editBrush_t &brush,
	const idVec3 &origin, const std::vector<int> &moved,
	const editVector_t &by ) {
	return idBrushReshape( brush, origin, moved, by ).Run();
}

editResult_t<editBrush_t> EditBrush_MoveSides( const editBrush_t &brush,
	const std::vector<int> &sides, const editVector_t &by ) {
	editBrush_t moved = brush;

	for ( const int side : sides ) {
		idPlane     &plane = moved.sides[side].plane;
		const double way = EditVector_Dot( EditVector( plane.Normal() ), by );
		plane[3] = static_cast<float>( plane[3] - way );
	}

	if ( EditBrush_Check( moved ).size() > EditBrush_Check( brush ).size() ) {
		return EditFail( EDIT_INVALID_PARAMETER,
			"the side would pass another one, and nothing be left between "
			"them" );
	}
	return moved;
}

/*
==============================================================================

    Cutting

==============================================================================
*/

editCut_t EditBrush_TestCut( const editBrush_t &brush, const idPlane &plane ) {
	const editCorners_t corners = EditBrush_Corners( brush );

	// a slice thinner than that is none
	constexpr double THIN = 0.1;

	const auto isAny = [&]( double sign ) {
		return std::ranges::any_of(
			corners.places, [&]( const editVector_t &place ) {
				return Distance( plane, place ) * sign > THIN;
			} );
	};
	if ( !isAny( 1.0 ) ) {
		return editCut_t::BEHIND;
	}
	return isAny( -1.0 ) ? editCut_t::CUT : editCut_t::FRONT;
}

editResult_t<editBrush_t> EditBrush_Cut( const editBrush_t &brush,
	const idVec3 &origin, const idPlane &plane, const editSide_t *look ) {
	const auto towards = [&]( const editSide_t &side ) {
		return side.plane.Normal() * plane.Normal();
	};
	editBrush_t cut = brush;
	editSide_t  side = look ? *look
							: *std::ranges::max_element(
                                 brush.sides, std::ranges::less(), towards );
	if ( !look && !EditTexture_IsFlat( side ) ) {
		const editTextureSource_t source =
			EditTexture_Source( side, origin, vec3_origin );
		side.plane = plane;
		EditTexture_Continue( side, origin, source );
	}
	side.plane = plane;
	cut.sides.push_back( std::move( side ) );

	// what is all in front has no points left
	const std::vector<idFixedWinding> windings = EditBrush_Windings( cut );
	std::vector<editSide_t>           left;
	for ( size_t i = 0; i < cut.sides.size(); i++ ) {
		if ( windings[i].GetNumPoints() >= 3 ) {
			left.push_back( std::move( cut.sides[i] ) );
		}
	}
	cut.sides = std::move( left );

	if ( !EditBrush_Check( cut ).empty() ) {
		return EditFail( EDIT_INVALID_PARAMETER,
			"the cut would leave a brush that is broken" );
	}
	return cut;
}
