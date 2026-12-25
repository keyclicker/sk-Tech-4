// SPDX-License-Identifier: GPL-3.0-or-later

#include "../edit/precompiled.h"

#include <algorithm>
#include <array>
#include <span>

#include "../framework/DeclParticle.h"
#include "../host/HostMaterials.h"
#include "../renderer/Image.h"
#include "../renderer/tr_local.h"
#include "Preview.h"

// a narrow view, so that a box looks like one and not like a pyramid
constexpr float FOV = 30.0f;

// Somebody speaks all the time. Lights that flicker with a sound are black
// without one
class idPreview::idLoudEmitter final : public idSoundEmitter {
public:
	void Free( bool ) override {}
	void UpdateEmitter(
		const idVec3 &, int, const soundShaderParms_t * ) override {}
	int StartSound( const idSoundShader *, const s_channelType, float, int,
		bool ) override {
		return 0;
	}
	void ModifySound(
		const s_channelType, const soundShaderParms_t * ) override {}
	void StopSound( const s_channelType ) override {}
	void FadeSound( const s_channelType, float, float ) override {}
	bool CurrentlyPlaying() const override { return true; }
	float CurrentAmplitude() override { return 1.0f; }
	int Index() const override { return 1; }
};

static std::vector<idVec3> CornersOf( const idBounds &bounds ) {
	std::vector<idVec3> corners( 8 );
	bounds.ToPoints( corners.data() );
	return corners;
}

/*
==============================================================================

    Shapes of our own

==============================================================================
*/

// The first corner is that of the image, the others go to the right and down
struct sheet_t {
	idVec3 origin;
	idVec3 right;
	idVec3 down;
	byte   color[4] = { 255, 255, 255, 255 };
};

/*
================
MakeSheets
================
*/
static hostModel_t MakeSheets(
	std::span<const sheet_t> sheets, const idMaterial *material ) {
	hostModel_t model( renderModelManager->AllocModel() );
	model->InitEmpty( "_preview" );

	const int       num = static_cast<int>( sheets.size() );
	srfTriangles_t *triangles =
		model->AllocSurfaceTriangles( num * 4, num * 6 );

	for ( const sheet_t &sheet : sheets ) {
		idVec3 normal = sheet.down.Cross( sheet.right );
		normal.Normalize();

		const int first = triangles->numVerts;
		for ( int i = 0; i < 4; i++ ) {
			const auto s = static_cast<float>( i == 1 || i == 2 );
			const auto t = static_cast<float>( i / 2 );

			idDrawVert &vertex = triangles->verts[triangles->numVerts++];
			vertex.Clear();
			vertex.xyz = sheet.origin + sheet.right * s + sheet.down * t;
			vertex.st = idVec2( s, t );
			vertex.normal = normal;
			std::copy_n( sheet.color, 4, vertex.color );
		}
		for ( const int index : { 0, 1, 2, 0, 2, 3 } ) {
			triangles->indexes[triangles->numIndexes++] = first + index;
		}
	}
	model->AddSurface( { .shader = material, .geometry = triangles } );
	model->FinishSurfaces();
	return model;
}

// what has the colors of its corners, whatever light there is
static const idMaterial *FindPlainMaterial() {
	return HostMaterial_Make( "_preview/plain",
		"\tnoShadows\n\t{\n\t\tmap _white\n\t\tvertexColor\n\t}\n" );
}

/*
================
MakeChecker

Behind what one can look through, as large as that
================
*/
static hostModel_t MakeChecker(
	const idVec2 &size, const idMaterial *material ) {
	constexpr float NUM = 8.0f; // along the longer side
	constexpr byte  SHADES[] = { 84, 120 };

	const float square = Max( size.x, size.y ) / NUM;
	const float behind = square * -0.1f;

	std::vector<sheet_t> sheets;
	int                  row = 0;
	for ( float z = 0.0f; z < size.y; z += square, row++ ) {
		int column = row;
		for ( float y = 0.0f; y < size.x; y += square, column++ ) {
			const byte shade = SHADES[column % 2];

			sheets.push_back( {
				.origin =
					idVec3( behind, y - size.x * 0.5f, size.y * 0.5f - z ),
				.right = idVec3( 0.0f, Min( square, size.x - y ), 0.0f ),
				.down = idVec3( 0.0f, 0.0f, -Min( square, size.y - z ) ),
				.color = { shade, shade, shade, 255 },
			} );
		}
	}
	return MakeSheets( sheets, material );
}

/*
================
MakeBox

Each side has a shade of its own
================
*/
static hostModel_t MakeBox( const idBounds &bounds, const idVec3 &color ) {
	std::vector<sheet_t> sheets;

	for ( int axis = 0; axis < 3; axis++ ) {
		const int next = ( axis + 1 ) % 3;
		const int last = ( axis + 2 ) % 3;

		for ( const int side : { 0, 1 } ) {
			constexpr float SHADES[] = { 0.7f, 0.5f, 1.0f };

			sheet_t sheet = {
				.origin = bounds[0], .right = vec3_origin, .down = vec3_origin
			};
			sheet.origin[axis] = bounds[side][axis];

			const int across = side ? last : next;
			const int along = side ? next : last;
			sheet.right[across] = bounds[1][across] - bounds[0][across];
			sheet.down[along] = bounds[1][along] - bounds[0][along];

			for ( int i = 0; i < 3; i++ ) {
				sheet.color[i] = static_cast<byte>( 255.0f * SHADES[axis]
					* idMath::ClampFloat( 0.0f, 1.0f, color[i] ) );
			}
			sheets.push_back( sheet );
		}
	}
	return MakeSheets( sheets, FindPlainMaterial() );
}

/*
==============================================================================

    The scene

==============================================================================
*/

idPreview::idPreview() : emitter( std::make_unique<idLoudEmitter>() ) {}
idPreview::~idPreview() = default;

void idPreview::Clear() {
	// a mirror would look for the rest of a level
	cvarSystem->SetCVarBool( "r_usePortals", false );
	cvarSystem->SetCVarBool( "r_skipSubviews", true );

	world.reset( renderSystem->AllocRenderWorld() );
	world->InitGrid( idBounds( vec3_origin ), MAX_WORLD_SIZE );
	models.clear();
	joints.clear();
	poses.Clear(); // one for each class, and there are hundreds

	// at nothing, which stays if there is nothing to show
	LookAt( { vec3_origin }, idVec3( 1.0f, 0.0f, 0.0f ) );
}

/*
================
idPreview::LookAt

From a direction, as close as all of the points can be seen
================
*/
void idPreview::LookAt(
	const std::vector<idVec3> &points, const idVec3 &from ) {
	constexpr float MARGIN = 1.04f;

	idVec3 ahead = -from;
	ahead.Normalize();
	axis = ahead.ToMat3();

	const auto toView = [&]( const idVec3 &point ) {
		return idVec3( point * axis[0], point * axis[1], point * axis[2] );
	};
	idBounds seen;
	seen.Clear();
	for ( const idVec3 &point : points ) {
		seen.AddPoint( toView( point ) );
	}

	const idVec3 center = seen.GetCenter();
	const float  slope = idMath::Tan( DEG2RAD( FOV * 0.5f ) ) / MARGIN;
	float        distance = 1.0f;

	for ( const idVec3 &point : points ) {
		const idVec3 offset = toView( point ) - center;
		const float  aside =
			Max( idMath::Fabs( offset.y ), idMath::Fabs( offset.z ) );

		distance = Max( distance, aside / slope - offset.x );
	}
	eye = center * axis - axis[0] * distance;
	fov = FOV;
}

void idPreview::AddModel( idRenderModel *model ) {
	renderEntity_t entity = {};
	entity.hModel = model;
	entity.bounds = model->Bounds();
	entity.axis = mat3_identity;
	entity.referenceSound = emitter.get();
	for ( int i = 0; i < 4; i++ ) {
		entity.shaderParms[i] = 1.0f;
	}
	world->AddEntityDef( &entity );
}

static void SetStrength( renderLight_t &light, float strength ) {
	light.shaderParms[SHADERPARM_RED] = strength;
	light.shaderParms[SHADERPARM_GREEN] = strength;
	light.shaderParms[SHADERPARM_BLUE] = strength;
	light.shaderParms[SHADERPARM_ALPHA] = 1.0f;
}

void idPreview::AddEvenLight( float strength ) {
	renderLight_t light = {};
	light.axis = mat3_identity;
	light.pointLight = true;
	light.noShadows = true;
	light.lightRadius = idVec3( 1.0f, 1.0f, 1.0f ) * MAX_WORLD_SIZE;
	light.shader = HostMaterial_Light( "_preview/even", true );
	SetStrength( light, strength );
	world->AddLightDef( &light );
}

/*
================
idPreview::AddLamp

At a place, or like the sun in a direction
================
*/
void idPreview::AddLamp(
	const idVec3 &toLamp, float strength, bool isParallel ) {
	renderLight_t light = {};
	light.axis = mat3_identity;
	light.pointLight = true;
	light.parallel = isParallel;
	light.noShadows = true;
	light.lightRadius = idVec3( 1.0f, 1.0f, 1.0f ) * MAX_WORLD_SIZE;
	light.lightCenter = toLamp;
	light.shader = HostMaterial_Light( "_preview/lamp", false );
	SetStrength( light, strength );
	world->AddLightDef( &light );
}

/*
==============================================================================

    Materials

==============================================================================
*/

static const char *NameOfSurface( surfTypes_t type ) {
	// as a material names them
	static constexpr const char *names[] = { "none", "metal", "stone", "flesh",
		"wood", "cardboard", "liquid", "glass", "plastic", "ricochet",
		"surftype10", "surftype11", "surftype12", "surftype13", "surftype14",
		"surftype15" };
	static_assert( std::size( names ) == MAX_SURFACE_TYPES );

	return names[type];
}

// nothing in most of them says that they are for lights, only the name
static bool IsLight( const idMaterial &material ) {
	const std::string_view name = material.GetName();

	return name.starts_with( "lights/" ) || name.starts_with( "fogs/" )
		|| material.LightFalloffImage() || material.IsFogLight()
		|| material.IsBlendLight() || material.IsAmbientLight();
}

/*
================
LacksImage

The engine draws black for an image that it can't find
================
*/
static bool LacksImage( const idMaterial &material ) {
	for ( int i = 0; i < material.GetNumStages(); i++ ) {
		const shaderStage_t *stage = material.GetStage( i );

		std::vector<idImage *> images = { stage->texture.image };
		if ( const newShaderStage_t *program = stage->newStage ) {
			images.insert( images.end(), program->fragmentProgramImages,
				program->fragmentProgramImages
					+ program->numFragmentProgramImages );
		}
		for ( idImage *image : images ) {
			if ( image && !image->backendImage ) {
				image->ActuallyLoadImage( true );
			}
			if ( image && image->defaulted ) {
				return true;
			}
		}
	}
	return false;
}

/*
================
FindMoment

Milliseconds until a material is bright. A strobe is black most of the time, and
what fades in is at the beginning
================
*/
static int FindMoment( const idMaterial &material, idSoundEmitter *emitter ) {
	constexpr int   NUM = 60;
	constexpr float STEP = 0.05f;
	constexpr float BRIGHTER = 1.1f; // or the first one is as good

	if ( material.ConstantRegisters() ) {
		return 0;
	}

	viewDef_t view = {};
	float     parms[MAX_ENTITY_SHADER_PARMS] = { 1.0f, 1.0f, 1.0f, 1.0f };
	std::ranges::fill( view.renderView.shaderParms, 1.0f );

	std::vector<float> registers( material.GetNumRegisters() );
	float              best = 0.0f;
	float              moment = 0.0f;

	for ( int i = 0; i < NUM; i++ ) {
		view.floatTime = STEP * i;
		material.EvaluateRegisters( registers.data(), parms, &view, emitter );

		float light = 0.0f;
		for ( int j = 0; j < material.GetNumStages(); j++ ) {
			const shaderStage_t *stage = material.GetStage( j );
			if ( registers[stage->conditionRegister] == 0.0f ) {
				continue;
			}
			for ( const int color : stage->color.registers ) {
				light += idMath::ClampFloat( 0.0f, 1.0f, registers[color] );
			}
		}
		if ( light > best * BRIGHTER ) {
			best = light;
			moment = view.floatTime;
		}
	}
	return SEC2MS( moment );
}

/*
================
FindEditorMaterial

What an editor shows for a material that the game doesn't draw, like a clip
================
*/
static const idMaterial *FindEditorMaterial( const idMaterial &material ) {
	const std::string image = material.GetEditorImage()->imgName.c_str();

	return HostMaterial_Make( ( "_preview/" + image ).c_str(),
		"\tnoShadows\n\t{\n\t\tmap \"" + image + "\"\n\t}\n" );
}

/*
================
idPreview::ShowSurface

Straight from the front, with a lamp close by so that bumps and what shines
can be seen
================
*/
void idPreview::ShowSurface( const idMaterial *material, const idVec2 &size ) {
	const float   large = Max( size.x, size.y );
	const sheet_t sheet = {
		.origin = idVec3( 0.0f, size.x * -0.5f, size.y * 0.5f ),
		.right = idVec3( 0.0f, size.x, 0.0f ),
		.down = idVec3( 0.0f, 0.0f, -size.y ),
	};

	if ( material->Coverage() != MC_OPAQUE ) {
		AddModel(
			models.emplace_back( MakeChecker( size, FindPlainMaterial() ) )
				.get() );
	}
	AddModel(
		models.emplace_back( MakeSheets( { &sheet, 1 }, material ) ).get() );

	AddEvenLight( 0.32f );
	AddLamp( idVec3( 0.9f, -0.35f, 0.5f ) * large, 0.34f, false );
	// there is a halo around a flare, and the model knows how large
	idVec3 corner( 0.0f, size.x * 0.5f, size.y * 0.5f );
	if ( material->Deform() == DFRM_FLARE ) {
		corner = models.back()->Bounds()[1];
		corner.x = 0.0f;
	}
	LookAt( { -corner, corner }, idVec3( 1.0f, 0.0f, 0.0f ) );
}

/*
================
idPreview::ShowLight

What it throws on a white floor, from above
================
*/
void idPreview::ShowLight( const idMaterial *material ) {
	constexpr float RADIUS = 64.0f;
	constexpr float HEIGHT = 32.0f;

	// some lights fall only on what is made for them
	const std::string spectrum = std::to_string( material->Spectrum() );
	const idMaterial *white =
		HostMaterial_Make( ( "_preview/floor" + spectrum ).c_str(),
			"\tspectrum " + spectrum
				+ "\n\tnoShadows\n\tbumpmap _flat\n\tdiffusemap _white\n"
				  "\tspecularmap _black\n" );
	const sheet_t floor = {
		.origin = idVec3( RADIUS, RADIUS, 0.0f ),
		.right = idVec3( 0.0f, RADIUS * -2.0f, 0.0f ),
		.down = idVec3( RADIUS * -2.0f, 0.0f, 0.0f ),
	};
	AddModel( models.emplace_back( MakeSheets( { &floor, 1 }, white ) ).get() );

	renderLight_t light = {};
	light.axis = mat3_identity;
	light.origin = idVec3( 0.0f, 0.0f, HEIGHT );
	light.pointLight = true;
	light.noShadows = true;
	light.lightRadius = idVec3( RADIUS, RADIUS, RADIUS );
	light.shader = material;
	light.referenceSound = emitter.get();
	SetStrength( light, 1.0f );
	world->AddLightDef( &light );

	LookAt( CornersOf( models.back()->Bounds() ), idVec3( 0.0f, 0.0f, 1.0f ) );
	axis = idMat3( idVec3( 0, 0, -1 ), idVec3( 0, 1, 0 ), idVec3( 1, 0, 0 ) );
}

/*
================
idPreview::ShowFog

In front of something that one can still see in it
================
*/
void idPreview::ShowFog( const idMaterial *material ) {
	constexpr float SIZE = 128.0f;
	constexpr float SIGHT = 2500.0f; // how far one sees, in units

	// there is fog only on what a light could fall on
	const idMaterial *lit = HostMaterial_Make( "_preview/lit",
		"\tnoShadows\n\tbumpmap _flat\n\t{\n\t\tblend diffusemap\n"
		"\t\tmap _white\n\t\tvertexColor\n\t}\n" );
	AddModel(
		models.emplace_back( MakeChecker( idVec2( SIZE, SIZE ), lit ) ).get() );
	AddEvenLight( 0.5f );

	renderLight_t light = {};
	light.axis = mat3_identity;
	light.pointLight = true;
	light.lightRadius = idVec3( 1.0f, 1.0f, 1.0f ) * SIZE * 8.0f;
	light.shader = material;
	SetStrength( light, 1.0f );
	light.shaderParms[SHADERPARM_ALPHA] = SIGHT;
	world->AddLightDef( &light );

	const idVec3 corner( 0.0f, SIZE * 0.5f, SIZE * 0.5f );
	LookAt( { -corner, corner }, idVec3( 1.0f, 0.0f, 0.0f ) );
}

void idPreview::ShowMaterial(
	const previewAsset_t &asset, previewFacts_t &facts ) {
	const idMaterial *material =
		declManager->FindMaterial( asset.name.c_str() );

	facts.surface = NameOfSurface( material->GetSurfaceType() );
	facts.isBroken = material->GetState() == DS_DEFAULTED;
	facts.lacksImages = !facts.isBroken && LacksImage( *material );
	if ( asset.seconds < 0.0f ) {
		milliseconds = FindMoment( *material, emitter.get() );
	}

	if ( material->IsFogLight() ) {
		facts.look = "fog";
		ShowFog( material );
	} else if ( IsLight( *material ) ) {
		facts.look = "light";
		ShowLight( material );
	} else if ( !material->IsDrawn() ) {
		facts.look = "hidden";
		ShowSurface( FindEditorMaterial( *material ), asset.size );
	} else {
		facts.look = material->Coverage() == MC_OPAQUE ? "opaque"
			: material->Coverage() == MC_PERFORATED    ? "perforated"
													   : "translucent";
		ShowSurface( material, asset.size );
	}
}

/*
==============================================================================

    Models, entities and particles

==============================================================================
*/

/*
================
FindBestSide

From the front if that shows most of it. A lamp for a wall may look elsewhere,
one for a ceiling looks down, and many have nothing at their back
================
*/
static idVec3 FindBestSide( const idRenderModel &model, const idMat3 &axis ) {
	constexpr float GOOD_ENOUGH = 0.8f; // of the best one

	std::vector<idVec3> sides;
	for ( const float up : { 0.45f, -0.45f } ) {
		sides.insert( sides.end(),
			{ idVec3( 1.0f, -0.6f, up ), idVec3( 0.6f, 1.0f, up ),
				idVec3( -0.6f, -1.0f, up ), idVec3( -1.0f, 0.6f, up ) } );
	}

	std::vector<float> areas( sides.size() );
	for ( int i = 0; i < model.NumSurfaces(); i++ ) {
		const modelSurface_t *surface = model.Surface( i );
		const srfTriangles_t *triangles = surface->geometry;
		if ( !triangles || !surface->shader->IsDrawn() ) {
			continue;
		}
		for ( int j = 0; j + 2 < triangles->numIndexes; j += 3 ) {
			const auto corner = [&]( int k ) {
				return triangles->verts[triangles->indexes[j + k]].xyz;
			};
			const idVec3 normal =
				( corner( 2 ) - corner( 0 ) ).Cross( corner( 1 ) - corner( 0 ) )
				* axis;
			for ( size_t k = 0; k < sides.size(); k++ ) {
				areas[k] += Max( 0.0f, normal * sides[k] );
			}
		}
	}

	const float best = *std::ranges::max_element( areas );
	const auto  found = std::ranges::find_if(
        areas, [&]( float area ) { return area >= best * GOOD_ENOUGH; } );
	return sides[found - areas.begin()];
}

static const idDeclParticle *FindParticle( const idRenderModel &model ) {
	idStr name = model.Name();
	name.StripFileExtension();

	return static_cast<const idDeclParticle *>(
		declManager->FindType( DECL_PARTICLE, name.c_str() ) );
}

/*
================
FindMoment

Milliseconds until there is most to see: what comes again and again needs a
while to fill up, a burst is at its best in the middle of it
================
*/
static int FindMoment( const idDeclParticle &particle ) {
	float moment = 0.0f;

	for ( int i = 0; i < particle.stages.Num(); i++ ) {
		const idParticleStage &stage = *particle.stages[i];
		const bool             isEndless = stage.cycles == 0.0f;

		if ( isEndless ) {
			return SEC2MS( stage.timeOffset
				+ 2.0f * ( stage.particleLife + stage.deadTime )
				+ 0.5f * stage.particleLife );
		}
		if ( i == 0 ) {
			moment = stage.timeOffset + 0.5f * stage.particleLife;
		}
	}
	return SEC2MS( moment );
}

/*
================
PointsOf

Of what one sees of it, where they are in the world. The bounds of a surface
have room for a halo or a sprite that turns
================
*/
static std::vector<idVec3> PointsOf(
	const idRenderModel &model, const idMat3 &axis ) {
	std::vector<idVec3> points;

	for ( int i = 0; i < model.NumSurfaces(); i++ ) {
		const modelSurface_t *surface = model.Surface( i );
		const srfTriangles_t *triangles = surface->geometry;
		if ( !triangles || triangles->numIndexes == 0
			|| !surface->shader->IsDrawn() ) {
			continue;
		}
		for ( int j = 0; j < triangles->numVerts; j++ ) {
			points.push_back( triangles->verts[j].xyz * axis );
		}
	}
	return points;
}

/*
================
idPreview::ShowRenderEntity
================
*/
void idPreview::ShowRenderEntity(
	renderEntity_t &entity, previewFacts_t &facts ) {
	entity.origin.Zero();
	entity.referenceSound = emitter.get();

	// the renderer makes the surfaces of a figure when it draws it
	if ( entity.hModel->NumJoints() > 0 ) {
		models.emplace_back( entity.hModel->InstantiateDynamicModel(
			&entity, nullptr, nullptr ) );
		if ( !models.back() ) {
			facts.isBroken = true;
			return;
		}
		entity.hModel = models.back().get();
		entity.joints = nullptr;
		entity.numJoints = 0;
	}
	entity.bounds = entity.hModel->Bounds( &entity );

	// and those of a particle for each frame, so this is only one to look at
	const idRenderModel *shape = entity.hModel;
	hostModel_t          moment;

	facts.from = idVec3( 1.0f, -0.6f, 0.2f );
	if ( entity.hModel->IsDynamicModel() == DM_CONTINUOUS ) {
		if ( milliseconds < 0 ) {
			milliseconds = FindMoment( *FindParticle( *entity.hModel ) );
		}
		viewDef_t view = {};
		view.renderView.time = milliseconds;
		view.renderView.viewaxis = ( -facts.from ).ToMat3();

		moment.reset(
			entity.hModel->InstantiateDynamicModel( &entity, &view, nullptr ) );
		shape = moment.get();
	} else {
		facts.from = FindBestSide( *entity.hModel, entity.axis );
	}

	std::vector<idVec3> points;
	if ( shape ) {
		points = PointsOf( *shape, entity.axis );
		for ( int i = 0; i < shape->NumSurfaces(); i++ ) {
			const modelSurface_t *surface = shape->Surface( i );
			if ( surface->geometry ) {
				facts.numTriangles += surface->geometry->numIndexes / 3;
			}
			facts.lacksImages |= LacksImage( *surface->shader );
		}
	}
	if ( points.empty() ) {
		points = CornersOf( entity.bounds );
	}
	world->AddEntityDef( &entity );
	LookAt( points, facts.from );

	facts.bounds.Clear();
	for ( const idVec3 &point : points ) {
		facts.bounds.AddPoint( point );
	}

	// from over the left shoulder, and a little from the other side
	const auto toWorld = [&]( float ahead, float left, float up ) {
		return axis[0] * -ahead + axis[1] * left + axis[2] * up;
	};
	AddEvenLight( 0.35f );
	AddLamp( toWorld( 1.0f, 0.8f, 1.0f ), 0.65f, true );
	AddLamp( toWorld( 0.4f, -1.0f, 0.2f ), 0.25f, true );
}

/*
================
idPreview::ShowModel
================
*/
void idPreview::ShowModel(
	const previewAsset_t &asset, previewFacts_t &facts ) {
	// a decl has a skin of its own
	idDict args;
	args.Set( "model", asset.name.c_str() );
	if ( !asset.skin.empty() ) {
		args.Set( "skin", asset.skin.c_str() );
	}

	renderEntity_t entity;
	gameEdit->ParseSpawnArgsToRenderEntity( &args, &entity );
	if ( !entity.hModel || entity.hModel->IsDefaultModel() ) {
		facts.isBroken = true;
		return;
	}

	const int numJoints = entity.hModel->NumJoints();
	if ( numJoints > 0 && !asset.animation.empty() ) {
		const idMD5Anim *animation =
			gameEdit->ANIM_GetAnim( asset.animation.c_str() );
		if ( !animation ) {
			common->Error(
				"there is no animation \"%s\"", asset.animation.c_str() );
		}

		joints.resize( numJoints );
		gameEdit->ANIM_CreateAnimFrame( entity.hModel, animation, numJoints,
			joints.data(), Max( 0, milliseconds ), vec3_origin, false );
		entity.joints = joints.data();
		entity.numJoints = numJoints;
	} else {
		poses.Pose( args, entity, joints );
	}
	ShowRenderEntity( entity, facts );
}

/*
================
idPreview::ShowMarker

An entity that nobody sees in the game: where it is, in the color of its class
================
*/
void idPreview::ShowMarker( const idDict &args, previewFacts_t &facts ) {
	const idVec3 mins = args.GetVector( "editor_mins", "-8 -8 -8" );
	const idVec3 maxs = args.GetVector( "editor_maxs", "8 8 8" );

	facts.isMarker = true;
	facts.from = idVec3( 1.0f, -0.6f, 0.45f );
	facts.bounds = mins.x < maxs.x ? idBounds( mins, maxs )
								   : idBounds( vec3_origin ).Expand( 8.0f );

	models.push_back( MakeBox(
		facts.bounds, args.GetVector( "editor_color", "0.6 0.6 0.6" ) ) );
	AddModel( models.back().get() );
	LookAt( CornersOf( facts.bounds ), facts.from );
}

/*
================
idPreview::ShowEntity
================
*/
void idPreview::ShowEntity(
	const previewAsset_t &asset, previewFacts_t &facts ) {
	const idDict *args =
		gameEdit->FindEntityDefDict( asset.name.c_str(), false );
	if ( !args ) {
		facts.isBroken = true;
		return;
	}

	renderEntity_t entity;
	gameEdit->ParseSpawnArgsToRenderEntity( args, &entity );
	if ( !entity.hModel ) {
		ShowMarker( *args, facts );
		return;
	}
	if ( entity.hModel->IsDefaultModel() ) {
		facts.isBroken = true;
		return;
	}
	poses.Pose( *args, entity, joints );
	ShowRenderEntity( entity, facts );
}

/*
================
idPreview::ShowParticle
================
*/
void idPreview::ShowParticle(
	const previewAsset_t &asset, previewFacts_t &facts ) {
	renderEntity_t entity = {};
	entity.hModel =
		renderModelManager->FindModel( ( asset.name + ".prt" ).c_str() );
	entity.axis = mat3_identity;
	std::fill_n( entity.shaderParms, 4, 1.0f );

	ShowRenderEntity( entity, facts );
}

/*
================
Preview_Note
================
*/
std::string Preview_Note(
	const previewAsset_t &asset, const previewFacts_t &facts ) {
	const auto number = []( float value ) {
		return std::to_string( idMath::Ftoi( value + 0.5f ) );
	};

	if ( facts.isBroken ) {
		return "broken";
	}
	if ( facts.lacksImages ) {
		return "lacks images";
	}
	if ( asset.type == previewType_t::MATERIAL ) {
		if ( facts.look == "light" || facts.look == "fog" ) {
			return facts.look;
		}
		std::string note =
			number( asset.size.x ) + " x " + number( asset.size.y );
		for ( const std::string &word : { facts.surface, facts.look } ) {
			if ( word != "none" && word != "opaque" ) {
				note += " " + word;
			}
		}
		return note;
	}

	const idVec3 size = facts.bounds[1] - facts.bounds[0];
	std::string  note =
		number( size.x ) + " x " + number( size.y ) + " x " + number( size.z );
	if ( facts.isMarker ) {
		note += " no model";
	} else if ( asset.type != previewType_t::PARTICLE ) {
		note += ", " + std::to_string( facts.numTriangles ) + " tris";
	}
	return note;
}

/*
==============================================================================

    idPreview

==============================================================================
*/

previewFacts_t idPreview::Show( const previewAsset_t &asset ) {
	previewFacts_t facts;
	facts.bounds.Zero();

	Clear();
	milliseconds = SEC2MS( asset.seconds );

	switch ( asset.type ) {
		case previewType_t::MATERIAL: ShowMaterial( asset, facts ); break;
		case previewType_t::MODEL: ShowModel( asset, facts ); break;
		case previewType_t::ENTITY: ShowEntity( asset, facts ); break;
		case previewType_t::PARTICLE: ShowParticle( asset, facts ); break;
	}
	milliseconds = Max( 0, milliseconds );
	return facts;
}

void idPreview::Render() const {
	renderView_t view = {};
	view.width = SCREEN_WIDTH;
	view.height = SCREEN_HEIGHT;
	view.fov_x = fov;
	view.fov_y = fov;
	view.vieworg = eye;
	view.viewaxis = axis;
	view.cramZNear = true; // some things are only a few units large
	view.time = milliseconds;
	for ( float &parm : view.shaderParms ) {
		parm = 1.0f;
	}
	world->RenderScene( &view );
}
