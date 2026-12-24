// SPDX-License-Identifier: GPL-3.0-or-later

#include "precompiled.h"

#include "EditorScene.h"

constexpr float CUBE_SIZE = 512.0f;

// of a view, so that a light can be in one and not in the other
enum : int {
	VIEW_LEVEL = 1,
	VIEW_EVEN = 2
};

/*
==============================================================================

    Lights that show everything

    One without a direction, so that nothing is black, and one like the sun,
    so that a corner can be told from a wall. They stay where they are: what
    a light has found out about each surface would be lost if it moved.

==============================================================================
*/

static const idMaterial *FindLightMaterial( const char *name, bool isAmbient ) {
	const std::string text = std::string( "material " ) + name + " {\n"
		+ ( isAmbient ? "\tambientLight\n" : "" )
		+ "\tnoShadows\n\tlightFalloffImage _noFalloff\n"
		  "\t{\n\t\tforceHighQuality\n\t\tmap _white\n\t\tcolored\n\t}\n}\n";

	idDecl *decl =
		declManager->CreateNewDecl( DECL_MATERIAL, name, "materials/_editor" );
	decl->SetText( text.c_str() );
	decl->Invalidate();
	return declManager->FindMaterial( name );
}

void idEditorScene::AddEvenLights() {
	const auto add = [&]( const char *name, bool isAmbient, float strength ) {
		renderLight_t light = {};
		light.axis = mat3_identity;
		light.pointLight = true;
		light.noShadows = true;
		light.lightRadius = idVec3( 1.0f, 1.0f, 1.0f ) * MAX_WORLD_SIZE;
		light.shader = FindLightMaterial( name, isAmbient );
		light.allowLightInViewID = VIEW_EVEN;
		light.shaderParms[SHADERPARM_RED] = strength;
		light.shaderParms[SHADERPARM_GREEN] = strength;
		light.shaderParms[SHADERPARM_BLUE] = strength;
		light.shaderParms[SHADERPARM_ALPHA] = 1.0f;

		if ( !isAmbient ) {
			light.parallel = true;
			light.noSpecular = true;
			light.lightCenter = idVec3( 0.45f, 0.3f, 1.0f );
		}
		world->AddLightDef( &light );
	};
	add( "_editor/even", true, 0.8f );
	add( "_editor/sun", false, 0.7f );
}

/*
==============================================================================

    Brushes and patches

==============================================================================
*/

bool idEditorScene::IsDrawn( const std::string &material ) {
	const idMaterial *found = declManager->FindMaterial( material.c_str() );
	return found && found->IsDrawn();
}

/*
================
idEditorScene::MakeModel

One surface for each material. Null if there is nothing to draw
================
*/
idEditorScene::model_t idEditorScene::MakeModel( const char *name,
	std::span<const editorShapePtr_t>                        shapes,
	const idEditorGeometry                                  &geometry ) {
	std::map<int, std::vector<const editorSurface_t *>> byMaterial;
	for ( const editorShapePtr_t &shape : shapes ) {
		for ( const editorSurface_t &surface : shape->surfaces ) {
			if ( !surface.indexes.empty() ) {
				byMaterial[surface.material].push_back( &surface );
			}
		}
	}
	std::erase_if( byMaterial, [&]( const auto &entry ) {
		return !IsDrawn( geometry.Material( entry.first ) );
	} );
	if ( byMaterial.empty() ) {
		return nullptr;
	}

	model_t model( renderModelManager->AllocModel() );
	model->InitEmpty( name );

	for ( const auto &[material, surfaces] : byMaterial ) {
		size_t numVertexes = 0;
		size_t numIndexes = 0;
		for ( const editorSurface_t *surface : surfaces ) {
			numVertexes += surface->vertexes.size();
			numIndexes += surface->indexes.size();
		}

		srfTriangles_t *triangles = model->AllocSurfaceTriangles(
			static_cast<int>( numVertexes ), static_cast<int>( numIndexes ) );
		for ( const editorSurface_t *surface : surfaces ) {
			const int first = triangles->numVerts;
			for ( const editorVertex_t &vertex : surface->vertexes ) {
				idDrawVert &drawn = triangles->verts[triangles->numVerts++];
				drawn.Clear();
				drawn.xyz = vertex.xyz;
				drawn.normal = vertex.normal;
				drawn.st = vertex.st;
			}
			for ( const int index : surface->indexes ) {
				triangles->indexes[triangles->numIndexes++] = first + index;
			}
		}

		model->AddSurface( { .id = model->NumSurfaces(),
			.shader = declManager->FindMaterial(
				geometry.Material( material ).c_str() ),
			.geometry = triangles } );
	}
	model->FinishSurfaces();
	return model;
}

/*
================
idEditorScene::UpdateWorld

A cube with the same shapes as before stays
================
*/
void idEditorScene::UpdateWorld(
	const idEditorGeometry &geometry, const editorEntity_t &entity ) {
	std::map<cubeKey_t, std::vector<editorShapePtr_t>> wanted;

	for ( const editorShapePtr_t &shape : entity.shapes ) {
		if ( shape->bounds.IsCleared() ) {
			continue;
		}
		const idVec3 center = shape->bounds.GetCenter();
		cubeKey_t    key;
		for ( int i = 0; i < 3; i++ ) {
			key[i] = idMath::FtoiFast( idMath::Floor( center[i] / CUBE_SIZE ) );
		}
		wanted[key].push_back( shape );
	}

	std::erase_if( cubes, [&]( const auto &entry ) {
		const auto &[key, cube] = entry;
		if ( wanted.contains( key ) ) {
			return false;
		}
		if ( cube.handle != -1 ) {
			world->FreeEntityDef( cube.handle );
		}
		return true;
	} );

	for ( auto &[key, shapes] : wanted ) {
		cube_t &cube = cubes[key];
		if ( cube.shapes == shapes ) {
			continue;
		}
		if ( cube.handle != -1 ) {
			world->FreeEntityDef( cube.handle );
			cube.handle = -1;
		}
		cube.shapes = std::move( shapes );
		cube.model = MakeModel( "_editor_world", cube.shapes, geometry );
		numCubesMade++;

		if ( cube.model ) {
			renderEntity_t drawn = {};
			drawn.hModel = cube.model.get();
			drawn.bounds = cube.model->Bounds();
			drawn.axis = mat3_identity;
			for ( int i = 0; i < 4; i++ ) {
				drawn.shaderParms[i] = 1.0f;
			}
			cube.handle = world->AddEntityDef( &drawn );
		}
	}
}

/*
==============================================================================

    Entities

==============================================================================
*/

// from 0 to 1
static kitColor_t ToColor( const idVec3 &color ) {
	const auto part = [&]( int i ) {
		return static_cast<uint8_t>(
			idMath::ClampFloat( 0.0f, 1.0f, color[i] ) * 255.0f + 0.5f );
	};
	return { part( 0 ), part( 1 ), part( 2 ), 255 };
}

/*
================
idEditorScene::Pose

Somebody with a skeleton has to stand somehow. The renderer keeps nothing of
it, so all of a class are one model
================
*/
idRenderModel *idEditorScene::Pose( const idDict &args, idRenderModel *model ) {
	const std::string className = args.GetString( "classname" );
	model_t          &pose = posed[className + "\n" + model->Name()];
	if ( pose ) {
		return pose.get();
	}

	for ( const char *name :
		{ args.GetString( "anim" ), "idle", "stand", "af_pose", "ik_pose" } ) {
		if ( name[0] ) {
			pose.reset( gameEdit->ANIM_CreateMeshForAnim(
				model, className.c_str(), name, 0, false ) );
		}
		if ( pose ) {
			return pose.get();
		}
	}
	return nullptr;
}

// the pose that it was made in
static std::vector<idJointMat> DefaultJoints( const idRenderModel &model ) {
	const int               num = model.NumJoints();
	const idMD5Joint       *skeleton = model.GetJoints();
	std::vector<idJointMat> joints( num );

	SIMDProcessor->ConvertJointQuatsToJointMats(
		joints.data(), model.GetDefaultPose(), num );
	for ( int i = 1; i < num; i++ ) {
		joints[i] *= joints[skeleton[i].parent - skeleton];
	}
	return joints;
}

void idEditorScene::ShowModel(
	const idDict &args, renderEntity_t &entity, shown_t &into ) {
	if ( entity.hModel->NumJoints() > 0 ) {
		if ( idRenderModel *pose = Pose( args, entity.hModel ) ) {
			entity.hModel = pose;
		} else {
			into.joints = DefaultJoints( *entity.hModel );
			entity.joints = into.joints.data();
			entity.numJoints = static_cast<int>( into.joints.size() );
		}
	}
	entity.bounds = entity.hModel->Bounds( &entity );
	into.entity = world->AddEntityDef( &entity );

	into.look.bounds = entity.bounds;
	into.look.origin = entity.origin;
	into.look.axis = entity.axis;
	into.look.isPoint = false;
}

void idEditorScene::ShowLight( const idDict &args, shown_t &into ) {
	renderLight_t light;
	gameEdit->ParseSpawnArgsToRenderLight( &args, &light );

	into.look.isLight = true;
	into.look.origin = light.origin;
	into.look.axis = light.axis;
	into.look.lightRadius = light.lightRadius;
	into.look.lightTarget = light.target;
	into.look.lightRight = light.right;
	into.look.lightUp = light.up;

	into.look.color = ToColor( idVec3( light.shaderParms[SHADERPARM_RED],
		light.shaderParms[SHADERPARM_GREEN],
		light.shaderParms[SHADERPARM_BLUE] ) );

	// as the level begins
	if ( !args.GetBool( "start_off" ) ) {
		light.suppressLightInViewID = VIEW_EVEN;
		into.light = world->AddLightDef( &light );
	}
}

/*
================
idEditorScene::ShowEntity
================
*/
void idEditorScene::ShowEntity( const idEditMap &map,
	const idEditorGeometry &geometry, int index, shown_t &into ) {
	const editorEntity_t &entity = geometry.Entities()[index];

	idDict args;
	for ( const auto &[key, value] : map.Keys( index ) ) {
		args.Set( key.c_str(), value.c_str() );
	}
	if ( const idDict *inherited = gameEdit->FindEntityDefDict(
			 args.GetString( "classname" ), false ) ) {
		args.SetDefaults( inherited );
	}

	// until something better is known
	editorLook_t &look = into.look;
	look.origin = entity.origin;
	look.axis = entity.axis;
	look.isPoint = true;
	look.color = ToColor( args.GetVector( "editor_color", "0.6 0.6 0.6" ) );
	const idVec3 mins = args.GetVector( "editor_mins", "-8 -8 -8" );
	const idVec3 maxs = args.GetVector( "editor_maxs", "8 8 8" );
	look.bounds = mins.x < maxs.x ? idBounds( mins, maxs )
								  : idBounds( vec3_origin ).Expand( 8.0f );

	const bool hasBrushes = !entity.shapes.empty();
	if ( hasBrushes ) {
		args.Delete( "model" ); // it is the name of them
		into.model = MakeModel( "_editor_entity", entity.shapes, geometry );
	}

	renderEntity_t drawn;
	gameEdit->ParseSpawnArgsToRenderEntity( &args, &drawn );
	if ( hasBrushes ) {
		drawn.hModel = into.model.get();
		drawn.axis = entity.axis; // "angle" is where a door goes
		look.bounds.Clear();
		for ( const editorShapePtr_t &shape : entity.shapes ) {
			look.bounds.AddBounds( shape->bounds );
		}
		look.isPoint = false;
		look.isGhost = !into.model;
	}
	if ( drawn.hModel ) {
		ShowModel( args, drawn, into );
	}
	if ( idStr::Icmp( args.GetString( "spawnclass" ), "idLight" ) == 0 ) {
		ShowLight( args, into );
	}
}

void idEditorScene::Hide( shown_t &gone ) {
	if ( gone.entity != -1 ) {
		world->FreeEntityDef( gone.entity );
	}
	if ( gone.light != -1 ) {
		world->FreeLightDef( gone.light );
	}
	gone = {};
}

/*
==============================================================================

    idEditorScene

==============================================================================
*/

void idEditorScene::Clear( const idBounds &bounds ) {
	constexpr float MAX_AREAS = 4096.0f;

	// a light looks at every entity of an area that it touches
	const idVec3 size = bounds[1] - bounds[0];
	float        areaSize = CUBE_SIZE;
	while ( size.x * size.y * size.z
		> MAX_AREAS * areaSize * areaSize * areaSize ) {
		areaSize *= 2.0f;
	}

	// a mirror would draw everything once more, without a wall in its way
	cvarSystem->SetCVarBool( "r_usePortals", false );
	cvarSystem->SetCVarBool( "r_skipSubviews", true );

	// the world goes first, it has pointers to the models
	world.reset( renderSystem->AllocRenderWorld() );
	world->InitGrid( bounds, areaSize );
	AddEvenLights();

	cubes.clear();
	shown.clear();
	posed.clear();
	problems.clear();
}

void idEditorScene::Update( const idEditMap &map,
	const idEditorGeometry &geometry, const editorChanges_t &changes ) {
	for ( const int id : changes.removed ) {
		if ( const auto gone = shown.find( id ); gone != shown.end() ) {
			Hide( gone->second );
			shown.erase( gone );
		}
	}

	for ( const int id : changes.changed ) {
		const int index = geometry.IndexOf( id );
		if ( index == 0 ) {
			UpdateWorld( geometry, geometry.Entities()[0] );
			continue;
		}

		shown_t &entity = shown[id];
		Hide( entity );
		try {
			ShowEntity( map, geometry, index, entity );
		} catch ( const idException &error ) {
			problems.push_back( map.Address( index ) + ": " + error.error );
		}
	}
}

const editorLook_t *idEditorScene::Look( int id ) const {
	const auto found = shown.find( id );
	return found != shown.end() ? &found->second.look : nullptr;
}

std::optional<float> idEditorScene::HitModel(
	int id, const editorRay_t &ray ) const {
	const auto found = shown.find( id );
	if ( found == shown.end() || found->second.entity == -1 ) {
		return std::nullopt;
	}

	const float  length = MAX_WORLD_SIZE;
	modelTrace_t trace;
	if ( !world->ModelTrace( trace, found->second.entity, ray.start,
			 ray.At( length ), 0.0f ) ) {
		return std::nullopt;
	}
	return trace.fraction * length;
}

void idEditorScene::Render( const idEditorCamera &camera,
	editorLighting_t lighting, int milliseconds ) const {
	renderView_t view = {};
	view.viewID = lighting == editorLighting_t::LEVEL ? VIEW_LEVEL : VIEW_EVEN;
	view.width = SCREEN_WIDTH;
	view.height = SCREEN_HEIGHT;
	view.fov_x = camera.FovX();
	view.fov_y = camera.FovY();
	view.vieworg = camera.Origin();
	view.viewaxis = camera.Axis();
	view.time = milliseconds;
	for ( int i = 0; i < 4; i++ ) {
		view.shaderParms[i] = 1.0f;
	}
	world->RenderScene( &view );
}
