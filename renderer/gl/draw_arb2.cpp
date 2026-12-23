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

#include "../../idlib/precompiled.h"
#pragma hdrstop

#include "gl_local.h"

/*
==============================================================================

GENERAL INTERACTION RENDERING

==============================================================================
*/

/*
====================
GL_SelectTextureNoClient
====================
*/
static void GL_SelectTextureNoClient( int unit ) {
	glState.currenttmu = unit;
	qglActiveTextureARB( GL_TEXTURE0_ARB + unit );
	RB_LogComment( "glActiveTextureARB( %i )\n", unit );
}

/*
==================
RB_ARB2_BeginSurface
==================
*/
static void RB_ARB2_BeginSurface( const drawSurf_t *surf ) {
	// change the matrix if needed
	if ( surf->space != backEnd.currentSpace ) {
		backEnd.currentSpace = surf->space;
		qglLoadMatrixf( surf->space->modelViewMatrix );
	}

	// change the scissor if needed
	if ( r_useScissor.GetBool()
		&& !backEnd.currentScissor.Equals( surf->scissorRect ) ) {
		backEnd.currentScissor = surf->scissorRect;
		qglScissor( backEnd.viewDef->viewport.x1 + backEnd.currentScissor.x1,
			backEnd.viewDef->viewport.y1 + backEnd.currentScissor.y1,
			backEnd.currentScissor.x2 + 1 - backEnd.currentScissor.x1,
			backEnd.currentScissor.y2 + 1 - backEnd.currentScissor.y1 );
	}

	// hack depth range if needed
	if ( surf->space->weaponDepthHack ) {
		RB_EnterWeaponDepthHack();
	}

	if ( surf->space->modelDepthHack ) {
		RB_EnterModelDepthHack( surf->space->modelDepthHack );
	}
}

/*
==================
RB_ARB2_EndSurface
==================
*/
static void RB_ARB2_EndSurface( const drawSurf_t *surf ) {
	// unhack depth range if needed
	if ( surf->space->weaponDepthHack || surf->space->modelDepthHack != 0.0f ) {
		RB_LeaveDepthHack();
	}
}

/*
==================
RB_ARB2_DrawInteraction
==================
*/
static void RB_ARB2_DrawInteraction( const drawInteraction_t *din ) {
	// load all the vertex program parameters
	qglProgramEnvParameter4fvARB( GL_VERTEX_PROGRAM_ARB, PP_LIGHT_ORIGIN,
		din->localLightOrigin.ToFloatPtr() );
	qglProgramEnvParameter4fvARB( GL_VERTEX_PROGRAM_ARB, PP_VIEW_ORIGIN,
		din->localViewOrigin.ToFloatPtr() );
	qglProgramEnvParameter4fvARB( GL_VERTEX_PROGRAM_ARB, PP_LIGHT_PROJECT_S,
		din->lightProjection[0].ToFloatPtr() );
	qglProgramEnvParameter4fvARB( GL_VERTEX_PROGRAM_ARB, PP_LIGHT_PROJECT_T,
		din->lightProjection[1].ToFloatPtr() );
	qglProgramEnvParameter4fvARB( GL_VERTEX_PROGRAM_ARB, PP_LIGHT_PROJECT_Q,
		din->lightProjection[2].ToFloatPtr() );
	qglProgramEnvParameter4fvARB( GL_VERTEX_PROGRAM_ARB, PP_LIGHT_FALLOFF_S,
		din->lightProjection[3].ToFloatPtr() );
	qglProgramEnvParameter4fvARB( GL_VERTEX_PROGRAM_ARB, PP_BUMP_MATRIX_S,
		din->bumpMatrix[0].ToFloatPtr() );
	qglProgramEnvParameter4fvARB( GL_VERTEX_PROGRAM_ARB, PP_BUMP_MATRIX_T,
		din->bumpMatrix[1].ToFloatPtr() );
	qglProgramEnvParameter4fvARB( GL_VERTEX_PROGRAM_ARB, PP_DIFFUSE_MATRIX_S,
		din->diffuseMatrix[0].ToFloatPtr() );
	qglProgramEnvParameter4fvARB( GL_VERTEX_PROGRAM_ARB, PP_DIFFUSE_MATRIX_T,
		din->diffuseMatrix[1].ToFloatPtr() );
	qglProgramEnvParameter4fvARB( GL_VERTEX_PROGRAM_ARB, PP_SPECULAR_MATRIX_S,
		din->specularMatrix[0].ToFloatPtr() );
	qglProgramEnvParameter4fvARB( GL_VERTEX_PROGRAM_ARB, PP_SPECULAR_MATRIX_T,
		din->specularMatrix[1].ToFloatPtr() );

	// testing fragment based normal mapping
	if ( r_testARBProgram.GetBool() ) {
		qglProgramEnvParameter4fvARB(
			GL_FRAGMENT_PROGRAM_ARB, 2, din->localLightOrigin.ToFloatPtr() );
		qglProgramEnvParameter4fvARB(
			GL_FRAGMENT_PROGRAM_ARB, 3, din->localViewOrigin.ToFloatPtr() );
	}

	static const float zero[4] = { 0, 0, 0, 0 };
	static const float one[4] = { 1, 1, 1, 1 };
	static const float negOne[4] = { -1, -1, -1, -1 };

	switch ( din->vertexColor ) {
		case SVC_IGNORE:
			qglProgramEnvParameter4fvARB(
				GL_VERTEX_PROGRAM_ARB, PP_COLOR_MODULATE, zero );
			qglProgramEnvParameter4fvARB(
				GL_VERTEX_PROGRAM_ARB, PP_COLOR_ADD, one );
			break;
		case SVC_MODULATE:
			qglProgramEnvParameter4fvARB(
				GL_VERTEX_PROGRAM_ARB, PP_COLOR_MODULATE, one );
			qglProgramEnvParameter4fvARB(
				GL_VERTEX_PROGRAM_ARB, PP_COLOR_ADD, zero );
			break;
		case SVC_INVERSE_MODULATE:
			qglProgramEnvParameter4fvARB(
				GL_VERTEX_PROGRAM_ARB, PP_COLOR_MODULATE, negOne );
			qglProgramEnvParameter4fvARB(
				GL_VERTEX_PROGRAM_ARB, PP_COLOR_ADD, one );
			break;
	}

	// set the constant colors
	qglProgramEnvParameter4fvARB(
		GL_FRAGMENT_PROGRAM_ARB, 0, din->diffuseColor.ToFloatPtr() );
	qglProgramEnvParameter4fvARB(
		GL_FRAGMENT_PROGRAM_ARB, 1, din->specularColor.ToFloatPtr() );

	// set the textures

	// texture 1 will be the per-surface bump map
	GL_SelectTextureNoClient( 1 );
	GL_BindImage( din->bumpImage );

	// texture 2 will be the light falloff texture
	GL_SelectTextureNoClient( 2 );
	GL_BindImage( din->lightFalloffImage );

	// texture 3 will be the light projection texture
	GL_SelectTextureNoClient( 3 );
	GL_BindImage( din->lightImage );

	// texture 4 is the per-surface diffuse map
	GL_SelectTextureNoClient( 4 );
	GL_BindImage( din->diffuseImage );

	// texture 5 is the per-surface specular map
	GL_SelectTextureNoClient( 5 );
	GL_BindImage( din->specularImage );

	// draw it
	RB_DrawElementsWithCounters( din->surf->geo );
}

/*
=============
RB_ARB2_CreateDrawInteractions

=============
*/
void RB_ARB2_CreateDrawInteractions( const drawSurf_t *surf ) {
	if ( !surf ) {
		return;
	}

	// perform setup here that will be constant for all interactions
	GL_State( GLS_SRCBLEND_ONE | GLS_DSTBLEND_ONE | GLS_DEPTHMASK
		| backEnd.depthFunc );

	// bind the vertex program
	if ( r_testARBProgram.GetBool() ) {
		qglBindProgramARB( GL_VERTEX_PROGRAM_ARB, VPROG_TEST );
		qglBindProgramARB( GL_FRAGMENT_PROGRAM_ARB, FPROG_TEST );
	} else {
		qglBindProgramARB( GL_VERTEX_PROGRAM_ARB, VPROG_INTERACTION );
		qglBindProgramARB( GL_FRAGMENT_PROGRAM_ARB, FPROG_INTERACTION );
	}

	qglEnable( GL_VERTEX_PROGRAM_ARB );
	qglEnable( GL_FRAGMENT_PROGRAM_ARB );

	// enable the vertex arrays
	qglEnableVertexAttribArrayARB( 8 );
	qglEnableVertexAttribArrayARB( 9 );
	qglEnableVertexAttribArrayARB( 10 );
	qglEnableVertexAttribArrayARB( 11 );
	qglEnableClientState( GL_COLOR_ARRAY );

	// texture 0 is the normalization cube map for the vector towards the light
	GL_SelectTextureNoClient( 0 );
	if ( backEnd.vLight->lightShader->IsAmbientLight() ) {
		GL_BindImage( globalImages->ambientNormalMap );
	} else {
		GL_BindImage( globalImages->normalCubeMapImage );
	}

	// texture 6 is the specular lookup table
	GL_SelectTextureNoClient( 6 );
	if ( r_testARBProgram.GetBool() ) {
		// variable specularity in alpha channel
		GL_BindImage( globalImages->specular2DTableImage );
	} else {
		GL_BindImage( globalImages->specularTableImage );
	}

	for ( ; surf; surf = surf->nextOnLight ) {
		// perform setup here that will not change over multiple interaction
		// passes

		// set the vertex pointers
		idDrawVert *ac =
			(idDrawVert *)GL_BindVertexCache( surf->geo->ambientCache );
		qglColorPointer( 4, GL_UNSIGNED_BYTE, sizeof( idDrawVert ), ac->color );
		qglVertexAttribPointerARB( 11, 3, GL_FLOAT, false, sizeof( idDrawVert ),
			ac->normal.ToFloatPtr() );
		qglVertexAttribPointerARB( 10, 3, GL_FLOAT, false, sizeof( idDrawVert ),
			ac->tangents[1].ToFloatPtr() );
		qglVertexAttribPointerARB( 9, 3, GL_FLOAT, false, sizeof( idDrawVert ),
			ac->tangents[0].ToFloatPtr() );
		qglVertexAttribPointerARB(
			8, 2, GL_FLOAT, false, sizeof( idDrawVert ), ac->st.ToFloatPtr() );
		qglVertexPointer(
			3, GL_FLOAT, sizeof( idDrawVert ), ac->xyz.ToFloatPtr() );

		// this may cause RB_ARB2_DrawInteraction to be exacuted multiple
		// times with different colors and images if the surface or light have
		// multiple layers
		RB_CreateSingleDrawInteractions( surf,
			{ RB_ARB2_BeginSurface, RB_ARB2_DrawInteraction,
				RB_ARB2_EndSurface } );
	}

	qglDisableVertexAttribArrayARB( 8 );
	qglDisableVertexAttribArrayARB( 9 );
	qglDisableVertexAttribArrayARB( 10 );
	qglDisableVertexAttribArrayARB( 11 );
	qglDisableClientState( GL_COLOR_ARRAY );

	// disable features
	GL_SelectTextureNoClient( 6 );
	GL_BindNull();

	GL_SelectTextureNoClient( 5 );
	GL_BindNull();

	GL_SelectTextureNoClient( 4 );
	GL_BindNull();

	GL_SelectTextureNoClient( 3 );
	GL_BindNull();

	GL_SelectTextureNoClient( 2 );
	GL_BindNull();

	GL_SelectTextureNoClient( 1 );
	GL_BindNull();

	glState.currenttmu = -1;
	GL_SelectTexture( 0 );

	qglDisable( GL_VERTEX_PROGRAM_ARB );
	qglDisable( GL_FRAGMENT_PROGRAM_ARB );
}

/*
==================
RB_ARB2_DrawInteractions
==================
*/
void RB_ARB2_DrawInteractions( void ) {
	viewLight_t      *vLight;
	const idMaterial *lightShader;

	GL_SelectTexture( 0 );
	qglDisableClientState( GL_TEXTURE_COORD_ARRAY );

	//
	// for each light, perform adding and shadowing
	//
	for ( vLight = backEnd.viewDef->viewLights; vLight;
		vLight = vLight->next ) {
		backEnd.vLight = vLight;

		// do fogging later
		if ( vLight->lightShader->IsFogLight() ) {
			continue;
		}
		if ( vLight->lightShader->IsBlendLight() ) {
			continue;
		}

		if ( !vLight->localInteractions && !vLight->globalInteractions
			&& !vLight->translucentInteractions ) {
			continue;
		}

		lightShader = vLight->lightShader;

		// clear the stencil buffer if needed
		if ( vLight->globalShadows || vLight->localShadows ) {
			backEnd.currentScissor = vLight->scissorRect;
			if ( r_useScissor.GetBool() ) {
				qglScissor(
					backEnd.viewDef->viewport.x1 + backEnd.currentScissor.x1,
					backEnd.viewDef->viewport.y1 + backEnd.currentScissor.y1,
					backEnd.currentScissor.x2 + 1 - backEnd.currentScissor.x1,
					backEnd.currentScissor.y2 + 1 - backEnd.currentScissor.y1 );
			}
			qglClear( GL_STENCIL_BUFFER_BIT );
		} else {
			// no shadows, so no need to read or write the stencil buffer
			// we might in theory want to use GL_ALWAYS instead of disabling
			// completely, to satisfy the invarience rules
			qglStencilFunc( GL_ALWAYS, 128, 255 );
		}

		if ( r_useShadowVertexProgram.GetBool() ) {
			qglEnable( GL_VERTEX_PROGRAM_ARB );
			qglBindProgramARB( GL_VERTEX_PROGRAM_ARB, VPROG_STENCIL_SHADOW );
			RB_StencilShadowPass( vLight->globalShadows );
			RB_ARB2_CreateDrawInteractions( vLight->localInteractions );
			qglEnable( GL_VERTEX_PROGRAM_ARB );
			qglBindProgramARB( GL_VERTEX_PROGRAM_ARB, VPROG_STENCIL_SHADOW );
			RB_StencilShadowPass( vLight->localShadows );
			RB_ARB2_CreateDrawInteractions( vLight->globalInteractions );

			// if there weren't any globalInteractions, it would have stayed on
			qglDisable( GL_VERTEX_PROGRAM_ARB );
		} else {
			RB_StencilShadowPass( vLight->globalShadows );
			RB_ARB2_CreateDrawInteractions( vLight->localInteractions );
			RB_StencilShadowPass( vLight->localShadows );
			RB_ARB2_CreateDrawInteractions( vLight->globalInteractions );
		}

		// translucent surfaces never get stencil shadowed
		if ( r_skipTranslucent.GetBool() ) {
			continue;
		}

		qglStencilFunc( GL_ALWAYS, 128, 255 );

		backEnd.depthFunc = GLS_DEPTHFUNC_LESS;
		RB_ARB2_CreateDrawInteractions( vLight->translucentInteractions );

		backEnd.depthFunc = GLS_DEPTHFUNC_EQUAL;
	}

	// disable stencil shadow test
	qglStencilFunc( GL_ALWAYS, 128, 255 );

	GL_SelectTexture( 0 );
	qglEnableClientState( GL_TEXTURE_COORD_ARRAY );
}

//============================================================================

/*
=================
idRenderBackendGL::LoadProgram
=================
*/
bool idRenderBackendGL::LoadProgram(
	programType_t type, int program, const char *text ) {
	const GLenum target = ( type == programType_t::VERTEX )
		? GL_VERTEX_PROGRAM_ARB
		: GL_FRAGMENT_PROGRAM_ARB;
	const int    length = idStr::Length( text );

	qglBindProgramARB( target, program );
	qglGetError();

	qglProgramStringARB( target, GL_PROGRAM_FORMAT_ASCII_ARB, length, text );

	const GLenum err = qglGetError();
	GLint        ofs;
	qglGetIntegerv( GL_PROGRAM_ERROR_POSITION_ARB, &ofs );

	if ( err == GL_INVALID_OPERATION ) {
		const GLubyte *str = qglGetString( GL_PROGRAM_ERROR_STRING_ARB );
		common->Printf( "\nGL_PROGRAM_ERROR_STRING_ARB: %s\n", str );
		if ( ofs < 0 ) {
			common->Printf( "GL_PROGRAM_ERROR_POSITION_ARB < 0 with error\n" );
		} else if ( ofs >= length ) {
			common->Printf( "error at end of program\n" );
		} else {
			common->Printf( "error at %i:\n%s", ofs, text + ofs );
		}
		return false;
	}

	if ( ofs != -1 ) {
		common->Printf(
			"\nGL_PROGRAM_ERROR_POSITION_ARB != -1 without error\n" );
		return false;
	}

	return true;
}

/*
==============================================================================

    Brightness and gamma.

    The last pass over the frame, in place of the monitor's gamma ramp that
    windows and compositors no longer give access to. The same formula as
    id's ramp had.

==============================================================================
*/

static const char *gammaProgramText =
	"!!ARBfp1.0\n"
	"PARAM	power = program.local[0];\n" // brightness, 1 / gamma
	"TEMP	color;\n"
	"TEX	color, fragment.texcoord[0], texture[0], 2D;\n"
	"MUL_SAT color, color, power.x;\n"
	"POW	result.color.x, color.x, power.y;\n"
	"POW	result.color.y, color.y, power.y;\n"
	"POW	result.color.z, color.z, power.y;\n"
	"MOV	result.color.w, 1.0;\n"
	"END\n";

static GLuint gammaTexture;
static int    gammaTextureSize[2];

/*
==================
R_InitGammaCorrection

every new context needs its own objects
==================
*/
void R_InitGammaCorrection( void ) {
	qglBindProgramARB( GL_FRAGMENT_PROGRAM_ARB, FPROG_GAMMA );
	qglProgramStringARB( GL_FRAGMENT_PROGRAM_ARB, GL_PROGRAM_FORMAT_ASCII_ARB,
		idStr::Length( gammaProgramText ), gammaProgramText );

	GLint errorPosition;
	qglGetIntegerv( GL_PROGRAM_ERROR_POSITION_ARB, &errorPosition );
	if ( errorPosition != -1 ) {
		common->FatalError( "gamma program: %s",
			(const char *)qglGetString( GL_PROGRAM_ERROR_STRING_ARB ) );
	}

	qglGenTextures( 1, &gammaTexture );
	gammaTextureSize[0] = gammaTextureSize[1] = 0;
}

/*
==================
RB_ARB2_CorrectGamma

applies r_brightness and r_gamma to the back buffer
==================
*/
void RB_ARB2_CorrectGamma( void ) {
	if ( r_brightness.GetFloat() == 1.0f && r_gamma.GetFloat() == 1.0f ) {
		return;
	}

	const int width = glConfig.vidWidth;
	const int height = glConfig.vidHeight;

	RB_SetGL2D();
	GL_State( GLS_DEPTHFUNC_ALWAYS );

	// copy the frame
	GL_SelectTexture( 0 );
	qglBindTexture( GL_TEXTURE_2D, gammaTexture );
	glState.tmu[0].current2DMap = 0;

	qglReadBuffer( GL_BACK );
	if ( gammaTextureSize[0] != width || gammaTextureSize[1] != height ) {
		gammaTextureSize[0] = width;
		gammaTextureSize[1] = height;
		qglCopyTexImage2D( GL_TEXTURE_2D, 0, GL_RGB8, 0, 0, width, height, 0 );
		qglTexParameterf( GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST );
		qglTexParameterf( GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST );
	} else {
		qglCopyTexSubImage2D( GL_TEXTURE_2D, 0, 0, 0, 0, 0, width, height );
	}

	// draw it back
	const float power[4] = {
		r_brightness.GetFloat(),
		1.0f / r_gamma.GetFloat(),
		0.0f,
		0.0f,
	};

	qglEnable( GL_FRAGMENT_PROGRAM_ARB );
	qglBindProgramARB( GL_FRAGMENT_PROGRAM_ARB, FPROG_GAMMA );
	qglProgramLocalParameter4fvARB( GL_FRAGMENT_PROGRAM_ARB, 0, power );

	qglBegin( GL_QUADS );
	qglTexCoord2f( 0, 1 );
	qglVertex2f( 0, 0 );
	qglTexCoord2f( 1, 1 );
	qglVertex2f( SCREEN_WIDTH, 0 );
	qglTexCoord2f( 1, 0 );
	qglVertex2f( SCREEN_WIDTH, SCREEN_HEIGHT );
	qglTexCoord2f( 0, 0 );
	qglVertex2f( 0, SCREEN_HEIGHT );
	qglEnd();

	qglDisable( GL_FRAGMENT_PROGRAM_ARB );
}
