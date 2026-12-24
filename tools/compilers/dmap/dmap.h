/*
===========================================================================

Doom 3 GPL Source Code
Copyright (C) 1999-2011 id Software LLC, a ZeniMax Media company.

This file is part of the Doom 3 GPL Source Code (?Doom 3 Source Code?).

Doom 3 Source Code is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

Doom 3 Source Code is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with Doom 3 Source Code.  If not, see <http://www.gnu.org/licenses/>.

In addition, the Doom 3 Source Code is also subject to certain additional terms.
You should have received a copy of these additional terms immediately following
the terms and conditions of the GNU General Public License which accompanied the
Doom 3 Source Code.  If not, please request a copy in writing from id Software
at the address below.

If you have questions concerning this license or the applicable additional
terms, you may contact in writing id Software LLC, c/o ZeniMax Media Inc., Suite
120, Rockville, Maryland 20850 USA.

===========================================================================
*/

#pragma once

#include "../../../renderer/tr_local.h"

/*
==============================================================================

    dmap: compiles a .map into a .proc

    The structs are linked lists of plain data. All of them are made with
    `new type()`: the parentheses clear the plain members. The constructors
    of vectors do nothing, those have a value of their own.

==============================================================================
*/

static const idBounds CLEARED_BOUNDS(
	idVec3( 0.0f, 0.0f, 0.0f ), idVec3( 0.0f, 0.0f, 0.0f ) );

struct primitive_t {
	primitive_t *next;

	// only one of these will be non-NULL
	struct uBrush_t *brush;
	struct mapTri_t *tris;
};

struct uArea_t {
	struct optimizeGroup_t *groups;
	// we might want to add other fields later
};

// An entity of the map with its brushes and triangles, and the BSP tree made of
// them.
struct uEntity_t {
	idMapEntity *mapEntity; // points into mapFile_t data

	idVec3         origin{ 0.0f, 0.0f, 0.0f };
	primitive_t   *primitives;
	struct tree_t *tree;

	idList<uArea_t> areas; // set by FloodAreas
};

// chains of mapTri_t are the general unit of processing
struct mapTri_t {
	mapTri_t *next;

	const idMaterial *material;
	void             *mergeGroup; // we want to avoid merging triangles
	                  // from different fixed groups, like guiSurfs and mirrors
	int               planeNum; // not set universally, just in some areas

	idDrawVert               v[3];
	const struct hashVert_t *hashVert[3];
	struct optVertex_t      *optVert[3];
};

#define PLANENUM_LEAF -1

// A polygon that the BSP tree may be split along.
struct bspface_t {
	bspface_t *next;
	int        planenum;

	// all portals will be selected before
	// any non-portals
	bool       portal;
	bool       checked; // used by SelectSplitPlaneNum()
	idWinding *w;
};

struct textureVectors_t {
	// the offset value will always be in the 0.0 to 1.0 range
	idVec4 v[2] = { vec4_origin, vec4_origin };
};

// A plane of a brush, with its material and the parts of it that matter.
struct side_t {
	int planenum;

	const idMaterial *material;
	textureVectors_t  texVec;

	idWinding *winding;     // only clipped to the other sides of the brush
	idWinding *visibleHull; // also clipped to the solid parts of the world
};

// A convex volume of the map. The tree cuts brushes up, a fragment knows its
// original.
struct uBrush_t {
	uBrush_t *next;

	// chopped up brushes will reference the originals
	uBrush_t *original;

	int entitynum; // editor numbering for messages
	int brushnum;  // editor numbering for messages

	// one face's shader will determine the volume attributes
	const idMaterial *contentShader;

	int  contents;
	bool opaque;

	idBounds       bounds;
	idList<side_t> sides;
};

// A node of the BSP tree, or a leaf: a convex piece of space that is solid or
// belongs to an area.
struct node_t {
	// both leafs and nodes
	int      planenum; // -1 = leaf node
	node_t  *parent;
	idBounds bounds = CLEARED_BOUNDS; // valid after portalization

	// nodes only
	side_t *side; // the side that created the node
	node_t *children[2];
	int     nodeNumber; // set after pruning

	// leafs only
	bool opaque; // view can never be inside

	// fragments of all brushes in this leaf
	// needed for FindSideForPortal
	uBrush_t *brushlist;

	int        area;     // determined by flood filling up to areaportals
	int        occupied; // 1 or greater can reach entity
	uEntity_t *occupant; // for leak file testing

	struct uPortal_t *portals; // also on nodes during construction
};

// The polygon between two leaf nodes. It is in the portal list of both, next
// goes by the side of the node.
struct uPortal_t {
	idPlane    plane{ 0.0f, 0.0f, 0.0f, 0.0f };
	node_t    *onnode;   // NULL = outside box
	node_t    *nodes[2]; // [0] = front side of plane
	uPortal_t *next[2];
	idWinding *winding;
};

// a tree_t is created by FaceBSP()
struct tree_t {
	node_t  *headnode;
	node_t   outside_node;
	idBounds bounds = CLEARED_BOUNDS;
};

// A light of the map, with the shadows that are computed in advance.
struct mapLight_t {
	idRenderLightLocal def;

	// for naming the shadow volume surface and interactions
	idStr           name;
	srfTriangles_t *shadowTris;
};

#define MAX_GROUP_LIGHTS 16

// Triangles on one plane that may be merged, as they look the same and the same
// lights reach them.
struct optimizeGroup_t {
	optimizeGroup_t *nextGroup;

	idBounds bounds = CLEARED_BOUNDS; // set in CarveGroupsByLight

	// all of these must match to add a triangle to the triList
	bool              smoothed; // curves will never merge with brushes
	int               planeNum;
	int               areaNum;
	const idMaterial *material;
	int               numGroupLights;
	mapLight_t *groupLights[MAX_GROUP_LIGHTS]; // lights effecting this list

	// if this differs (guiSurfs, mirrors, etc), the
	// groups will not be combined into model surfaces
	// after optimization
	void            *mergeGroup;
	textureVectors_t texVec;

	bool surfaceEmited;

	mapTri_t *triList;
	mapTri_t *regeneratedTris; // after each island optimization
	// orthogonal to the plane, so optimization can be 2D
	idVec3    axis[2] = { vec3_origin, vec3_origin };
};

// all primitives from the map are added to optimzeGroups, creating new ones as
// needed each optimizeGroup is then split into the map areas, creating groups
// in each area each optimizeGroup is then divided by each light, creating more
// groups the final list of groups is then tjunction fixed against all groups,
// then optimized internally multiple optimizeGroups will be merged together
// into .proc surfaces, but no further optimization is done on them

//=============================================================================

// dmap.cpp

enum shadowOptLevel_t {
	SO_NONE,           // 0
	SO_MERGE_SURFACES, // 1
	SO_CULL_OCCLUDED,  // 2
	SO_CLIP_OCCLUDERS, // 3
	SO_CLIP_SILS,      // 4
	SO_SIL_OPTIMIZE    // 5
};

// The options of the command line and the map that is compiled.
struct dmapGlobals_t {
	// mapFileBase will contain the qpath without any extension: "maps/test_box"
	char mapFileBase[1024] = {};

	idMapFile *dmapFile = nullptr;

	idPlaneSet mapPlanes;

	int        num_entities = 0;
	uEntity_t *uEntities = nullptr;

	int entityNum = 0;

	idList<mapLight_t *> mapLights;

	bool verbose = false;

	bool noOptimize = false;
	bool verboseentities = false;
	bool noCurves = false;
	bool fullCarve = true;
	bool noTJunc = false;
	bool noFlood = false;

	// don't cut sides by solid leafs, use the entire thing
	bool noClipSides = false;

	// extra triangle subdivision by light frustums
	bool noLightCarve = true;

	// merge all surfaces for the shadows, but no super optimization
	shadowOptLevel_t shadowOptLevel = SO_MERGE_SURFACES;

	int totalShadowTriangles = 0;
	int totalShadowVerts = 0;
};

extern dmapGlobals_t dmapGlobals;

int FindFloatPlane( const idPlane &plane, bool *fixedDegeneracies = nullptr );

//=============================================================================

// brush.cpp

#ifndef CLIP_EPSILON
#define CLIP_EPSILON 0.1f
#endif

void FreeBrush( uBrush_t *brush );
void FreeBrushList( uBrush_t *brushes );
uBrush_t *CopyBrush( const uBrush_t *brush );
bool BoundBrush( uBrush_t *brush );
bool CreateBrushWindings( uBrush_t *brush );

void FilterBrushesIntoTree( uEntity_t *e );

void SplitBrush(
	uBrush_t *brush, int planenum, uBrush_t **front, uBrush_t **back );
node_t *AllocNode();

//=============================================================================

// map.cpp

bool LoadDMapFile( const char *filename );
void FreeOptimizeGroupList( optimizeGroup_t *groups );
void FreeDMapFile();

//=============================================================================

// portals.cpp

// An area portal that goes to the .proc file.
struct interAreaPortal_t {
	int     area0, area1;
	side_t *side;
};

extern idList<interAreaPortal_t> interAreaPortals;

bool FloodEntities( tree_t *tree );
void FillOutside( uEntity_t *e );
void FloodAreas( uEntity_t *e );
void MakeTreePortals( tree_t *tree );
void RemovePortalFromNode( uPortal_t *portal, node_t *l );
void FreePortal( uPortal_t *p );

//=============================================================================

// leakfile.cpp

void LeakFile( tree_t *tree );

//=============================================================================

// facebsp.cpp

tree_t *AllocTree();

void FreeTree( tree_t *tree );

void FreeTree_r( node_t *node );
void FreeTreePortals_r( node_t *node );

bspface_t *MakeStructuralBspFaceList( primitive_t *list );
tree_t *FaceBSP( bspface_t *list );

//=============================================================================

// surface.cpp

void ClipSidesByTree( uEntity_t *e );
void PutPrimitivesInAreas( uEntity_t *e );
void Prelight( uEntity_t *e );

//=============================================================================

// tritjunction.cpp

void FreeTJunctionHash();
int CountGroupListTris( const optimizeGroup_t *groupList );
void FixEntityTjunctions( uEntity_t *e );
void FixAreaGroupsTjunctions( optimizeGroup_t *groupList );
void FixGlobalTjunctions( uEntity_t *e );

//=============================================================================

// optimize.cpp -- trianlge mesh reoptimization

// the shadow volume optimizer call internal optimizer routines, normal
// triangles will just be done by OptimizeEntity()

struct optVertex_t {
	idDrawVert        v;
	// projected against planar axis, third value is 0
	idVec3            pv{ 0.0f, 0.0f, 0.0f };
	struct optEdge_t *edges;
	optVertex_t      *islandLink;
	bool              emited; // when regenerating triangles
};

struct optEdge_t {
	optVertex_t     *v1, *v2;
	optEdge_t       *islandLink;
	bool             created; // not one of the original edges
	struct optTri_t *frontTri, *backTri;
	optEdge_t       *v1link, *v2link;
};

struct optTri_t {
	optTri_t    *next;
	idVec3       midpoint{ 0.0f, 0.0f, 0.0f };
	optVertex_t *v[3];
	bool         filled;
};

struct optIsland_t {
	optimizeGroup_t *group;
	optVertex_t     *verts;
	optEdge_t       *edges;
	optTri_t        *tris;
};

void OptimizeEntity( uEntity_t *e );
void OptimizeGroupList( optimizeGroup_t *groupList );

//=============================================================================

// tritools.cpp

mapTri_t *AllocTri();
void FreeTri( mapTri_t *tri );
int CountTriList( const mapTri_t *list );
mapTri_t *MergeTriLists( mapTri_t *a, mapTri_t *b );
mapTri_t **AppendTriList( mapTri_t **tail, mapTri_t *tris );
mapTri_t *CopyTriList( const mapTri_t *a );
void FreeTriList( mapTri_t *a );
mapTri_t *CopyMapTri( const mapTri_t *tri );
float MapTriArea( const mapTri_t *tri );
void TriVertsFromOriginal( mapTri_t *tri, const mapTri_t *original );
void PlaneForTri( const mapTri_t *tri, idPlane &plane );
idWinding *WindingForTri( const mapTri_t *tri );
mapTri_t *WindingToTriList( const idWinding *w, const mapTri_t *originalTri );

//=============================================================================

// output.cpp

srfTriangles_t *ShareMapTriVerts( const mapTri_t *tris );
void WriteOutputFile();

//=============================================================================

// shadowopt3.cpp

srfTriangles_t *CreateLightShadow(
	optimizeGroup_t *shadowerGroups, const mapLight_t *light );
