// SPDX-License-Identifier: GPL-3.0-or-later

#include "../../idlib/precompiled.h"
#pragma hdrstop

#include "webgpu_local.h"

#include <unordered_set>

/*
==============================================================================

    Debug tools: r_show* and friends.

    What each one draws is id's, from ../gl/tr_rendertools.cpp. WebGPU has no
    polygon mode and no wide lines, so wire frames are lists of edges, and
    r_debugLineWidth does nothing.

==============================================================================
*/

namespace webgpu {

/*
==============================================================================

    Geometry

==============================================================================
*/

/*
================
idToolGeometry

Collects vertexes, as between glBegin and glEnd
================
*/
class idToolGeometry {
public:
	void SetColor( const idVec4 &color );
	void SetColor( const byte *rgba );
	void AddVertex( const idVec3 &xyz, const idVec2 &st = vec2_origin );

	void AddLine( const idVec3 &start, const idVec3 &end );
	void AddLoop( const idVec3 *points, int numPoints );
	void AddBounds( const idBounds &bounds );
	void AddText( const char *text, const idVec3 &origin, float scale,
		const idMat3 &viewAxis, int align );

	// Draw it in the current space, or with a matrix.
	void DrawLines();
	void DrawTriangles();
	void DrawTriangles( const idVec4 mvp[4], idImage *image );

private:
	void Draw( bool lines, const idVec4 mvp[4], idImage *image );

	std::vector<toolVert_t> vertexes;
	toolVert_t next = { vec3_origin, { 255, 255, 255, 255 }, vec2_origin };
};

/*
================
idToolGeometry::SetColor
================
*/
void idToolGeometry::SetColor( const idVec4 &color ) {
	for ( int i = 0; i < 4; i++ ) {
		const float value = idMath::ClampFloat( 0.0f, 1.0f, color[i] );

		next.color[i] = idMath::FtoiFast( value * 255.0f );
	}
}

void idToolGeometry::SetColor( const byte *rgba ) {
	memcpy( next.color, rgba, sizeof( next.color ) );
}

/*
================
idToolGeometry::AddVertex
================
*/
void idToolGeometry::AddVertex( const idVec3 &xyz, const idVec2 &st ) {
	next.xyz = xyz;
	next.st = st;
	vertexes.push_back( next );
}

/*
================
idToolGeometry::AddLine
================
*/
void idToolGeometry::AddLine( const idVec3 &start, const idVec3 &end ) {
	AddVertex( start );
	AddVertex( end );
}

/*
================
idToolGeometry::AddLoop
================
*/
void idToolGeometry::AddLoop( const idVec3 *points, int numPoints ) {
	for ( int i = 0; i < numPoints; i++ ) {
		AddLine( points[i], points[( i + 1 ) % numPoints] );
	}
}

/*
================
idToolGeometry::AddBounds
================
*/
void idToolGeometry::AddBounds( const idBounds &bounds ) {
	if ( bounds.IsCleared() ) {
		return;
	}

	// the lower four, then those above them
	idVec3 points[8];
	bounds.ToPoints( points );

	AddLoop( points, 4 );
	AddLoop( points + 4, 4 );
	for ( int i = 0; i < 4; i++ ) {
		AddLine( points[i], points[i + 4] );
	}
}

/*
================
idToolGeometry::AddText
================
*/
void idToolGeometry::AddText( const char *text, const idVec3 &origin,
	float scale, const idMat3 &viewAxis, int align ) {
	idList<idVec3> points;
	RB_GetTextLines( text, origin, scale, viewAxis, align, points );

	for ( int i = 0; i < points.Num(); i++ ) {
		AddVertex( points[i] );
	}
}

/*
================
idToolGeometry::Draw
================
*/
void idToolGeometry::Draw( bool lines, const idVec4 mvp[4], idImage *image ) {
	if ( vertexes.empty() ) {
		return;
	}

	struct {
		idVec4 mvp[4];
	} uniforms;
	std::copy( mvp, mvp + 4, uniforms.mvp );

	frame.state.lines = lines;
	frame.BindImage( 0, image );
	frame.SetUniforms( uniforms );
	frame.StreamVertexes(
		vertexLayout_t::TOOL, vertexes.data(), vertexes.size() );
	frame.Draw( BuiltinShader( builtin_t::TOOL ), vertexes.size() );
	frame.state.lines = false;

	vertexes.clear();
}

void idToolGeometry::DrawLines() {
	Draw( true, matrices.mvp, globalImages->whiteImage );
}

void idToolGeometry::DrawTriangles() {
	Draw( false, matrices.mvp, globalImages->whiteImage );
}

void idToolGeometry::DrawTriangles( const idVec4 mvp[4], idImage *image ) {
	Draw( false, mvp, image );
}

/*
==============================================================================

    State

==============================================================================
*/

/*
================
BeginTool

The state that all of a tool's surfaces share
================
*/
static void BeginTool(
	int stateBits, bool depthTest = true, int cull = CT_FRONT_SIDED ) {
	frame.state = {};
	frame.state.stateBits = stateBits;
	frame.state.depthTest = depthTest;
	frame.state.cull = cull;

	backEnd.currentSpace = NULL;
}

/*
================
SetSurface

These tools draw weapons where they are, not where their depth hack puts them
================
*/
static void SetSurface( const drawSurf_t *surf ) {
	SetSpace( surf->space, false );
	SetViewScissor( surf->scissorRect );
}

/*
================
SetWorld
================
*/
static void SetWorld() {
	SetSpace( &backEnd.viewDef->worldSpace );
	SetViewScissor( backEnd.viewDef->scissor );
}

struct flatUniforms_t {
	idVec4 mvp[4];
	idVec4 color;
};

/*
================
SetFlatColor

for what the flat shader draws in the current space
================
*/
static void SetFlatColor( const idVec4 &color, float depthOffset = 0.0f ) {
	flatUniforms_t uniforms;
	std::copy( matrices.mvp, matrices.mvp + 4, uniforms.mvp );
	uniforms.mvp[2] -= depthOffset * uniforms.mvp[3];
	uniforms.color = color;

	frame.SetUniforms( uniforms );
}

/*
================
GetFrontIndexes

The triangles that GL_Cull( CT_FRONT_SIDED ) keeps in the current space. The
GPU culls triangles only, not their edges
================
*/
static std::vector<glIndex_t> GetFrontIndexes( const srfTriangles_t *tri ) {
	// where on the screen, not divided by the last component
	std::vector<idVec3> points( tri->numVerts );
	for ( int i = 0; i < tri->numVerts; i++ ) {
		const idVec4 xyz( tri->verts[i].xyz.x, tri->verts[i].xyz.y,
			tri->verts[i].xyz.z, 1.0f );
		points[i].Set( xyz * matrices.mvp[0], xyz * matrices.mvp[1],
			xyz * matrices.mvp[3] );
	}

	const float            side = backEnd.viewDef->isMirror ? 1.0f : -1.0f;
	std::vector<glIndex_t> indexes;

	for ( int i = 0; i < tri->numIndexes; i += 3 ) {
		const glIndex_t *corners = tri->indexes + i;
		const idVec3    &a = points[corners[0]];
		const idVec3    &b = points[corners[1]];
		const idVec3    &c = points[corners[2]];

		// the sign of the area, wherever the corners are
		if ( a * b.Cross( c ) * side > 0.0f ) {
			indexes.insert( indexes.end(), corners, corners + 3 );
		}
	}
	return indexes;
}

/*
================
DrawWireSurfaces
================
*/
static void DrawWireSurfaces( drawSurf_t **drawSurfs, int numDrawSurfs,
	const idVec4 &color, bool frontOnly, float depthOffset ) {
	frame.state.lines = true;

	for ( int i = 0; i < numDrawSurfs; i++ ) {
		const srfTriangles_t *tri = drawSurfs[i]->geo;

		if ( !tri->ambientCache || !tri->indexes ) {
			continue;
		}

		SetSpace( drawSurfs[i]->space );
		SetViewScissor( drawSurfs[i]->scissorRect );
		SetFlatColor( color, depthOffset );
		frame.SetVertexes( vertexLayout_t::DRAWVERT, tri->ambientCache );

		if ( frontOnly && tri->verts ) {
			const std::vector<glIndex_t> front = GetFrontIndexes( tri );
			frame.DrawIndexed( BuiltinShader( builtin_t::FLAT ),
				GetEdges( front.data(), front.size() ) );
		} else {
			frame.DrawIndexed( BuiltinShader( builtin_t::FLAT ),
				GetEdges( tri->indexes, tri->numIndexes ) );
		}
	}

	frame.state.lines = false;
}

/*
==============================================================================

    Counts, in the stencil buffer

==============================================================================
*/

/*
================
FillView
================
*/
static void FillView( const idVec4 &color, int stateBits, stencilMode_t stencil,
	int stencilReference ) {
	const idScreenRect &viewport = backEnd.viewDef->viewport;

	BeginTool( stateBits, false, CT_TWO_SIDED );
	frame.state.stencil = stencil;
	frame.state.stencilReference = stencilReference;

	frame.SetScissor( viewport.x1, viewport.y1, viewport.x2 + 1 - viewport.x1,
		viewport.y2 + 1 - viewport.y1 );
	frame.SetVertexes( vertexLayout_t::NONE, NULL );
	frame.SetUniforms( color );
	frame.Draw( BuiltinShader( builtin_t::FILL ), 3 );
}

/*
================
BeginCount
================
*/
static void BeginCount( int stateBits, stencilMode_t mode ) {
	FillView(
		vec4_zero, GLS_COLORMASK | GLS_ALPHAMASK, stencilMode_t::RESET, 0 );

	BeginTool( stateBits | GLS_COLORMASK | GLS_ALPHAMASK | GLS_DEPTHMASK, true,
		CT_TWO_SIDED );
	frame.state.stencil = mode;
}

/*
================
ShowCount

0 = black, 1 = red, 2 = green, 3 = blue, 4 = cyan, 5 = magenta, more = white
================
*/
static void ShowCount() {
	const idVec4 colors[] = {
		colorBlack,
		colorRed,
		colorGreen,
		colorBlue,
		colorCyan,
		colorMagenta,
	};

	frame.ClearColor( colorWhite );
	for ( int i = 0; i < static_cast<int>( std::size( colors ) ); i++ ) {
		FillView( colors[i], 0, stencilMode_t::EQUAL, i );
	}
}

/*
================
ShowLightCount

Draw each surface with a color based on how many lights are effecting it
================
*/
static void ShowLightCount() {
	if ( !r_showLightCount.GetBool() ) {
		return;
	}

	// optionally count everything through walls
	const bool all = r_showLightCount.GetInteger() >= 2;

	BeginCount( GLS_DEPTHFUNC_EQUAL,
		all ? stencilMode_t::COUNT_ALL : stencilMode_t::COUNT_VISIBLE );
	frame.state.cull = CT_FRONT_SIDED;

	for ( const viewLight_t *light = backEnd.viewDef->viewLights; light;
		light = light->next ) {
		for ( const drawSurf_t *chain :
			{ light->globalInteractions, light->localInteractions } ) {
			for ( const drawSurf_t *surf = chain; surf;
				surf = surf->nextOnLight ) {
				if ( !surf->geo->ambientCache ) {
					continue;
				}

				SetSurface( surf );
				SetFlatColor( colorWhite );
				frame.SetVertexes(
					vertexLayout_t::DRAWVERT, surf->geo->ambientCache );
				DrawSurfaceElements(
					BuiltinShader( builtin_t::FLAT ), surf->geo );
			}
		}
	}

	ShowCount();
}

/*
================
ShowShadowCount

Draw only the shadow volumes and count up the total fill usage
================
*/
static void ShowShadowCount() {
	const int mode = r_showShadowCount.GetInteger();

	if ( !mode ) {
		return;
	}

	BeginCount( GLS_DEFAULT, stencilMode_t::COUNT_ALL );

	for ( const viewLight_t *light = backEnd.viewDef->viewLights; light;
		light = light->next ) {
		for ( const drawSurf_t *chain :
			{ light->globalShadows, light->localShadows } ) {
			for ( const drawSurf_t *surf = chain; surf;
				surf = surf->nextOnLight ) {
				const srfTriangles_t *tri = surf->geo;
				const bool            turbo =
					( tri->numShadowIndexesNoCaps == tri->numIndexes );

				if ( !tri->shadowCache || ( mode == 3 && !turbo )
					|| ( mode == 4 && turbo ) ) {
					continue;
				}

				SetSurface( surf );
				SetFlatColor( colorWhite );
				frame.SetVertexes( vertexLayout_t::SHADOW, tri->shadowCache );
				DrawSurfaceElements( BuiltinShader( builtin_t::FLAT ), tri );
			}
		}
	}

	ShowCount();
}

/*
==============================================================================

    Surfaces

==============================================================================
*/

const int BLEND_ALPHA =
	GLS_SRCBLEND_SRC_ALPHA | GLS_DSTBLEND_ONE_MINUS_SRC_ALPHA;

/*
================
TextureArea

Twice the area of a triangle on the texture, negative if it is mirrored
================
*/
static float TextureArea(
	const idDrawVert &a, const idDrawVert &b, const idDrawVert &c ) {
	const idVec2 d0 = b.st - a.st;
	const idVec2 d1 = c.st - a.st;

	return d0.x * d1.y - d0.y * d1.x;
}

/*
================
ShowTexturePolarity

Shade triangle red if they have a positive texture area
green if they have a negative texture area, or blue if degenerate area
================
*/
static void ShowTexturePolarity( drawSurf_t **drawSurfs, int numDrawSurfs ) {
	if ( !r_showTexturePolarity.GetBool() ) {
		return;
	}

	BeginTool( BLEND_ALPHA );

	for ( int i = 0; i < numDrawSurfs; i++ ) {
		const srfTriangles_t *tri = drawSurfs[i]->geo;
		if ( !tri->verts ) {
			continue;
		}

		idToolGeometry geometry;
		for ( int j = 0; j < tri->numIndexes; j += 3 ) {
			const idDrawVert &a = tri->verts[tri->indexes[j]];
			const idDrawVert &b = tri->verts[tri->indexes[j + 1]];
			const idDrawVert &c = tri->verts[tri->indexes[j + 2]];
			const float       area = TextureArea( a, b, c );

			if ( idMath::Fabs( area ) < 0.0001f ) {
				geometry.SetColor( idVec4( 0.0f, 0.0f, 1.0f, 0.5f ) );
			} else if ( area < 0.0f ) {
				geometry.SetColor( idVec4( 1.0f, 0.0f, 0.0f, 0.5f ) );
			} else {
				geometry.SetColor( idVec4( 0.0f, 1.0f, 0.0f, 0.5f ) );
			}

			geometry.AddVertex( a.xyz );
			geometry.AddVertex( b.xyz );
			geometry.AddVertex( c.xyz );
		}

		SetSurface( drawSurfs[i] );
		geometry.DrawTriangles();
	}
}

/*
================
ShowUnsmoothedTangents

Shade materials that are using unsmoothed tangents
================
*/
static void ShowUnsmoothedTangents( drawSurf_t **drawSurfs, int numDrawSurfs ) {
	if ( !r_showUnsmoothedTangents.GetBool() ) {
		return;
	}

	BeginTool( BLEND_ALPHA );

	for ( int i = 0; i < numDrawSurfs; i++ ) {
		const srfTriangles_t *tri = drawSurfs[i]->geo;
		if ( !drawSurfs[i]->material->UseUnsmoothedTangents()
			|| !tri->ambientCache ) {
			continue;
		}

		SetSurface( drawSurfs[i] );
		SetFlatColor( idVec4( 0.0f, 1.0f, 0.0f, 0.5f ) );
		frame.SetVertexes( vertexLayout_t::DRAWVERT, tri->ambientCache );
		DrawSurfaceElements( BuiltinShader( builtin_t::FLAT ), tri );
	}
}

/*
================
ShowTangentSpace

Shade a triangle by the RGB colors of its tangent space
1 = tangents[0]
2 = tangents[1]
3 = normal
================
*/
static void ShowTangentSpace( drawSurf_t **drawSurfs, int numDrawSurfs ) {
	const int mode = r_showTangentSpace.GetInteger();

	if ( !mode ) {
		return;
	}

	BeginTool( BLEND_ALPHA );

	for ( int i = 0; i < numDrawSurfs; i++ ) {
		const srfTriangles_t *tri = drawSurfs[i]->geo;
		if ( !tri->verts ) {
			continue;
		}

		idToolGeometry geometry;
		for ( int j = 0; j < tri->numIndexes; j++ ) {
			const idDrawVert &vert = tri->verts[tri->indexes[j]];
			const idVec3     &axis = ( mode == 1 || mode == 2 )
					? vert.tangents[mode - 1]
					: vert.normal;
			const idVec3      color = idVec3( 0.5f, 0.5f, 0.5f ) + 0.5f * axis;

			geometry.SetColor( idVec4( color.x, color.y, color.z, 0.5f ) );
			geometry.AddVertex( vert.xyz );
		}

		SetSurface( drawSurfs[i] );
		geometry.DrawTriangles();
	}
}

/*
================
ShowVertexColor

Draw each triangle with the solid vertex colors
================
*/
static void ShowVertexColor( drawSurf_t **drawSurfs, int numDrawSurfs ) {
	if ( !r_showVertexColor.GetBool() ) {
		return;
	}

	BeginTool( GLS_DEPTHFUNC_LESS );

	for ( int i = 0; i < numDrawSurfs; i++ ) {
		const srfTriangles_t *tri = drawSurfs[i]->geo;
		if ( !tri->verts ) {
			continue;
		}

		idToolGeometry geometry;
		for ( int j = 0; j < tri->numIndexes; j++ ) {
			const idDrawVert &vert = tri->verts[tri->indexes[j]];

			geometry.SetColor( vert.color );
			geometry.AddVertex( vert.xyz );
		}

		SetSurface( drawSurfs[i] );
		geometry.DrawTriangles();
	}
}

/*
================
ShowTris
================
*/
static void ShowTris( drawSurf_t **drawSurfs, int numDrawSurfs ) {
	// lines have no polygon offset, so this comes on top of the mvp matrix
	const float VISIBLE_OFFSET = 0.00001f;

	switch ( r_showTris.GetInteger() ) {
		case 0: break;

		case 1: // only draw visible ones
			BeginTool( GLS_DEFAULT );
			DrawWireSurfaces(
				drawSurfs, numDrawSurfs, colorWhite, true, VISIBLE_OFFSET );
			break;

		case 3: // draw all
			BeginTool( GLS_DEFAULT, false );
			DrawWireSurfaces(
				drawSurfs, numDrawSurfs, colorWhite, false, 0.0f );
			break;

		default: // draw all front facing
			BeginTool( GLS_DEFAULT, false );
			DrawWireSurfaces( drawSurfs, numDrawSurfs, colorWhite, true, 0.0f );
			break;
	}
}

/*
================
ShowSurfaceInfo
================
*/
static void ShowSurfaceInfo() {
	if ( !r_showSurfaceInfo.GetBool() ) {
		return;
	}

	const renderView_t &view = tr.primaryView->renderView;

	// start far enough away that we don't hit the player model
	const idVec3 start = view.vieworg + view.viewaxis[0] * 16.0f;
	const idVec3 end = start + view.viewaxis[0] * 1000.0f;

	modelTrace_t trace;
	if ( !tr.primaryWorld->Trace( trace, start, end, 0.0f, false ) ) {
		return;
	}

	tr.primaryWorld->DrawText( trace.entity->hModel->Name(),
		trace.point + view.viewaxis[2] * 12.0f, 0.35f, colorRed,
		view.viewaxis );
	tr.primaryWorld->DrawText( trace.material->GetName(), trace.point, 0.35f,
		colorBlue, view.viewaxis );
}

/*
================
ShowEdges

Non-shared edges are yellow, dangling silhouette edges red
================
*/
static void ShowEdges( drawSurf_t **drawSurfs, int numDrawSurfs ) {
	if ( !r_showEdges.GetBool() ) {
		return;
	}

	BeginTool( GLS_DEFAULT, false );

	for ( int i = 0; i < numDrawSurfs; i++ ) {
		const srfTriangles_t *tri = drawSurfs[i]->geo;
		if ( !tri->verts ) {
			continue;
		}

		const std::vector<glIndex_t> edges =
			GetEdges( tri->indexes, tri->numIndexes );
		const auto key = []( glIndex_t from, glIndex_t to ) {
			return static_cast<uint64_t>( from ) << 32
				| static_cast<uint32_t>( to );
		};

		std::unordered_set<uint64_t> directed;
		for ( size_t j = 0; j < edges.size(); j += 2 ) {
			directed.insert( key( edges[j], edges[j + 1] ) );
		}

		idToolGeometry geometry;
		geometry.SetColor( colorYellow );
		for ( size_t j = 0; j < edges.size(); j += 2 ) {
			// if another triangle has it backwards, the edge is shared
			if ( !directed.contains( key( edges[j + 1], edges[j] ) ) ) {
				geometry.AddLine(
					tri->verts[edges[j]].xyz, tri->verts[edges[j + 1]].xyz );
			}
		}

		// the plane number after all real planes is the dangling edge
		const int danglePlane = tri->numIndexes / 3;

		geometry.SetColor( colorRed );
		for ( int j = 0; tri->silEdges && j < tri->numSilEdges; j++ ) {
			const silEdge_t &edge = tri->silEdges[j];

			if ( edge.p1 == danglePlane || edge.p2 == danglePlane ) {
				geometry.AddLine(
					tri->verts[edge.v1].xyz, tri->verts[edge.v2].xyz );
			}
		}

		SetSurface( drawSurfs[i] );
		geometry.DrawLines();
	}
}

/*
================
ShowNormalNumbers

of the vertexes in white, of the triangles in cyan
================
*/
static void ShowNormalNumbers( const drawSurf_t *surf ) {
	const srfTriangles_t *tri = surf->geo;
	const idMat3         &axis = backEnd.viewDef->renderView.viewaxis;

	idToolGeometry geometry;
	idVec3         pos;

	geometry.SetColor( colorWhite );
	for ( int i = 0; i < tri->numVerts; i++ ) {
		const idDrawVert &vert = tri->verts[i];

		R_LocalPointToGlobal( surf->space->modelMatrix,
			vert.xyz + vert.tangents[0] + vert.normal * 0.2f, pos );
		geometry.AddText( va( "%d", i ), pos, 0.01f, axis, 1 );
	}

	geometry.SetColor( colorCyan );
	for ( int i = 0; i < tri->numIndexes; i += 3 ) {
		const idDrawVert &a = tri->verts[tri->indexes[i]];
		const idDrawVert &b = tri->verts[tri->indexes[i + 1]];
		const idDrawVert &c = tri->verts[tri->indexes[i + 2]];
		const idVec3      middle = ( a.xyz + b.xyz + c.xyz ) * ( 1.0f / 3.0f );

		R_LocalPointToGlobal(
			surf->space->modelMatrix, middle + a.normal * 0.2f, pos );
		geometry.AddText( va( "%d", i / 3 ), pos, 0.01f, axis, 1 );
	}

	geometry.DrawLines();
}

/*
================
ShowNormals
================
*/
static void ShowNormals( drawSurf_t **drawSurfs, int numDrawSurfs ) {
	// negative also shows numbers
	const float size = idMath::Fabs( r_showNormals.GetFloat() );

	if ( size == 0.0f ) {
		return;
	}

	BeginTool( GLS_DEFAULT, r_debugLineDepthTest.GetBool() );

	for ( int i = 0; i < numDrawSurfs; i++ ) {
		const srfTriangles_t *tri = drawSurfs[i]->geo;
		if ( !tri->verts ) {
			continue;
		}

		idToolGeometry geometry;
		for ( int j = 0; j < tri->numVerts; j++ ) {
			const idDrawVert &vert = tri->verts[j];

			geometry.SetColor( colorBlue );
			geometry.AddLine( vert.xyz, vert.xyz + size * vert.normal );
			geometry.SetColor( colorRed );
			geometry.AddLine( vert.xyz, vert.xyz + size * vert.tangents[0] );
			geometry.SetColor( colorGreen );
			geometry.AddLine( vert.xyz, vert.xyz + size * vert.tangents[1] );
		}

		SetSurface( drawSurfs[i] );
		geometry.DrawLines();
	}

	if ( r_showNormals.GetFloat() < 0.0f ) {
		SetWorld();
		for ( int i = 0; i < numDrawSurfs; i++ ) {
			if ( drawSurfs[i]->geo->verts ) {
				ShowNormalNumbers( drawSurfs[i] );
			}
		}
	}
}

/*
================
ShowTextureVectors

Draw texture vectors in the center of each triangle
================
*/
static void ShowTextureVectors( drawSurf_t **drawSurfs, int numDrawSurfs ) {
	const float size = r_showTextureVectors.GetFloat();

	if ( size == 0.0f ) {
		return;
	}

	BeginTool( GLS_DEPTHFUNC_LESS );

	for ( int i = 0; i < numDrawSurfs; i++ ) {
		const srfTriangles_t *tri = drawSurfs[i]->geo;
		if ( !tri->verts || !tri->facePlanes ) {
			continue;
		}

		idToolGeometry geometry;
		for ( int j = 0; j < tri->numIndexes; j += 3 ) {
			const idDrawVert &a = tri->verts[tri->indexes[j]];
			const idDrawVert &b = tri->verts[tri->indexes[j + 1]];
			const idDrawVert &c = tri->verts[tri->indexes[j + 2]];

			const float area = TextureArea( a, b, c );
			if ( area == 0.0f ) {
				continue;
			}

			// make the midpoint slightly above the triangle
			const idVec3 middle = ( a.xyz + b.xyz + c.xyz ) * ( 1.0f / 3.0f )
				+ 0.1f * tri->facePlanes[j / 3].Normal();

			// calculate the texture vectors
			const idVec3 d0 = b.xyz - a.xyz;
			const idVec3 d1 = c.xyz - a.xyz;
			const idVec2 st0 = b.st - a.st;
			const idVec2 st1 = c.st - a.st;

			idVec3 tangents[2] = {
				( d0 * st1.y - d1 * st0.y ) / area,
				( d1 * st0.x - d0 * st1.x ) / area,
			};
			tangents[0].Normalize();
			tangents[1].Normalize();

			geometry.SetColor( colorRed );
			geometry.AddLine( middle, middle + tangents[0] * size );
			geometry.SetColor( colorGreen );
			geometry.AddLine( middle, middle + tangents[1] * size );
		}

		SetSurface( drawSurfs[i] );
		geometry.DrawLines();
	}
}

/*
================
ShowDominantTris

Draw lines from each vertex to the dominant triangle center
================
*/
static void ShowDominantTris( drawSurf_t **drawSurfs, int numDrawSurfs ) {
	if ( !r_showDominantTri.GetBool() ) {
		return;
	}

	BeginTool( GLS_DEPTHFUNC_LESS );

	for ( int i = 0; i < numDrawSurfs; i++ ) {
		const srfTriangles_t *tri = drawSurfs[i]->geo;
		if ( !tri->verts || !tri->dominantTris ) {
			continue;
		}

		idToolGeometry geometry;
		geometry.SetColor( colorYellow );
		for ( int j = 0; j < tri->numVerts; j++ ) {
			const idVec3 &a = tri->verts[j].xyz;
			const idVec3 &b = tri->verts[tri->dominantTris[j].v2].xyz;
			const idVec3 &c = tri->verts[tri->dominantTris[j].v3].xyz;

			geometry.AddLine( ( a + b + c ) * ( 1.0f / 3.0f ), a );
		}

		SetSurface( drawSurfs[i] );
		geometry.DrawLines();
	}
}

/*
==============================================================================

    The world

==============================================================================
*/

/*
================
ShowViewEntitys
================
*/
static void ShowViewEntitys() {
	const viewEntity_t *entitys = backEnd.viewDef->viewEntitys;

	if ( !r_showViewEntitys.GetBool() ) {
		return;
	}
	if ( r_showViewEntitys.GetInteger() == 2 ) {
		common->Printf( "view entities: " );
		for ( const viewEntity_t *entity = entitys; entity;
			entity = entity->next ) {
			common->Printf(
				"%i ", entity->entityDef ? entity->entityDef->index : -1 );
		}
		common->Printf( "\n" );
		return;
	}

	BeginTool( GLS_DEFAULT, false );
	SetViewScissor( backEnd.viewDef->scissor );

	for ( const viewEntity_t *entity = entitys; entity;
		entity = entity->next ) {
		if ( !entity->entityDef ) {
			continue;
		}

		// draw the reference bounds in yellow
		idToolGeometry geometry;
		geometry.SetColor( colorYellow );
		geometry.AddBounds( entity->entityDef->referenceBounds );

		// draw the model bounds in white
		// particles won't instantiate without a current view
		idRenderModel *model = R_EntityDefDynamicModel( entity->entityDef );

		if ( model ) {
			geometry.SetColor( colorWhite );
			geometry.AddBounds( model->Bounds( &entity->entityDef->parms ) );
		}

		SetSpace( entity, false );
		geometry.DrawLines();
	}
}

/*
================
ShowLights

Visualize all light volumes used in the current scene
r_showLights 1	: just print volumes numbers, highlighting ones covering view
r_showLights 2	: also draw planes of each volume
r_showLights 3	: also draw edges of each volume
================
*/
static void ShowLights() {
	const int mode = r_showLights.GetInteger();
	int       count = 0;

	if ( !mode ) {
		return;
	}

	common->Printf( "volumes: " );

	for ( const viewLight_t *light = backEnd.viewDef->viewLights; light;
		light = light->next ) {
		const srfTriangles_t *tri = light->lightDef->frustumTris;
		count++;

		// depth buffered planes
		if ( mode >= 2 ) {
			BeginTool( BLEND_ALPHA | GLS_DEPTHMASK, true, CT_TWO_SIDED );
			SetWorld();
			SetFlatColor( idVec4( 0.0f, 0.0f, 1.0f, 0.25f ) );
			frame.StreamVertexes(
				vertexLayout_t::DRAWVERT, tri->verts, tri->numVerts );
			DrawSurfaceElements( BuiltinShader( builtin_t::FLAT ), tri );
		}

		// non-hidden lines
		if ( mode >= 3 ) {
			BeginTool( GLS_DEPTHMASK, false );
			SetWorld();
			SetFlatColor( colorWhite );
			frame.state.lines = true;
			frame.StreamVertexes(
				vertexLayout_t::DRAWVERT, tri->verts, tri->numVerts );
			frame.DrawIndexed( BuiltinShader( builtin_t::FLAT ),
				GetEdges( tri->indexes, tri->numIndexes ) );
		}

		// brackets if the view is in this volume
		const idRenderWorldLocal *world = backEnd.viewDef->renderWorld;
		const int index = world->lightDefs.FindIndex( light->lightDef );
		common->Printf( light->viewInsideLight ? "[%i] " : "%i ", index );
	}

	common->Printf( " = %i total\n", count );
}

/*
================
ShowPortals

Debugging tool, won't work correctly with SMP or when mirrors are present
================
*/
static void ShowPortals() {
	if ( !r_showPortals.GetBool() ) {
		return;
	}

	BeginTool( GLS_DEFAULT, false );
	SetWorld();

	backEnd.viewDef->renderWorld->ShowPortals(
		[]( const idWinding &winding, const idVec4 &color ) {
			idToolGeometry geometry;
			geometry.SetColor( color );
			for ( int i = 0; i < winding.GetNumPoints(); i++ ) {
				geometry.AddLine( winding[i].ToVec3(),
					winding[( i + 1 ) % winding.GetNumPoints()].ToVec3() );
			}
			geometry.DrawLines();
		} );
}

/*
================
ShowSilhouette

Blacks out all edges, then adds color for each edge that a shadow
plane extends from, allowing you to see doubled edges
================
*/
static void ShowSilhouette() {
	if ( !r_showSilhouette.GetBool() ) {
		return;
	}

	// clear all triangle edges to black
	BeginTool( GLS_DEFAULT, false );
	DrawWireSurfaces( backEnd.viewDef->drawSurfs, backEnd.viewDef->numDrawSurfs,
		colorBlack, false, 0.0f );

	// now blend in edges that cast silhouettes
	BeginTool( GLS_SRCBLEND_ONE | GLS_DSTBLEND_ONE, false );
	frame.state.lines = true;

	for ( const viewLight_t *light = backEnd.viewDef->viewLights; light;
		light = light->next ) {
		for ( const drawSurf_t *chain :
			{ light->globalShadows, light->localShadows } ) {
			for ( const drawSurf_t *surf = chain; surf;
				surf = surf->nextOnLight ) {
				const srfTriangles_t *tri = surf->geo;
				if ( !tri->shadowCache || !tri->indexes ) {
					continue;
				}

				// odd vertexes are the projected ones
				std::vector<glIndex_t> edges;
				for ( int i = 0; i < tri->numIndexes; i += 3 ) {
					const glIndex_t a = tri->indexes[i];
					const glIndex_t b = tri->indexes[i + 1];
					const glIndex_t c = tri->indexes[i + 2];

					if ( ( a & 1 ) + ( b & 1 ) + ( c & 1 ) == 1
						&& !( a & 1 ) ) {
						edges.insert( edges.end(), { a, ( b & 1 ) ? c : b } );
					}
				}

				SetSurface( surf );
				SetFlatColor( idVec4( 0.5f, 0.0f, 0.0f, 1.0f ) );
				frame.SetVertexes(
					vertexLayout_t::SHADOW_XYZ, tri->shadowCache );
				frame.DrawIndexed( BuiltinShader( builtin_t::FLAT ), edges );
			}
		}
	}
}

/*
==============================================================================

    What the game and the renderer ask for

==============================================================================
*/

/*
================
ShowDebugLines

First those without a depth test, if r_debugLineDepthTest doesn't force it
================
*/
static void ShowDebugLines() {
	if ( !rb_numDebugLines ) {
		return;
	}

	for ( const bool depthTest : { false, true } ) {
		idToolGeometry geometry;

		for ( int i = 0; i < rb_numDebugLines; i++ ) {
			const debugLine_t &line = rb_debugLines[i];

			if ( line.depthTest == depthTest ) {
				geometry.SetColor( line.rgb );
				geometry.AddLine( line.start, line.end );
			}
		}

		BeginTool( GLS_DEFAULT, depthTest || r_debugLineDepthTest.GetBool() );
		SetWorld();
		geometry.DrawLines();
	}
}

/*
================
ShowDebugText
================
*/
static void ShowDebugText() {
	if ( !rb_numDebugText ) {
		return;
	}

	for ( const bool depthTest : { false, true } ) {
		idToolGeometry geometry;

		for ( int i = 0; i < rb_numDebugText; i++ ) {
			const debugText_t &text = rb_debugText[i];

			if ( text.depthTest == depthTest ) {
				geometry.SetColor( text.color );
				geometry.AddText( text.text, text.origin, text.scale,
					text.viewAxis, text.align );
			}
		}

		BeginTool( GLS_DEFAULT, depthTest || r_debugLineDepthTest.GetBool() );
		SetWorld();
		geometry.DrawLines();
	}
}

/*
================
ShowDebugPolygons
================
*/
static void ShowDebugPolygons() {
	if ( !rb_numDebugPolygons ) {
		return;
	}

	const bool     filled = r_debugPolygonFilled.GetBool();
	idToolGeometry geometry;

	for ( int i = 0; i < rb_numDebugPolygons; i++ ) {
		const idWinding &winding = rb_debugPolygons[i].winding;
		const int        numPoints = winding.GetNumPoints();

		geometry.SetColor( rb_debugPolygons[i].rgb );

		if ( filled ) {
			for ( int j = 2; j < numPoints; j++ ) {
				geometry.AddVertex( winding[0].ToVec3() );
				geometry.AddVertex( winding[j - 1].ToVec3() );
				geometry.AddVertex( winding[j].ToVec3() );
			}
		} else {
			for ( int j = 0; j < numPoints; j++ ) {
				geometry.AddLine( winding[j].ToVec3(),
					winding[( j + 1 ) % numPoints].ToVec3() );
			}
		}
	}

	BeginTool( filled ? BLEND_ALPHA | GLS_DEPTHMASK : GLS_DEFAULT );
	SetWorld();

	if ( filled ) {
		frame.state.offsetFactor = -1.0f;
		frame.state.offsetUnits = -2.0f;
		geometry.DrawTriangles();
	} else {
		geometry.DrawLines();
	}
}

/*
==============================================================================

    Pictures

==============================================================================
*/

/*
================
DrawPicture

The corners are parts of the viewport, from its lower left corner. The first
row of the image is at the bottom if it is upright
================
*/
static void DrawPicture( idImage *image, const idVec2 &mins, const idVec2 &maxs,
	bool upright, int stateBits ) {
	const idVec4 mvp[4] = {
		idVec4( 2.0f, 0.0f, 0.0f, -1.0f ),
		idVec4( 0.0f, 2.0f, 0.0f, -1.0f ),
		vec4_zero,
		idVec4( 0.0f, 0.0f, 0.0f, 1.0f ),
	};
	const float bottom = upright ? 0.0f : 1.0f;

	const auto addCorner = [&]( idToolGeometry &geometry, bool right,
							   bool top ) {
		geometry.AddVertex(
			idVec3( right ? maxs.x : mins.x, top ? maxs.y : mins.y, 0.0f ),
			idVec2( right ? 1.0f : 0.0f, top ? 1.0f - bottom : bottom ) );
	};

	idToolGeometry geometry;
	addCorner( geometry, false, false );
	addCorner( geometry, false, true );
	addCorner( geometry, true, true );
	addCorner( geometry, false, false );
	addCorner( geometry, true, true );
	addCorner( geometry, true, false );

	BeginTool( stateBits | GLS_DEPTHMASK, false, CT_TWO_SIDED );
	geometry.DrawTriangles( mvp, image );
}

/*
================
TestImage

Display a single image over most of the screen
================
*/
static void TestImage() {
	idImage *image = tr.testImage;
	idVec2   size( 0.25f, 0.25f );

	if ( !image ) {
		return;
	}

	if ( tr.testVideo ) {
		const cinData_t cin = tr.testVideo->ImageForTime( static_cast<int>(
			1000 * ( backEnd.viewDef->floatTime - tr.testVideoStartTime ) ) );

		if ( !cin.image ) {
			tr.testImage = NULL;
			return;
		}
		image->UploadScratch( cin.image, cin.imageWidth, cin.imageHeight );
	} else {
		const float largest = Max( image->uploadWidth, image->uploadHeight );

		size.x *= image->uploadWidth / largest * glConfig.vidHeight
			/ glConfig.vidWidth;
		size.y *= image->uploadHeight / largest;
	}

	DrawPicture( image, idVec2( 0.5f - size.x, 0.0f ),
		idVec2( 0.5f + size.x, size.y * 2.0f ), false, BLEND_ALPHA );
}

// the pictures of the gamma tests
const int GAMMA_SIZE = 512;
const int GAMMA_BAR = 64;
const int GAMMA_COLUMN = GAMMA_SIZE / 4;

/*
================
DrawGammaPicture

pixel by pixel. The function gives the color at a column and row
================
*/
template<class T>
static void DrawGammaPicture( T &&getColor ) {
	std::vector<byte> texels( GAMMA_SIZE * GAMMA_SIZE * 4, 255 );

	for ( int y = 0; y < GAMMA_SIZE; y++ ) {
		for ( int x = 0; x < GAMMA_SIZE; x++ ) {
			for ( int i = 0; i < 3; i++ ) {
				texels[( y * GAMMA_SIZE + x ) * 4 + i] =
					idMath::ClampInt( 0, 255, getColor( x, y, i ) );
			}
		}
	}
	globalImages->cinematicImage->UploadScratch(
		texels.data(), GAMMA_SIZE, GAMMA_SIZE );

	const idScreenRect &viewport = backEnd.viewDef->viewport;
	const idVec2        pixel( 1.0f / ( viewport.x2 + 1 - viewport.x1 ),
			   1.0f / ( viewport.y2 + 1 - viewport.y1 ) );
	const idVec2        mins( idMath::Rint( 0.01f / pixel.x ) * pixel.x,
			   idMath::Rint( 0.01f / pixel.y ) * pixel.y );

	DrawPicture( globalImages->cinematicImage, mins, mins + pixel * GAMMA_SIZE,
		true, GLS_DEFAULT );
}

/*
================
GammaStep

The geometrically increasing steps of the columns
================
*/
static float GammaStep( int x ) {
	return 64.0f * powf( 1.5f, x / GAMMA_COLUMN );
}

/*
================
TestGamma

Solid colors above dithered ones, which look alike if the gamma is right
================
*/
static void TestGamma() {
	if ( r_testGamma.GetInteger() <= 0 ) {
		return;
	}

	DrawGammaPicture( []( int x, int y, int component ) -> int {
		const int mask = y / GAMMA_BAR;
		const int base = x / GAMMA_COLUMN * 64;

		if ( mask == 0 ) {
			return GammaStep( x );
		}
		if ( !( mask & ( 1 << component ) ) ) {
			return 0;
		}
		if ( y % GAMMA_BAR < GAMMA_BAR / 2 ) {
			return base + 32;
		}
		return ( ( x ^ y ) & 1 ) ? base : base + 63;
	} );
}

/*
================
TestGammaBias
================
*/
static void TestGammaBias() {
	if ( r_testGammaBias.GetInteger() <= 0 ) {
		return;
	}

	DrawGammaPicture( []( int x, int y, int ) -> int {
		return GammaStep( x ) - 40 + y / GAMMA_BAR * 10;
	} );
}

/*
================
ShowImages

Draw all the images to the screen, on top of whatever
was there.  This is used to test for texture thrashing.
================
*/
void ShowImages() {
	// a grid on id's virtual screen
	const float width = glConfig.vidWidth / 20 / 640.0f;
	const float height = glConfig.vidHeight / 15 / 480.0f;

	frame.SetViewport( 0, 0, glConfig.vidWidth, glConfig.vidHeight, true );
	frame.SetDepthRange( 1.0f );
	frame.SetScissor( 0, 0, glConfig.vidWidth, glConfig.vidHeight );

	for ( int i = 0; i < globalImages->images.Num(); i++ ) {
		idImage *image = globalImages->images[i];

		if ( !image->backendImage && !image->partialImage ) {
			continue;
		}

		const float left = i % 20 * width;
		const float top = 1.0f - i / 20 * height;

		// show in proportional size in mode 2
		idVec2 size( width, height );
		if ( r_showImages.GetInteger() == 2 ) {
			size.x *= image->uploadWidth / 512.0f;
			size.y *= image->uploadHeight / 512.0f;
		}

		DrawPicture( image, idVec2( left, top - size.y ),
			idVec2( left + size.x, top ), false, BLEND_ALPHA );
	}
}

/*
==============================================================================

    Traces

==============================================================================
*/

/*
================
AddExpandedTriangles

The outlines of triangles grown by a radius
================
*/
static void AddExpandedTriangles( idToolGeometry &geometry,
	const srfTriangles_t *tri, float radius, const idVec3 &view ) {
	for ( int i = 0; i < tri->numIndexes; i += 3 ) {
		idVec3 corners[3];
		for ( int j = 0; j < 3; j++ ) {
			corners[j] = tri->verts[tri->indexes[i + j]].xyz;
		}

		const idVec3 edge = corners[0] - corners[1];
		const idVec3 normal = edge.Cross( corners[1] - corners[2] );
		if ( normal * corners[0] < normal * view ) {
			continue;
		}

		// away from each side
		idVec3 sides[3];
		for ( int j = 0; j < 3; j++ ) {
			sides[j] = normal.Cross( corners[j] - corners[( j + 1 ) % 3] );
			sides[j].Normalize();
		}

		// an arc around each corner
		std::vector<idVec3> outline;
		for ( int j = 0; j < 3; j++ ) {
			const int k = ( j + 1 ) % 3;

			for ( int step = 0; step <= 4; step++ ) {
				const float part = step * 0.25f;
				idVec3      dir = sides[j] * ( 1.0f - part ) + sides[k] * part;
				dir.Normalize();
				outline.push_back( corners[k] + dir * radius );
			}
		}
		geometry.AddLoop( outline.data(), outline.size() );
	}
}

/*
================
ShowTrace

What is in front of the view
================
*/
static void ShowTrace( drawSurf_t **drawSurfs, int numDrawSurfs ) {
	if ( !r_showTrace.GetInteger() ) {
		return;
	}

	const float radius = ( r_showTrace.GetInteger() == 2 ) ? 5.0f : 0.0f;

	// determine the points of the trace
	const renderView_t &view = backEnd.viewDef->renderView;
	const idVec3        start = view.vieworg;
	const idVec3        end = start + 4000.0f * view.viewaxis[0];

	for ( int i = 0; i < numDrawSurfs; i++ ) {
		const drawSurf_t     *surf = drawSurfs[i];
		const srfTriangles_t *tri = surf->geo;

		if ( !tri || !tri->verts || !tri->ambientCache ) {
			continue;
		}

		// transform the points into local space
		idVec3 localStart, localEnd;
		R_GlobalPointToLocal( surf->space->modelMatrix, start, localStart );
		R_GlobalPointToLocal( surf->space->modelMatrix, end, localEnd );

		// check the bounding box
		if ( !tri->bounds.Expand( radius ).LineIntersection(
				 localStart, localEnd ) ) {
			continue;
		}

		// highlight the surface
		BeginTool( BLEND_ALPHA );
		SetSpace( surf->space, false );
		SetViewScissor( backEnd.viewDef->scissor );
		SetFlatColor( idVec4( 1.0f, 0.0f, 0.0f, 0.25f ) );
		frame.SetVertexes( vertexLayout_t::DRAWVERT, tri->ambientCache );
		DrawSurfaceElements( BuiltinShader( builtin_t::FLAT ), tri );

		// draw the bounding box
		idToolGeometry geometry;
		geometry.AddBounds( tri->bounds );

		if ( radius != 0.0f ) {
			geometry.SetColor( idVec4( 0.5f, 0.5f, 1.0f, 1.0f ) );
			AddExpandedTriangles( geometry, tri, radius, localStart );
		}

		// check the exact surfaces
		const localTrace_t hit =
			R_LocalTrace( localStart, localEnd, radius, tri );
		if ( hit.fraction < 1.0f ) {
			geometry.SetColor( colorWhite );
			geometry.AddBounds( idBounds( hit.point ).Expand( 1.0f ) );
		}

		frame.state.stateBits = GLS_DEPTHFUNC_ALWAYS;
		geometry.DrawLines();
	}
}

/*
================
ShowDebugTools
================
*/
void ShowDebugTools( drawSurf_t **drawSurfs, int numDrawSurfs ) {
	// don't do anything if this was a 2D rendering
	if ( !backEnd.viewDef->viewEntitys ) {
		return;
	}

	RB_LogComment( "---------- ShowDebugTools ----------\n" );

	SetViewScissor( backEnd.viewDef->scissor );

	ShowLightCount();
	ShowShadowCount();
	ShowTexturePolarity( drawSurfs, numDrawSurfs );
	ShowTangentSpace( drawSurfs, numDrawSurfs );
	ShowVertexColor( drawSurfs, numDrawSurfs );
	ShowTris( drawSurfs, numDrawSurfs );
	ShowUnsmoothedTangents( drawSurfs, numDrawSurfs );
	ShowSurfaceInfo();
	ShowEdges( drawSurfs, numDrawSurfs );
	ShowNormals( drawSurfs, numDrawSurfs );
	ShowViewEntitys();
	ShowLights();
	ShowTextureVectors( drawSurfs, numDrawSurfs );
	ShowDominantTris( drawSurfs, numDrawSurfs );

	// these are for the whole view
	SetViewScissor( backEnd.viewDef->scissor );
	frame.SetDepthRange( 1.0f );

	TestGamma();
	TestGammaBias();
	TestImage();
	ShowPortals();
	ShowSilhouette();

	SetViewScissor( backEnd.viewDef->scissor );
	if ( r_showDepth.GetBool() ) {
		frame.FilterScene( BuiltinShader( builtin_t::SHOW_DEPTH ) );
	}
	if ( r_showIntensity.GetBool() ) {
		frame.FilterScene( BuiltinShader( builtin_t::SHOW_INTENSITY ) );
	}

	ShowDebugLines();
	ShowDebugText();
	ShowDebugPolygons();
	ShowTrace( drawSurfs, numDrawSurfs );

	frame.state = {};
}

} // namespace webgpu
