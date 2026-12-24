// SPDX-License-Identifier: GPL-3.0-or-later

#include "precompiled.h"

#include <chrono>

#include "EditorLevel.h"

idEditorLevel::idEditorLevel( idEditSession &session ) : session( session ) {
	session.History().AddListener( *this );
}

idEditorLevel::~idEditorLevel() {
	session.History().RemoveListener( *this );
}

editResult_t<void> idEditorLevel::Open( std::string_view newPath ) {
	const auto opened =
		session.Documents().OpenAs<idEditMap>( std::string( newPath ) );
	if ( !opened ) {
		return std::unexpected( opened.error() );
	}

	// ids are of a document, so nothing of the old one can stay
	map = *opened;
	path = newPath;
	geometry = {};
	const editorChanges_t everything = geometry.Update( map );
	scene.Clear( Bounds() );
	scene.Update( *map, geometry, everything );
	changed = false;
	revision++;
	return {};
}

void idEditorLevel::DocumentChanged(
	const idEditDocument &document, const editHunks_t & ) {
	changed |= &document == map;
}

void idEditorLevel::Remake() {
	const auto start = std::chrono::steady_clock::now();

	scene.Update( *map, geometry, geometry.Update( map ) );
	changed = false;
	revision++;

	followTime = std::chrono::duration<double, std::milli>(
		std::chrono::steady_clock::now() - start )
					 .count();
}

void idEditorLevel::Follow() {
	if ( changed ) {
		Remake();
	}
}

/*
================
idEditorLevel::Bounds
================
*/
idBounds idEditorLevel::Bounds() const {
	idBounds all;
	all.Clear();
	for ( const editorEntity_t &entity : geometry.Entities() ) {
		const idBounds bounds = entity.Bounds();
		if ( !bounds.IsCleared() ) {
			all.AddBounds( bounds );
		} else if ( entity.id != geometry.Entities()[0].id ) {
			all.AddPoint( entity.origin );
		}
	}
	return all.IsCleared() ? idBounds( vec3_origin ).Expand( 256.0f ) : all;
}

void idEditorLevel::Enter( idEditorCamera &camera ) const {
	constexpr float EYES = 68.0f; // above the feet

	for ( int i = 0; i < map->NumEntities(); i++ ) {
		if ( map->ClassName( i ) == "info_player_start" ) {
			float angle = 0.0f;
			sscanf(
				std::string( map->Value( i, "angle" ) ).c_str(), "%f", &angle );
			camera.SetOrigin(
				geometry.Entities()[i].origin + idVec3( 0, 0, EYES ) );
			camera.SetAngles( idAngles( 0.0f, angle, 0.0f ) );
			return;
		}
	}
	camera.SetAngles( idAngles( 30.0f, 45.0f, 0.0f ) );
	camera.Frame( Bounds() );
}
