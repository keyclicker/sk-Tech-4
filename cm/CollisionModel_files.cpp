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

/*
==============================================================================

    Trace model vs. polygonal model collision detection.

==============================================================================
*/

#include "../idlib/precompiled.h"

#include "CollisionModel_local.h"

#define CM_FILE_EXT    "cm"
#define CM_FILEID      "CM"
#define CM_FILEVERSION "1.00"

/*
==============================================================================

Writing of collision model file

==============================================================================
*/

/*
================
idCollisionModelManagerLocal::WriteNodes
================
*/
void idCollisionModelManagerLocal::WriteNodes( idFile *fp, cm_node_t *node ) {
	fp->WriteFloatString( "\t( %d %f )\n", node->planeType, node->planeDist );
	if ( node->planeType != -1 ) {
		WriteNodes( fp, node->children[0] );
		WriteNodes( fp, node->children[1] );
	}
}

/*
================
idCollisionModelManagerLocal::CountPolygonMemory
================
*/
int idCollisionModelManagerLocal::CountPolygonMemory( cm_node_t *node ) const {
	cm_polygonRef_t *pref;
	cm_polygon_t    *p;
	int              memory;

	memory = 0;
	for ( pref = node->polygons; pref; pref = pref->next ) {
		p = pref->p;
		if ( p->checkcount == checkCount ) {
			continue;
		}
		p->checkcount = checkCount;

		memory += sizeof( cm_polygon_t )
			+ ( p->numEdges - 1 ) * sizeof( p->edges[0] );
	}
	if ( node->planeType != -1 ) {
		memory += CountPolygonMemory( node->children[0] );
		memory += CountPolygonMemory( node->children[1] );
	}
	return memory;
}

/*
================
idCollisionModelManagerLocal::WritePolygons
================
*/
void idCollisionModelManagerLocal::WritePolygons(
	idFile *fp, cm_node_t *node ) {
	cm_polygonRef_t *pref;
	cm_polygon_t    *p;
	int              i;

	for ( pref = node->polygons; pref; pref = pref->next ) {
		p = pref->p;
		if ( p->checkcount == checkCount ) {
			continue;
		}
		p->checkcount = checkCount;
		fp->WriteFloatString( "\t%d (", p->numEdges );
		for ( i = 0; i < p->numEdges; i++ ) {
			fp->WriteFloatString( " %d", p->edges[i] );
		}
		fp->WriteFloatString( " ) ( %f %f %f ) %f", p->plane.Normal()[0],
			p->plane.Normal()[1], p->plane.Normal()[2], p->plane.Dist() );
		fp->WriteFloatString( " ( %f %f %f )", p->bounds[0][0], p->bounds[0][1],
			p->bounds[0][2] );
		fp->WriteFloatString( " ( %f %f %f )", p->bounds[1][0], p->bounds[1][1],
			p->bounds[1][2] );
		fp->WriteFloatString( " \"%s\"\n", p->material->GetName() );
	}
	if ( node->planeType != -1 ) {
		WritePolygons( fp, node->children[0] );
		WritePolygons( fp, node->children[1] );
	}
}

/*
================
idCollisionModelManagerLocal::CountBrushMemory
================
*/
int idCollisionModelManagerLocal::CountBrushMemory( cm_node_t *node ) const {
	cm_brushRef_t *bref;
	cm_brush_t    *b;
	int            memory;

	memory = 0;
	for ( bref = node->brushes; bref; bref = bref->next ) {
		b = bref->b;
		if ( b->checkcount == checkCount ) {
			continue;
		}
		b->checkcount = checkCount;

		memory += sizeof( cm_brush_t )
			+ ( b->numPlanes - 1 ) * sizeof( b->planes[0] );
	}
	if ( node->planeType != -1 ) {
		memory += CountBrushMemory( node->children[0] );
		memory += CountBrushMemory( node->children[1] );
	}
	return memory;
}

/*
================
idCollisionModelManagerLocal::WriteBrushes
================
*/
void idCollisionModelManagerLocal::WriteBrushes( idFile *fp, cm_node_t *node ) {
	cm_brushRef_t *bref;
	cm_brush_t    *b;
	int            i;

	for ( bref = node->brushes; bref; bref = bref->next ) {
		b = bref->b;
		if ( b->checkcount == checkCount ) {
			continue;
		}
		b->checkcount = checkCount;
		fp->WriteFloatString( "\t%d {\n", b->numPlanes );
		for ( i = 0; i < b->numPlanes; i++ ) {
			fp->WriteFloatString( "\t\t( %f %f %f ) %f\n",
				b->planes[i].Normal()[0], b->planes[i].Normal()[1],
				b->planes[i].Normal()[2], b->planes[i].Dist() );
		}
		fp->WriteFloatString( "\t} ( %f %f %f )", b->bounds[0][0],
			b->bounds[0][1], b->bounds[0][2] );
		fp->WriteFloatString( " ( %f %f %f ) \"%s\"\n", b->bounds[1][0],
			b->bounds[1][1], b->bounds[1][2],
			StringFromContents( b->contents ) );
	}
	if ( node->planeType != -1 ) {
		WriteBrushes( fp, node->children[0] );
		WriteBrushes( fp, node->children[1] );
	}
}

/*
================
idCollisionModelManagerLocal::WriteCollisionModel
================
*/
void idCollisionModelManagerLocal::WriteCollisionModel(
	idFile *fp, cm_model_t *model ) {
	int i, polygonMemory, brushMemory;

	fp->WriteFloatString( "collisionModel \"%s\" {\n", model->name.c_str() );
	// vertices
	fp->WriteFloatString(
		"\tvertices { /* numVertices = */ %d\n", model->numVertices );
	for ( i = 0; i < model->numVertices; i++ ) {
		fp->WriteFloatString( "\t/* %d */ ( %f %f %f )\n", i,
			model->vertices[i].p[0], model->vertices[i].p[1],
			model->vertices[i].p[2] );
	}
	fp->WriteFloatString( "\t}\n" );
	// edges
	fp->WriteFloatString( "\tedges { /* numEdges = */ %d\n", model->numEdges );
	for ( i = 0; i < model->numEdges; i++ ) {
		fp->WriteFloatString( "\t/* %d */ ( %d %d ) %d %d\n", i,
			model->edges[i].vertexNum[0], model->edges[i].vertexNum[1],
			model->edges[i].internal, model->edges[i].numUsers );
	}
	fp->WriteFloatString( "\t}\n" );
	// nodes
	fp->WriteFloatString( "\tnodes {\n" );
	WriteNodes( fp, model->node );
	fp->WriteFloatString( "\t}\n" );
	// polygons
	checkCount++;
	polygonMemory = CountPolygonMemory( model->node );
	fp->WriteFloatString(
		"\tpolygons /* polygonMemory = */ %d {\n", polygonMemory );
	checkCount++;
	WritePolygons( fp, model->node );
	fp->WriteFloatString( "\t}\n" );
	// brushes
	checkCount++;
	brushMemory = CountBrushMemory( model->node );
	fp->WriteFloatString( "\tbrushes /* brushMemory = */ %d {\n", brushMemory );
	checkCount++;
	WriteBrushes( fp, model->node );
	fp->WriteFloatString( "\t}\n" );
	// closing brace
	fp->WriteFloatString( "}\n" );
}

/*
================
idCollisionModelManagerLocal::WriteCollisionModelsToFile
================
*/
void idCollisionModelManagerLocal::WriteCollisionModelsToFile(
	const char *filename, int firstModel, int lastModel,
	unsigned int mapFileCRC ) {
	int     i;
	idFile *fp;
	idStr   name;

	name = filename;
	name.SetFileExtension( CM_FILE_EXT );

	common->Printf( "writing %s\n", name.c_str() );
	// _D3XP was saving to fs_cdpath
	fp = fileSystem->OpenFileWrite( name, "fs_devpath" );
	if ( !fp ) {
		common->Warning( "idCollisionModelManagerLocal::"
						 "WriteCollisionModelsToFile: Error opening file %s\n",
			name.c_str() );
		return;
	}

	// write file id and version
	fp->WriteFloatString( "%s \"%s\"\n\n", CM_FILEID, CM_FILEVERSION );
	// write the map file crc
	fp->WriteFloatString( "%u\n\n", mapFileCRC );

	// write the collision models
	for ( i = firstModel; i < lastModel; i++ ) {
		WriteCollisionModel( fp, models[i] );
	}

	fileSystem->CloseFile( fp );
}

/*
================
idCollisionModelManagerLocal::WriteCollisionModelForMapEntity
================
*/
bool idCollisionModelManagerLocal::WriteCollisionModelForMapEntity(
	const idMapEntity *mapEnt, const char *filename,
	const bool testTraceModel ) {
	idFile     *fp;
	idStr       name;
	cm_model_t *model;

	SetupHash();
	model = CollisionModelForMapEntity( mapEnt );
	ShutdownHash();

	if ( !model ) {
		common->Printf(
			"idCollisionModelManagerLocal::WriteCollisionModelForMapEntity: "
			"no brushes or patches for %s\n",
			filename );
		return false;
	}
	model->name = filename;

	name = filename;
	name.SetFileExtension( CM_FILE_EXT );

	common->Printf( "writing %s\n", name.c_str() );
	fp = fileSystem->OpenFileWrite( name, "fs_devpath" );
	if ( !fp ) {
		common->Printf(
			"idCollisionModelManagerLocal::WriteCollisionModelForMapEntity: "
			"Error opening file %s\n",
			name.c_str() );
		FreeModel( model );
		return false;
	}

	// write file id and version
	fp->WriteFloatString( "%s \"%s\"\n\n", CM_FILEID, CM_FILEVERSION );
	// write the map file crc
	fp->WriteFloatString( "%u\n\n", 0 );

	// write the collision model
	WriteCollisionModel( fp, model );

	fileSystem->CloseFile( fp );

	if ( testTraceModel ) {
		idTraceModel trm;
		TrmFromModel( model, trm );
	}

	FreeModel( model );

	return true;
}

/*
==============================================================================

Loading of collision model file

==============================================================================
*/

/*
================
CM_ParseCount

  number of elements that follow
================
*/
static int CM_ParseCount( idLexer *src, const char *what, size_t elementSize ) {
	const int count = src->ParseInt();

	if ( count < 0 || count > INT_MAX / static_cast<int>( elementSize ) ) {
		src->Error( "bad number of %s: %d", what, count );
	}
	return count;
}

/*
================
CM_ParsePlane
================
*/
static void CM_ParsePlane( idLexer *src, idPlane &plane ) {
	idVec3 normal;

	src->Parse1DMatrix( 3, normal.ToFloatPtr() );
	plane.SetNormal( normal );
	plane.SetDist( src->ParseFloat() );
}

/*
================
CM_ParseBlock

  allocates the block for all polygons or brushes, if the file has its size
  the size is a hint, what doesn't fit is allocated on its own
================
*/
template<class block_t>
static void CM_ParseBlock( idLexer *src, block_t *&block ) {
	idToken token;

	if ( block || !src->CheckTokenType( TT_NUMBER, 0, &token ) ) {
		return;
	}

	const int size = idMath::ClampInt(
		0, INT_MAX - (int)sizeof( block_t ), token.GetIntValue() );

	block = (block_t *)Mem_Alloc( sizeof( block_t ) + size );
	block->bytesRemaining = size;
	block->next = ( (byte *)block ) + sizeof( block_t );
	block->end = block->next + size;
}

/*
================
idCollisionModelManagerLocal::ParseVertices
================
*/
void idCollisionModelManagerLocal::ParseVertices(
	idLexer *src, cm_model_t *model ) {
	int i;

	if ( model->vertices ) {
		src->Error( "model %s has vertices twice", model->name.c_str() );
	}

	src->ExpectTokenString( "{" );
	model->numVertices =
		CM_ParseCount( src, "vertices", sizeof( cm_vertex_t ) );
	model->maxVertices = model->numVertices;
	model->vertices =
		(cm_vertex_t *)Mem_Alloc( model->maxVertices * sizeof( cm_vertex_t ) );
	for ( i = 0; i < model->numVertices; i++ ) {
		src->Parse1DMatrix( 3, model->vertices[i].p.ToFloatPtr() );
		model->vertices[i].side = 0;
		model->vertices[i].sideSet = 0;
		model->vertices[i].checkcount = 0;
	}
	src->ExpectTokenString( "}" );
}

/*
================
idCollisionModelManagerLocal::ParseEdges
================
*/
void idCollisionModelManagerLocal::ParseEdges(
	idLexer *src, cm_model_t *model ) {
	int i;

	if ( model->edges ) {
		src->Error( "model %s has edges twice", model->name.c_str() );
	}

	src->ExpectTokenString( "{" );
	model->numEdges = CM_ParseCount( src, "edges", sizeof( cm_edge_t ) );
	model->maxEdges = model->numEdges;
	model->edges =
		(cm_edge_t *)Mem_Alloc( model->maxEdges * sizeof( cm_edge_t ) );
	for ( i = 0; i < model->numEdges; i++ ) {
		src->ExpectTokenString( "(" );
		for ( int &vertexNum : model->edges[i].vertexNum ) {
			vertexNum = src->ParseInt();
			// the first edge is a dummy
			if ( i > 0
				&& ( vertexNum < 0 || vertexNum >= model->numVertices ) ) {
				src->Error( "edge %d has bad vertex %d", i, vertexNum );
			}
		}
		src->ExpectTokenString( ")" );
		model->edges[i].side = 0;
		model->edges[i].sideSet = 0;
		model->edges[i].internal = src->ParseInt();
		model->edges[i].numUsers = src->ParseInt();
		model->edges[i].normal = vec3_origin;
		model->edges[i].checkcount = 0;
		model->numInternalEdges += model->edges[i].internal;
	}
	src->ExpectTokenString( "}" );
}

/*
================
idCollisionModelManagerLocal::ParseNodes
================
*/
cm_node_t *idCollisionModelManagerLocal::ParseNodes(
	idLexer *src, cm_model_t *model, cm_node_t *parent ) {
	cm_node_t *node;

	model->numNodes++;
	node = AllocNode( model,
		model->numNodes < NODE_BLOCK_SIZE_SMALL ? NODE_BLOCK_SIZE_SMALL
												: NODE_BLOCK_SIZE_LARGE );
	node->brushes = nullptr;
	node->polygons = nullptr;
	node->parent = parent;
	src->ExpectTokenString( "(" );
	node->planeType = src->ParseInt();
	if ( node->planeType < -1 || node->planeType > 2 ) {
		src->Error( "node has bad plane type %d", node->planeType );
	}
	node->planeDist = src->ParseFloat();
	src->ExpectTokenString( ")" );
	if ( node->planeType != -1 ) {
		node->children[0] = ParseNodes( src, model, node );
		node->children[1] = ParseNodes( src, model, node );
	}
	return node;
}

/*
================
idCollisionModelManagerLocal::ParsePolygons
================
*/
void idCollisionModelManagerLocal::ParsePolygons(
	idLexer *src, cm_model_t *model ) {
	cm_polygon_t *p;
	int           i, numEdges, edges[CM_MAX_POLYGON_EDGES];
	idPlane       plane;
	idBounds      bounds;
	idToken       token;

	if ( !model->node ) {
		src->Error( "model %s has polygons before nodes", model->name.c_str() );
	}

	CM_ParseBlock( src, model->polygonBlock );

	src->ExpectTokenString( "{" );
	while ( !src->CheckTokenString( "}" ) ) {
		// parse polygon
		numEdges = src->ParseInt();
		if ( numEdges < 1 || numEdges > CM_MAX_POLYGON_EDGES ) {
			src->Error( "polygon has bad number of edges %d", numEdges );
		}
		src->ExpectTokenString( "(" );
		for ( i = 0; i < numEdges; i++ ) {
			edges[i] = src->ParseInt();
			// negative for a reversed edge
			if ( edges[i] == 0 || edges[i] <= -model->numEdges
				|| edges[i] >= model->numEdges ) {
				src->Error( "polygon has bad edge %d", edges[i] );
			}
		}
		src->ExpectTokenString( ")" );
		CM_ParsePlane( src, plane );
		src->Parse1DMatrix( 3, bounds[0].ToFloatPtr() );
		src->Parse1DMatrix( 3, bounds[1].ToFloatPtr() );
		src->ExpectTokenType( TT_STRING, 0, &token );

		p = AllocPolygon( model, numEdges );
		p->numEdges = numEdges;
		std::copy_n( edges, numEdges, p->edges );
		p->plane = plane;
		p->bounds = bounds;
		// get material
		p->material = declManager->FindMaterial( token );
		p->contents = p->material->GetContentFlags();
		p->checkcount = 0;
		// filter polygon into tree
		R_FilterPolygonIntoTree( model, model->node, nullptr, p );
	}
}

/*
================
idCollisionModelManagerLocal::ParseBrushes
================
*/
void idCollisionModelManagerLocal::ParseBrushes(
	idLexer *src, cm_model_t *model ) {
	cm_brush_t     *b;
	int             i, contents;
	idList<idPlane> planes;
	idBounds        bounds;
	idToken         token;

	if ( !model->node ) {
		src->Error( "model %s has brushes before nodes", model->name.c_str() );
	}

	CM_ParseBlock( src, model->brushBlock );

	src->ExpectTokenString( "{" );
	while ( !src->CheckTokenString( "}" ) ) {
		// parse brush
		planes.SetNum(
			CM_ParseCount( src, "brush planes", sizeof( idPlane ) ), false );
		if ( !planes.Num() ) {
			src->Error( "brush without planes" );
		}
		src->ExpectTokenString( "{" );
		for ( i = 0; i < planes.Num(); i++ ) {
			CM_ParsePlane( src, planes[i] );
		}
		src->ExpectTokenString( "}" );
		src->Parse1DMatrix( 3, bounds[0].ToFloatPtr() );
		src->Parse1DMatrix( 3, bounds[1].ToFloatPtr() );
		src->ReadToken( &token );
		if ( token.type == TT_NUMBER ) {
			// old .cm files use a single integer
			contents = token.GetIntValue();
		} else {
			contents = ContentsFromString( token );
		}

		b = AllocBrush( model, planes.Num() );
		b->numPlanes = planes.Num();
		std::copy_n( planes.Ptr(), planes.Num(), b->planes );
		b->bounds = bounds;
		b->contents = contents;
		b->material = nullptr;
		b->checkcount = 0;
		b->primitiveNum = 0;
		// filter brush into tree
		R_FilterBrushIntoTree( model, model->node, nullptr, b );
	}
}

/*
================
idCollisionModelManagerLocal::ParseCollisionModel
================
*/
bool idCollisionModelManagerLocal::ParseCollisionModel( idLexer *src ) {
	idToken token;

	if ( numModels >= MAX_SUBMODELS ) {
		common->Error( "LoadModel: no free slots" );
		return false;
	}

	// frees the model when an error leaves this function
	std::unique_ptr<cm_model_t, void ( * )( cm_model_t * )> owner(
		AllocModel(), FreeModel );
	cm_model_t *model = owner.get();

	// parse the file
	src->ExpectTokenType( TT_STRING, 0, &token );
	model->name = token;
	src->ExpectTokenString( "{" );
	while ( !src->CheckTokenString( "}" ) ) {
		src->ReadToken( &token );

		if ( token == "vertices" ) {
			ParseVertices( src, model );
			continue;
		}

		if ( token == "edges" ) {
			ParseEdges( src, model );
			continue;
		}

		if ( token == "nodes" ) {
			if ( model->node ) {
				src->Error( "model %s has nodes twice", model->name.c_str() );
			}
			src->ExpectTokenString( "{" );
			model->node = ParseNodes( src, model, nullptr );
			src->ExpectTokenString( "}" );
			continue;
		}

		if ( token == "polygons" ) {
			ParsePolygons( src, model );
			continue;
		}

		if ( token == "brushes" ) {
			ParseBrushes( src, model );
			continue;
		}

		src->Error( "ParseCollisionModel: bad token \"%s\"", token.c_str() );
	}
	if ( !model->node ) {
		src->Error( "model %s has no nodes", model->name.c_str() );
	}

	// calculate edge normals
	checkCount++;
	CalculateEdgeNormals( model, model->node );
	// get model bounds from brush and polygon bounds
	CM_GetNodeBounds( &model->bounds, model->node );
	// get model contents
	model->contents = CM_GetNodeContents( model->node );
	// total memory used by this model
	model->usedMemory = model->numVertices * sizeof( cm_vertex_t )
		+ model->numEdges * sizeof( cm_edge_t ) + model->polygonMemory
		+ model->brushMemory + model->numNodes * sizeof( cm_node_t )
		+ model->numPolygonRefs * sizeof( cm_polygonRef_t )
		+ model->numBrushRefs * sizeof( cm_brushRef_t );

	models[numModels] = owner.release();
	numModels++;

	return true;
}

/*
================
idCollisionModelManagerLocal::LoadCollisionModelFile
================
*/
bool idCollisionModelManagerLocal::LoadCollisionModelFile(
	const char *name, unsigned int mapFileCRC ) {
	idStr        fileName;
	idToken      token;
	unsigned int crc;

	// load it
	fileName = name;
	fileName.SetFileExtension( CM_FILE_EXT );
	idLexer src( fileName );
	src.SetFlags( LEXFL_NOSTRINGCONCAT | LEXFL_NODOLLARPRECOMPILE );
	if ( !src.IsLoaded() ) {
		return false;
	}

	if ( !src.ExpectTokenString( CM_FILEID ) ) {
		common->Warning( "%s is not an CM file.", fileName.c_str() );
		return false;
	}

	if ( !src.ReadToken( &token ) || token != CM_FILEVERSION ) {
		common->Warning( "%s has version %s instead of %s", fileName.c_str(),
			token.c_str(), CM_FILEVERSION );
		return false;
	}

	if ( !src.ExpectTokenType( TT_NUMBER, TT_INTEGER, &token ) ) {
		common->Warning( "%s has no map file CRC", fileName.c_str() );
		return false;
	}

	crc = token.GetUnsignedIntValue();
	if ( mapFileCRC && crc != mapFileCRC ) {
		common->Printf( "%s is out of date\n", fileName.c_str() );
		return false;
	}

	// parse the file
	while ( true ) {
		if ( !src.ReadToken( &token ) ) {
			break;
		}

		if ( token == "collisionModel" ) {
			if ( !ParseCollisionModel( &src ) ) {
				return false;
			}
			continue;
		}

		src.Error( "idCollisionModelManagerLocal::LoadCollisionModelFile: bad "
				   "token \"%s\"",
			token.c_str() );
	}

	return true;
}
