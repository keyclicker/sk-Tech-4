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

#include "../../../idlib/precompiled.h"

#include "../../../renderer/tr_local.h"

#include <vector>

/*
==============================================================================

    renderbump

    Renders the normal map of a low poly model from a high poly one. The
    material of a surface has a renderbump command that names both.

    To make ray-tracing into the high poly mesh efficient, we preconstruct
    a 3D hash table of the triangles that need to be tested for a given source
    point.

    This task is easier than a general ray tracing optimization, because we
    known that all of the triangles are going to be "near" the source point.

    traceFrac determines the maximum distance in any direction that a trace
    will go. It is expressed as a fraction of the largest axis of the bounding
    box, so it doesn't matter what units are used for modeling.

==============================================================================
*/

#define HASH_AXIS_BINS 100

// what is left between the triangles
const byte EMPTY = 128;

/*
================
highMesh_t

All the triangles of a high poly model
================
*/
struct highMesh_t {
	struct triangle_t {
		int  indexes[3];
		bool nullNormal; // no light should reflect from it
	};

	idList<idDrawVert> verts;
	idList<triangle_t> triangles;
	idList<idPlane>    planes;
	idBounds           bounds;

	explicit highMesh_t( const char *name );
};

/*
================
highMesh_t::highMesh_t
================
*/
highMesh_t::highMesh_t( const char *name ) {
	common->Printf( "loading %s...\n", name );

	// load the source in "fastload" mode, because we don't
	// need tangent and shadow information
	const auto freeModel = []( idRenderModel *model ) {
		renderModelManager->FreeModel( model );
	};
	const std::unique_ptr<idRenderModel, decltype( freeModel )> model(
		renderModelManager->AllocModel(), freeModel );

	model->PartialInitFromFile( name );
	if ( model->IsDefaultModel() ) {
		common->Error( "failed to load %s", name );
	}

	bounds.Clear();

	for ( int i = 0; i < model->NumSurfaces(); i++ ) {
		const modelSurface_t *const surf = model->Surface( i );
		srfTriangles_t *const       tri = surf->geometry;
		const int                   firstVert = verts.Num();
		const bool                  nullNormal =
			( surf->shader->GetSurfaceFlags() & SURF_NULLNORMAL ) != 0;

		R_DeriveFacePlanes( tri );
		if ( tri->generateNormals ) {
			R_CreateVertexNormals( tri );
		}

		verts.Resize( firstVert + tri->numVerts );
		for ( int j = 0; j < tri->numVerts; j++ ) {
			verts.Append( tri->verts[j] );
			bounds.AddPoint( tri->verts[j].xyz );
		}

		triangles.Resize( triangles.Num() + tri->numIndexes / 3 );
		planes.Resize( triangles.Num() + tri->numIndexes / 3 );
		for ( int j = 0; j < tri->numIndexes; j += 3 ) {
			triangles.Append( { { int( firstVert + tri->indexes[j + 0] ),
									int( firstVert + tri->indexes[j + 1] ),
									int( firstVert + tri->indexes[j + 2] ) },
				nullNormal } );
			planes.Append( tri->facePlanes[j / 3] );
		}
	}

	if ( triangles.Num() == 0 ) {
		common->Error( "%s has no triangles", name );
	}
}

/*
==============================================================================

    Tracing

==============================================================================
*/

/*
================
idTriHash

Sorts the triangles of a mesh into bins by where they are
================
*/
class idTriHash {
public:
	explicit idTriHash( const highMesh_t &mesh );

	// finds the best surface normal in the high poly mesh for a ray coming from
	// the surface of the low poly mesh, up to maxDist in front of it or behind.
	// Returns false if the trace doesn't hit anything
	bool Sample( const idVec3 &point, const idVec3 &direction, float maxDist,
		idVec3 &sampledNormal, byte sampledColor[4] );

private:
	struct triLink_t {
		int faceNum;
		int nextLink;
	};

	struct binLink_t {
		int triLink = -1;
		int rayNumber = -1; // don't need to test again if still on same ray
	};

	const highMesh_t &mesh;
	idVec3            binSize;
	int               rayNumber = 0;
	idList<triLink_t> links;
	idList<binLink_t> bins;

	binLink_t &Bin( int x, int y, int z ) {
		return bins[( x * HASH_AXIS_BINS + y ) * HASH_AXIS_BINS + z];
	}

	bool TraceToMeshFace( int faceNum, float minDist, float maxDist,
		const idVec3 &point, const idVec3 &normal, float &dist,
		idVec3 &sampledNormal, byte sampledColor[4] ) const;
};

/*
================
idTriHash::idTriHash
================
*/
idTriHash::idTriHash( const highMesh_t &mesh ) : mesh( mesh ) {
	const idBounds &bounds = mesh.bounds;

	// divide each axis as needed
	for ( int i = 0; i < 3; i++ ) {
		binSize[i] = ( bounds[1][i] - bounds[0][i] ) / HASH_AXIS_BINS;
		if ( binSize[i] <= 0 ) {
			common->Error( "renderbump: bad bounds: (%s) to (%s)",
				bounds[0].ToString(), bounds[1].ToString() );
		}
	}

	bins.SetNum( HASH_AXIS_BINS * HASH_AXIS_BINS * HASH_AXIS_BINS );
	links.SetGranularity( 0x40000 );

	// for each triangle, place a triLink in each bin that might reference it
	for ( int i = 0; i < mesh.triangles.Num(); i++ ) {
		idBounds triBounds;
		int      iBounds[2][3];

		triBounds.Clear();
		for ( const int index : mesh.triangles[i].indexes ) {
			triBounds.AddPoint( mesh.verts[index].xyz );
		}

		for ( int j = 0; j < 3; j++ ) {
			// one more on the low side, in case of a rounding error
			const int low = ( triBounds[0][j] - bounds[0][j] ) / binSize[j];
			const int high = ( triBounds[1][j] - bounds[0][j] ) / binSize[j];

			iBounds[0][j] = idMath::ClampInt( 0, HASH_AXIS_BINS - 1, low - 1 );
			iBounds[1][j] = idMath::ClampInt( 0, HASH_AXIS_BINS - 1, high );
		}

		for ( int x = iBounds[0][0]; x <= iBounds[1][0]; x++ ) {
			for ( int y = iBounds[0][1]; y <= iBounds[1][1]; y++ ) {
				for ( int z = iBounds[0][2]; z <= iBounds[1][2]; z++ ) {
					binLink_t &bin = Bin( x, y, z );
					bin.triLink = links.Append( { i, bin.triLink } );
				}
			}
		}
	}

	common->Printf(
		"%i triangles made %i links\n", mesh.triangles.Num(), links.Num() );
}

/*
=================
idTriHash::TraceToMeshFace

Returns true and the distance from the point to the intersection if it is
between the two
=================
*/
bool idTriHash::TraceToMeshFace( int faceNum, float minDist, float maxDist,
	const idVec3 &point, const idVec3 &normal, float &dist,
	idVec3 &sampledNormal, byte sampledColor[4] ) const {
	const int *const  indexes = mesh.triangles[faceNum].indexes;
	const idDrawVert &a = mesh.verts[indexes[0]];
	const idDrawVert &b = mesh.verts[indexes[1]];
	const idDrawVert &c = mesh.verts[indexes[2]];
	const idPlane    &plane = mesh.planes[faceNum];

	// only test against planes facing the same direction as our normal
	const float d = plane.Normal() * normal;
	if ( d <= 0.0001f ) {
		return false;
	}

	// find the point of impact on the plane
	const float planeDist = plane.Distance( point ) / -d;

	// if this would be beyond our requested trace distance,
	// don't even check it
	if ( planeDist > maxDist || planeDist < minDist ) {
		return false;
	}

	// if normal is inside all edge planes, this face is hit
	const idVec3 dirA = a.xyz - point;
	const idVec3 dirB = b.xyz - point;
	const idVec3 dirC = c.xyz - point;

	if ( normal * dirA.Cross( dirB ) > 0.0f
		|| normal * dirB.Cross( dirC ) > 0.0f
		|| normal * dirC.Cross( dirA ) > 0.0f ) {
		return false;
	}

	// calculate barycentric coordinates of the impact point
	// on the high poly triangle
	const idVec3 testVert = point + planeDist * normal;
	const float  baseArea = idWinding::TriangleArea( a.xyz, b.xyz, c.xyz );
	const float  bary[3] = {
        idWinding::TriangleArea( testVert, b.xyz, c.xyz ) / baseArea,
        idWinding::TriangleArea( a.xyz, testVert, c.xyz ) / baseArea,
        idWinding::TriangleArea( a.xyz, b.xyz, testVert ) / baseArea,
	};

	if ( bary[0] + bary[1] + bary[2] > 1.1 ) {
		return false;
	}

	// triangularly interpolate the normals to the sample point
	sampledNormal =
		bary[0] * a.normal + bary[1] * b.normal + bary[2] * c.normal;
	sampledNormal.Normalize();

	for ( int i = 0; i < 4; i++ ) {
		sampledColor[i] =
			bary[0] * a.color[i] + bary[1] * b.color[i] + bary[2] * c.color[i];
	}

	dist = planeDist;
	return true;
}

/*
================
idTriHash::Sample
================
*/
bool idTriHash::Sample( const idVec3 &point, const idVec3 &direction,
	float maxDist, idVec3 &sampledNormal, byte sampledColor[4] ) {
	// we allow non-normalized directions on input
	idVec3 normal = direction;
	normal.Normalize();

	// step no further than the size of a bin
	int numSteps = 100;
	for ( int i = 0; i < 3; i++ ) {
		numSteps = Max<int>( numSteps,
			ceil( idMath::Fabs( normal[i] ) * 2.0f * maxDist / binSize[i] ) );
	}

	// increment our uniqueness counter
	rayNumber++;

	float bestDist = -maxDist;
	bool  hit = false;

	sampledNormal = vec3_origin;

	// this is a pretty damn lazy way to walk through a 3D grid, and has a (very
	// slight) chance of missing a triangle in a corner crossing case
	for ( int i = 0; i < numSteps; i++ ) {
		const idVec3 p = point - mesh.bounds[0]
			+ normal * ( -1.0 + 2.0 * i / numSteps ) * maxDist;
		const float x = floor( p[0] / binSize[0] );
		const float y = floor( p[1] / binSize[1] );
		const float z = floor( p[2] / binSize[2] );

		if ( x < 0 || x >= HASH_AXIS_BINS || y < 0 || y >= HASH_AXIS_BINS
			|| z < 0 || z >= HASH_AXIS_BINS ) {
			continue;
		}

		binLink_t &bin = Bin( x, y, z );
		if ( bin.rayNumber == rayNumber ) {
			continue; // already tested this block
		}
		bin.rayNumber = rayNumber;

		// the one that is the furthest out counts
		for ( int j = bin.triLink; j != -1; j = links[j].nextLink ) {
			if ( TraceToMeshFace( links[j].faceNum, bestDist, maxDist, point,
					 normal, bestDist, sampledNormal, sampledColor ) ) {
				hit = true;
			}
		}
	}

	return hit;
}

/*
==============================================================================

    Images, RGBA

==============================================================================
*/

/*
================
WrapTexel

Texture coordinates repeat
================
*/
static int WrapTexel( int texel, int size ) {
	texel %= size;
	return texel < 0 ? texel + size : texel;
}

/*
================
IsEmpty
================
*/
static bool IsEmpty( const byte *texel ) {
	return texel[0] == EMPTY && texel[1] == EMPTY && texel[2] == EMPTY;
}

/*
================
OutlineMap

Puts a single pixel border around all non-empty pixels
Does NOT copy the alpha channel, so it can be used as
an alpha test map.
================
*/
static void OutlineMap(
	idList<byte> &data, int width, int height, bool isNormalMap ) {
	const idList<byte> orig = data;

	for ( int x = 0; x < width; x++ ) {
		for ( int y = 0; y < height; y++ ) {
			byte *const out = &data[( y * width + x ) * 4];
			if ( !IsEmpty( out ) ) {
				continue;
			}

			// add up the neighbors
			idVec3 sum = vec3_origin;
			int    count = 0;

			for ( int k = -1; k < 2; k++ ) {
				for ( int l = -1; l < 2; l++ ) {
					const int   row = WrapTexel( y + l, height );
					const int   column = WrapTexel( x + k, width );
					const byte *in = &orig[( row * width + column ) * 4];

					if ( IsEmpty( in ) ) {
						continue;
					}

					const int zero = isNormalMap ? 128 : 0;
					sum[0] += in[0] - zero;
					sum[1] += in[1] - zero;
					sum[2] += in[2] - zero;
					count++;
				}
			}

			if ( !count ) {
				continue;
			}

			if ( isNormalMap ) {
				if ( sum.Normalize() < 0.5 ) {
					continue; // no valid samples
				}
				sum = idVec3( 128, 128, 128 ) + 127 * sum;
			} else {
				sum *= 1.0 / count;
			}

			out[0] = sum[0];
			out[1] = sum[1];
			out[2] = sum[2];
		}
	}
}

/*
================
StoreNormal
================
*/
static void StoreNormal( byte *texel, const idVec3 &normal ) {
	texel[0] = 128 + 127 * normal[0];
	texel[1] = 128 + 127 * normal[1];
	texel[2] = 128 + 127 * normal[2];
	texel[3] = 255;
}

/*
================
WriteMap

The name is that of another file with something at the end
================
*/
static void WriteMap( const char *name, const char *suffix,
	const idList<byte> &data, int width, int height ) {
	idStr filename = name;
	filename.StripFileExtension();
	filename += suffix;

	common->Printf( "writing %s (%i,%i)\n", filename.c_str(), width, height );
	R_WriteTGA( filename, data.Ptr(), width, height );
}

/*
==============================================================================

    renderBump_t

    An image that one or more surfaces of the low poly model use

==============================================================================
*/

struct renderBump_t {
	idStr outputName;
	idStr highName;
	int   width = 512;
	int   height = 512;
	int   antiAlias = 1;
	int   outline = 8;
	bool  saveGlobalMap = false;
	bool  saveColorMap = false;
	float traceFrac = 0.05f;
	float traceDist = 0.0f;

	std::unique_ptr<highMesh_t> mesh; // high poly mesh
	std::unique_ptr<idTriHash>  hash;

	idList<byte> localPic;  // the normal map
	idList<byte> globalPic; // object space, not surface space
	idList<byte> colorPic;  // for artist reference

	// starts out -1 for untraced, for each texel, 0 = true interior, >0 =
	// off-edge rasterization
	idList<float> edgeDistances;

	bool Parse( const char *cmdLine );
	void Init();
	void RasterizeTriangle( const srfTriangles_t *lowMesh,
		const idList<idVec3> &lowMeshNormals, int lowFaceNum );
	void RenderTriangles( srfTriangles_t *lowMesh );
	void Write();
};

/*
===============
renderBump_t::Parse

Returns false if there is nothing to do
===============
*/
bool renderBump_t::Parse( const char *cmdLine ) {
	idCmdArgs args;
	args.TokenizeString( cmdLine, false );

	if ( args.Argc() < 2 ) {
		return false;
	}

	int i;
	for ( i = 0; i < args.Argc() - 2; i++ ) {
		// the dash may stand alone
		const char *s = args.Argv( i );
		if ( s[0] == '-' ) {
			i++;
			s = args.Argv( i );
			if ( s[0] == '\0' ) {
				continue;
			}
		}

		if ( !idStr::Icmp( s, "size" ) ) {
			width = atoi( args.Argv( i + 1 ) );
			height = atoi( args.Argv( i + 2 ) );
			i += 2;
		} else if ( !idStr::Icmp( s, "trace" ) ) {
			traceFrac = atof( args.Argv( i + 1 ) );
			i += 1;
		} else if ( !idStr::Icmp( s, "globalMap" ) ) {
			saveGlobalMap = true;
		} else if ( !idStr::Icmp( s, "colorMap" ) ) {
			saveColorMap = true;
		} else if ( !idStr::Icmp( s, "outline" ) ) {
			outline = atoi( args.Argv( i + 1 ) );
			i += 1;
		} else if ( !idStr::Icmp( s, "aa" ) ) {
			antiAlias = atoi( args.Argv( i + 1 ) );
			i += 1;
		} else {
			common->Printf( "WARNING: Unknown option \"%s\"\n", s );
			break;
		}
	}

	const int MAX_SIZE = 8192;
	if ( i != args.Argc() - 2 || width < 1 || width > MAX_SIZE || height < 1
		|| height > MAX_SIZE || antiAlias < 0 || antiAlias > 2 ) {
		common->Error( "usage: renderBump [-size width height] [-aa <0-2>] "
					   "[globalMap] [colorMap] [-trace <0.01 - 1.0>] "
					   "[-outline <pixels>] normalMapImageFile "
					   "highPolyAseFile" );
	}

	outputName = args.Argv( i );
	highName = args.Argv( i + 1 );

	// adjust size for anti-aliasing
	width <<= antiAlias;
	height <<= antiAlias;

	return true;
}

/*
===============
renderBump_t::Init
===============
*/
void renderBump_t::Init() {
	mesh = std::make_unique<highMesh_t>( highName );

	// create a face hash table to accelerate the tracing
	hash = std::make_unique<idTriHash>( *mesh );

	// the traceDist will be the traceFrac times the larges bounds axis
	for ( int i = 0; i < 3; i++ ) {
		traceDist = Max( traceDist,
			traceFrac * ( mesh->bounds[1][i] - mesh->bounds[0][i] ) );
	}
	common->Printf(
		"trace fraction %4.2f = %6.2f model units\n", traceFrac, traceDist );

	// the artists use the alpha for masking traced pixels sometimes
	const int numTexels = width * height;
	localPic.Resize( numTexels * 4 );
	for ( int i = 0; i < numTexels; i++ ) {
		localPic.Append( EMPTY );
		localPic.Append( EMPTY );
		localPic.Append( EMPTY );
		localPic.Append( 0 );
	}
	globalPic = localPic;
	colorPic = localPic;

	edgeDistances.AssureSize( numTexels, -1.0f ); // not traced yet
}

/*
=============
TriTextureArea

This may be negative
=============
*/
static float TriTextureArea(
	const idVec2 &a, const idVec2 &b, const idVec2 &c ) {
	const idVec3 d1( b[0] - a[0], b[1] - a[1], 0 );
	const idVec3 d2( c[0] - a[0], c[1] - a[1], 0 );
	const idVec3 cross = d1.Cross( d2 );
	const float  area = 0.5 * cross.Length();

	return cross[2] < 0 ? -area : area;
}

/*
================
renderBump_t::RasterizeTriangle

It is ok for the texcoords to wrap around, the rasterization
will deal with it properly.
================
*/
void renderBump_t::RasterizeTriangle( const srfTriangles_t *lowMesh,
	const idList<idVec3> &lowMeshNormals, int lowFaceNum ) {
	const glIndex_t *const indexes = lowMesh->indexes + lowFaceNum * 3;

	// this is a brain-dead rasterizer, but compared to the ray trace,
	// nothing we do here is going to matter performance-wise

	// adjust for resolution and texel centers
	idVec2 verts[3];
	for ( int i = 0; i < 3; i++ ) {
		const idVec2 &st = lowMesh->verts[indexes[i]].st;
		verts[i].Set( st[0] * width - 0.5, st[1] * height - 0.5 );
	}

	const float baseArea = TriTextureArea( verts[0], verts[1], verts[2] );
	if ( baseArea == 0 ) {
		return;
	}

	// we intentionally rasterize somewhat outside the triangles, so
	// the bilerp support texels (which may be anti-aliased down)
	// are not just duplications of what is on the interior
	const float edgeOverlap = 4.0;

	int ibounds[2][2];
	for ( int i = 0; i < 2; i++ ) {
		ibounds[0][i] = floor(
			Min3( verts[0][i], verts[1][i], verts[2][i] ) - edgeOverlap );
		ibounds[1][i] =
			ceil( Max3( verts[0][i], verts[1][i], verts[2][i] ) + edgeOverlap );
	}

	// calculate edge vectors
	float edge[3][3];
	for ( int i = 0; i < 3; i++ ) {
		const idVec2 &v1 = verts[i];
		const idVec2 &v2 = verts[( i + 1 ) % 3];

		edge[i][0] = v2[1] - v1[1];
		edge[i][1] = v1[0] - v2[0];
		const float len =
			sqrt( edge[i][0] * edge[i][0] + edge[i][1] * edge[i][1] );
		edge[i][0] /= len;
		edge[i][1] /= len;
		edge[i][2] = -( v1[0] * edge[i][0] + v1[1] * edge[i][1] );
	}

	// iterate over the bounding box, testing against edge vectors
	for ( int i = ibounds[0][1]; i < ibounds[1][1]; i++ ) {
		for ( int j = ibounds[0][0]; j < ibounds[1][0]; j++ ) {
			const int texel =
				WrapTexel( i, height ) * width + WrapTexel( j, width );
			float &edgeDistance = edgeDistances[texel];

			// if this texel has already been filled by a true interior pixel,
			// don't overwrite it
			if ( edgeDistance == 0 ) {
				continue;
			}

			// check against the three edges to see if the pixel is inside the
			// triangle
			float dists[3];
			for ( int k = 0; k < 3; k++ ) {
				dists[k] = i * edge[k][1] + j * edge[k][0] + edge[k][2];
			}

			// the edge polarities might be either way
			const float minDist = Min3( dists[0], dists[1], dists[2] );
			const float maxDist = Max3( dists[0], dists[1], dists[2] );
			if ( minDist < -edgeOverlap && maxDist > edgeOverlap ) {
				continue;
			}

			// if this texel has already been filled by another edge pixel,
			// don't overwrite it
			const bool edgeTexel = minDist < 0 && maxDist > 0;
			if ( edgeTexel && edgeDistance == 1 ) {
				continue;
			}

			// calculate the barycentric coordinates in the triangle for this
			// sample
			const idVec2 testVert( j, i );
			const float  bary[3] = {
                TriTextureArea( testVert, verts[1], verts[2] ) / baseArea,
                TriTextureArea( verts[0], testVert, verts[2] ) / baseArea,
                TriTextureArea( verts[0], verts[1], testVert ) / baseArea,
			};

			const float totalArea = bary[0] + bary[1] + bary[2];
			if ( totalArea < 0.99 || totalArea > 1.01 ) {
				continue; // should never happen
			}

			// calculate the interpolated xyz, normal, and tangents of this
			// sample
			idVec3 point = vec3_origin;
			idVec3 traceNormal = vec3_origin;
			idMat3 tangentSpace = mat3_zero;

			for ( int k = 0; k < 3; k++ ) {
				const idDrawVert &vert = lowMesh->verts[indexes[k]];

				point += bary[k] * vert.xyz;

				// traceNormal will differ from normal if the surface uses
				// unsmoothedTangents
				traceNormal += bary[k] * lowMeshNormals[indexes[k]];

				tangentSpace[0] += bary[k] * vert.tangents[0];
				tangentSpace[1] += bary[k] * vert.tangents[1];
				tangentSpace[2] += bary[k] * vert.normal;
			}

			// find the best triangle in the high poly model for this
			// sampledNormal will be normalized
			idVec3 sampledNormal;
			byte   sampledColor[4];
			if ( !hash->Sample( point, traceNormal, traceDist, sampledNormal,
					 sampledColor ) ) {
				continue;
			}

			// mark whether this is an interior or edge texel
			edgeDistance = edgeTexel ? 1.0 : 0;

			// fill the object space normal map spot
			StoreNormal( &globalPic[texel * 4], sampledNormal );

			// transform to local tangent space
			tangentSpace.InverseSelf();
			idVec3 localNormal = tangentSpace * sampledNormal;
			localNormal.Normalize();
			StoreNormal( &localPic[texel * 4], localNormal );

			memcpy( &colorPic[texel * 4], sampledColor, 4 );
		}
	}
}

/*
==============
renderBump_t::RenderTriangles
==============
*/
void renderBump_t::RenderTriangles( srfTriangles_t *lowMesh ) {
	// create smoothed normals for the surface, which might be
	// different than the normals at the vertexes if the
	// surface uses unsmoothedNormals, which only takes the
	// normal from a single triangle.  We need properly smoothed
	// normals to make sure that the traces always go off normal
	// to the true surface.
	idList<idVec3> lowMeshNormals;
	lowMeshNormals.AssureSize( lowMesh->numVerts, vec3_origin );

	R_DeriveFacePlanes( lowMesh );

	// recreate, merging the mirrored verts back together
	R_CreateSilIndexes( lowMesh );
	for ( int i = 0; i < lowMesh->numIndexes; i++ ) {
		lowMeshNormals[lowMesh->silIndexes[i]] +=
			lowMesh->facePlanes[i / 3].Normal();
	}

	// normalize and replicate from silIndexes to all indexes
	for ( int i = 0; i < lowMesh->numIndexes; i++ ) {
		idVec3 &normal = lowMeshNormals[lowMesh->indexes[i]];
		normal = lowMeshNormals[lowMesh->silIndexes[i]];
		normal.Normalize();
	}

	// rasterize each low poly face
	for ( int i = 0; i < lowMesh->numIndexes / 3; i++ ) {
		// pump the event loop so the window can be dragged around
		Sys_GenerateEvents();

		RasterizeTriangle( lowMesh, lowMeshNormals, i );
	}
}

/*
==============
renderBump_t::Write
==============
*/
void renderBump_t::Write() {
	int finalWidth = width;
	int finalHeight = height;

	const auto finish = [&]( idList<byte> &pic, bool isNormalMap ) {
		// outline the image several times to help bilinear filtering across
		// disconnected edges, and mip-mapping
		for ( int i = 0; i < outline << antiAlias; i++ ) {
			OutlineMap( pic, width, height, isNormalMap );
		}

		// filter down if we are anti-aliasing
		finalWidth = width;
		finalHeight = height;
		for ( int i = 0; i < antiAlias; i++ ) {
			byte *const half =
				R_MipMap( pic.Ptr(), finalWidth, finalHeight, false );
			finalWidth >>= 1;
			finalHeight >>= 1;

			pic.SetNum( finalWidth * finalHeight * 4 );
			memcpy( pic.Ptr(), half, pic.Num() );
			R_StaticFree( half );
		}
	};

	finish( localPic, true );
	WriteMap( outputName, ".tga", localPic, finalWidth, finalHeight );

	if ( saveGlobalMap ) {
		finish( globalPic, true );
		WriteMap(
			outputName, "_global.tga", globalPic, finalWidth, finalHeight );
	}

	if ( saveColorMap ) {
		finish( colorPic, false );
		WriteMap( outputName, "_color.tga", colorPic, finalWidth, finalHeight );
	}
}

/*
==============
RenderBump_f
==============
*/
void RenderBump_f( const idCmdArgs &args ) {
	// there should be a single parameter, the filename for a game loadable
	// low-poly model
	if ( args.Argc() != 2 ) {
		common->Error( "Usage: renderbump <lowPolyModel>" );
	}

	common->Printf( "----- Renderbump %s -----\n", args.Argv( 1 ) );

	const int startTime = Sys_Milliseconds();

	// get the lowPoly model
	idRenderModel *lowPoly = renderModelManager->CheckModel( args.Argv( 1 ) );
	if ( !lowPoly ) {
		common->Error( "Can't load model %s", args.Argv( 1 ) );
	}

	std::vector<renderBump_t> renderBumps;

	for ( int i = 0; i < lowPoly->NumSurfaces(); i++ ) {
		const modelSurface_t *const ms = lowPoly->Surface( i );
		const char *const           cmdLine = ms->shader->GetRenderBump();

		common->Printf( "surface %i, shader %s\nrenderBump = %s ", i,
			ms->shader->GetName(), cmdLine );

		if ( !ms->geometry ) {
			common->Printf( "(no geometry)\n" );
			continue;
		}

		renderBump_t opt;
		if ( !opt.Parse( cmdLine ) ) {
			common->Printf( "(no action)\n" );
			continue;
		}

		common->Printf( "(rendering)\n" );

		// see if we already have a renderbump going for another surface that
		// this should use
		auto rb = std::ranges::find_if(
			renderBumps, [&]( const renderBump_t &other ) {
				return !other.outputName.Icmp( opt.outputName );
			} );

		if ( rb == renderBumps.end() ) {
			opt.Init();
			renderBumps.push_back( std::move( opt ) );
			rb = renderBumps.end() - 1;
		} else {
			// all the other parameters must match, or it is an error
			if ( rb->highName.Icmp( opt.highName ) || rb->width != opt.width
				|| rb->height != opt.height || rb->antiAlias != opt.antiAlias
				|| rb->traceFrac != opt.traceFrac ) {
				common->Error( "mismatched renderbump parameters on image %s",
					rb->outputName.c_str() );
			}

			// one surface that wants them is enough
			rb->saveGlobalMap |= opt.saveGlobalMap;
			rb->saveColorMap |= opt.saveColorMap;
			rb->outline = Max( rb->outline, opt.outline );
		}

		// render the triangles for this surface
		rb->RenderTriangles( ms->geometry );
	}

	//
	// anti-alias and write out all renderbumps that we have completed
	//
	for ( renderBump_t &rb : renderBumps ) {
		rb.Write();
	}

	common->Printf( "%5.2f seconds for renderBump\n",
		( Sys_Milliseconds() - startTime ) / 1000.0 );
	common->Printf( "---------- RenderBump Completed ----------\n" );
}

/*
==============================================================================

    renderbumpFlat

    The normal map of a high poly model that is flat, on the XZ plane. It is
    drawn the way it looks from the front.

==============================================================================
*/

/*
================
idFlatImage

Draws triangles, a sample for each pixel
================
*/
class idFlatImage {
public:
	idFlatImage( int width, int height ) : width( width ), height( height ) {}

	void Clear();
	void DrawTriangle( const idVec3 verts[3], const idVec3 colors[3] );

	idList<byte> pixels; // RGBA, the alpha is 255 where something is drawn

private:
	const int     width;
	const int     height;
	idList<float> depth;
};

/*
================
idFlatImage::Clear
================
*/
void idFlatImage::Clear() {
	pixels.SetNum( width * height * 4 );
	for ( int i = 0; i < pixels.Num(); i++ ) {
		pixels[i] = ( i & 3 ) == 3 ? 0 : EMPTY;
	}

	depth.SetNum( width * height );
	std::fill( depth.begin(), depth.end(), idMath::INFINITY );
}

/*
================
idFlatImage::DrawTriangle

The vertexes are in pixels from the upper left corner, and the depth. Colors
are 0 to 1. Only draws the triangles that face the viewer.
================
*/
void idFlatImage::DrawTriangle(
	const idVec3 verts[3], const idVec3 colors[3] ) {
	const float area = TriTextureArea(
		verts[0].ToVec2(), verts[1].ToVec2(), verts[2].ToVec2() );
	if ( area <= 0 ) {
		return;
	}

	idBounds bounds;
	bounds.Clear();
	for ( int i = 0; i < 3; i++ ) {
		bounds.AddPoint( verts[i] );
	}

	const int minX = Max<int>( floor( bounds[0].x ), 0 );
	const int minY = Max<int>( floor( bounds[0].y ), 0 );
	const int maxX = Min<int>( ceil( bounds[1].x ), width );
	const int maxY = Min<int>( ceil( bounds[1].y ), height );

	for ( int y = minY; y < maxY; y++ ) {
		for ( int x = minX; x < maxX; x++ ) {
			const idVec2 center( x + 0.5f, y + 0.5f );
			float        bary[3];

			for ( int i = 0; i < 3; i++ ) {
				bary[i] = TriTextureArea( center, verts[( i + 1 ) % 3].ToVec2(),
							  verts[( i + 2 ) % 3].ToVec2() )
					/ area;
			}
			if ( bary[0] < 0 || bary[1] < 0 || bary[2] < 0 ) {
				continue;
			}

			const float z = bary[0] * verts[0].z + bary[1] * verts[1].z
				+ bary[2] * verts[2].z;
			if ( z > depth[y * width + x] ) {
				continue;
			}
			depth[y * width + x] = z;

			const idVec3 color =
				bary[0] * colors[0] + bary[1] * colors[1] + bary[2] * colors[2];
			byte *const pixel = &pixels[( y * width + x ) * 4];
			for ( int i = 0; i < 3; i++ ) {
				pixel[i] = idMath::ClampFloat( 0, 1, color[i] ) * 255 + 0.5f;
			}
			pixel[3] = 255;
		}
	}
}

/*
==============
RenderBumpFlat_f
==============
*/
void RenderBumpFlat_f( const idCmdArgs &args ) {
	int width = 256;
	int height = 256;
	int onArg = 1;

	if ( args.Argc() == 5 || args.Argc() == 6 ) {
		// the dash may stand alone
		if ( args.Argc() == 6 && !idStr::Cmp( args.Argv( 1 ), "-" ) ) {
			onArg++;
		}
		if ( !idStr::Icmp( args.Argv( onArg ), "size" )
			|| !idStr::Icmp( args.Argv( onArg ), "-size" ) ) {
			width = atoi( args.Argv( onArg + 1 ) );
			height = atoi( args.Argv( onArg + 2 ) );
			onArg += 3;
		}
	}

	if ( onArg != args.Argc() - 1 || width < 1 || height < 1 ) {
		common->Error( "usage: renderBumpFlat [-size width height] asefile" );
	}

	common->Printf( "Final image size: %i, %i\n", width, height );

	const idStr      source = args.Argv( onArg );
	const highMesh_t mesh( source );

	const float scaleX = width / ( mesh.bounds[1].x - mesh.bounds[0].x );
	const float scaleZ = height / ( mesh.bounds[1].z - mesh.bounds[0].z );

	// flat maps are automatically anti-aliased
	const int NUM_SAMPLES = 16;

	idFlatImage image( width, height );
	idList<int> normalSum;
	idList<int> colorSum;

	normalSum.AssureSize( width * height * 4, 0 );
	colorSum.AssureSize( width * height * 4, 0 );

	for ( int sample = 0; sample < NUM_SAMPLES; sample++ ) {
		const float xOff = ( sample & 3 ) / 4.0f;
		const float yOff = ( sample / 4 ) / 4.0f;

		const auto draw = [&]( const auto &getColor ) {
			image.Clear();
			for ( const highMesh_t::triangle_t &tri : mesh.triangles ) {
				idVec3 verts[3];
				idVec3 colors[3];

				for ( int i = 0; i < 3; i++ ) {
					const idDrawVert &vert = mesh.verts[tri.indexes[i]];

					verts[i].x =
						( vert.xyz.x - mesh.bounds[0].x ) * scaleX + xOff;
					verts[i].y =
						( mesh.bounds[1].z - vert.xyz.z ) * scaleZ - yOff;
					verts[i].z = vert.xyz.y;
					colors[i] = getColor( tri, vert );
				}
				image.DrawTriangle( verts, colors );
			}
		};

		//
		// the normal map, smooth shaded from the vertex normals
		//
		draw( []( const highMesh_t::triangle_t &tri, const idDrawVert &vert ) {
			// NULLNORMAL is used by the artists to force an
			// area to reflect no light at all
			if ( tri.nullNormal ) {
				return idVec3( 0.5f, 0.5f, 0.5f );
			}

			// we are going to flip the normal Z direction
			return idVec3( 0.5f + 0.5f * vert.normal.x,
				0.5f - 0.5f * vert.normal.z, 0.5f - 0.5f * vert.normal.y );
		} );

		for ( int i = 0; i < image.pixels.Num(); i += 4 ) {
			byte *const pixel = &image.pixels[i];
			if ( IsEmpty( pixel ) ) {
				continue;
			}

			idVec3 normal( pixel[0] - 128, pixel[1] - 128, pixel[2] - 128 );
			normal.Normalize();
			StoreNormal( pixel, normal );
		}

		// outline into non-drawn areas
		for ( int i = 0; i < 8; i++ ) {
			OutlineMap( image.pixels, width, height, true );
		}

		for ( int i = 0; i < normalSum.Num(); i++ ) {
			normalSum[i] += image.pixels[i];
		}

		//
		// just render the surface color for artist visualization
		//
		draw( []( const highMesh_t::triangle_t &tri, const idDrawVert &vert ) {
			return idVec3( vert.color[0], vert.color[1], vert.color[2] )
				/ 255.0f;
		} );

		for ( int i = 0; i < colorSum.Num(); i++ ) {
			colorSum[i] += image.pixels[i];
		}
	}

	// scale the sum buffers back down to the sample buffer
	// we allow this to denormalize
	const auto write = [&]( const idList<int> &sum, const char *suffix ) {
		for ( int i = 0; i < sum.Num(); i++ ) {
			image.pixels[i] = sum[i] / NUM_SAMPLES;
		}
		WriteMap( source, suffix, image.pixels, width, height );
	};

	write( colorSum, "_color.tga" );
	write( normalSum, "_local.tga" );
}
