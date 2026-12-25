// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <span>
#include <string>
#include <utility>
#include <vector>

/*
==============================================================================

    Brushes and patches as values

    What idMapBrush and idMapPatch hold, to look at and to make new ones.
    Coordinates are those of the entity: relative to its origin.

==============================================================================
*/

using editKeys_t = std::vector<std::pair<std::string, std::string>>;

struct editSide_t {
	idPlane     plane;      // looks out of the brush
	idVec3      texture[2]; // see idMapBrushSide::GetTextureVectors
	std::string material;
};

struct editBrush_t {
	std::vector<editSide_t> sides;
	editKeys_t              keys;
};

struct editPoint_t {
	idVec3 xyz;
	idVec2 st;
};

struct editPatch_t {
	std::string              material;
	int                      width = 0;
	int                      height = 0;
	// columns first, as the file has them: a point is [column * height + row]
	std::vector<editPoint_t> points;

	// 0 leaves the number of subdivisions to the engine
	int horzSubdivisions = 0;
	int vertSubdivisions = 0;

	editKeys_t keys;
};

// How many units a texture covers before it repeats. What id's editor starts
// with is that of 128 texels
struct editTextureSize_t {
	static constexpr float TEXELS_PER_UNIT = 2.0f;

	float width = 128.0f / TEXELS_PER_UNIT;
	float height = 128.0f / TEXELS_PER_UNIT;
};

// a side with a texture that is not turned and begins at the origin
editSide_t EditSide( const idPlane &plane, const std::string &material,
	const editTextureSize_t &size = {} );
editBrush_t EditBrush_Box( const idBounds &bounds, const std::string &material,
	const editTextureSize_t &size = {} );
// The smallest brush around some corners. Without a volume it has defects
editBrush_t EditBrush_Hull( std::span<const idVec3> corners,
	const std::string &material, const editTextureSize_t &size = {} );

// Texture coordinates by the length of the patch along its rows and columns,
// so a texture is not stretched. The points have to be all there
void EditPatch_SetNaturalTexture(
	editPatch_t &patch, const editTextureSize_t &size = {} );

// what is wrong with a brush or a patch. Codes are those of EditMap_Check
struct editDefect_t {
	std::string code;
	std::string message;
	int         side = -1;
};

// The polygon of each side, clipped by the others: empty if nothing is left of
// it. Brush_MakeFaceWinding of id's editor, on idWinding
std::vector<idFixedWinding> EditBrush_Windings( const editBrush_t &brush );
std::vector<editDefect_t> EditBrush_Check( const editBrush_t &brush );
std::vector<editDefect_t> EditPatch_Check( const editPatch_t &patch );

/*
==============================================================================

    Text in the format of id's writer, idMapFile::Write

==============================================================================
*/

void EditText_AppendNumber( std::string &text, float number );
void EditText_AppendKey( std::string &text, std::string_view key,
	std::string_view value, std::string_view indent = {} );

// from brace to brace, with a line end after it
std::string EditBrush_ToText( const editBrush_t &brush );
// a map has points of patches in the world, so add the origin before
std::string EditPatch_ToText( const editPatch_t &patch );
