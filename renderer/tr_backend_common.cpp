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
#pragma hdrstop

#include "tr_local.h"

/*

  What every backend needs to draw a view and is not specific to its API:
  the maths of the material stages and the walk over the interactions.

*/

backEndState_t backEnd;

/*
====================
RB_LogComment
====================
*/
void RB_LogComment( const char *comment, ... ) {
	va_list marker;

	if ( !tr.logFile ) {
		return;
	}

	fprintf( tr.logFile, "// " );
	va_start( marker, comment );
	vfprintf( tr.logFile, comment, marker );
	va_end( marker );
}

/*
======================
RB_GetShaderTextureMatrix
======================
*/
void RB_GetShaderTextureMatrix( const float *shaderRegisters,
	const textureStage_t *texture, float matrix[16] ) {
	matrix[0] = shaderRegisters[texture->matrix[0][0]];
	matrix[4] = shaderRegisters[texture->matrix[0][1]];
	matrix[8] = 0;
	matrix[12] = shaderRegisters[texture->matrix[0][2]];

	// we attempt to keep scrolls from generating incredibly large texture
	// values, but center rotations and center scales can still generate offsets
	// that need to be > 1
	if ( matrix[12] < -40 || matrix[12] > 40 ) {
		matrix[12] -= (int)matrix[12];
	}

	matrix[1] = shaderRegisters[texture->matrix[1][0]];
	matrix[5] = shaderRegisters[texture->matrix[1][1]];
	matrix[9] = 0;
	matrix[13] = shaderRegisters[texture->matrix[1][2]];
	if ( matrix[13] < -40 || matrix[13] > 40 ) {
		matrix[13] -= (int)matrix[13];
	}

	matrix[2] = 0;
	matrix[6] = 0;
	matrix[10] = 1;
	matrix[14] = 0;

	matrix[3] = 0;
	matrix[7] = 0;
	matrix[11] = 0;
	matrix[15] = 1;
}

/*
=====================
RB_BakeTextureMatrixIntoTexgen
=====================
*/
void RB_BakeTextureMatrixIntoTexgen(
	idPlane lightProject[3], const float *textureMatrix ) {
	float genMatrix[16];
	float final[16];

	genMatrix[0] = lightProject[0][0];
	genMatrix[4] = lightProject[0][1];
	genMatrix[8] = lightProject[0][2];
	genMatrix[12] = lightProject[0][3];

	genMatrix[1] = lightProject[1][0];
	genMatrix[5] = lightProject[1][1];
	genMatrix[9] = lightProject[1][2];
	genMatrix[13] = lightProject[1][3];

	genMatrix[2] = 0;
	genMatrix[6] = 0;
	genMatrix[10] = 0;
	genMatrix[14] = 0;

	genMatrix[3] = lightProject[2][0];
	genMatrix[7] = lightProject[2][1];
	genMatrix[11] = lightProject[2][2];
	genMatrix[15] = lightProject[2][3];

	myGlMultMatrix( genMatrix, backEnd.lightTextureMatrix, final );

	lightProject[0][0] = final[0];
	lightProject[0][1] = final[4];
	lightProject[0][2] = final[8];
	lightProject[0][3] = final[12];

	lightProject[1][0] = final[1];
	lightProject[1][1] = final[5];
	lightProject[1][2] = final[9];
	lightProject[1][3] = final[13];
}

/*
=================
RB_DetermineLightScale

Sets:
backEnd.lightScale
backEnd.overBright

Find out how much we are going to need to overscale the lighting, so we
can down modulate the pre-lighting passes.

We only look at light calculations, but an argument could be made that
we should also look at surface evaluations, which would let surfaces
overbright past 1.0
=================
*/
void RB_DetermineLightScale( void ) {
	viewLight_t         *vLight;
	const idMaterial    *shader;
	float                max;
	int                  i, j, numStages;
	const shaderStage_t *stage;

	// the light scale will be based on the largest color component of any
	// surface that will be drawn. should we consider separating rgb scales?

	// if there are no lights, this will remain at 1.0, so GUI-only
	// rendering will not lose any bits of precision
	max = 1.0;

	for ( vLight = backEnd.viewDef->viewLights; vLight;
		vLight = vLight->next ) {
		// lights with no surfaces or shaderparms may still be present
		// for debug display
		if ( !vLight->localInteractions && !vLight->globalInteractions
			&& !vLight->translucentInteractions ) {
			continue;
		}

		shader = vLight->lightShader;
		numStages = shader->GetNumStages();
		for ( i = 0; i < numStages; i++ ) {
			stage = shader->GetStage( i );
			for ( j = 0; j < 3; j++ ) {
				float v = r_lightScale.GetFloat()
					* vLight->shaderRegisters[stage->color.registers[j]];
				if ( v > max ) {
					max = v;
				}
			}
		}
	}

	backEnd.pc.maxLightValue = max;
	if ( max <= tr.backEndRendererMaxLight ) {
		backEnd.lightScale = r_lightScale.GetFloat();
		backEnd.overBright = 1.0;
	} else {
		backEnd.lightScale =
			r_lightScale.GetFloat() * tr.backEndRendererMaxLight / max;
		backEnd.overBright = max / tr.backEndRendererMaxLight;
	}
}

/*
==================
RB_GetProgramEnvironment
==================
*/
void RB_GetProgramEnvironment( idVec4 vertexEnv[2], idVec4 fragmentEnv[2] ) {
	const idScreenRect &viewport = backEnd.viewDef->viewport;
	const float         width = viewport.x2 - viewport.x1 + 1;
	const float         height = viewport.y2 - viewport.y1 + 1;

	// screen power of two correction factor, assuming the copy to
	// _currentRender also copied an extra row and column for the bilerp
	const idImage *currentRender = globalImages->currentRenderImage;
	vertexEnv[0].Set( width / currentRender->uploadWidth,
		height / currentRender->uploadHeight, 0.0f, 1.0f );
	fragmentEnv[0] = vertexEnv[0];

	// window coord to 0.0 to 1.0 conversion
	fragmentEnv[1].Set( 1.0f / width, 1.0f / height, 0.0f, 1.0f );

	// eye position in global space
	vertexEnv[1].ToVec3() = backEnd.viewDef->renderView.vieworg;
	vertexEnv[1].w = 1.0f;
}

/*
==================
RB_GetProgramEnvironmentSpace
==================
*/
void RB_GetProgramEnvironmentSpace( idVec4 vertexEnv[4] ) {
	const float *modelMatrix = backEnd.currentSpace->modelMatrix;

	// eye position in local space
	R_GlobalPointToLocal( modelMatrix, backEnd.viewDef->renderView.vieworg,
		vertexEnv[0].ToVec3() );
	vertexEnv[0].w = 1.0f;

	// we need the model matrix without it being combined with the view matrix
	// so we can transform local vectors to global coordinates
	for ( int row = 0; row < 3; row++ ) {
		vertexEnv[1 + row].Set( modelMatrix[row], modelMatrix[row + 4],
			modelMatrix[row + 8], modelMatrix[row + 12] );
	}
}

/*
==================
RB_GetShadowIndexes

How many indexes of a shadow volume to draw. We always draw the sil planes,
but we may not need to draw the front or rear caps.

External volumes are counted in front of what the view sees, the other ones
behind it, as the near plane may cut them.
==================
*/
int RB_GetShadowIndexes( const drawSurf_t *surf, bool &external ) {
	const srfTriangles_t *tri = surf->geo;

	external = false;

	if ( !r_useExternalShadows.GetInteger() ) {
		return tri->numIndexes;
	}

	if ( r_useExternalShadows.GetInteger() == 2 ) {
		// force to no caps for testing
		return tri->numShadowIndexesNoCaps;
	}

	if ( !( surf->dsFlags & DSF_VIEW_INSIDE_SHADOW ) ) {
		// if we aren't inside the shadow projection, no caps are ever needed
		external = true;
		return tri->numShadowIndexesNoCaps;
	}

	if ( !backEnd.vLight->viewInsideLight
		&& !( tri->shadowCapPlaneBits & SHADOW_CAP_INFINITE ) ) {
		// if we are inside the shadow projection, but outside the light, and
		// drawing a non-infinite shadow, we can skip some caps
		external = true;

		if ( backEnd.vLight->viewSeesShadowPlaneBits
			& tri->shadowCapPlaneBits ) {
			// we can see through a rear cap, so we need to draw it, but we can
			// skip the caps on the actual surface
			return tri->numShadowIndexesNoFrontCaps;
		}

		// we don't need to draw any caps
		return tri->numShadowIndexesNoCaps;
	}

	// must draw everything
	return tri->numIndexes;
}

/*
==================
RB_GetShadowColor

of a shadow volume, for r_showShadows
==================
*/
idVec3 RB_GetShadowColor(
	const srfTriangles_t *tri, int numIndexes, bool external ) {
	idVec3 color;

	if ( r_showShadows.GetInteger() == 3 ) {
		// the red ones are the surfaces that require the reverse
		color =
			external ? idVec3( 0.1f, 1.0f, 0.1f ) : idVec3( 1.0f, 0.1f, 0.1f );
	} else if ( tri->shadowCapPlaneBits & SHADOW_CAP_INFINITE ) {
		// draw different color for turboshadows
		color = ( numIndexes == tri->numIndexes ) ? idVec3( 1.0f, 0.1f, 0.1f )
												  : idVec3( 1.0f, 0.4f, 0.1f );
	} else if ( numIndexes == tri->numIndexes ) {
		color.Set( 0.1f, 1.0f, 0.1f );
	} else if ( numIndexes == tri->numShadowIndexesNoFrontCaps ) {
		color.Set( 0.1f, 1.0f, 0.6f );
	} else {
		color.Set( 0.6f, 1.0f, 0.1f );
	}

	return color / backEnd.overBright;
}

/*
==================
R_SetDrawInteraction
==================
*/
static void R_SetDrawInteraction( const shaderStage_t *surfaceStage,
	const float *surfaceRegs, idImage **image, idVec4 matrix[2],
	float color[4] ) {
	*image = surfaceStage->texture.image;
	if ( surfaceStage->texture.hasMatrix ) {
		matrix[0][0] = surfaceRegs[surfaceStage->texture.matrix[0][0]];
		matrix[0][1] = surfaceRegs[surfaceStage->texture.matrix[0][1]];
		matrix[0][2] = 0;
		matrix[0][3] = surfaceRegs[surfaceStage->texture.matrix[0][2]];

		matrix[1][0] = surfaceRegs[surfaceStage->texture.matrix[1][0]];
		matrix[1][1] = surfaceRegs[surfaceStage->texture.matrix[1][1]];
		matrix[1][2] = 0;
		matrix[1][3] = surfaceRegs[surfaceStage->texture.matrix[1][2]];

		// we attempt to keep scrolls from generating incredibly large texture
		// values, but center rotations and center scales can still generate
		// offsets that need to be > 1
		if ( matrix[0][3] < -40 || matrix[0][3] > 40 ) {
			matrix[0][3] -= (int)matrix[0][3];
		}
		if ( matrix[1][3] < -40 || matrix[1][3] > 40 ) {
			matrix[1][3] -= (int)matrix[1][3];
		}
	} else {
		matrix[0][0] = 1;
		matrix[0][1] = 0;
		matrix[0][2] = 0;
		matrix[0][3] = 0;

		matrix[1][0] = 0;
		matrix[1][1] = 1;
		matrix[1][2] = 0;
		matrix[1][3] = 0;
	}

	if ( color ) {
		for ( int i = 0; i < 4; i++ ) {
			color[i] = surfaceRegs[surfaceStage->color.registers[i]];
			// clamp here, so card with greater range don't look different.
			// we could perform overbrighting like we do for lights, but
			// it doesn't currently look worth it.
			if ( color[i] < 0 ) {
				color[i] = 0;
			} else if ( color[i] > 1.0 ) {
				color[i] = 1.0;
			}
		}
	}
}

/*
=================
RB_SubmittInteraction
=================
*/
static void RB_SubmittInteraction(
	drawInteraction_t *din, const interactionFuncs_t &funcs ) {
	if ( !din->bumpImage ) {
		return;
	}

	if ( !din->diffuseImage || r_skipDiffuse.GetBool() ) {
		din->diffuseImage = globalImages->blackImage;
	}
	if ( !din->specularImage || r_skipSpecular.GetBool()
		|| din->ambientLight ) {
		din->specularImage = globalImages->blackImage;
	}
	if ( !din->bumpImage || r_skipBump.GetBool() ) {
		din->bumpImage = globalImages->flatNormalMap;
	}

	// if we wouldn't draw anything, don't call the Draw function
	if ( ( ( din->diffuseColor[0] > 0 || din->diffuseColor[1] > 0
			   || din->diffuseColor[2] > 0 )
			 && din->diffuseImage != globalImages->blackImage )
		|| ( ( din->specularColor[0] > 0 || din->specularColor[1] > 0
				 || din->specularColor[2] > 0 )
			&& din->specularImage != globalImages->blackImage ) ) {
		funcs.DrawInteraction( din );
	}
}

/*
=============
RB_CreateSingleDrawInteractions

This can be used by different draw_* backends to decompose a complex light /
surface interaction into primitive interactions
=============
*/
void RB_CreateSingleDrawInteractions(
	const drawSurf_t *surf, const interactionFuncs_t &funcs ) {
	const idMaterial  *surfaceShader = surf->material;
	const float       *surfaceRegs = surf->shaderRegisters;
	const viewLight_t *vLight = backEnd.vLight;
	const idMaterial  *lightShader = vLight->lightShader;
	const float       *lightRegs = vLight->shaderRegisters;
	drawInteraction_t  inter;
	inter.diffuseMatrix[0].Zero();
	inter.diffuseMatrix[1].Zero();
	inter.specularMatrix[0].Zero();
	inter.specularMatrix[1].Zero();

	if ( r_skipInteractions.GetBool() || !surf->geo
		|| !surf->geo->ambientCache ) {
		return;
	}

	if ( tr.logFile ) {
		RB_LogComment(
			"---------- RB_CreateSingleDrawInteractions %s on %s ----------\n",
			lightShader->GetName(), surfaceShader->GetName() );
	}

	funcs.BeginSurface( surf );

	inter.surf = surf;
	inter.lightFalloffImage = vLight->falloffImage;

	R_GlobalPointToLocal( surf->space->modelMatrix, vLight->globalLightOrigin,
		inter.localLightOrigin.ToVec3() );
	R_GlobalPointToLocal( surf->space->modelMatrix,
		backEnd.viewDef->renderView.vieworg, inter.localViewOrigin.ToVec3() );
	inter.localLightOrigin[3] = 0;
	inter.localViewOrigin[3] = 1;
	inter.ambientLight = lightShader->IsAmbientLight();

	// the base projections may be modified by texture matrix on light stages
	idPlane lightProject[4];
	for ( int i = 0; i < 4; i++ ) {
		R_GlobalPlaneToLocal( surf->space->modelMatrix,
			backEnd.vLight->lightProject[i], lightProject[i] );
	}

	for ( int lightStageNum = 0; lightStageNum < lightShader->GetNumStages();
		lightStageNum++ ) {
		const shaderStage_t *lightStage =
			lightShader->GetStage( lightStageNum );

		// ignore stages that fail the condition
		if ( !lightRegs[lightStage->conditionRegister] ) {
			continue;
		}

		inter.lightImage = lightStage->texture.image;

		memcpy( inter.lightProjection, lightProject,
			sizeof( inter.lightProjection ) );
		// now multiply the texgen by the light texture matrix
		if ( lightStage->texture.hasMatrix ) {
			RB_GetShaderTextureMatrix(
				lightRegs, &lightStage->texture, backEnd.lightTextureMatrix );
			RB_BakeTextureMatrixIntoTexgen(
				reinterpret_cast<class idPlane *>( inter.lightProjection ),
				backEnd.lightTextureMatrix );
		}

		inter.bumpImage = NULL;
		inter.specularImage = NULL;
		inter.diffuseImage = NULL;
		inter.diffuseColor[0] = inter.diffuseColor[1] = inter.diffuseColor[2] =
			inter.diffuseColor[3] = 0;
		inter.specularColor[0] = inter.specularColor[1] =
			inter.specularColor[2] = inter.specularColor[3] = 0;

		float lightColor[4];

		// backEnd.lightScale is calculated so that lightColor[] will never
		// exceed tr.backEndRendererMaxLight
		lightColor[0] =
			backEnd.lightScale * lightRegs[lightStage->color.registers[0]];
		lightColor[1] =
			backEnd.lightScale * lightRegs[lightStage->color.registers[1]];
		lightColor[2] =
			backEnd.lightScale * lightRegs[lightStage->color.registers[2]];
		lightColor[3] = lightRegs[lightStage->color.registers[3]];

		// go through the individual stages
		for ( int surfaceStageNum = 0;
			surfaceStageNum < surfaceShader->GetNumStages();
			surfaceStageNum++ ) {
			const shaderStage_t *surfaceStage =
				surfaceShader->GetStage( surfaceStageNum );

			switch ( surfaceStage->lighting ) {
				case SL_AMBIENT: {
					// ignore ambient stages while drawing interactions
					break;
				}
				case SL_BUMP: {
					// ignore stage that fails the condition
					if ( !surfaceRegs[surfaceStage->conditionRegister] ) {
						break;
					}
					// draw any previous interaction
					RB_SubmittInteraction( &inter, funcs );
					inter.diffuseImage = NULL;
					inter.specularImage = NULL;
					R_SetDrawInteraction( surfaceStage, surfaceRegs,
						&inter.bumpImage, inter.bumpMatrix, NULL );
					break;
				}
				case SL_DIFFUSE: {
					// ignore stage that fails the condition
					if ( !surfaceRegs[surfaceStage->conditionRegister] ) {
						break;
					}
					if ( inter.diffuseImage ) {
						RB_SubmittInteraction( &inter, funcs );
					}
					R_SetDrawInteraction( surfaceStage, surfaceRegs,
						&inter.diffuseImage, inter.diffuseMatrix,
						inter.diffuseColor.ToFloatPtr() );
					inter.diffuseColor[0] *= lightColor[0];
					inter.diffuseColor[1] *= lightColor[1];
					inter.diffuseColor[2] *= lightColor[2];
					inter.diffuseColor[3] *= lightColor[3];
					inter.vertexColor = surfaceStage->vertexColor;
					break;
				}
				case SL_SPECULAR: {
					// ignore stage that fails the condition
					if ( !surfaceRegs[surfaceStage->conditionRegister] ) {
						break;
					}
					if ( inter.specularImage ) {
						RB_SubmittInteraction( &inter, funcs );
					}
					R_SetDrawInteraction( surfaceStage, surfaceRegs,
						&inter.specularImage, inter.specularMatrix,
						inter.specularColor.ToFloatPtr() );
					inter.specularColor[0] *= lightColor[0];
					inter.specularColor[1] *= lightColor[1];
					inter.specularColor[2] *= lightColor[2];
					inter.specularColor[3] *= lightColor[3];
					inter.vertexColor = surfaceStage->vertexColor;
					break;
				}
			}
		}

		// draw the final interaction
		RB_SubmittInteraction( &inter, funcs );
	}

	funcs.EndSurface( surf );
}

/*
==================
RB_ShowOverdraw

Replaces the materials of the view with one that adds up
==================
*/
void RB_ShowOverdraw( void ) {
	const idMaterial *material;
	int               i;
	drawSurf_t      **drawSurfs;
	const drawSurf_t *surf;
	int               numDrawSurfs;
	viewLight_t      *vLight;

	if ( r_showOverDraw.GetInteger() == 0 ) {
		return;
	}

	material =
		declManager->FindMaterial( "textures/common/overdrawtest", false );
	if ( material == NULL ) {
		return;
	}

	drawSurfs = backEnd.viewDef->drawSurfs;
	numDrawSurfs = backEnd.viewDef->numDrawSurfs;

	int interactions = 0;
	for ( vLight = backEnd.viewDef->viewLights; vLight;
		vLight = vLight->next ) {
		for ( surf = vLight->localInteractions; surf;
			surf = surf->nextOnLight ) {
			interactions++;
		}
		for ( surf = vLight->globalInteractions; surf;
			surf = surf->nextOnLight ) {
			interactions++;
		}
	}

	drawSurf_t **newDrawSurfs = (drawSurf_t **)R_FrameAlloc(
		( numDrawSurfs + interactions ) * sizeof( newDrawSurfs[0] ) );

	for ( i = 0; i < numDrawSurfs; i++ ) {
		surf = drawSurfs[i];
		if ( surf->material ) {
			const_cast<drawSurf_t *>( surf )->material = material;
		}
		newDrawSurfs[i] = const_cast<drawSurf_t *>( surf );
	}

	for ( vLight = backEnd.viewDef->viewLights; vLight;
		vLight = vLight->next ) {
		for ( surf = vLight->localInteractions; surf;
			surf = surf->nextOnLight ) {
			const_cast<drawSurf_t *>( surf )->material = material;
			newDrawSurfs[i++] = const_cast<drawSurf_t *>( surf );
		}
		for ( surf = vLight->globalInteractions; surf;
			surf = surf->nextOnLight ) {
			const_cast<drawSurf_t *>( surf )->material = material;
			newDrawSurfs[i++] = const_cast<drawSurf_t *>( surf );
		}
		vLight->localInteractions = NULL;
		vLight->globalInteractions = NULL;
	}

	switch ( r_showOverDraw.GetInteger() ) {
		case 1: // geometry overdraw
			const_cast<viewDef_t *>( backEnd.viewDef )->drawSurfs =
				newDrawSurfs;
			const_cast<viewDef_t *>( backEnd.viewDef )->numDrawSurfs =
				numDrawSurfs;
			break;
		case 2: // light interaction overdraw
			const_cast<viewDef_t *>( backEnd.viewDef )->drawSurfs =
				&newDrawSurfs[numDrawSurfs];
			const_cast<viewDef_t *>( backEnd.viewDef )->numDrawSurfs =
				interactions;
			break;
		case 3: // geometry + light interaction overdraw
			const_cast<viewDef_t *>( backEnd.viewDef )->drawSurfs =
				newDrawSurfs;
			const_cast<viewDef_t *>( backEnd.viewDef )->numDrawSurfs +=
				interactions;
			break;
	}
}
