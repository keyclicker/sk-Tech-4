// SPDX-License-Identifier: GPL-3.0-or-later

#include "precompiled.h"

#include "EditPrimitive.h"

editSide_t EditSide( const idPlane &plane, const std::string &material ) {
	return {
		.plane = plane,
		.texture = { idVec3( EDIT_DEFAULT_TEXTURE_SCALE, 0.0f, 0.0f ),
			idVec3( 0.0f, EDIT_DEFAULT_TEXTURE_SCALE, 0.0f ) },
		.material = material,
	};
}

// the sides in the order id's maps have them
editBrush_t EditBrush_Box(
	const idBounds &bounds, const std::string &material ) {
	editBrush_t brush;

	const auto add = [&]( int axis, bool positive ) {
		idPlane plane( 0.0f, 0.0f, 0.0f, 0.0f );

		plane[axis] = positive ? 1.0f : -1.0f;
		plane.SetDist( positive ? bounds[1][axis] : -bounds[0][axis] );
		brush.sides.push_back( EditSide( plane, material ) );
	};

	add( 2, false );
	add( 2, true );
	add( 1, false );
	add( 0, true );
	add( 1, true );
	add( 0, false );
	return brush;
}

/*
==============================================================================

    Defects

==============================================================================
*/

/*
================
SamePlane

As id's editor sees it
================
*/
static bool SamePlane( const idPlane &a, const idPlane &b ) {
	return a.Normal() * b.Normal() > 0.999f
		&& idMath::Fabs( a[3] - b[3] ) < 0.01f;
}

std::vector<idFixedWinding> EditBrush_Windings( const editBrush_t &brush ) {
	std::vector<idFixedWinding> windings;

	for ( size_t i = 0; i < brush.sides.size(); i++ ) {
		const idPlane  &plane = brush.sides[i].plane;
		idFixedWinding &winding = windings.emplace_back();

		if ( plane.Normal().LengthSqr() == 0.0f ) {
			continue;
		}
		winding.BaseForPlane( plane );

		for ( size_t j = 0; j < brush.sides.size(); j++ ) {
			const idPlane &other = brush.sides[j].plane;

			if ( i == j || other.Normal().LengthSqr() == 0.0f ) {
				continue;
			}

			// of two equal ones the last counts
			if ( SamePlane( plane, other ) ) {
				if ( j > i ) {
					winding.Clear();
					break;
				}
				continue;
			}
			if ( !winding.ClipInPlace( -other, ON_EPSILON, true ) ) {
				winding.Clear();
				break;
			}
		}
	}
	return windings;
}

std::vector<editDefect_t> EditBrush_Check( const editBrush_t &brush ) {
	const std::vector<idFixedWinding> windings = EditBrush_Windings( brush );
	std::vector<editDefect_t>         defects;
	int                               numSides = 0;
	bool                              isOpen = false;

	for ( size_t i = 0; i < brush.sides.size(); i++ ) {
		const idPlane &plane = brush.sides[i].plane;
		const int      side = static_cast<int>( i );

		if ( idMath::Fabs( plane.Normal().Length() - 1.0f ) > 0.01f ) {
			defects.push_back( { "bad-plane",
				"the normal of the side doesn't have the length 1", side } );
			continue;
		}

		const bool isDouble = std::any_of( brush.sides.begin() + side + 1,
			brush.sides.end(), [&]( const editSide_t &other ) {
				return SamePlane( plane, other.plane );
			} );
		if ( isDouble ) {
			defects.push_back(
				{ "duplicate-side", "another side has the same plane", side } );
			continue;
		}

		const idFixedWinding &winding = windings[i];
		if ( winding.GetNumPoints() < 3 ) {
			defects.push_back( { "unused-side",
				"nothing is left of the side, others cut it off", side } );
			continue;
		}
		numSides++;

		for ( int j = 0; j < winding.GetNumPoints(); j++ ) {
			for ( int k = 0; k < 3; k++ ) {
				isOpen |= idMath::Fabs( winding[j][k] ) > MAX_WORLD_COORD;
			}
		}
	}

	if ( isOpen ) {
		defects.push_back( { "open-brush",
			"the sides don't close the brush, one is missing" } );
	} else if ( numSides < 4 ) {
		defects.push_back(
			{ "empty-brush", "the sides leave nothing between them" } );
	}
	return defects;
}

std::vector<editDefect_t> EditPatch_Check( const editPatch_t &patch ) {
	if ( patch.width < 3 || patch.height < 3 || patch.width % 2 == 0
		|| patch.height % 2 == 0 ) {
		return { { "bad-patch",
			"a patch needs an odd number of rows and columns, 3 or more" } };
	}
	return {};
}

/*
==============================================================================

    Text

==============================================================================
*/

/*
================
EditText_AppendNumber

AppendFloat of idFile without the C locale. A negative zero loses its sign
================
*/
void EditText_AppendNumber( std::string &text, float number ) {
	char       buffer[64];
	const auto result = std::to_chars( buffer, buffer + sizeof( buffer ),
		static_cast<double>( number ), std::chars_format::fixed, 10 );

	std::string_view digits( buffer, result.ptr - buffer );
	digits = digits.substr( 0, digits.find_last_not_of( '0' ) + 1 );
	if ( digits.ends_with( '.' ) ) {
		digits.remove_suffix( 1 );
	}
	text += digits == "-0" ? "0" : digits;
}

static void AppendNumbers(
	std::string &text, const float *numbers, int count ) {
	text += "(";
	for ( int i = 0; i < count; i++ ) {
		text += " ";
		EditText_AppendNumber( text, numbers[i] );
	}
	text += " )";
}

void EditText_AppendKey( std::string &text, std::string_view key,
	std::string_view value, std::string_view indent ) {
	text += indent;
	text += "\"";
	text += key;
	text += "\" \"";
	text += value;
	text += "\"\n";
}

std::string EditBrush_ToText( const editBrush_t &brush ) {
	std::string text = "{\n brushDef3\n {\n";

	for ( const auto &[key, value] : brush.keys ) {
		EditText_AppendKey( text, key, value, "  " );
	}

	for ( const editSide_t &side : brush.sides ) {
		text += "  ";
		AppendNumbers( text, side.plane.ToFloatPtr(), 4 );
		text += " ( ";
		AppendNumbers( text, side.texture[0].ToFloatPtr(), 3 );
		text += " ";
		AppendNumbers( text, side.texture[1].ToFloatPtr(), 3 );
		text += " ) \"" + side.material + "\" 0 0 0\n";
	}
	return text + " }\n}\n";
}

std::string EditPatch_ToText( const editPatch_t &patch ) {
	const bool explicitSubdivisions =
		patch.horzSubdivisions > 0 || patch.vertSubdivisions > 0;

	std::string text =
		explicitSubdivisions ? "{\n patchDef3\n {\n" : "{\n patchDef2\n {\n";

	text += "  \"" + patch.material + "\"\n  ( " + std::to_string( patch.width )
		+ " " + std::to_string( patch.height );
	if ( explicitSubdivisions ) {
		text += " " + std::to_string( patch.horzSubdivisions ) + " "
			+ std::to_string( patch.vertSubdivisions );
	}
	text += " 0 0 0 )\n  (\n";

	size_t next = 0;
	for ( int i = 0; i < patch.width; i++ ) {
		text += "   ( ";
		for ( int j = 0; j < patch.height; j++ ) {
			const editPoint_t &point = patch.points[next++];
			const float numbers[] = { point.xyz.x, point.xyz.y, point.xyz.z,
				point.st.x, point.st.y };

			text += " ";
			AppendNumbers( text, numbers, 5 );
		}
		text += " )\n";
	}
	text += "  )\n";

	// idMapFile reads them here, and never writes them
	for ( const auto &[key, value] : patch.keys ) {
		EditText_AppendKey( text, key, value, "  " );
	}
	return text + " }\n}\n";
}
