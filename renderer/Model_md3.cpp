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

#include "tr_local.h"
#include "Model_local.h"
#include "Model_md3.h"

/***********************************************************************

    idMD3Mesh

***********************************************************************/

idRenderModelMD3::~idRenderModelMD3() {
	Mem_Free( md3 );
}

/*
=================
idRenderModelMD3::Validate

All the counts and offsets of the file, everything after this trusts them.
Returns what is wrong, or null
=================
*/
const char *idRenderModelMD3::Validate( int size ) const {
	// a list of things, from an offset that counts from the base
	auto inFile = [&]( const void *base, int ofs, int64_t count, int length ) {
		const int64_t start =
			reinterpret_cast<const byte *>( base ) - (const byte *)md3 + ofs;

		return ofs >= 0 && count >= 0 && ofs % 4 == 0
			&& start + count * length <= size;
	};

	if ( md3->version != MD3_VERSION ) {
		return va(
			"has wrong version (%i should be %i)", md3->version, MD3_VERSION );
	}
	if ( md3->numFrames < 1 ) {
		return "has no frames";
	}
	if ( !inFile( md3, md3->ofsFrames, md3->numFrames, sizeof( md3Frame_t ) )
		|| md3->numSurfaces < 0 ) {
		return "is cut off";
	}

	const byte *data = (const byte *)md3;
	const byte *next = data + md3->ofsSurfaces;
	if ( !inFile( md3, md3->ofsSurfaces, 0, 0 ) ) {
		return "is cut off";
	}

	for ( int i = 0; i < md3->numSurfaces; i++ ) {
		const md3Surface_t *surf = (const md3Surface_t *)next;

		if ( !inFile( surf, 0, 1, sizeof( md3Surface_t ) ) ) {
			return "is cut off";
		}
		if ( surf->numVerts < 0 || surf->numVerts > SHADER_MAX_VERTEXES ) {
			return va( "has more than %i verts on a surface (%i)",
				SHADER_MAX_VERTEXES, surf->numVerts );
		}
		if ( surf->numTriangles < 0
			|| surf->numTriangles > SHADER_MAX_INDEXES / 3 ) {
			return va( "has more than %i triangles on a surface (%i)",
				SHADER_MAX_INDEXES / 3, surf->numTriangles );
		}

		const int64_t numXyz =
			static_cast<int64_t>( surf->numVerts ) * md3->numFrames;
		if ( !inFile( surf, surf->ofsShaders, surf->numShaders,
				 sizeof( md3Shader_t ) )
			|| !inFile( surf, surf->ofsTriangles, surf->numTriangles,
				sizeof( md3Triangle_t ) )
			|| !inFile( surf, surf->ofsSt, surf->numVerts, sizeof( md3St_t ) )
			|| !inFile(
				surf, surf->ofsXyzNormals, numXyz, sizeof( md3XyzNormal_t ) )
			|| !inFile( surf, surf->ofsEnd, 0, 0 ) ) {
			return "is cut off";
		}

		const int *indexes =
			(const int *)( (const byte *)surf + surf->ofsTriangles );
		for ( int j = 0; j < surf->numTriangles * 3; j++ ) {
			if ( indexes[j] < 0 || indexes[j] >= surf->numVerts ) {
				return "has bad vertex indexes";
			}
		}

		next += surf->ofsEnd;
	}
	return nullptr;
}

/*
=================
idRenderModelMD3::InitFromFile

The file is kept as it is: like the engine, it is little endian
=================
*/
void idRenderModelMD3::InitFromFile( const char *fileName ) {
	void *buffer;

	InitEmpty( fileName );
	reloadable = true;
	shaders.Clear();
	Mem_Free( md3 );
	md3 = nullptr;

	const int size = fileSystem->ReadFile( fileName, &buffer, &timeStamp );
	if ( !buffer ) {
		MakeDefaultModel();
		return;
	}

	const char *problem = "is cut off";
	if ( size >= static_cast<int>( sizeof( md3Header_t ) ) ) {
		md3 = (md3Header_t *)Mem_Alloc( size );
		memcpy( md3, buffer, size );
		problem = Validate( size );
	}
	fileSystem->FreeFile( buffer );

	if ( problem ) {
		common->Warning( "InitFromFile: %s %s", fileName, problem );
		Mem_Free( md3 );
		md3 = nullptr;
		MakeDefaultModel();
		return;
	}

	// register the shaders
	md3Surface_t *surf = (md3Surface_t *)( (byte *)md3 + md3->ofsSurfaces );
	for ( int i = 0; i < md3->numSurfaces; i++ ) {
		md3Shader_t *shader =
			(md3Shader_t *)( (byte *)surf + surf->ofsShaders );

		for ( int j = 0; j < surf->numShaders; j++, shader++ ) {
			// the name isn't terminated in a damaged file
			shader->name[MAX_MD3PATH - 1] = '\0';
			shader->shaderIndex =
				shaders.AddUnique( declManager->FindMaterial( shader->name ) );
		}

		// find the next surface
		surf = (md3Surface_t *)( (byte *)surf + surf->ofsEnd );
	}
}

/*
=================
idRenderModelMD3::IsDynamicModel
=================
*/
dynamicModel_t idRenderModelMD3::IsDynamicModel() const {
	// a damaged file leaves the static default model
	return md3 ? DM_CACHED : DM_STATIC;
}

/*
=================
idRenderModelMD3::FrameNum

A frame there is, whatever the entity asks for
=================
*/
int idRenderModelMD3::FrameNum( float parm ) const {
	return static_cast<int>(
		idMath::ClampFloat( 0, md3->numFrames - 1, parm ) );
}

/*
=================
idRenderModelMD3::LerpMeshVertexes
=================
*/
void idRenderModelMD3::LerpMeshVertexes( srfTriangles_t *tri,
	const struct md3Surface_t *surf, const float backlerp, const int frame,
	const int oldframe ) const {
	const short *oldXyz, *newXyz;
	float        oldXyzScale, newXyzScale;
	int          vertNum;
	int          numVerts;

	newXyz = (const short *)( (const byte *)surf + surf->ofsXyzNormals )
		+ ( frame * surf->numVerts * 4 );

	newXyzScale = MD3_XYZ_SCALE * ( 1.0 - backlerp );

	numVerts = surf->numVerts;

	if ( backlerp == 0 ) {
		//
		// just copy the vertexes
		//
		for ( vertNum = 0; vertNum < numVerts; vertNum++, newXyz += 4 ) {
			idDrawVert *outvert = &tri->verts[tri->numVerts];

			outvert->xyz.x = newXyz[0] * newXyzScale;
			outvert->xyz.y = newXyz[1] * newXyzScale;
			outvert->xyz.z = newXyz[2] * newXyzScale;

			tri->numVerts++;
		}
	} else {
		//
		// interpolate and copy the vertexes
		//
		oldXyz = (const short *)( (const byte *)surf + surf->ofsXyzNormals )
			+ ( oldframe * surf->numVerts * 4 );

		oldXyzScale = MD3_XYZ_SCALE * backlerp;

		for ( vertNum = 0; vertNum < numVerts;
			vertNum++, oldXyz += 4, newXyz += 4 ) {
			idDrawVert *outvert = &tri->verts[tri->numVerts];

			// interpolate the xyz
			outvert->xyz.x = oldXyz[0] * oldXyzScale + newXyz[0] * newXyzScale;
			outvert->xyz.y = oldXyz[1] * oldXyzScale + newXyz[1] * newXyzScale;
			outvert->xyz.z = oldXyz[2] * oldXyzScale + newXyz[2] * newXyzScale;

			tri->numVerts++;
		}
	}
}

/*
=============
idRenderModelMD3::InstantiateDynamicModel
=============
*/
idRenderModel *idRenderModelMD3::InstantiateDynamicModel(
	const struct renderEntity_t *ent, const struct viewDef_t *view,
	idRenderModel *cachedModel ) {
	int                  i, j;
	float                backlerp;
	int                 *triangles;
	float               *texCoords;
	int                  indexes;
	int                  numVerts;
	md3Surface_t        *surface;
	int                  frame, oldframe;
	idRenderModelStatic *staticModel;

	if ( cachedModel ) {
		delete cachedModel;
		cachedModel = nullptr;
	}

	staticModel = new idRenderModelStatic;
	staticModel->bounds.Clear();

	surface = (md3Surface_t *)( (byte *)md3 + md3->ofsSurfaces );

	// TODO: these need set by an entity
	// probably want to keep frames < 1000 or so
	frame = FrameNum( ent->shaderParms[SHADERPARM_MD3_FRAME] );
	oldframe = FrameNum( ent->shaderParms[SHADERPARM_MD3_LASTFRAME] );
	backlerp = ent->shaderParms[SHADERPARM_MD3_BACKLERP];

	for ( i = 0; i < md3->numSurfaces; i++ ) {
		srfTriangles_t *tri = R_AllocStaticTriSurf();
		R_AllocStaticTriSurfVerts( tri, surface->numVerts );
		R_AllocStaticTriSurfIndexes( tri, surface->numTriangles * 3 );
		tri->bounds.Clear();
		for ( j = 0; j < surface->numVerts; j++ ) {
			tri->verts[j].Clear();
		}

		modelSurface_t surf;

		surf.geometry = tri;

		md3Shader_t *shaders =
			(md3Shader_t *)( (byte *)surface + surface->ofsShaders );
		// FIXME: theoretically there can be multiple shaders?
		surf.shader = surface->numShaders > 0
			? this->shaders[shaders->shaderIndex]
			: tr.defaultMaterial;

		LerpMeshVertexes( tri, surface, backlerp, frame, oldframe );

		triangles = (int *)( (byte *)surface + surface->ofsTriangles );
		indexes = surface->numTriangles * 3;
		for ( j = 0; j < indexes; j++ ) {
			tri->indexes[j] = triangles[j];
		}
		tri->numIndexes += indexes;

		texCoords = (float *)( (byte *)surface + surface->ofsSt );

		numVerts = surface->numVerts;
		for ( j = 0; j < numVerts; j++ ) {
			idDrawVert *stri = &tri->verts[j];
			stri->st[0] = texCoords[j * 2 + 0];
			stri->st[1] = texCoords[j * 2 + 1];
		}

		R_BoundTriSurf( tri );

		// DG: make sure to initialize id; FIXME: or just set id to 0?
		surf.id = staticModel->NumSurfaces();
		staticModel->AddSurface( surf );
		staticModel->bounds.AddPoint( surf.geometry->bounds[0] );
		staticModel->bounds.AddPoint( surf.geometry->bounds[1] );

		// find the next surface
		surface = (md3Surface_t *)( (byte *)surface + surface->ofsEnd );
	}

	return staticModel;
}

/*
=====================
idRenderModelMD3::Bounds
=====================
*/

idBounds idRenderModelMD3::Bounds( const struct renderEntity_t *ent ) const {
	idBounds ret;

	ret.Clear();

	if ( !md3 ) {
		return bounds;
	}

	if ( !ent ) {
		// just give it the editor bounds
		ret.AddPoint( idVec3( -10, -10, -10 ) );
		ret.AddPoint( idVec3( 10, 10, 10 ) );
		return ret;
	}

	md3Frame_t *frame = (md3Frame_t *)( (byte *)md3 + md3->ofsFrames );

	// DG: use bounds of current frame
	frame += FrameNum( ent->shaderParms[SHADERPARM_MD3_FRAME] );

	ret.AddPoint( frame->bounds[0] );
	ret.AddPoint( frame->bounds[1] );

	return ret;
}
