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

#include "../idlib/precompiled.h"

#include "tr_local.h"

/*
================
idRenderWorldLocal::FreeAreas

  the portal areas, their portals and the nodes above them
================
*/
void idRenderWorldLocal::FreeAreas() {
	// free all the portals and check light/model references
	for ( int i = 0; i < numPortalAreas; i++ ) {
		portalArea_t *area;
		portal_t     *portal, *nextPortal;

		area = &portalAreas[i];
		for ( portal = area->portals; portal; portal = nextPortal ) {
			nextPortal = portal->next;
			delete portal->w;
			R_StaticFree( portal );
		}

		// there shouldn't be any remaining lightRefs or entityRefs
		if ( area->lightRefs.areaNext != &area->lightRefs ) {
			common->Error( "FreeWorld: unexpected remaining lightRefs" );
		}
		if ( area->entityRefs.areaNext != &area->entityRefs ) {
			common->Error( "FreeWorld: unexpected remaining entityRefs" );
		}
	}

	if ( portalAreas ) {
		R_StaticFree( portalAreas );
		portalAreas = nullptr;
		numPortalAreas = 0;
		R_StaticFree( areaScreenRect );
		areaScreenRect = nullptr;
	}

	if ( doublePortals ) {
		R_StaticFree( doublePortals );
		doublePortals = nullptr;
		numInterAreaPortals = 0;
	}

	if ( areaNodes ) {
		R_StaticFree( areaNodes );
		areaNodes = nullptr;
		numAreaNodes = 0;
	}
}

/*
================
idRenderWorldLocal::FreeWorld
================
*/
void idRenderWorldLocal::FreeWorld() {
	// this will free all the lightDefs and entityDefs
	FreeDefs();

	FreeAreas();

	// free all the inline idRenderModels
	for ( idRenderModel *localModel : localModels ) {
		renderModelManager->RemoveModel( localModel );
		delete localModel;
	}
	localModels.Clear();

	areaReferenceAllocator.Shutdown();
	interactionAllocator.Shutdown();
	areaNumRefAllocator.Shutdown();

	mapName = "<FREED>";
}

/*
================
idRenderWorldLocal::TouchWorldModels
================
*/
void idRenderWorldLocal::TouchWorldModels() {
	int i;

	for ( i = 0; i < localModels.Num(); i++ ) {
		renderModelManager->CheckModel( localModels[i]->Name() );
	}
}

// More than any map has, and small enough to allocate
static const int MAX_PROC_ELEMENTS = 1 << 24;

/*
================
R_ParseProcInt

  an integer of a .proc file that has to be from 0 to max
================
*/
static int R_ParseProcInt( idLexer *src, const char *what, int max ) {
	const int value = src->ParseInt();

	if ( value < 0 || value > max ) {
		src->Error( "bad %s: %i", what, value );
	}

	return value;
}

/*
================
R_ParseProcIndexes
================
*/
static void R_ParseProcIndexes( idLexer *src, srfTriangles_t *tri ) {
	if ( tri->numIndexes % 3 ) {
		src->Error( "bad number of indexes: %i", tri->numIndexes );
	}

	R_AllocStaticTriSurfIndexes( tri, tri->numIndexes );
	for ( int i = 0; i < tri->numIndexes; i++ ) {
		tri->indexes[i] = R_ParseProcInt( src, "index", tri->numVerts - 1 );
	}
}

/*
================
idRenderWorldLocal::ParseModel
================
*/
idRenderModel *idRenderWorldLocal::ParseModel( idLexer *src ) {
	idToken token;

	src->ExpectTokenString( "{" );

	// parse the name
	src->ExpectAnyToken( &token );

	std::unique_ptr<idRenderModel> model( renderModelManager->AllocModel() );
	model->InitEmpty( token );

	const int numSurfaces =
		R_ParseProcInt( src, "number of surfaces", MAX_PROC_ELEMENTS );
	for ( int i = 0; i < numSurfaces; i++ ) {
		src->ExpectTokenString( "{" );

		src->ExpectAnyToken( &token );

		modelSurface_t surf = {};
		surf.shader = declManager->FindMaterial( token );
		surf.geometry = R_AllocStaticTriSurf();

		const_cast<idMaterial *>( surf.shader )->AddReference();

		// the model frees it, also after an error
		model->AddSurface( surf );

		srfTriangles_t *tri = surf.geometry;

		tri->numVerts =
			R_ParseProcInt( src, "number of vertices", MAX_PROC_ELEMENTS );
		tri->numIndexes =
			R_ParseProcInt( src, "number of indexes", MAX_PROC_ELEMENTS );

		R_AllocStaticTriSurfVerts( tri, tri->numVerts );
		for ( int j = 0; j < tri->numVerts; j++ ) {
			float vec[8];

			src->Parse1DMatrix( 8, vec );

			tri->verts[j].xyz.Set( vec[0], vec[1], vec[2] );
			tri->verts[j].st.Set( vec[3], vec[4] );
			tri->verts[j].normal.Set( vec[5], vec[6], vec[7] );
		}

		R_ParseProcIndexes( src, tri );
		src->ExpectTokenString( "}" );
	}

	src->ExpectTokenString( "}" );

	model->FinishSurfaces();

	return model.release();
}

/*
================
idRenderWorldLocal::ParseShadowModel
================
*/
idRenderModel *idRenderWorldLocal::ParseShadowModel( idLexer *src ) {
	idToken token;

	src->ExpectTokenString( "{" );

	// parse the name
	src->ExpectAnyToken( &token );

	std::unique_ptr<idRenderModel> model( renderModelManager->AllocModel() );
	model->InitEmpty( token );

	srfTriangles_t *tri = R_AllocStaticTriSurf();

	// the bounds that AddSurface adds are known after the vertexes
	std::unique_ptr<srfTriangles_t, void ( * )( srfTriangles_t * )> owner(
		tri, R_FreeStaticTriSurf );

	tri->numVerts =
		R_ParseProcInt( src, "number of vertices", MAX_PROC_ELEMENTS );
	tri->numShadowIndexesNoCaps =
		R_ParseProcInt( src, "number of indexes", MAX_PROC_ELEMENTS );
	tri->numShadowIndexesNoFrontCaps =
		R_ParseProcInt( src, "number of indexes", MAX_PROC_ELEMENTS );
	tri->numIndexes =
		R_ParseProcInt( src, "number of indexes", MAX_PROC_ELEMENTS );
	tri->shadowCapPlaneBits = src->ParseInt();

	if ( tri->numShadowIndexesNoCaps > tri->numIndexes
		|| tri->numShadowIndexesNoFrontCaps > tri->numIndexes ) {
		src->Error( "shadow has more indexes without caps than with them" );
	}

	R_AllocStaticTriSurfShadowVerts( tri, tri->numVerts );
	tri->bounds.Clear();
	for ( int j = 0; j < tri->numVerts; j++ ) {
		idVec3 vec;

		src->Parse1DMatrix( 3, vec.ToFloatPtr() );
		tri->shadowVertexes[j].xyz.Set( vec.x, vec.y, vec.z, 1 );

		tri->bounds.AddPoint( vec );
	}

	R_ParseProcIndexes( src, tri );
	src->ExpectTokenString( "}" );

	// add the completed surface to the model
	modelSurface_t surf = {};
	surf.shader = tr.defaultMaterial;
	surf.geometry = owner.release();
	model->AddSurface( surf );

	// we do NOT do a model->FinishSurfaceces, because we don't need sil edges,
	// planes, tangents, etc.
	//	model->FinishSurfaces();

	return model.release();
}

/*
================
idRenderWorldLocal::SetupAreaRefs
================
*/
void idRenderWorldLocal::SetupAreaRefs() {
	int i;

	connectedAreaNum = 0;
	for ( i = 0; i < numPortalAreas; i++ ) {
		portalAreas[i].areaNum = i;
		portalAreas[i].lightRefs.areaNext = portalAreas[i].lightRefs.areaPrev =
			&portalAreas[i].lightRefs;
		portalAreas[i].entityRefs.areaNext =
			portalAreas[i].entityRefs.areaPrev = &portalAreas[i].entityRefs;
	}
}

/*
================
idRenderWorldLocal::ParseInterAreaPortals
================
*/
void idRenderWorldLocal::ParseInterAreaPortals( idLexer *src ) {
	int i, j;

	src->ExpectTokenString( "{" );

	if ( portalAreas ) {
		src->Error( "interAreaPortals twice" );
	}

	numPortalAreas =
		R_ParseProcInt( src, "number of areas", MAX_PROC_ELEMENTS );
	AllocAreas( numPortalAreas );

	numInterAreaPortals =
		R_ParseProcInt( src, "number of portals", MAX_PROC_ELEMENTS );

	doublePortals = (doublePortal_t *)R_ClearedStaticAlloc(
		numInterAreaPortals * sizeof( doublePortals[0] ) );

	for ( i = 0; i < numInterAreaPortals; i++ ) {
		int        numPoints, a1, a2;
		idWinding *w;
		portal_t  *p;

		numPoints = R_ParseProcInt(
			src, "number of points of a portal", MAX_POINTS_ON_WINDING );
		a1 = R_ParseProcInt( src, "area of a portal", numPortalAreas - 1 );
		a2 = R_ParseProcInt( src, "area of a portal", numPortalAreas - 1 );

		idFixedWinding points;
		points.SetNumPoints( numPoints );
		for ( j = 0; j < numPoints; j++ ) {
			src->Parse1DMatrix( 3, points[j].ToFloatPtr() );
			// no texture coordinates
			points[j][3] = 0;
			points[j][4] = 0;
		}
		w = points.Copy();

		// add the portal to a1
		p = (portal_t *)R_ClearedStaticAlloc( sizeof( *p ) );
		p->intoArea = a2;
		p->doublePortal = &doublePortals[i];
		p->w = w;
		p->w->GetPlane( p->plane );

		p->next = portalAreas[a1].portals;
		portalAreas[a1].portals = p;

		doublePortals[i].portals[0] = p;

		// reverse it for a2
		p = (portal_t *)R_ClearedStaticAlloc( sizeof( *p ) );
		p->intoArea = a1;
		p->doublePortal = &doublePortals[i];
		p->w = w->Reverse();
		p->w->GetPlane( p->plane );

		p->next = portalAreas[a2].portals;
		portalAreas[a2].portals = p;

		doublePortals[i].portals[1] = p;
	}

	src->ExpectTokenString( "}" );
}

/*
================
idRenderWorldLocal::ParseNodes
================
*/
void idRenderWorldLocal::ParseNodes( idLexer *src ) {
	int i;

	src->ExpectTokenString( "{" );

	if ( areaNodes ) {
		src->Error( "nodes twice" );
	}

	numAreaNodes = R_ParseProcInt( src, "number of nodes", MAX_PROC_ELEMENTS );
	areaNodes = (areaNode_t *)R_ClearedStaticAlloc(
		numAreaNodes * sizeof( areaNodes[0] ) );

	for ( i = 0; i < numAreaNodes; i++ ) {
		areaNode_t *node;

		node = &areaNodes[i];

		src->Parse1DMatrix( 4, node->plane.ToFloatPtr() );

		// another node, always a later one, or an area
		for ( int &child : node->children ) {
			child = src->ParseInt();
			if ( child > 0 ? child <= i || child >= numAreaNodes
						   : child < -MAX_PROC_ELEMENTS ) {
				src->Error( "node %i has bad child %i", i, child );
			}
		}
	}

	src->ExpectTokenString( "}" );
}

/*
================
idRenderWorldLocal::CommonChildrenArea_r
================
*/
int idRenderWorldLocal::CommonChildrenArea_r( areaNode_t *node ) {
	int nums[2];

	for ( int i = 0; i < 2; i++ ) {
		if ( node->children[i] <= 0 ) {
			nums[i] = -1 - node->children[i];
		} else {
			nums[i] = CommonChildrenArea_r( &areaNodes[node->children[i]] );
		}
	}

	// solid nodes will match any area
	if ( nums[0] == AREANUM_SOLID ) {
		nums[0] = nums[1];
	}
	if ( nums[1] == AREANUM_SOLID ) {
		nums[1] = nums[0];
	}

	int common;
	if ( nums[0] == nums[1] ) {
		common = nums[0];
	} else {
		common = CHILDREN_HAVE_MULTIPLE_AREAS;
	}

	node->commonChildrenArea = common;

	return common;
}

/*
=================
idRenderWorldLocal::ClearWorld

Sets up for a single area world
=================
*/
void idRenderWorldLocal::ClearWorld() {
	AllocAreas( 1 );
	CreateSingleNode();
}

/*
=================
idRenderWorldLocal::AllocAreas
=================
*/
void idRenderWorldLocal::AllocAreas( int num ) {
	numPortalAreas = num;
	portalAreas =
		(portalArea_t *)R_ClearedStaticAlloc( num * sizeof( portalAreas[0] ) );
	areaScreenRect =
		(idScreenRect *)R_ClearedStaticAlloc( num * sizeof( idScreenRect ) );

	// set the doubly linked lists
	SetupAreaRefs();
}

/*
=================
idRenderWorldLocal::InitGrid
=================
*/
void idRenderWorldLocal::InitGrid( const idBounds &bounds, float cubeSize ) {
	const int first[3] = {};
	int       num[3];

	FreeWorld();
	mapName.Clear();

	for ( int i = 0; i < 3; i++ ) {
		const float size = bounds[1][i] - bounds[0][i];
		num[i] = Max( 1, idMath::FtoiFast( idMath::Ceil( size / cubeSize ) ) );
	}
	const int numCubes = num[0] * num[1] * num[2];
	AllocAreas( numCubes );
	BuildInteractionTable( 100, 100 ); // it grows

	if ( numCubes == 1 ) {
		CreateSingleNode();
		return;
	}
	areaNodes = (areaNode_t *)R_ClearedStaticAlloc(
		( numCubes - 1 ) * sizeof( areaNodes[0] ) );
	numAreaNodes = 0;
	AddGridNode_r( bounds, first, num, num, cubeSize );
	CommonChildrenArea_r( &areaNodes[0] );
}

/*
=================
idRenderWorldLocal::AddGridNode_r

Halve a block of cubes along its longest side, until it is one. Returns the
child of a node: another node, or an area. What is outside of the grid belongs
to the cube that is the nearest
=================
*/
int idRenderWorldLocal::AddGridNode_r( const idBounds &bounds,
	const int ( &first )[3], const int ( &num )[3], const int ( &total )[3],
	float cubeSize ) {
	int axis = 0;
	for ( int i = 1; i < 3; i++ ) {
		if ( num[i] > num[axis] ) {
			axis = i;
		}
	}
	if ( num[axis] == 1 ) {
		const int area =
			( first[2] * total[1] + first[1] ) * total[0] + first[0];
		return -1 - area;
	}

	const int half = num[axis] / 2;
	int       upperFirst[3] = { first[0], first[1], first[2] };
	int       upperNum[3] = { num[0], num[1], num[2] };
	int       lowerNum[3] = { num[0], num[1], num[2] };
	upperFirst[axis] += half;
	upperNum[axis] -= half;
	lowerNum[axis] = half;

	const int   index = numAreaNodes++;
	areaNode_t &node = areaNodes[index];
	node.plane.Zero();
	node.plane[axis] = 1.0f;
	node.plane[3] = -( bounds[0][axis] + upperFirst[axis] * cubeSize );
	node.children[0] =
		AddGridNode_r( bounds, upperFirst, upperNum, total, cubeSize );
	node.children[1] =
		AddGridNode_r( bounds, first, lowerNum, total, cubeSize );
	return index;
}

/*
=================
idRenderWorldLocal::CreateSingleNode

Even without a BSP tree there is a node, with both children pointing at the
first area, so that nobody has to check for one
=================
*/
void idRenderWorldLocal::CreateSingleNode() {
	if ( areaNodes ) {
		R_StaticFree( areaNodes );
	}

	numAreaNodes = 1;
	areaNodes = (areaNode_t *)R_ClearedStaticAlloc( sizeof( areaNodes[0] ) );
	areaNodes[0].plane[3] = 1;
	areaNodes[0].children[0] = -1;
	areaNodes[0].children[1] = -1;
}

/*
=================
idRenderWorldLocal::FreeDefs

dump all the interactions
=================
*/
void idRenderWorldLocal::FreeDefs() {
	int i;

	generateAllInteractionsCalled = false;

	if ( interactionTable ) {
		R_StaticFree( interactionTable );
		interactionTable = nullptr;
	}

	// free all lightDefs
	for ( i = 0; i < lightDefs.Num(); i++ ) {
		idRenderLightLocal *light;

		light = lightDefs[i];
		if ( light && light->world == this ) {
			FreeLightDef( i );
			lightDefs[i] = nullptr;
		}
	}

	// free all entityDefs
	for ( i = 0; i < entityDefs.Num(); i++ ) {
		idRenderEntityLocal *mod;

		mod = entityDefs[i];
		if ( mod && mod->world == this ) {
			FreeEntityDef( i );
			entityDefs[i] = nullptr;
		}
	}
}

/*
=================
idRenderWorldLocal::InitFromMap

A NULL or empty name will make a world without a map model, which
is still useful for displaying a bare model
=================
*/
bool idRenderWorldLocal::InitFromMap( const char *name ) {
	idToken        token;
	idStr          filename;
	idRenderModel *lastModel;

	// if this is an empty world, initialize manually
	if ( !name || !name[0] ) {
		FreeWorld();
		mapName.Clear();
		ClearWorld();
		return true;
	}

	// load it
	filename = name;
	filename.SetFileExtension( PROC_FILE_EXT );

	// if we are reloading the same map, check the timestamp
	// and try to skip all the work
	ID_TIME_T currentTimeStamp;
	fileSystem->ReadFile( filename, nullptr, &currentTimeStamp );

	if ( name == mapName ) {
		if ( currentTimeStamp != FILE_NOT_FOUND_TIMESTAMP
			&& currentTimeStamp == mapTimeStamp ) {
			common->Printf(
				"idRenderWorldLocal::InitFromMap: retaining existing map\n" );
			FreeDefs();
			TouchWorldModels();
			AddWorldModelEntities();
			ClearPortalStates();
			return true;
		}
		common->Printf( "idRenderWorldLocal::InitFromMap: timestamp has "
						"changed, reloading.\n" );
	}

	FreeWorld();

	idLexer src( filename, LEXFL_NOSTRINGCONCAT | LEXFL_NODOLLARPRECOMPILE );
	if ( !src.IsLoaded() ) {
		common->Printf( "idRenderWorldLocal::InitFromMap: %s not found\n",
			filename.c_str() );
		ClearWorld();
		return false;
	}

	if ( !src.ReadToken( &token ) || token.Icmp( PROC_FILE_ID ) ) {
		common->Printf(
			"idRenderWorldLocal::InitFromMap: bad id '%s' instead of '%s'\n",
			token.c_str(), PROC_FILE_ID );
		ClearWorld();
		return false;
	}

	mapName = name;
	mapTimeStamp = FILE_NOT_FOUND_TIMESTAMP; // until it is loaded

	// if we are writing a demo, archive the load command
	if ( session->writeDemo ) {
		WriteLoadMap();
	}

	// parse the file
	while ( true ) {
		if ( !src.ReadToken( &token ) ) {
			break;
		}

		if ( token == "model" ) {
			lastModel = ParseModel( &src );

			// add it to the model manager list
			renderModelManager->AddModel( lastModel );

			// save it in the list to free when clearing this map
			localModels.Append( lastModel );
			continue;
		}

		if ( token == "shadowModel" ) {
			lastModel = ParseShadowModel( &src );

			// add it to the model manager list
			renderModelManager->AddModel( lastModel );

			// save it in the list to free when clearing this map
			localModels.Append( lastModel );
			continue;
		}

		if ( token == "interAreaPortals" ) {
			ParseInterAreaPortals( &src );
			continue;
		}

		if ( token == "nodes" ) {
			ParseNodes( &src );
			continue;
		}

		src.Error( "idRenderWorldLocal::InitFromMap: bad token \"%s\"",
			token.c_str() );
	}

	// if it was a trivial map without any areas, create a single area
	if ( !numPortalAreas ) {
		FreeAreas();
		ClearWorld();
	} else if ( !numAreaNodes ) {
		CreateSingleNode();
	}

	// the areas may come after the nodes
	for ( int i = 0; i < numAreaNodes; i++ ) {
		for ( const int child : areaNodes[i].children ) {
			if ( child < -numPortalAreas ) {
				common->Error( "node %i has bad area %i", i, -1 - child );
			}
		}
	}

	// find the points where we can early-our of reference pushing into the BSP
	// tree
	CommonChildrenArea_r( &areaNodes[0] );

	AddWorldModelEntities();
	ClearPortalStates();

	mapTimeStamp = currentTimeStamp;

	// done!
	return true;
}

/*
=====================
idRenderWorldLocal::ClearPortalStates
=====================
*/
void idRenderWorldLocal::ClearPortalStates() {
	int i, j;

	// all portals start off open
	for ( i = 0; i < numInterAreaPortals; i++ ) {
		doublePortals[i].blockingBits = PS_BLOCK_NONE;
	}

	// flood fill all area connections
	for ( i = 0; i < numPortalAreas; i++ ) {
		for ( j = 0; j < NUM_PORTAL_ATTRIBUTES; j++ ) {
			connectedAreaNum++;
			FloodConnectedAreas( &portalAreas[i], j );
		}
	}
}

/*
=====================
idRenderWorldLocal::AddWorldModelEntities
=====================
*/
void idRenderWorldLocal::AddWorldModelEntities() {
	int i;

	// add the world model for each portal area
	// we can't just call AddEntityDef, because that would place the references
	// based on the bounding box, rather than explicitly into the correct area
	for ( i = 0; i < numPortalAreas; i++ ) {
		idRenderEntityLocal *def;
		int                  index;

		def = new idRenderEntityLocal;

		// try and reuse a free spot
		index = entityDefs.FindNull();
		if ( index == -1 ) {
			index = entityDefs.Append( def );
		} else {
			entityDefs[index] = def;
		}

		def->index = index;
		def->world = this;

		def->parms.hModel = renderModelManager->FindModel( va( "_area%i", i ) );
		if ( def->parms.hModel->IsDefaultModel()
			|| !def->parms.hModel->IsStaticWorldModel() ) {
			common->Error(
				"idRenderWorldLocal::InitFromMap: bad area model lookup" );
		}

		idRenderModel *hModel = def->parms.hModel;

		for ( int j = 0; j < hModel->NumSurfaces(); j++ ) {
			const modelSurface_t *surf = hModel->Surface( j );

			if ( surf->shader->GetName()
				== idStr( "textures/smf/portal_sky" ) ) {
				def->needsPortalSky = true;
			}
		}

		def->referenceBounds = def->parms.hModel->Bounds();

		def->parms.axis[0][0] = 1;
		def->parms.axis[1][1] = 1;
		def->parms.axis[2][2] = 1;

		R_AxisToModelMatrix(
			def->parms.axis, def->parms.origin, def->modelMatrix );

		// in case an explicit shader is used on the world, we don't
		// want it to have a 0 alpha or color
		def->parms.shaderParms[0] = def->parms.shaderParms[1] =
			def->parms.shaderParms[2] = def->parms.shaderParms[3] = 1;

		AddEntityRefToArea( def, &portalAreas[i] );
	}
}

/*
=====================
CheckAreaForPortalSky
=====================
*/
bool idRenderWorldLocal::CheckAreaForPortalSky( int areaNum ) {
	areaReference_t *ref;

	assert( areaNum >= 0 && areaNum < numPortalAreas );

	for ( ref = portalAreas[areaNum].entityRefs.areaNext; ref->entity;
		ref = ref->areaNext ) {
		assert( ref->area == &portalAreas[areaNum] );

		if ( ref->entity && ref->entity->needsPortalSky ) {
			return true;
		}
	}

	return false;
}
