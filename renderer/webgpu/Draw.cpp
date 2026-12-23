// SPDX-License-Identifier: GPL-3.0-or-later

#include "../../idlib/precompiled.h"

#include "webgpu_local.h"

/*
==============================================================================

    Views: the depth fill, the stages of materials that don't take part in
    lighting, fog and blend lights.

    The order of everything, and what is skipped, is that of the OpenGL
    backend in ../gl/draw_common.cpp.

==============================================================================
*/

namespace webgpu {

programParms_t programParms;
matrices_t     matrices;

/*
================
GetRows

The rows of a matrix as id and OpenGL store them
================
*/
static void GetRows( const float matrix[16], idVec4 *rows, int numRows ) {
	for ( int i = 0; i < numRows; i++ ) {
		rows[i].Set( matrix[i], matrix[4 + i], matrix[8 + i], matrix[12 + i] );
	}
}

/*
================
ClampColor

Fixed-function OpenGL clamps every color it is given
================
*/
static idVec4 ClampColor( const float *color ) {
	return idVec4( idMath::ClampFloat( 0.0f, 1.0f, color[0] ),
		idMath::ClampFloat( 0.0f, 1.0f, color[1] ),
		idMath::ClampFloat( 0.0f, 1.0f, color[2] ),
		idMath::ClampFloat( 0.0f, 1.0f, color[3] ) );
}

/*
================
GetStageColor
================
*/
static idVec4 GetStageColor( const shaderStage_t *stage, const float *regs ) {
	return idVec4( regs[stage->color.registers[0]],
		regs[stage->color.registers[1]], regs[stage->color.registers[2]],
		regs[stage->color.registers[3]] );
}

/*
================
GetTextureMatrix
================
*/
static void GetTextureMatrix(
	const textureStage_t &texture, const float *regs, idVec4 rows[2] ) {
	if ( texture.hasMatrix ) {
		float matrix[16];
		RB_GetShaderTextureMatrix( regs, &texture, matrix );
		GetRows( matrix, rows, 2 );
	} else {
		rows[0].Set( 1.0f, 0.0f, 0.0f, 0.0f );
		rows[1].Set( 0.0f, 1.0f, 0.0f, 0.0f );
	}
}

/*
==============================================================================

    Programs

==============================================================================
*/

/*
================
GetMatrixRow
================
*/
static idVec4 GetMatrixRow( const arb::Parameter &parameter ) {
	const idVec4 *rows;

	switch ( parameter.matrix ) {
		case arb::Matrix::ModelView: rows = matrices.modelView; break;
		case arb::Matrix::Projection: rows = matrices.projection; break;
		case arb::Matrix::ModelViewProjection: rows = matrices.mvp; break;
		case arb::Matrix::Texture: rows = matrices.texture; break;
		default: return mat4_identity[parameter.row];
	}

	// only the first unit ever has a matrix
	if ( parameter.matrix == arb::Matrix::Texture && parameter.index != 0 ) {
		return mat4_identity[parameter.row];
	}
	if ( parameter.form == arb::MatrixForm::Plain ) {
		return rows[parameter.row];
	}

	idMat4 matrix( rows[0], rows[1], rows[2], rows[3] );
	if ( parameter.form != arb::MatrixForm::Transpose ) {
		matrix.InverseSelf();
	}
	if ( parameter.form != arb::MatrixForm::Inverse ) {
		matrix.TransposeSelf();
	}
	return matrix[parameter.row];
}

/*
================
GetParameter
================
*/
static idVec4 GetParameter(
	const arb::Parameter &parameter, programType_t type ) {
	switch ( parameter.kind ) {
		case arb::ParameterKind::Env:
			if ( parameter.index < MAX_PROGRAM_ENVS ) {
				return ( type == programType_t::VERTEX )
					? programParms.vertexEnv[parameter.index]
					: programParms.fragmentEnv[parameter.index];
			}
			break;

		case arb::ParameterKind::Local:
			if ( type == programType_t::VERTEX
				&& parameter.index < MAX_PROGRAM_LOCALS ) {
				return programParms.vertexLocal[parameter.index];
			}
			break;

		case arb::ParameterKind::MatrixRow: return GetMatrixRow( parameter );

		case arb::ParameterKind::Literal:
			return idVec4( parameter.value[0], parameter.value[1],
				parameter.value[2], parameter.value[3] );

		case arb::ParameterKind::RenderTargetSize:
			return idVec4( glConfig.vidWidth, glConfig.vidHeight, 0.0f, 0.0f );

		case arb::ParameterKind::DepthRange:
			return idVec4( 0.0f, 1.0f, 1.0f, 0.0f );

		default:
			// state that the engine never sets
			break;
	}
	return vec4_zero;
}

/*
================
SetProgramUniforms
================
*/
void SetProgramUniforms( const shader_t &shader ) {
	idVec4 block[MAX_UNIFORM_BLOCK / sizeof( idVec4 )];

	const auto load = [&]( const std::vector<arb::Parameter> &parms,
						  programType_t                       type ) {
		const int count = Min( parms.size(), std::size( block ) );

		for ( int i = 0; i < count; i++ ) {
			block[i] = GetParameter( parms[i], type );
		}
		frame.SetUniforms( type, block, Max( count, 1 ) * sizeof( idVec4 ) );
	};

	block[0].Zero();
	load( shader.vertexParms, programType_t::VERTEX );

	if ( !shader.fragmentParms.empty() ) {
		load( shader.fragmentParms, programType_t::FRAGMENT );
	}
}

/*
==============================================================================

    State shared by the passes

==============================================================================
*/

/*
================
SetSpace
================
*/
void SetSpace( const viewEntity_t *space, bool depthHacks ) {
	if ( space == backEnd.currentSpace ) {
		return;
	}
	backEnd.currentSpace = space;

	float projection[16];
	memcpy(
		projection, backEnd.viewDef->projectionMatrix, sizeof( projection ) );

	// draw things in front of others that they would go through
	float depthRange = 1.0f;
	if ( depthHacks && space->modelDepthHack != 0.0f ) {
		projection[14] -= space->modelDepthHack;
	} else if ( depthHacks && space->weaponDepthHack ) {
		projection[14] *= 0.25f;
		depthRange = 0.5f;
	}
	frame.SetDepthRange( depthRange );

	float mvp[16];
	myGlMultMatrix( space->modelViewMatrix, projection, mvp );

	GetRows( space->modelViewMatrix, matrices.modelView, 4 );
	GetRows( projection, matrices.projection, 4 );
	GetRows( mvp, matrices.mvp, 4 );
}

/*
================
SetViewScissor
================
*/
void SetViewScissor( const idScreenRect &rect ) {
	if ( !r_useScissor.GetBool() ) {
		return;
	}

	backEnd.currentScissor = rect;
	frame.SetScissor( backEnd.viewDef->viewport.x1 + rect.x1,
		backEnd.viewDef->viewport.y1 + rect.y1, rect.x2 + 1 - rect.x1,
		rect.y2 + 1 - rect.y1 );
}

/*
================
SetPolygonOffset
================
*/
static void SetPolygonOffset( float offset ) {
	frame.state.offsetFactor = r_offsetFactor.GetFloat();
	frame.state.offsetUnits = r_offsetUnits.GetFloat() * offset;
}

/*
================
ClearPolygonOffset
================
*/
static void ClearPolygonOffset() {
	frame.state.offsetFactor = 0.0f;
	frame.state.offsetUnits = 0.0f;
}

/*
================
DrawSurfaceElements
================
*/
void DrawSurfaceElements( const shader_t &shader, const srfTriangles_t *tri ) {
	backEnd.pc.c_drawElements++;
	backEnd.pc.c_drawIndexes += tri->numIndexes;
	backEnd.pc.c_drawVertexes += tri->numVerts;

	if ( tri->ambientSurface != nullptr ) {
		if ( tri->indexes == tri->ambientSurface->indexes ) {
			backEnd.pc.c_drawRefIndexes += tri->numIndexes;
		}
		if ( tri->verts == tri->ambientSurface->verts ) {
			backEnd.pc.c_drawRefVertexes += tri->numVerts;
		}
	}

	frame.DrawIndexed( shader, tri, tri->numIndexes );
}

/*
================
GetEdges
================
*/
std::vector<glIndex_t> GetEdges( const glIndex_t *indexes, int numIndexes ) {
	std::vector<glIndex_t> edges;
	edges.reserve( numIndexes * 2 );

	for ( int i = 0; i + 2 < numIndexes; i += 3 ) {
		const glIndex_t a = indexes[i];
		const glIndex_t b = indexes[i + 1];
		const glIndex_t c = indexes[i + 2];

		edges.insert( edges.end(), { a, b, b, c, c, a } );
	}
	return edges;
}

/*
================
IsScreenTexgen
================
*/
static bool IsScreenTexgen( texgen_t texgen ) {
	return texgen == TG_SCREEN || texgen == TG_SCREEN2;
}

/*
==============================================================================

    Depth fill

==============================================================================
*/

struct depthUniforms_t {
	idVec4 mvp[4];
	idVec4 textureMatrix[2];
	idVec4 color;
	idVec4 clipPlane;
	float  alphaReference;
	float  screen;
	float  padding[2];
};

/*
================
FillSurfaceDepth
================
*/
static void FillSurfaceDepth( const drawSurf_t *surf ) {
	const srfTriangles_t *tri = surf->geo;
	const idMaterial     *shader = surf->material;
	const float          *regs = surf->shaderRegisters;

	SetSpace( surf->space );
	SetViewScissor( surf->scissorRect );

	// some deforms may disable themselves by setting numIndexes = 0
	if ( !shader->IsDrawn() || !tri->numIndexes ) {
		return;
	}

	// translucent surfaces don't put anything in the depth buffer and don't
	// test against it, which makes them fail the mirror clip plane operation
	if ( shader->Coverage() == MC_TRANSLUCENT ) {
		return;
	}

	if ( !tri->ambientCache ) {
		common->Printf( "FillSurfaceDepth: !tri->ambientCache\n" );
		return;
	}

	// if all stages of a material have been conditioned off, don't do anything
	bool enabled = false;
	for ( int i = 0; i < shader->GetNumStages() && !enabled; i++ ) {
		enabled = regs[shader->GetStage( i )->conditionRegister] != 0;
	}
	if ( !enabled ) {
		return;
	}

	if ( shader->TestMaterialFlag( MF_POLYGONOFFSET ) ) {
		SetPolygonOffset( shader->GetPolygonOffset() );
	}

	depthUniforms_t uniforms = {};
	memcpy( uniforms.mvp, matrices.mvp, sizeof( uniforms.mvp ) );
	uniforms.color.Set( 0.0f, 0.0f, 0.0f, 1.0f );
	uniforms.clipPlane.Set( 0.0f, 0.0f, 0.0f, 1.0f );

	// subviews will just down-modulate the color buffer by overbright,
	// others just draw black
	if ( shader->GetSort() == SS_SUBVIEW ) {
		frame.state.stateBits =
			GLS_SRCBLEND_DST_COLOR | GLS_DSTBLEND_ZERO | GLS_DEPTHFUNC_LESS;
		uniforms.color.ToVec3().Set( 1.0f / backEnd.overBright,
			1.0f / backEnd.overBright, 1.0f / backEnd.overBright );
	}

	// alpha is zero behind the plane of a mirror
	if ( backEnd.viewDef->numClipPlanes ) {
		idPlane plane;
		R_GlobalPlaneToLocal(
			surf->space->modelMatrix, backEnd.viewDef->clipPlanes[0], plane );
		uniforms.clipPlane.Set( plane[0], plane[1], plane[2], plane[3] + 0.5f );
	}

	frame.SetVertexes( vertexLayout_t::DRAWVERT, tri->ambientCache );

	bool drawSolid = ( shader->Coverage() == MC_OPAQUE );

	// perforated surfaces may have multiple alpha tested stages
	if ( shader->Coverage() == MC_PERFORATED ) {
		// if the only alpha tested stages are condition register omitted,
		// draw a normal opaque surface
		bool didDraw = false;

		for ( int i = 0; i < shader->GetNumStages(); i++ ) {
			const shaderStage_t *stage = shader->GetStage( i );

			if ( !stage->hasAlphaTest || regs[stage->conditionRegister] == 0 ) {
				continue;
			}

			// if we at least tried to draw an alpha tested stage,
			// we won't draw the opaque surface
			didDraw = true;

			// skip the entire stage if alpha would be black
			const float alpha = regs[stage->color.registers[3]];
			if ( alpha <= 0.0f ) {
				continue;
			}

			uniforms.color.w = Min( alpha, 1.0f );
			uniforms.alphaReference = idMath::ClampFloat(
				0.0f, 1.0f, regs[stage->alphaTestRegister] );
			uniforms.screen = IsScreenTexgen( stage->texture.texgen );
			GetTextureMatrix( stage->texture, regs, uniforms.textureMatrix );

			if ( stage->privatePolygonOffset ) {
				SetPolygonOffset( stage->privatePolygonOffset );
			}

			frame.BindImage( 0, stage->texture.image );
			frame.SetUniforms( uniforms );
			DrawSurfaceElements(
				BuiltinShader( builtin_t::DEPTH_TESTED ), tri );

			if ( stage->privatePolygonOffset
				&& !shader->TestMaterialFlag( MF_POLYGONOFFSET ) ) {
				ClearPolygonOffset();
			}
		}

		drawSolid = !didDraw;
	}

	if ( drawSolid ) {
		GetTextureMatrix( {}, regs, uniforms.textureMatrix );

		frame.SetUniforms( uniforms );
		DrawSurfaceElements( BuiltinShader( builtin_t::DEPTH ), tri );
	}

	ClearPolygonOffset();
	frame.state.stateBits = GLS_DEPTHFUNC_LESS;
}

/*
================
FillDepthBuffer
================
*/
static void FillDepthBuffer( drawSurf_t **drawSurfs, int numDrawSurfs ) {
	// if we are just doing 2D rendering, no need to fill the depth buffer
	if ( !backEnd.viewDef->viewEntitys ) {
		return;
	}

	RB_LogComment( "---------- FillDepthBuffer ----------\n" );

	frame.state.stateBits = GLS_DEPTHFUNC_LESS;
	backEnd.currentSpace = nullptr;

	for ( int i = 0; i < numDrawSurfs; i++ ) {
		FillSurfaceDepth( drawSurfs[i] );
	}
}

/*
==============================================================================

    Material stages

==============================================================================
*/

struct stageUniforms_t {
	idVec4 mvp[4];
	idVec4 textureMatrix[2];
	idVec4 modulate;
	idVec4 add;
	idVec4 color;
	float  screen;
	float  padding[3];
};

/*
================
StageImage

Generates a frame of a cinematic if needed
================
*/
static idImage *StageImage( const textureStage_t &texture ) {
	if ( !texture.cinematic ) {
		return texture.image ? texture.image : globalImages->defaultImage;
	}

	if ( r_skipDynamicTextures.GetBool() ) {
		return globalImages->defaultImage;
	}

	// offset time by shaderParm[7] (FIXME: make the time offset a parameter of
	// the shader?) We make no attempt to optimize for multiple identical
	// cinematics being in view, or for cinematics going at a lower framerate
	// than the renderer.
	const cinData_t cin = texture.cinematic->ImageForTime( (int)( 1000
		* ( backEnd.viewDef->floatTime
			+ backEnd.viewDef->renderView.shaderParms[11] ) ) );

	if ( !cin.image ) {
		return globalImages->blackImage;
	}

	globalImages->cinematicImage->UploadScratch(
		cin.image, cin.imageWidth, cin.imageHeight );
	return globalImages->cinematicImage;
}

/*
================
DrawProgramStage

A stage with a vertex and a fragment program of the material
================
*/
static void DrawProgramStage(
	const drawSurf_t *surf, const shaderStage_t *stage ) {
	const newShaderStage_t *newStage = stage->newStage;
	const float            *regs = surf->shaderRegisters;

	if ( newStage->megaTexture ) {
		static bool warned;
		if ( !warned ) {
			warned = true;
			common->Warning( "WebGPU doesn't draw MegaTextures: %s",
				surf->material->GetName() );
		}
		return;
	}

	// NULL if one of the programs wasn't found, too
	const shader_t *shader =
		ProgramShader( newStage->vertexProgram, newStage->fragmentProgram );
	if ( !shader ) {
		return;
	}

	// the program finds zeros where the material sets nothing
	memset( programParms.vertexLocal, 0, sizeof( programParms.vertexLocal ) );
	for ( int i = 0; i < newStage->numVertexParms; i++ ) {
		const int *registers = newStage->vertexParms[i];
		programParms.vertexLocal[i].Set( regs[registers[0]], regs[registers[1]],
			regs[registers[2]], regs[registers[3]] );
	}

	for ( int i = 0; i < newStage->numFragmentProgramImages; i++ ) {
		if ( newStage->fragmentProgramImages[i] ) {
			frame.BindImage( i, newStage->fragmentProgramImages[i] );
		}
	}

	SetProgramUniforms( *shader );
	frame.SetVertexes( vertexLayout_t::DRAWVERT, surf->geo->ambientCache );
	DrawSurfaceElements( *shader, surf->geo );
}

/*
================
DrawReflectStage

Per-pixel reflection mapping, with the normal map if the material has one
================
*/
static void DrawReflectStage(
	const drawSurf_t *surf, const shaderStage_t *stage, const idVec4 &color ) {
	const shaderStage_t *bumpStage = surf->material->GetBumpStage();

	const shader_t *shader = bumpStage
		? ProgramShader( VPROG_BUMPY_ENVIRONMENT, FPROG_BUMPY_ENVIRONMENT )
		: ProgramShader( VPROG_ENVIRONMENT, FPROG_ENVIRONMENT );
	if ( !shader ) {
		return;
	}

	if ( bumpStage ) {
		frame.BindImage( 1, bumpStage->texture.image );
	}

	if ( stage->texture.hasMatrix ) {
		GetTextureMatrix(
			stage->texture, surf->shaderRegisters, matrices.texture );
	}

	// Program env 5, 6, 7, 8 have been set in DrawShaderPasses
	SetProgramUniforms( *shader );

	frame.SetConstantColor( color );
	frame.SetVertexes( stage->vertexColor == SVC_IGNORE
			? vertexLayout_t::DRAWVERT_NO_COLOR
			: vertexLayout_t::DRAWVERT,
		surf->geo->ambientCache );
	DrawSurfaceElements( *shader, surf->geo );

	if ( stage->texture.hasMatrix ) {
		GetTextureMatrix( {}, nullptr, matrices.texture );
	}
}

/*
================
DrawFixedStage

What the fixed functions of OpenGL draw
================
*/
static void DrawFixedStage( const drawSurf_t *surf, const shaderStage_t *stage,
	const idImage *image, const idVec4 &color ) {
	stageUniforms_t uniforms = {};

	memcpy( uniforms.mvp, matrices.mvp, sizeof( uniforms.mvp ) );
	GetTextureMatrix(
		stage->texture, surf->shaderRegisters, uniforms.textureMatrix );

	switch ( stage->vertexColor ) {
		case SVC_IGNORE:
			uniforms.modulate.Zero();
			uniforms.add.Set( 1.0f, 1.0f, 1.0f, 1.0f );
			break;
		case SVC_MODULATE:
			uniforms.modulate.Set( 1.0f, 1.0f, 1.0f, 1.0f );
			uniforms.add.Zero();
			break;
		case SVC_INVERSE_MODULATE:
			// OpenGL inverts the color and not the alpha
			uniforms.modulate.Set( -1.0f, -1.0f, -1.0f, 1.0f );
			uniforms.add.Set( 1.0f, 1.0f, 1.0f, 0.0f );
			break;
	}

	uniforms.color = color;
	uniforms.screen = IsScreenTexgen( stage->texture.texgen );

	switch ( stage->texture.texgen ) {
		case TG_DIFFUSE_CUBE:
			frame.SetVertexes( vertexLayout_t::DRAWVERT_NORMAL_COORD,
				surf->geo->ambientCache );
			break;
		case TG_SKYBOX_CUBE:
		case TG_WOBBLESKY_CUBE:
			frame.SetVertexes( vertexLayout_t::DRAWVERT_SKY,
				surf->geo->ambientCache, surf->dynamicTexCoords );
			break;
		default:
			frame.SetVertexes(
				vertexLayout_t::DRAWVERT, surf->geo->ambientCache );
			break;
	}

	frame.SetUniforms( uniforms );

	const builtin_t shader =
		( image->type == TT_CUBIC ) ? builtin_t::STAGE_CUBE : builtin_t::STAGE;
	DrawSurfaceElements( BuiltinShader( shader ), surf->geo );
}

/*
================
DrawStage
================
*/
static void DrawStage( const drawSurf_t *surf, const shaderStage_t *stage ) {
	const float *regs = surf->shaderRegisters;
	const int    blend =
		stage->drawStateBits & ( GLS_SRCBLEND_BITS | GLS_DSTBLEND_BITS );

	// check the enable condition, skip the stages involved in lighting
	if ( regs[stage->conditionRegister] == 0
		|| stage->lighting != SL_AMBIENT ) {
		return;
	}

	// skip if the stage is ( GL_ZERO, GL_ONE ), which is used for some alpha
	// masks
	if ( blend == ( GLS_SRCBLEND_ZERO | GLS_DSTBLEND_ONE ) ) {
		return;
	}

	frame.state.stateBits = stage->drawStateBits;

	if ( stage->newStage ) {
		if ( !r_skipNewAmbient.GetBool() ) {
			DrawProgramStage( surf, stage );
		}
		return;
	}

	const idVec4 color = GetStageColor( stage, regs );

	// skip the entire stage if an add would be black
	if ( blend == ( GLS_SRCBLEND_ONE | GLS_DSTBLEND_ONE ) && color.x <= 0.0f
		&& color.y <= 0.0f && color.z <= 0.0f ) {
		return;
	}

	// skip the entire stage if a blend would be completely transparent
	if ( blend == ( GLS_SRCBLEND_SRC_ALPHA | GLS_DSTBLEND_ONE_MINUS_SRC_ALPHA )
		&& color.w <= 0.0f ) {
		return;
	}

	if ( stage->texture.texgen == TG_GLASSWARP ) {
		// its program was not in the demo
		static bool warned;
		if ( !warned ) {
			warned = true;
			common->Warning( "WebGPU doesn't draw glasswarp: %s",
				surf->material->GetName() );
		}
		return;
	}

	idImage *image = StageImage( stage->texture );
	frame.BindImage( 0, image );

	if ( stage->privatePolygonOffset ) {
		SetPolygonOffset( stage->privatePolygonOffset );
	}

	if ( stage->texture.texgen == TG_REFLECT_CUBE ) {
		DrawReflectStage( surf, stage, ClampColor( color.ToFloatPtr() ) );
	} else {
		DrawFixedStage( surf, stage, image, ClampColor( color.ToFloatPtr() ) );
	}

	if ( stage->privatePolygonOffset
		&& !surf->material->TestMaterialFlag( MF_POLYGONOFFSET ) ) {
		ClearPolygonOffset();
	}
}

/*
================
DrawShaderPasses

This is also called for the generated 2D rendering
================
*/
static void DrawShaderPasses( const drawSurf_t *surf ) {
	const srfTriangles_t *tri = surf->geo;
	const idMaterial     *shader = surf->material;

	if ( !shader->HasAmbient() || shader->IsPortalSky() ) {
		return;
	}

	if ( surf->space != backEnd.currentSpace ) {
		SetSpace( surf->space );
		RB_GetProgramEnvironmentSpace( programParms.vertexEnv + 5 );
	}
	SetViewScissor( surf->scissorRect );

	// some deforms may disable themselves by setting numIndexes = 0
	if ( !tri->numIndexes ) {
		return;
	}

	if ( !tri->ambientCache ) {
		common->Printf( "DrawShaderPasses: !tri->ambientCache\n" );
		return;
	}

	frame.state.cull = shader->GetCullType();

	if ( shader->TestMaterialFlag( MF_POLYGONOFFSET ) ) {
		SetPolygonOffset( shader->GetPolygonOffset() );
	}

	for ( int i = 0; i < shader->GetNumStages(); i++ ) {
		DrawStage( surf, shader->GetStage( i ) );
	}

	ClearPolygonOffset();
}

/*
================
DrawAllShaderPasses

Draw non-light dependent passes. Returns how many surfaces it got through
================
*/
static int DrawAllShaderPasses( drawSurf_t **drawSurfs, int numDrawSurfs ) {
	const viewDef_t *view = backEnd.viewDef;

	// only obey skipAmbient if we are rendering a view
	if ( view->viewEntitys && r_skipAmbient.GetBool() ) {
		return numDrawSurfs;
	}

	RB_LogComment( "---------- DrawAllShaderPasses ----------\n" );

	// if we are about to draw the first surface that needs
	// the rendering in a texture, copy it over
	if ( drawSurfs[0]->material->GetSort() >= SS_POST_PROCESS ) {
		if ( r_skipPostProcess.GetBool() ) {
			return 0;
		}

		// only dump if in a 3d view
		if ( view->viewEntitys ) {
			frame.CopyScene( globalImages->currentRenderImage,
				view->viewport.x1, view->viewport.y1,
				view->viewport.x2 - view->viewport.x1 + 1,
				view->viewport.y2 - view->viewport.y1 + 1, true );
		}
		backEnd.currentRenderCopied = true;
	}

	RB_GetProgramEnvironment(
		programParms.vertexEnv, programParms.fragmentEnv );

	backEnd.currentSpace = nullptr;

	int i;
	for ( i = 0; i < numDrawSurfs; i++ ) {
		const drawSurf_t *surf = drawSurfs[i];

		if ( surf->material->SuppressInSubview() ) {
			continue;
		}

		if ( view->isXraySubview && surf->space->entityDef
			&& surf->space->entityDef->parms.xrayIndex != 2 ) {
			continue;
		}

		// we need to draw the post process shaders after we have drawn the fog
		// lights
		if ( surf->material->GetSort() >= SS_POST_PROCESS
			&& !backEnd.currentRenderCopied ) {
			break;
		}

		DrawShaderPasses( surf );
	}

	frame.state.cull = CT_FRONT_SIDED;

	return i;
}

/*
==============================================================================

    Fog and blend lights

==============================================================================
*/

struct blendLightUniforms_t {
	idVec4  mvp[4];
	idVec4  textureMatrix[2];
	idPlane project[3];
	idPlane falloff;
	idVec4  color;
};

/*
================
DrawBlendLightSurfaces
================
*/
static void DrawBlendLightSurfaces(
	const drawSurf_t *surf, blendLightUniforms_t &uniforms ) {
	backEnd.currentSpace = nullptr;

	for ( ; surf; surf = surf->nextOnLight ) {
		const srfTriangles_t *tri = surf->geo;

		if ( surf->space != backEnd.currentSpace ) {
			SetSpace( surf->space );

			for ( int i = 0; i < 3; i++ ) {
				R_GlobalPlaneToLocal( surf->space->modelMatrix,
					backEnd.vLight->lightProject[i], uniforms.project[i] );
			}
			R_GlobalPlaneToLocal( surf->space->modelMatrix,
				backEnd.vLight->lightProject[3], uniforms.falloff );

			memcpy( uniforms.mvp, matrices.mvp, sizeof( uniforms.mvp ) );
		}
		SetViewScissor( surf->scissorRect );

		// this gets used for both blend lights and shadow draws
		if ( tri->ambientCache ) {
			frame.SetVertexes( vertexLayout_t::DRAWVERT, tri->ambientCache );
		} else if ( tri->shadowCache ) {
			frame.SetVertexes( vertexLayout_t::SHADOW_XYZ, tri->shadowCache );
		} else {
			continue;
		}

		frame.SetUniforms( uniforms );
		DrawSurfaceElements( BuiltinShader( builtin_t::BLEND_LIGHT ), tri );
	}
}

/*
================
DrawBlendLight

Dual texture together the falloff and projection texture with a blend
mode to the framebuffer, instead of interacting with the surface texture
================
*/
static void DrawBlendLight( const viewLight_t *light ) {
	const idMaterial *lightShader = light->lightShader;
	const float      *regs = light->shaderRegisters;

	if ( !light->globalInteractions || r_skipBlendLights.GetBool() ) {
		return;
	}

	RB_LogComment( "---------- DrawBlendLight ----------\n" );

	frame.BindImage( 1, light->falloffImage );

	for ( int i = 0; i < lightShader->GetNumStages(); i++ ) {
		const shaderStage_t *stage = lightShader->GetStage( i );

		if ( !regs[stage->conditionRegister] ) {
			continue;
		}

		frame.state.stateBits =
			GLS_DEPTHMASK | stage->drawStateBits | GLS_DEPTHFUNC_EQUAL;
		frame.BindImage( 0, stage->texture.image );

		blendLightUniforms_t uniforms;

		// get the modulate values from the light, including alpha, unlike
		// normal lights
		const idVec4 color = GetStageColor( stage, regs );
		uniforms.color = ClampColor( color.ToFloatPtr() );

		GetTextureMatrix( stage->texture, regs, uniforms.textureMatrix );

		DrawBlendLightSurfaces( light->globalInteractions, uniforms );
		DrawBlendLightSurfaces( light->localInteractions, uniforms );
	}
}

struct fogUniforms_t {
	idVec4  mvp[4];
	idVec4  color;
	idPlane distance;
	idPlane enter;
	float   viewEnter;
	float   padding[3];
};

/*
================
DrawFogSurface
================
*/
static void DrawFogSurface( const drawSurf_t *surf, const idPlane &distance,
	const idPlane &enter, fogUniforms_t &uniforms ) {
	if ( surf->space != backEnd.currentSpace ) {
		SetSpace( surf->space );

		R_GlobalPlaneToLocal(
			surf->space->modelMatrix, distance, uniforms.distance );
		uniforms.distance[3] += 0.5f;

		R_GlobalPlaneToLocal( surf->space->modelMatrix, enter, uniforms.enter );
		uniforms.enter[3] += FOG_ENTER;

		memcpy( uniforms.mvp, matrices.mvp, sizeof( uniforms.mvp ) );
	}
	SetViewScissor( surf->scissorRect );

	if ( !surf->geo->ambientCache ) {
		return;
	}

	frame.SetVertexes( vertexLayout_t::DRAWVERT, surf->geo->ambientCache );
	frame.SetUniforms( uniforms );
	DrawSurfaceElements( BuiltinShader( builtin_t::FOG ), surf->geo );
}

/*
================
DrawFog
================
*/
static void DrawFog( const viewLight_t *light ) {
	const viewDef_t *view = backEnd.viewDef;

	RB_LogComment( "---------- DrawFog ----------\n" );

	// if we ran out of vertex cache memory, skip it
	if ( !light->frustumTris->ambientCache ) {
		return;
	}

	// find the current color and density of the fog
	// assume fog shaders have only a single stage
	const idVec4 color = GetStageColor(
		light->lightShader->GetStage( 0 ), light->shaderRegisters );

	fogUniforms_t uniforms = {};
	uniforms.color = ClampColor( color.ToFloatPtr() );
	uniforms.color.w = 1.0f;

	// if they left the default value on, set a fog distance of 500,
	// otherwise, distance = alpha color
	const float scale =
		-0.5f / ( color.w <= 1.0f ? DEFAULT_FOG_DISTANCE : color.w );

	const float  *modelView = view->worldSpace.modelViewMatrix;
	const idPlane distance( scale * modelView[2], scale * modelView[6],
		scale * modelView[10], scale * modelView[14] );

	// the fade plane, which is always the "top" plane on unrotated lights
	idPlane enter;
	for ( int i = 0; i < 4; i++ ) {
		enter[i] = 0.001f * light->fogPlane[i];
	}

	uniforms.viewEnter =
		FOG_ENTER + view->renderView.vieworg * enter.Normal() + enter[3];

	frame.BindImage( 0, globalImages->fogImage );
	// the entering plane fade correction
	frame.BindImage( 1, globalImages->fogEnterImage );

	frame.state.stateBits = GLS_DEPTHMASK | GLS_SRCBLEND_SRC_ALPHA
		| GLS_DSTBLEND_ONE_MINUS_SRC_ALPHA | GLS_DEPTHFUNC_EQUAL;

	for ( const drawSurf_t *chain :
		{ light->globalInteractions, light->localInteractions } ) {
		backEnd.currentSpace = nullptr;

		for ( const drawSurf_t *surf = chain; surf; surf = surf->nextOnLight ) {
			DrawFogSurface( surf, distance, enter, uniforms );
		}
	}

	// the light frustum bounding planes aren't in the depth buffer, so use
	// depthfunc_less instead of depthfunc_equal
	drawSurf_t frustum = {};
	frustum.space = &view->worldSpace;
	frustum.geo = light->frustumTris;
	frustum.scissorRect = view->scissor;

	frame.state.stateBits = GLS_DEPTHMASK | GLS_SRCBLEND_SRC_ALPHA
		| GLS_DSTBLEND_ONE_MINUS_SRC_ALPHA | GLS_DEPTHFUNC_LESS;
	frame.state.cull = CT_BACK_SIDED;
	backEnd.currentSpace = nullptr;
	DrawFogSurface( &frustum, distance, enter, uniforms );
	frame.state.cull = CT_FRONT_SIDED;
}

/*
================
DrawFogLights
================
*/
static void DrawFogLights() {
	if ( r_skipFogLights.GetBool() || r_showOverDraw.GetInteger() != 0
		|| backEnd.viewDef->isXraySubview ) { // dont fog in xray mode
		return;
	}

	RB_LogComment( "---------- DrawFogLights ----------\n" );

	for ( viewLight_t *light = backEnd.viewDef->viewLights; light;
		light = light->next ) {
		backEnd.vLight = light;

		if ( light->lightShader->IsFogLight() ) {
			DrawFog( light );
		} else if ( light->lightShader->IsBlendLight() ) {
			DrawBlendLight( light );
		}
	}
}

/*
==============================================================================

    Views

==============================================================================
*/

/*
================
ScaleLight

Perform extra blending passes to multiply the entire buffer by
a floating point value
================
*/
static void ScaleLight() {
	if ( backEnd.overBright == 1.0f || r_skipLightScale.GetBool() ) {
		return;
	}

	RB_LogComment( "---------- ScaleLight ----------\n" );

	// the scissor may be smaller than the viewport for subviews
	SetViewScissor( backEnd.viewDef->scissor );

	const drawState_t oldState = frame.state;
	frame.state = {};
	frame.state.stateBits = GLS_SRCBLEND_DST_COLOR | GLS_DSTBLEND_SRC_COLOR;
	frame.state.cull = CT_TWO_SIDED; // so mirror views also get it
	frame.state.depthTest = false;
	frame.SetVertexes( vertexLayout_t::NONE, nullptr );

	float value = 1.0f;
	// a little extra slop
	while ( idMath::Fabs( value - backEnd.overBright ) > 0.01f ) {
		const float factor = Min( backEnd.overBright / value / 2.0f, 1.0f );
		value *= factor * 2.0f;

		frame.SetUniforms( idVec4( factor, factor, factor, 1.0f ) );
		frame.Draw( BuiltinShader( builtin_t::FILL ), 3 );
	}

	frame.state = oldState;
}

/*
================
BeginView

Any mirrored or portaled views have already been drawn, so prepare
to actually render the visible surfaces for this view
================
*/
static void BeginView() {
	const viewDef_t    *view = backEnd.viewDef;
	const idScreenRect &viewport = view->viewport;
	const int           x = tr.viewportOffset[0] + viewport.x1;
	const int           y = tr.viewportOffset[1] + viewport.y1;

	frame.SetViewport( x, y, viewport.x2 + 1 - viewport.x1,
		viewport.y2 + 1 - viewport.y1, !view->viewEntitys );
	frame.SetDepthRange( 1.0f );

	// the scissor may be smaller than the viewport for subviews
	frame.SetScissor( x + view->scissor.x1, y + view->scissor.y1,
		view->scissor.x2 + 1 - view->scissor.x1,
		view->scissor.y2 + 1 - view->scissor.y1 );
	backEnd.currentScissor = view->scissor;

	frame.state = {};

	// we don't have to clear the depth / stencil buffer for 2D rendering
	if ( view->viewEntitys ) {
		frame.ClearDepth();
	} else {
		frame.state.depthTest = false;
	}

	GetTextureMatrix( {}, nullptr, matrices.texture );
	matrices.texture[2] = mat4_identity[2];
	matrices.texture[3] = mat4_identity[3];
}

/*
================
DrawView
================
*/
void DrawView( const drawSurfsCommand_t *command ) {
	backEnd.viewDef = command->viewDef;

	// we will need to do a new copy of the screen
	// when a SS_POST_PROCESS material is used
	backEnd.currentRenderCopied = false;

	drawSurf_t **drawSurfs = backEnd.viewDef->drawSurfs;
	const int    numDrawSurfs = backEnd.viewDef->numDrawSurfs;

	// if there aren't any drawsurfs, do nothing
	if ( !numDrawSurfs ) {
		return;
	}

	// skip render bypasses everything that has models, assuming
	// them to be 3D views, but leaves 2D rendering visible
	if ( ( r_skipRender.GetBool() || r_skipRenderContext.GetBool() )
		&& backEnd.viewDef->viewEntitys ) {
		return;
	}

	backEnd.pc.c_surfaces += numDrawSurfs;

	RB_ShowOverdraw();

	RB_LogComment( "---------- DrawView ----------\n" );

	backEnd.depthFunc = GLS_DEPTHFUNC_EQUAL;

	BeginView();

	// decide how much overbrighting we are going to do
	RB_DetermineLightScale();

	// fill the depth buffer and clear color buffer to black except on
	// subviews
	FillDepthBuffer( drawSurfs, numDrawSurfs );

	DrawInteractions();

	// uplight the entire screen to crutch up not having better blending range
	ScaleLight();

	// now draw any non-light dependent shading passes
	const int processed = DrawAllShaderPasses( drawSurfs, numDrawSurfs );

	DrawFogLights();

	// now draw any post-processing effects using _currentRender
	if ( processed < numDrawSurfs ) {
		DrawAllShaderPasses( drawSurfs + processed, numDrawSurfs - processed );
	}

	ShowDebugTools( drawSurfs, numDrawSurfs );
}

} // namespace webgpu
