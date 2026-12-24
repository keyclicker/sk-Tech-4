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

// 64-bit and portability fixes from dhewm3, https://github.com/dhewm/dhewm3

#include "../idlib/precompiled.h"

#include <algorithm>
#include <array>
#include <memory>
#include <numeric>
#include <vector>

#include "tr_local.h"
#include "Model_local.h"
#include "Model_ase.h"
#include "Model_lwo.h"
#include "Model_ma.h"

idCVar idRenderModelStatic::r_mergeModelSurfaces( "r_mergeModelSurfaces", "1",
	CVAR_BOOL | CVAR_RENDERER,
	"combine model surfaces with the same material" );
idCVar idRenderModelStatic::r_slopVertex( "r_slopVertex", "0.01", CVAR_RENDERER,
	"merge xyz coordinates this far apart" );
idCVar idRenderModelStatic::r_slopTexCoord( "r_slopTexCoord", "0.001",
	CVAR_RENDERER, "merge texture coordinates this far apart" );
idCVar idRenderModelStatic::r_slopNormal( "r_slopNormal", "0.02", CVAR_RENDERER,
	"merge normals that dot less than this" );

/*
================
idRenderModelStatic::idRenderModelStatic
================
*/
idRenderModelStatic::idRenderModelStatic() {
	name = "<undefined>";
	bounds.Clear();
	lastModifiedFrame = 0;
	lastArchivedFrame = 0;
	overlaysAdded = 0;
	shadowHull = nullptr;
	isStaticWorldModel = false;
	defaulted = false;
	purged = false;
	fastLoad = false;
	reloadable = true;
	levelLoadReferenced = false;
	timeStamp = 0;
}

/*
================
idRenderModelStatic::~idRenderModelStatic
================
*/
idRenderModelStatic::~idRenderModelStatic() {
	PurgeModel();
}

/*
==============
idRenderModelStatic::Print
==============
*/
void idRenderModelStatic::Print() const {
	common->Printf( "%s\n", name.c_str() );
	common->Printf( "Static model.\n" );
	common->Printf( "bounds: (%f %f %f) to (%f %f %f)\n", bounds[0][0],
		bounds[0][1], bounds[0][2], bounds[1][0], bounds[1][1], bounds[1][2] );

	common->Printf( "    verts  tris material\n" );
	for ( int i = 0; i < NumSurfaces(); i++ ) {
		const modelSurface_t *surf = Surface( i );

		srfTriangles_t   *tri = surf->geometry;
		const idMaterial *material = surf->shader;

		if ( !tri ) {
			common->Printf(
				"%2i: %s, NULL surface geometry\n", i, material->GetName() );
			continue;
		}

		common->Printf( "%2i: %5i %5i %s", i, tri->numVerts,
			tri->numIndexes / 3, material->GetName() );
		if ( tri->generateNormals ) {
			common->Printf( " (smoothed)\n" );
		} else {
			common->Printf( "\n" );
		}
	}
}

/*
==============
idRenderModelStatic::Memory
==============
*/
int idRenderModelStatic::Memory() const {
	int totalBytes = 0;

	totalBytes += sizeof( *this );
	totalBytes += name.DynamicMemoryUsed();
	totalBytes += surfaces.MemoryUsed();

	if ( shadowHull ) {
		totalBytes += R_TriSurfMemory( shadowHull );
	}

	for ( int j = 0; j < NumSurfaces(); j++ ) {
		const modelSurface_t *surf = Surface( j );
		if ( !surf->geometry ) {
			continue;
		}
		totalBytes += R_TriSurfMemory( surf->geometry );
	}

	return totalBytes;
}

/*
==============
idRenderModelStatic::List
==============
*/
void idRenderModelStatic::List() const {
	int totalTris = 0;
	int totalVerts = 0;
	int totalBytes = 0;

	totalBytes = Memory();

	char closed = 'C';
	for ( int j = 0; j < NumSurfaces(); j++ ) {
		const modelSurface_t *surf = Surface( j );
		if ( !surf->geometry ) {
			continue;
		}
		if ( !surf->geometry->perfectHull ) {
			closed = ' ';
		}
		totalTris += surf->geometry->numIndexes / 3;
		totalVerts += surf->geometry->numVerts;
	}
	common->Printf( "%c%4ik %3i %4i %4i %s", closed, totalBytes / 1024,
		NumSurfaces(), totalVerts, totalTris, Name() );

	if ( IsDynamicModel() == DM_CACHED ) {
		common->Printf( " (DM_CACHED)" );
	}
	if ( IsDynamicModel() == DM_CONTINUOUS ) {
		common->Printf( " (DM_CONTINUOUS)" );
	}
	if ( defaulted ) {
		common->Printf( " (DEFAULTED)" );
	}
	if ( bounds[0][0] >= bounds[1][0] ) {
		common->Printf( " (EMPTY BOUNDS)" );
	}
	if ( bounds[1][0] - bounds[0][0] > 100000 ) {
		common->Printf( " (HUGE BOUNDS)" );
	}

	common->Printf( "\n" );
}

/*
================
idRenderModelStatic::IsDefaultModel
================
*/
bool idRenderModelStatic::IsDefaultModel() const {
	return defaulted;
}

/*
================
AddCubeFace
================
*/
static void AddCubeFace(
	srfTriangles_t *tri, idVec3 v1, idVec3 v2, idVec3 v3, idVec3 v4 ) {
	tri->verts[tri->numVerts + 0].Clear();
	tri->verts[tri->numVerts + 0].xyz = v1 * 8;
	tri->verts[tri->numVerts + 0].st[0] = 0;
	tri->verts[tri->numVerts + 0].st[1] = 0;

	tri->verts[tri->numVerts + 1].Clear();
	tri->verts[tri->numVerts + 1].xyz = v2 * 8;
	tri->verts[tri->numVerts + 1].st[0] = 1;
	tri->verts[tri->numVerts + 1].st[1] = 0;

	tri->verts[tri->numVerts + 2].Clear();
	tri->verts[tri->numVerts + 2].xyz = v3 * 8;
	tri->verts[tri->numVerts + 2].st[0] = 1;
	tri->verts[tri->numVerts + 2].st[1] = 1;

	tri->verts[tri->numVerts + 3].Clear();
	tri->verts[tri->numVerts + 3].xyz = v4 * 8;
	tri->verts[tri->numVerts + 3].st[0] = 0;
	tri->verts[tri->numVerts + 3].st[1] = 1;

	tri->indexes[tri->numIndexes + 0] = tri->numVerts + 0;
	tri->indexes[tri->numIndexes + 1] = tri->numVerts + 1;
	tri->indexes[tri->numIndexes + 2] = tri->numVerts + 2;
	tri->indexes[tri->numIndexes + 3] = tri->numVerts + 0;
	tri->indexes[tri->numIndexes + 4] = tri->numVerts + 2;
	tri->indexes[tri->numIndexes + 5] = tri->numVerts + 3;

	tri->numVerts += 4;
	tri->numIndexes += 6;
}

/*
================
idRenderModelStatic::MakeDefaultModel
================
*/
void idRenderModelStatic::MakeDefaultModel() {
	defaulted = true;

	// throw out any surfaces we already have
	PurgeModel();

	// create one new surface
	modelSurface_t surf;

	srfTriangles_t *tri = R_AllocStaticTriSurf();

	surf.shader = tr.defaultMaterial;
	surf.geometry = tri;

	R_AllocStaticTriSurfVerts( tri, 24 );
	R_AllocStaticTriSurfIndexes( tri, 36 );

	AddCubeFace( tri, idVec3( -1, 1, 1 ), idVec3( 1, 1, 1 ), idVec3( 1, -1, 1 ),
		idVec3( -1, -1, 1 ) );
	AddCubeFace( tri, idVec3( -1, 1, -1 ), idVec3( -1, -1, -1 ),
		idVec3( 1, -1, -1 ), idVec3( 1, 1, -1 ) );

	AddCubeFace( tri, idVec3( 1, -1, 1 ), idVec3( 1, 1, 1 ), idVec3( 1, 1, -1 ),
		idVec3( 1, -1, -1 ) );
	AddCubeFace( tri, idVec3( -1, -1, 1 ), idVec3( -1, -1, -1 ),
		idVec3( -1, 1, -1 ), idVec3( -1, 1, 1 ) );

	AddCubeFace( tri, idVec3( -1, -1, 1 ), idVec3( 1, -1, 1 ),
		idVec3( 1, -1, -1 ), idVec3( -1, -1, -1 ) );
	AddCubeFace( tri, idVec3( -1, 1, 1 ), idVec3( -1, 1, -1 ),
		idVec3( 1, 1, -1 ), idVec3( 1, 1, 1 ) );

	tri->generateNormals = true;

	AddSurface( surf );
	FinishSurfaces();
}

/*
================
idRenderModelStatic::PartialInitFromFile
================
*/
void idRenderModelStatic::PartialInitFromFile( const char *fileName ) {
	fastLoad = true;
	InitFromFile( fileName );
}

/*
================
idRenderModelStatic::InitFromFile
================
*/
void idRenderModelStatic::InitFromFile( const char *fileName ) {
	bool  loaded;
	idStr extension;

	InitEmpty( fileName );

	// FIXME: load new .proc map format

	name.ExtractFileExtension( extension );

	if ( extension.Icmp( "ase" ) == 0 ) {
		loaded = LoadASE( name );
		reloadable = true;
	} else if ( extension.Icmp( "lwo" ) == 0 ) {
		loaded = LoadLWO( name );
		reloadable = true;
	} else if ( extension.Icmp( "ma" ) == 0 ) {
		loaded = LoadMA( name );
		reloadable = true;
	} else {
		common->Warning(
			"idRenderModelStatic::InitFromFile: unknown type for model: \'%s\'",
			name.c_str() );
		loaded = false;
	}

	if ( !loaded ) {
		common->Warning( "Couldn't load model: '%s'", name.c_str() );
		MakeDefaultModel();
		return;
	}

	// it is now available for use
	purged = false;

	// create the bounds for culling and dynamic surface creation
	FinishSurfaces();
}

/*
================
idRenderModelStatic::LoadModel
================
*/
void idRenderModelStatic::LoadModel() {
	PurgeModel();
	InitFromFile( name );
}

/*
================
idRenderModelStatic::InitEmpty
================
*/
void idRenderModelStatic::InitEmpty( const char *fileName ) {
	// model names of the form _area* are static parts of the
	// world, and have already been considered for optimized shadows
	// other model names are inline entity models, and need to be
	// shadowed normally
	if ( !idStr::Cmpn( fileName, "_area", 5 ) ) {
		isStaticWorldModel = true;
	} else {
		isStaticWorldModel = false;
	}

	name = fileName;
	reloadable = false; // if it didn't come from a file, we can't reload it
	defaulted = false;
	PurgeModel();
	purged = false;
	bounds.Zero();
}

/*
================
idRenderModelStatic::AddSurface
================
*/
void idRenderModelStatic::AddSurface( modelSurface_t surface ) {
	surfaces.Append( surface );
	if ( surface.geometry ) {
		bounds += surface.geometry->bounds;
	}
}

/*
================
idRenderModelStatic::Name
================
*/
const char *idRenderModelStatic::Name() const {
	return name;
}

/*
================
idRenderModelStatic::Timestamp
================
*/
ID_TIME_T idRenderModelStatic::Timestamp() const {
	return timeStamp;
}

/*
================
idRenderModelStatic::NumSurfaces
================
*/
int idRenderModelStatic::NumSurfaces() const {
	return surfaces.Num();
}

/*
================
idRenderModelStatic::NumBaseSurfaces
================
*/
int idRenderModelStatic::NumBaseSurfaces() const {
	return surfaces.Num() - overlaysAdded;
}

/*
================
idRenderModelStatic::Surface
================
*/
const modelSurface_t *idRenderModelStatic::Surface( int surfaceNum ) const {
	return &surfaces[surfaceNum];
}

/*
================
idRenderModelStatic::AllocSurfaceTriangles
================
*/
srfTriangles_t *idRenderModelStatic::AllocSurfaceTriangles(
	int numVerts, int numIndexes ) const {
	srfTriangles_t *tri = R_AllocStaticTriSurf();
	R_AllocStaticTriSurfVerts( tri, numVerts );
	R_AllocStaticTriSurfIndexes( tri, numIndexes );
	return tri;
}

/*
================
idRenderModelStatic::FreeSurfaceTriangles
================
*/
void idRenderModelStatic::FreeSurfaceTriangles( srfTriangles_t *tris ) const {
	R_FreeStaticTriSurf( tris );
}

/*
================
idRenderModelStatic::ShadowHull
================
*/
srfTriangles_t *idRenderModelStatic::ShadowHull() const {
	return shadowHull;
}

/*
================
idRenderModelStatic::IsStaticWorldModel
================
*/
bool idRenderModelStatic::IsStaticWorldModel() const {
	return isStaticWorldModel;
}

/*
================
idRenderModelStatic::IsDynamicModel
================
*/
dynamicModel_t idRenderModelStatic::IsDynamicModel() const {
	// dynamic subclasses will override this
	return DM_STATIC;
}

/*
================
idRenderModelStatic::IsReloadable
================
*/
bool idRenderModelStatic::IsReloadable() const {
	return reloadable;
}

/*
================
idRenderModelStatic::Bounds
================
*/
idBounds idRenderModelStatic::Bounds(
	const struct renderEntity_t *mdef ) const {
	return bounds;
}

/*
================
idRenderModelStatic::DepthHack
================
*/
float idRenderModelStatic::DepthHack() const {
	return 0.0f;
}

/*
================
idRenderModelStatic::InstantiateDynamicModel
================
*/
idRenderModel *idRenderModelStatic::InstantiateDynamicModel(
	const struct renderEntity_t *ent, const struct viewDef_t *view,
	idRenderModel *cachedModel ) {
	if ( cachedModel ) {
		delete cachedModel;
		cachedModel = nullptr;
	}
	common->Error(
		"InstantiateDynamicModel called on static model '%s'", name.c_str() );
	return nullptr;
}

/*
================
idRenderModelStatic::NumJoints
================
*/
int idRenderModelStatic::NumJoints() const {
	return 0;
}

/*
================
idRenderModelStatic::GetJoints
================
*/
const idMD5Joint *idRenderModelStatic::GetJoints() const {
	return nullptr;
}

/*
================
idRenderModelStatic::GetJointHandle
================
*/
jointHandle_t idRenderModelStatic::GetJointHandle( const char *name ) const {
	return INVALID_JOINT;
}

/*
================
idRenderModelStatic::GetJointName
================
*/
const char *idRenderModelStatic::GetJointName( jointHandle_t handle ) const {
	return "";
}

/*
================
idRenderModelStatic::GetDefaultPose
================
*/
const idJointQuat *idRenderModelStatic::GetDefaultPose() const {
	return nullptr;
}

/*
================
idRenderModelStatic::NearestJoint
================
*/
int idRenderModelStatic::NearestJoint(
	int surfaceNum, int a, int b, int c ) const {
	return INVALID_JOINT;
}

//=====================================================================

/*
================
idRenderModelStatic::FinishSurfaces

The mergeShadows option allows surfaces with different textures to share
silhouette edges for shadow calculation, instead of leaving shared edges
hanging.

If any of the original shaders have the noSelfShadow flag set, the surfaces
can't be merged, because they will need to be drawn in different order.

If there is only one surface, a separate merged surface won't be generated.

A model with multiple surfaces can't later have a skinned shader change the
state of the noSelfShadow flag.

-----------------

Creates mirrored copies of two sided surfaces with normal maps, which would
otherwise light funny.

Extends the bounds of deformed surfaces so they don't cull incorrectly at screen
edges.

================
*/
void idRenderModelStatic::FinishSurfaces() {
	int i;

	purged = false;

	// make sure we don't have a huge bounds even if we don't finish everything
	bounds.Zero();

	if ( surfaces.Num() == 0 ) {
		return;
	}

	// renderBump doesn't care about most of this
	if ( fastLoad ) {
		bounds.Zero();
		for ( i = 0; i < surfaces.Num(); i++ ) {
			const modelSurface_t *surf = &surfaces[i];

			R_BoundTriSurf( surf->geometry );
			bounds.AddBounds( surf->geometry->bounds );
		}

		return;
	}

	// decide if we are going to merge all the surfaces into one shadower
	int numOriginalSurfaces = surfaces.Num();

	// make sure there aren't any NULL shaders or geometry
	for ( i = 0; i < numOriginalSurfaces; i++ ) {
		const modelSurface_t *surf = &surfaces[i];

		if ( surf->geometry == nullptr ) {
			MakeDefaultModel();
			common->Error(
				"Model %s, surface %i had NULL geometry", name.c_str(), i );
		}
		if ( surf->shader == nullptr ) {
			MakeDefaultModel();
			common->Error(
				"Model %s, surface %i had NULL shader", name.c_str(), i );
		}
	}

	// duplicate and reverse triangles for two sided bump mapped surfaces
	// note that this won't catch surfaces that have their shaders dynamically
	// changed, and won't work with animated models.
	// It is better to create completely separate surfaces, rather than
	// add vertexes and indexes to the existing surface, because the
	// tangent generation wouldn't like the acute shared edges
	for ( i = 0; i < numOriginalSurfaces; i++ ) {
		const modelSurface_t *surf = &surfaces[i];

		if ( surf->shader->ShouldCreateBackSides() ) {
			srfTriangles_t *newTri;

			newTri = R_CopyStaticTriSurf( surf->geometry );
			R_ReverseTriangles( newTri );

			modelSurface_t newSurf;

			newSurf.id = surfaces.Num();
			newSurf.shader = surf->shader;
			newSurf.geometry = newTri;

			AddSurface( newSurf );
		}
	}

	// clean the surfaces
	for ( i = 0; i < surfaces.Num(); i++ ) {
		const modelSurface_t *surf = &surfaces[i];

		R_CleanupTriangles( surf->geometry, surf->geometry->generateNormals,
			true, surf->shader->UseUnsmoothedTangents() );
	}

	// add up the total surface area for development information
	for ( i = 0; i < surfaces.Num(); i++ ) {
		const modelSurface_t *surf = &surfaces[i];
		srfTriangles_t       *tri = surf->geometry;

		for ( int j = 0; j < tri->numIndexes; j += 3 ) {
			float area =
				idWinding::TriangleArea( tri->verts[tri->indexes[j]].xyz,
					tri->verts[tri->indexes[j + 1]].xyz,
					tri->verts[tri->indexes[j + 2]].xyz );
			const_cast<idMaterial *>( surf->shader )->AddToSurfaceArea( area );
		}
	}

	// calculate the bounds
	if ( surfaces.Num() == 0 ) {
		bounds.Zero();
	} else {
		bounds.Clear();
		for ( i = 0; i < surfaces.Num(); i++ ) {
			modelSurface_t *surf = &surfaces[i];

			// if the surface has a deformation, increase the bounds
			// the amount here is somewhat arbitrary, designed to handle
			// autosprites and flares, but could be done better with exact
			// deformation information.
			// Note that this doesn't handle deformations that are skinned in
			// at run time...
			if ( surf->shader->Deform() != DFRM_NONE ) {
				srfTriangles_t *tri = surf->geometry;
				idVec3 mid = ( tri->bounds[1] + tri->bounds[0] ) * 0.5f;
				float  radius = ( tri->bounds[0] - mid ).Length();
				radius += 20.0f;

				tri->bounds[0][0] = mid[0] - radius;
				tri->bounds[0][1] = mid[1] - radius;
				tri->bounds[0][2] = mid[2] - radius;

				tri->bounds[1][0] = mid[0] + radius;
				tri->bounds[1][1] = mid[1] + radius;
				tri->bounds[1][2] = mid[2] + radius;
			}

			// add to the model bounds
			bounds.AddBounds( surf->geometry->bounds );
		}
	}
}

/*
==============================================================================

    Conversion of the model files

    They number positions, texture coordinates, normals and colors on their
    own, a surface needs vertexes that have all of them.

==============================================================================
*/

// The color of a vertex as four bytes in one
using vertColor_t = std::array<byte, 4>;

static constexpr vertColor_t identityColor = { 255, 255, 255, 255 };

/*
=================
R_VertColor

Too bright a color wraps around: there are models that have one, and this is
how they have always looked
=================
*/
static vertColor_t R_VertColor( float r, float g, float b, float a ) {
	auto toByte = []( float value ) {
		return static_cast<byte>( static_cast<int>(
			idMath::ClampFloat( -1e6f, 1e6f, value * 255 ) ) );
	};
	return { toByte( r ), toByte( g ), toByte( b ), toByte( a ) };
}

// A vertex as the file has it, the numbers are the slopped ones
struct matchVert_t {
	int         v, tv;
	vertColor_t color;
	idVec3      normal;
	int         next; // with the same position, -1 for none
};

class idSurfaceBuilder {
public:
	idSurfaceBuilder(
		int numPositions, int maxIndexes, bool useNormals, float normalSlop );

	// adds a corner of a triangle
	void AddCorner( int v, int tv, vertColor_t color, const idVec3 &normal );

	// the vertexes have no texture coordinates yet
	srfTriangles_t *Finish( const idVec3 *positions ) const;

	const matchVert_t &Vert( int num ) const { return verts[num]; }

private:
	std::vector<matchVert_t> verts;
	std::vector<int>         firstVert; // for each position, -1 for none
	std::vector<glIndex_t>   indexes;
	bool                     useNormals;
	float                    normalEpsilon;
};

idSurfaceBuilder::idSurfaceBuilder(
	int numPositions, int maxIndexes, bool useNormals, float normalSlop )
	: firstVert( numPositions, -1 ),
	  useNormals( useNormals ),
	  normalEpsilon( 1.0f - normalSlop ) {
	verts.reserve( maxIndexes );
	indexes.reserve( maxIndexes );
}

/*
=================
idSurfaceBuilder::AddCorner
=================
*/
void idSurfaceBuilder::AddCorner(
	int v, int tv, vertColor_t color, const idVec3 &normal ) {
	int last = -1;
	int match = firstVert[v];

	// find a matching vert
	for ( ; match != -1; last = match, match = verts[match].next ) {
		const matchVert_t &mv = verts[match];

		if ( mv.tv != tv || mv.color != color ) {
			continue;
		}

		// if we are going to create the normals, just matching texcoords is
		// enough
		if ( !useNormals || mv.normal * normal > normalEpsilon ) {
			break; // we already have this one
		}
	}

	if ( match == -1 ) {
		match = static_cast<int>( verts.size() );

		matchVert_t &mv = verts.emplace_back();
		mv.v = v;
		mv.tv = tv;
		mv.normal = normal;
		mv.color = color;
		mv.next = -1;

		if ( last != -1 ) {
			verts[last].next = match;
		} else {
			firstVert[v] = match;
		}
	}

	indexes.push_back( match );
}

/*
=================
idSurfaceBuilder::Finish
=================
*/
srfTriangles_t *idSurfaceBuilder::Finish( const idVec3 *positions ) const {
	srfTriangles_t *tri = R_AllocStaticTriSurf();

	tri->numVerts = static_cast<int>( verts.size() );
	tri->numIndexes = static_cast<int>( indexes.size() );
	tri->generateNormals = !useNormals;

	R_AllocStaticTriSurfIndexes( tri, tri->numIndexes );
	std::copy( indexes.begin(), indexes.end(), tri->indexes );

	R_AllocStaticTriSurfVerts( tri, tri->numVerts );
	for ( int i = 0; i < tri->numVerts; i++ ) {
		idDrawVert &vert = tri->verts[i];

		vert.Clear();
		vert.xyz = positions[verts[i].v];
		vert.normal = verts[i].normal;
		memcpy( vert.color, verts[i].color.data(), sizeof( vert.color ) );
	}
	return tri;
}

/*
=================
R_MergeSlop

It seems like the tools our artists are using often generate verts and
texcoords slightly separated that should be merged. Returns which one stands
for each of them.

note that we really should combine the surfaces with common materials before
doing this operation, because we can miss a slop combination if they are in
different surfaces
=================
*/
template<class vec_t>
static std::vector<int> R_MergeSlop(
	const std::vector<vec_t> &list, float epsilon ) {
	constexpr int    DIMENSION = sizeof( vec_t ) / sizeof( float );
	const int        num = static_cast<int>( list.size() );
	std::vector<int> remap( num );

	if ( num == 0 ) {
		return remap;
	}

	vec_t mins, maxs;
	SIMDProcessor->MinMax( mins, maxs, list.data(), num );

	const float expand = 2 * 32 * epsilon;
	for ( int i = 0; i < DIMENSION; i++ ) {
		mins[i] -= expand;
		maxs[i] += expand;
	}

	idVectorSubset<vec_t, DIMENSION> subset;
	subset.Init( mins, maxs, 32, 1024 );
	for ( int i = 0; i < num; i++ ) {
		remap[i] = subset.FindVector( list.data(), i, epsilon );
	}
	return remap;
}

/*
=================
R_KeepSlop

renderbump doesn't care about vertex count
=================
*/
static std::vector<int> R_KeepSlop( size_t num ) {
	std::vector<int> remap( num );
	std::iota( remap.begin(), remap.end(), 0 );
	return remap;
}

/*
=================
R_UsesNormals

completely ignore any explict normals on surfaces with a renderbump command
which will guarantee the best contours and least vertexes.
=================
*/
static bool R_UsesNormals( const idMaterial *material ) {
	const char *renderBump = material->GetRenderBump();
	return !renderBump || !renderBump[0];
}

/*
=================
idRenderModelStatic::SurfaceForMaterial

the modeling programs can save out multiple surfaces with a common material, but
we would like to merge them together where possible
=================
*/
int idRenderModelStatic::SurfaceForMaterial(
	const idMaterial *material, bool merge ) {
	// flares, autosprites, etc are never merged
	if ( merge && !material->IsDiscrete() ) {
		for ( int i = 0; i < surfaces.Num(); i++ ) {
			if ( surfaces[i].shader == material ) {
				return i;
			}
		}
	}

	modelSurface_t surf;
	surf.id = surfaces.Num();
	surf.shader = material;
	surf.geometry = nullptr;
	AddSurface( surf );
	return surf.id;
}

/*
=================
idRenderModelStatic::AddToSurface
=================
*/
void idRenderModelStatic::AddToSurface( int surfaceNum, srfTriangles_t *tri ) {
	modelSurface_t &surf = surfaces[surfaceNum];

	if ( !surf.geometry ) {
		surf.geometry = tri;
		return;
	}

	// merge with a previous surface of the same material
	srfTriangles_t *previous = surf.geometry;
	surf.geometry = R_MergeTriangles( previous, tri );
	R_FreeStaticTriSurf( tri );
	R_FreeStaticTriSurf( previous );
}

/*
=================
idRenderModelStatic::ConvertASEToModelSurfaces
=================
*/
bool idRenderModelStatic::ConvertASEToModelSurfaces( const aseModel_t &ase ) {
	timeStamp = ase.timeStamp;

	// an object can miss its material, or all of them do
	auto findMaterial = [&ase]( const aseObject_t &object ) {
		const int num = object.materialRef;

		return num >= 0 && num < static_cast<int>( ase.materials.size() )
			? &ase.materials[num]
			: nullptr;
	};

	// all the surfaces come before what is in them
	const bool merge = ase.materials.empty() || r_mergeModelSurfaces.GetBool();
	std::vector<int> mergeTo;
	for ( const aseObject_t &object : ase.objects ) {
		const aseMaterial_t *material = findMaterial( object );

		mergeTo.push_back( SurfaceForMaterial( material
				? declManager->FindMaterial( material->name )
				: tr.defaultMaterial,
			merge ) );
	}

	// build the surfaces
	for ( size_t objectNum = 0; objectNum < ase.objects.size(); objectNum++ ) {
		const aseObject_t &object = ase.objects[objectNum];
		const aseMesh_t   &mesh = object.mesh;
		const int          surfaceNum = mergeTo[objectNum];

		const bool useNormals =
			mesh.normalsParsed && R_UsesNormals( surfaces[surfaceNum].shader );

		const std::vector<int> vRemap = fastLoad
			? R_KeepSlop( mesh.vertexes.size() )
			: R_MergeSlop( mesh.vertexes, r_slopVertex.GetFloat() );
		const std::vector<int> tvRemap = fastLoad
			? R_KeepSlop( mesh.tvertexes.size() )
			: R_MergeSlop( mesh.tvertexes, r_slopTexCoord.GetFloat() );

		// we may or may not have texcoords
		const bool useTexCoords =
			mesh.numTVFaces == mesh.numFaces && !mesh.tvertexes.empty();

		// find all the unique combinations
		idSurfaceBuilder builder( static_cast<int>( mesh.vertexes.size() ),
			static_cast<int>( mesh.faces.size() * 3 ), useNormals,
			r_slopNormal.GetFloat() );
		for ( const aseFace_t &face : mesh.faces ) {
			for ( int k = 0; k < 3; k++ ) {
				const int v = face.vertexNum[k];
				const int tv = useTexCoords ? face.tVertexNum[k] : 0;

				if ( v < 0 || v >= static_cast<int>( vRemap.size() ) ) {
					common->Warning(
						"ConvertASEToModelSurfaces: bad vertex index in %s",
						name.c_str() );
					return false;
				}
				if ( useTexCoords
					&& ( tv < 0
						|| tv >= static_cast<int>( tvRemap.size() ) ) ) {
					common->Warning(
						"ConvertASEToModelSurfaces: bad tex coord index in %s",
						name.c_str() );
					return false;
				}

				vertColor_t color = identityColor;
				if ( const int num = face.cVertexNum[k]; num != -1 ) {
					if ( num < 0
						|| num >= static_cast<int>( mesh.cvertexes.size() ) ) {
						common->Warning(
							"ConvertASEToModelSurfaces: bad color index in %s",
							name.c_str() );
						return false;
					}
					const idVec3 &rgb = mesh.cvertexes[num];
					color = R_VertColor( rgb.x, rgb.y, rgb.z, 1.0f );
				}

				builder.AddCorner( vRemap[v], useTexCoords ? tvRemap[tv] : 0,
					color, useNormals ? face.vertexNormals[k] : vec3_origin );
			}
		}

		srfTriangles_t *tri = builder.Finish( mesh.vertexes.data() );

		// an ASE allows the texture coordinates to be scaled, translated, and
		// rotated
		if ( useTexCoords ) {
			const aseMaterial_t *found = findMaterial( object );
			const aseMaterial_t  material = found ? *found : aseMaterial_t();
			const float          textureSin = idMath::Sin( material.angle );
			const float          textureCos = idMath::Cos( material.angle );

			for ( int j = 0; j < tri->numVerts; j++ ) {
				const idVec2 &tv = mesh.tvertexes[builder.Vert( j ).tv];
				const float   u = tv.x * material.uTiling - material.uOffset;
				const float   v = tv.y * material.vTiling + material.vOffset;

				tri->verts[j].st[0] = u * textureCos + v * textureSin;
				tri->verts[j].st[1] = u * -textureSin + v * textureCos;
			}
		}

		AddToSurface( surfaceNum, tri );
	}

	return true;
}

/*
=================
idRenderModelStatic::ConvertLWOToModelSurfaces
=================
*/
bool idRenderModelStatic::ConvertLWOToModelSurfaces( const lwoModel_t &lwo ) {
	timeStamp = lwo.timeStamp;

	if ( lwo.points.empty() ) {
		common->Warning( "ConvertLWOToModelSurfaces: model \'%s\' has bad or "
						 "missing vertex data",
			name.c_str() );
		return false;
	}

	// vertex positions
	std::vector<idVec3> positions;
	positions.reserve( lwo.points.size() );
	for ( const lwoPoint_t &point : lwo.points ) {
		positions.emplace_back( point.pos[0], point.pos[2], point.pos[1] );
	}

	// vertex texture coords
	std::vector<idVec2> texCoords;
	texCoords.reserve( lwo.texCoords.size() );
	for ( const idVec2 &tv : lwo.texCoords ) {
		// invert the t
		texCoords.emplace_back( tv.x, 1.0f - tv.y );
	}
	if ( texCoords.empty() ) {
		common->Warning( "ConvertLWOToModelSurfaces: model \'%s\' has bad or "
						 "missing uv data",
			name.c_str() );
		texCoords.emplace_back( 0.0f, 0.0f );
	}

	const std::vector<int> vRemap = fastLoad
		? R_KeepSlop( positions.size() )
		: R_MergeSlop( positions, r_slopVertex.GetFloat() );
	const std::vector<int> tvRemap = fastLoad
		? R_KeepSlop( texCoords.size() )
		: R_MergeSlop( texCoords, r_slopTexCoord.GetFloat() );

	// all the surfaces come before what is in them
	std::vector<int> mergeTo;
	mergeTo.reserve( lwo.surfaces.size() );
	std::vector<int> numPolygons( lwo.surfaces.size(), 0 );
	for ( const lwoSurface_t &surf : lwo.surfaces ) {
		mergeTo.push_back(
			SurfaceForMaterial( declManager->FindMaterial( surf.name ),
				r_mergeModelSurfaces.GetBool() ) );
	}
	for ( const lwoPolygon_t &poly : lwo.polygons ) {
		numPolygons[poly.surface]++;
	}

	// build the surfaces
	for ( int i = 0; i < static_cast<int>( lwo.surfaces.size() ); i++ ) {
		const lwoSurface_t &surf = lwo.surfaces[i];

		const vertColor_t surfaceColor =
			R_VertColor( surf.color[0], surf.color[1], surf.color[2], 1.0f );

		// don't merge unless completely exact for renderbump
		const float normalSlop = fastLoad ? 0.0f : r_slopNormal.GetFloat();

		// find all the unique combinations
		idSurfaceBuilder builder( static_cast<int>( positions.size() ),
			numPolygons[i] * 3, R_UsesNormals( surfaces[mergeTo[i]].shader ),
			normalSlop );
		for ( const lwoPolygon_t &poly : lwo.polygons ) {
			if ( poly.surface != i ) {
				continue;
			}

			if ( poly.numVertexes != 3 ) {
				common->Warning(
					"ConvertLWOToModelSurfaces: model %s has too many verts "
					"for a poly! Make sure you triplet it down",
					name.c_str() );
				continue;
			}

			for ( int k = 0; k < 3; k++ ) {
				const lwoVertex_t &vertex = lwo.vertexes[poly.firstVertex + k];
				const lwoAttributes_t &ofPoint =
					lwo.points[vertex.point].attributes;
				const lwoAttributes_t &ofVertex = vertex.attributes;

				// LWO models aren't all that pretty when it comes down to the
				// floating point values they store
				idVec3 normal(
					vertex.normal[0], vertex.normal[2], vertex.normal[1] );
				normal.FixDegenerateNormal();

				// the vertex comes before its point, and that one before the
				// surface
				const int    tv = Max( 0,
                    ofVertex.texCoord != -1 ? ofVertex.texCoord
											   : ofPoint.texCoord );
				const float *own = ofVertex.hasColor ? ofVertex.color
					: ofPoint.hasColor               ? ofPoint.color
													 : nullptr;

				builder.AddCorner( vRemap[vertex.point], tvRemap[tv],
					own ? R_VertColor( own[0], own[1], own[2], own[3] )
						: surfaceColor,
					normal );
			}
		}

		srfTriangles_t *tri = builder.Finish( positions.data() );
		for ( int j = 0; j < tri->numVerts; j++ ) {
			tri->verts[j].st = texCoords[builder.Vert( j ).tv];
		}

		AddToSurface( mergeTo[i], tri );
	}

	return true;
}

/*
=================
idRenderModelStatic::ConvertMAToModelSurfaces
=================
*/
bool idRenderModelStatic::ConvertMAToModelSurfaces( const maModel_t &ma ) {
	timeStamp = ma.timeStamp;

	// all the surfaces come before what is in them
	const bool merge = ma.materials.empty() || r_mergeModelSurfaces.GetBool();
	std::vector<int> mergeTo;
	mergeTo.reserve( ma.objects.size() );
	for ( const maObject_t &object : ma.objects ) {
		mergeTo.push_back( SurfaceForMaterial( object.materialRef >= 0
				? declManager->FindMaterial(
					  ma.materials[object.materialRef].name )
				: tr.defaultMaterial,
			merge ) );
	}

	// build the surfaces
	for ( size_t objectNum = 0; objectNum < ma.objects.size(); objectNum++ ) {
		const maMesh_t &mesh = ma.objects[objectNum].mesh;
		const int       surfaceNum = mergeTo[objectNum];

		const bool useNormals =
			mesh.normalsParsed && R_UsesNormals( surfaces[surfaceNum].shader );
		const bool useTexCoords = !mesh.tvertexes.empty();

		const std::vector<int> vRemap = fastLoad
			? R_KeepSlop( mesh.vertexes.size() )
			: R_MergeSlop( mesh.vertexes, r_slopVertex.GetFloat() );
		const std::vector<int> tvRemap = fastLoad
			? R_KeepSlop( mesh.tvertexes.size() )
			: R_MergeSlop( mesh.tvertexes, r_slopTexCoord.GetFloat() );

		// a corner without a color has the one of the corner before it
		vertColor_t color = identityColor;

		// find all the unique combinations
		idSurfaceBuilder builder( static_cast<int>( mesh.vertexes.size() ),
			static_cast<int>( mesh.faces.size() * 3 ), useNormals,
			r_slopNormal.GetFloat() );
		for ( const maFace_t &face : mesh.faces ) {
			for ( int k = 0; k < 3; k++ ) {
				const int v = face.vertexNum[k];
				const int tv = useTexCoords ? face.tVertexNum[k] : 0;

				if ( v < 0 || v >= static_cast<int>( vRemap.size() ) ) {
					common->Warning(
						"ConvertMAToModelSurfaces: bad vertex index in %s",
						name.c_str() );
					return false;
				}
				if ( useTexCoords
					&& ( tv < 0
						|| tv >= static_cast<int>( tvRemap.size() ) ) ) {
					common->Warning(
						"ConvertMAToModelSurfaces: bad tex coord index in %s",
						name.c_str() );
					return false;
				}

				const int colorNum = face.vertexColors[k];
				if ( colorNum >= static_cast<int>( mesh.colors.size() ) ) {
					common->Warning(
						"ConvertMAToModelSurfaces: bad color index in %s",
						name.c_str() );
					return false;
				}
				if ( colorNum >= 0 ) {
					const idVec4 &rgba = mesh.colors[colorNum];
					color = R_VertColor( rgba.x, rgba.y, rgba.z, rgba.w );
				}

				builder.AddCorner( vRemap[v], useTexCoords ? tvRemap[tv] : 0,
					color, useNormals ? face.vertexNormals[k] : vec3_origin );
			}
		}

		srfTriangles_t *tri = builder.Finish( mesh.vertexes.data() );
		if ( useTexCoords ) {
			for ( int j = 0; j < tri->numVerts; j++ ) {
				tri->verts[j].st = mesh.tvertexes[builder.Vert( j ).tv];
			}
		}

		AddToSurface( surfaceNum, tri );
	}

	return true;
}

/*
=================
idRenderModelStatic::LoadASE
=================
*/
bool idRenderModelStatic::LoadASE( const char *fileName ) {
	const std::unique_ptr<aseModel_t> ase = ASE_Load( fileName );

	return ase && ConvertASEToModelSurfaces( *ase );
}

/*
=================
idRenderModelStatic::LoadLWO
=================
*/
bool idRenderModelStatic::LoadLWO( const char *fileName ) {
	const std::unique_ptr<lwoModel_t> lwo = LWO_Load( fileName );

	return lwo && ConvertLWOToModelSurfaces( *lwo );
}

/*
=================
idRenderModelStatic::LoadMA
=================
*/
bool idRenderModelStatic::LoadMA( const char *fileName ) {
	const std::unique_ptr<maModel_t> ma = MA_Load( fileName );

	return ma && ConvertMAToModelSurfaces( *ma );
}

//=============================================================================

/*
================
idRenderModelStatic::PurgeModel
================
*/
void idRenderModelStatic::PurgeModel() {
	int             i;
	modelSurface_t *surf;

	for ( i = 0; i < surfaces.Num(); i++ ) {
		surf = &surfaces[i];

		if ( surf->geometry ) {
			R_FreeStaticTriSurf( surf->geometry );
		}
	}
	surfaces.Clear();

	purged = true;
}

/*
==============
idRenderModelStatic::FreeVertexCache

We are about to restart the vertex cache, so dump everything
==============
*/
void idRenderModelStatic::FreeVertexCache() {
	for ( int j = 0; j < surfaces.Num(); j++ ) {
		srfTriangles_t *tri = surfaces[j].geometry;
		if ( !tri ) {
			continue;
		}
		if ( tri->ambientCache ) {
			vertexCache.Free( tri->ambientCache );
			tri->ambientCache = nullptr;
		}
		// static shadows may be present
		if ( tri->shadowCache ) {
			vertexCache.Free( tri->shadowCache );
			tri->shadowCache = nullptr;
		}
	}
}

/*
================
idRenderModelStatic::ReadFromDemoFile
================
*/
void idRenderModelStatic::ReadFromDemoFile( class idDemoFile *f ) {
	PurgeModel();

	InitEmpty( f->ReadHashString() );

	// a damaged demo can't ask for more than any model has
	auto readCount = [&]() {
		int count = 0;
		f->ReadInt( count );
		if ( count < 0 || count > 1 << 24 ) {
			common->Error( "Bad model '%s' in the demo", name.c_str() );
		}
		return count;
	};

	const int numSurfaces = readCount();
	for ( int i = 0; i < numSurfaces; i++ ) {
		modelSurface_t surf;

		surf.id = i;
		surf.shader = declManager->FindMaterial( f->ReadHashString() );
		surf.geometry = R_AllocStaticTriSurf();

		// the model frees it, also after an error
		this->AddSurface( surf );

		srfTriangles_t *tri = surf.geometry;

		tri->numIndexes = readCount();
		R_AllocStaticTriSurfIndexes( tri, tri->numIndexes );
		for ( int j = 0; j < tri->numIndexes; ++j ) {
			f->ReadInt( (int &)tri->indexes[j] );
		}

		tri->numVerts = readCount();
		R_AllocStaticTriSurfVerts( tri, tri->numVerts );
		for ( int j = 0; j < tri->numVerts; ++j ) {
			f->ReadVec3( tri->verts[j].xyz );
			f->ReadVec2( tri->verts[j].st );
			f->ReadVec3( tri->verts[j].normal );
			f->ReadVec3( tri->verts[j].tangents[0] );
			f->ReadVec3( tri->verts[j].tangents[1] );
			f->ReadUnsignedChar( tri->verts[j].color[0] );
			f->ReadUnsignedChar( tri->verts[j].color[1] );
			f->ReadUnsignedChar( tri->verts[j].color[2] );
			f->ReadUnsignedChar( tri->verts[j].color[3] );
		}

		for ( int j = 0; j < tri->numIndexes; ++j ) {
			if ( tri->indexes[j] < 0 || tri->indexes[j] >= tri->numVerts ) {
				common->Error( "Bad model '%s' in the demo", name.c_str() );
			}
		}
	}
	this->FinishSurfaces();
}

/*
================
idRenderModelStatic::WriteToDemoFile
================
*/
void idRenderModelStatic::WriteToDemoFile( class idDemoFile *f ) {
	int data[1];

	// note that it has been updated
	lastArchivedFrame = tr.frameCount;

	data[0] = DC_DEFINE_MODEL;
	f->WriteInt( data[0] );
	f->WriteHashString( this->Name() );

	int i, j, iData = surfaces.Num();
	f->WriteInt( iData );

	for ( i = 0; i < surfaces.Num(); i++ ) {
		const modelSurface_t *surf = &surfaces[i];

		f->WriteHashString( surf->shader->GetName() );

		srfTriangles_t *tri = surf->geometry;
		f->WriteInt( tri->numIndexes );
		for ( j = 0; j < tri->numIndexes; ++j ) {
			f->WriteInt( (int &)tri->indexes[j] );
		}
		f->WriteInt( tri->numVerts );
		for ( j = 0; j < tri->numVerts; ++j ) {
			f->WriteVec3( tri->verts[j].xyz );
			f->WriteVec2( tri->verts[j].st );
			f->WriteVec3( tri->verts[j].normal );
			f->WriteVec3( tri->verts[j].tangents[0] );
			f->WriteVec3( tri->verts[j].tangents[1] );
			f->WriteUnsignedChar( tri->verts[j].color[0] );
			f->WriteUnsignedChar( tri->verts[j].color[1] );
			f->WriteUnsignedChar( tri->verts[j].color[2] );
			f->WriteUnsignedChar( tri->verts[j].color[3] );
		}
	}
}

/*
================
idRenderModelStatic::IsLoaded
================
*/
bool idRenderModelStatic::IsLoaded() const {
	return !purged;
}

/*
================
idRenderModelStatic::SetLevelLoadReferenced
================
*/
void idRenderModelStatic::SetLevelLoadReferenced( bool referenced ) {
	levelLoadReferenced = referenced;
}

/*
================
idRenderModelStatic::IsLevelLoadReferenced
================
*/
bool idRenderModelStatic::IsLevelLoadReferenced() {
	return levelLoadReferenced;
}

/*
=================
idRenderModelStatic::TouchData
=================
*/
void idRenderModelStatic::TouchData() {
	for ( int i = 0; i < surfaces.Num(); i++ ) {
		const modelSurface_t *surf = &surfaces[i];

		// re-find the material to make sure it gets added to the
		// level keep list
		declManager->FindMaterial( surf->shader->GetName() );
	}
}

/*
=================
idRenderModelStatic::DeleteSurfaceWithId
=================
*/
bool idRenderModelStatic::DeleteSurfaceWithId( int id ) {
	int i;

	for ( i = 0; i < surfaces.Num(); i++ ) {
		if ( surfaces[i].id == id ) {
			R_FreeStaticTriSurf( surfaces[i].geometry );
			surfaces.RemoveIndex( i );
			return true;
		}
	}
	return false;
}

/*
=================
idRenderModelStatic::DeleteSurfacesWithNegativeId
=================
*/
void idRenderModelStatic::DeleteSurfacesWithNegativeId() {
	int i;

	for ( i = 0; i < surfaces.Num(); i++ ) {
		if ( surfaces[i].id < 0 ) {
			R_FreeStaticTriSurf( surfaces[i].geometry );
			surfaces.RemoveIndex( i );
			i--;
		}
	}
}

/*
=================
idRenderModelStatic::FindSurfaceWithId
=================
*/
bool idRenderModelStatic::FindSurfaceWithId( int id, int &surfaceNum ) {
	int i;

	for ( i = 0; i < surfaces.Num(); i++ ) {
		if ( surfaces[i].id == id ) {
			surfaceNum = i;
			return true;
		}
	}
	return false;
}
