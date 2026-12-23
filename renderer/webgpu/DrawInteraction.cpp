// SPDX-License-Identifier: GPL-3.0-or-later

#include "../../idlib/precompiled.h"
#pragma hdrstop

#include "webgpu_local.h"

/*
==============================================================================

    Lights and their stencil shadows, drawn with id's own programs.

    The order of everything, and what is skipped, is that of the OpenGL
    backend in ../gl/draw_arb2.cpp.

==============================================================================
*/

namespace webgpu {

/*
==============================================================================

    Stencil shadows

==============================================================================
*/

/*
================
DrawShadow

the shadow volumes face INSIDE
================
*/
static void DrawShadow( const drawSurf_t *surf ) {
	const srfTriangles_t *tri = surf->geo;

	if ( surf->space != backEnd.currentSpace ) {
		SetSpace( surf->space );

		// the vertex program projects the rear surfaces away from the light
		idVec4 &localLight = programParms.vertexEnv[PP_LIGHT_ORIGIN];
		R_GlobalPointToLocal( surf->space->modelMatrix,
			backEnd.vLight->globalLightOrigin, localLight.ToVec3() );
		localLight.w = 0.0f;
	}
	SetViewScissor( surf->scissorRect );

	if ( !tri->shadowCache ) {
		return;
	}

	bool      external;
	const int numIndexes = RB_GetShadowIndexes( surf, external );

	const shader_t *shader = r_useShadowVertexProgram.GetBool()
		? FlatProgramShader( VPROG_STENCIL_SHADOW )
		: &BuiltinShader( builtin_t::FLAT );
	if ( !shader ) {
		common->FatalError( "shadow.vp is missing or broken" );
	}

	idVec4 color( 0.0f, 0.0f, 0.0f, 1.0f );
	if ( r_showShadows.GetInteger() ) {
		color.ToVec3() = RB_GetShadowColor( tri, numIndexes, external );
	}

	if ( r_useShadowVertexProgram.GetBool() ) {
		SetProgramUniforms( *shader );
		frame.SetUniforms( programType_t::FRAGMENT, &color, sizeof( color ) );
	} else {
		struct {
			idVec4 mvp[4];
			idVec4 color;
		} uniforms;
		memcpy( uniforms.mvp, matrices.mvp, sizeof( uniforms.mvp ) );
		uniforms.color = color;
		frame.SetUniforms( uniforms );
	}

	if ( r_showShadows.GetInteger() ) {
		frame.state.stencil = stencilMode_t::OFF;
	} else {
		frame.state.stencil = external ? stencilMode_t::VOLUME_EXTERNAL
									   : stencilMode_t::VOLUME_INTERNAL;
	}

	frame.SetVertexes( vertexLayout_t::SHADOW, tri->shadowCache );
	if ( frame.state.lines ) {
		frame.DrawIndexed( *shader, GetEdges( tri->indexes, numIndexes ) );
	} else {
		frame.DrawIndexed( *shader, tri, numIndexes );
	}

	backEnd.pc.c_shadowElements++;
	backEnd.pc.c_shadowIndexes += numIndexes;
	backEnd.pc.c_shadowVertexes += tri->numVerts;
}

/*
================
DrawShadows

The stencil buffer should have been set to 128 on any surfaces that might
receive shadows
================
*/
static void DrawShadows( const drawSurf_t *surf ) {
	if ( !r_shadows.GetBool() || !surf ) {
		return;
	}

	RB_LogComment( "---------- DrawShadows ----------\n" );

	const drawState_t oldState = frame.state;
	frame.state.cull = CT_TWO_SIDED;

	// for visualizing the shadows
	if ( r_showShadows.GetInteger() == 2 ) {
		// draw filled in
		frame.state.stateBits = GLS_DEPTHMASK | GLS_SRCBLEND_ONE
			| GLS_DSTBLEND_ONE | GLS_DEPTHFUNC_LESS;
	} else if ( r_showShadows.GetInteger() ) {
		// draw as lines, filling the depth buffer
		frame.state.stateBits =
			GLS_SRCBLEND_ONE | GLS_DSTBLEND_ZERO | GLS_DEPTHFUNC_ALWAYS;
		frame.state.lines = true;
	} else {
		// don't write to the color buffer, just the stencil buffer
		frame.state.stateBits =
			GLS_DEPTHMASK | GLS_COLORMASK | GLS_ALPHAMASK | GLS_DEPTHFUNC_LESS;
	}

	frame.state.offsetFactor = r_shadowPolygonFactor.GetFloat();
	frame.state.offsetUnits = -r_shadowPolygonOffset.GetFloat();

	backEnd.currentSpace = NULL;
	for ( ; surf; surf = surf->nextOnLight ) {
		DrawShadow( surf );
	}

	frame.state = oldState;
}

/*
================
ResetStencil

for a light. WebGPU clears whole targets only, so this is a draw
================
*/
static void ResetStencil( const idScreenRect &scissor ) {
	const drawState_t oldState = frame.state;

	frame.state = {};
	frame.state.stateBits = GLS_COLORMASK | GLS_ALPHAMASK;
	frame.state.cull = CT_TWO_SIDED;
	frame.state.depthTest = false;
	frame.state.stencil = stencilMode_t::RESET;

	SetViewScissor( scissor );
	frame.SetVertexes( vertexLayout_t::NONE, NULL );
	frame.SetUniforms( vec4_zero );
	frame.Draw( BuiltinShader( builtin_t::FILL ), 3 );

	frame.state = oldState;
}

/*
==============================================================================

    Interactions

==============================================================================
*/

static const shader_t *interactionShader;

/*
================
BeginSurface
================
*/
static void BeginSurface( const drawSurf_t *surf ) {
	SetSpace( surf->space );
	SetViewScissor( surf->scissorRect );
	frame.SetVertexes( vertexLayout_t::DRAWVERT, surf->geo->ambientCache );
}

/*
================
DrawInteraction
================
*/
static void DrawInteraction( const drawInteraction_t *din ) {
	idVec4 *vertexEnv = programParms.vertexEnv;
	idVec4 *fragmentEnv = programParms.fragmentEnv;

	vertexEnv[PP_LIGHT_ORIGIN] = din->localLightOrigin;
	vertexEnv[PP_VIEW_ORIGIN] = din->localViewOrigin;
	vertexEnv[PP_LIGHT_PROJECT_S] = din->lightProjection[0];
	vertexEnv[PP_LIGHT_PROJECT_T] = din->lightProjection[1];
	vertexEnv[PP_LIGHT_PROJECT_Q] = din->lightProjection[2];
	vertexEnv[PP_LIGHT_FALLOFF_S] = din->lightProjection[3];
	vertexEnv[PP_BUMP_MATRIX_S] = din->bumpMatrix[0];
	vertexEnv[PP_BUMP_MATRIX_T] = din->bumpMatrix[1];
	vertexEnv[PP_DIFFUSE_MATRIX_S] = din->diffuseMatrix[0];
	vertexEnv[PP_DIFFUSE_MATRIX_T] = din->diffuseMatrix[1];
	vertexEnv[PP_SPECULAR_MATRIX_S] = din->specularMatrix[0];
	vertexEnv[PP_SPECULAR_MATRIX_T] = din->specularMatrix[1];

	const idVec4 one( 1.0f, 1.0f, 1.0f, 1.0f );

	switch ( din->vertexColor ) {
		case SVC_IGNORE:
			vertexEnv[PP_COLOR_MODULATE] = vec4_zero;
			vertexEnv[PP_COLOR_ADD] = one;
			break;
		case SVC_MODULATE:
			vertexEnv[PP_COLOR_MODULATE] = one;
			vertexEnv[PP_COLOR_ADD] = vec4_zero;
			break;
		case SVC_INVERSE_MODULATE:
			vertexEnv[PP_COLOR_MODULATE] = -one;
			vertexEnv[PP_COLOR_ADD] = one;
			break;
	}

	fragmentEnv[0] = din->diffuseColor;
	fragmentEnv[1] = din->specularColor;

	// testing fragment based normal mapping
	if ( r_testARBProgram.GetBool() ) {
		fragmentEnv[2] = din->localLightOrigin;
		fragmentEnv[3] = din->localViewOrigin;
	}

	SetProgramUniforms( *interactionShader );

	frame.BindImage( 1, din->bumpImage ); // per-surface
	frame.BindImage( 2, din->lightFalloffImage );
	frame.BindImage( 3, din->lightImage );
	frame.BindImage( 4, din->diffuseImage );  // per-surface
	frame.BindImage( 5, din->specularImage ); // per-surface

	DrawSurfaceElements( *interactionShader, din->surf->geo );
}

/*
================
DrawSurfaceInteractions
================
*/
static void DrawSurfaceInteractions( const drawSurf_t *surf ) {
	if ( !surf ) {
		return;
	}

	const bool test = r_testARBProgram.GetBool();

	interactionShader = test
		? ProgramShader( VPROG_TEST, FPROG_TEST )
		: ProgramShader( VPROG_INTERACTION, FPROG_INTERACTION );
	if ( !interactionShader ) {
		common->FatalError(
			"%s.vfp is missing or broken", test ? "test" : "interaction" );
	}

	frame.state.stateBits =
		GLS_SRCBLEND_ONE | GLS_DSTBLEND_ONE | GLS_DEPTHMASK | backEnd.depthFunc;

	// texture 0 is the normalization cube map for the vector towards the light
	const bool ambient = backEnd.vLight->lightShader->IsAmbientLight();
	frame.BindImage( 0,
		ambient ? globalImages->ambientNormalMap
				: globalImages->normalCubeMapImage );

	// texture 6 is the specular lookup table. The test has variable
	// specularity in the alpha channel
	frame.BindImage( 6,
		test ? globalImages->specular2DTableImage
			 : globalImages->specularTableImage );

	backEnd.currentSpace = NULL;
	for ( ; surf; surf = surf->nextOnLight ) {
		// this may cause DrawInteraction to be exacuted multiple times with
		// different colors and images if the surface or light have multiple
		// layers
		RB_CreateSingleDrawInteractions( surf,
			{ BeginSurface, DrawInteraction, []( const drawSurf_t * ) {} } );
	}
}

/*
================
DrawInteractions
================
*/
void DrawInteractions() {
	//
	// for each light, perform adding and shadowing
	//
	for ( viewLight_t *light = backEnd.viewDef->viewLights; light;
		light = light->next ) {
		backEnd.vLight = light;

		// do fogging later
		if ( light->lightShader->IsFogLight()
			|| light->lightShader->IsBlendLight() ) {
			continue;
		}

		if ( !light->localInteractions && !light->globalInteractions
			&& !light->translucentInteractions ) {
			continue;
		}

		// without shadows there is no need to touch the stencil buffer
		if ( light->globalShadows || light->localShadows ) {
			ResetStencil( light->scissorRect );
			frame.state.stencil = stencilMode_t::TEST;
		}

		DrawShadows( light->globalShadows );
		DrawSurfaceInteractions( light->localInteractions );
		DrawShadows( light->localShadows );
		DrawSurfaceInteractions( light->globalInteractions );

		frame.state.stencil = stencilMode_t::OFF;

		// translucent surfaces never get stencil shadowed
		if ( !r_skipTranslucent.GetBool() ) {
			backEnd.depthFunc = GLS_DEPTHFUNC_LESS;
			DrawSurfaceInteractions( light->translucentInteractions );
			backEnd.depthFunc = GLS_DEPTHFUNC_EQUAL;
		}
	}
}

} // namespace webgpu
