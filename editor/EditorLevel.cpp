// SPDX-License-Identifier: GPL-3.0-or-later

#include "precompiled.h"

#include <algorithm>
#include <chrono>

#include "EditorLevel.h"
#include "EditorPicking.h"

idEditorLevel::idEditorLevel( idEditSession &session ) : session( session ) {
	session.History().AddListener( *this );
}

idEditorLevel::~idEditorLevel() {
	if ( IsOpen() ) {
		session.Documents().Release( path );
	}
	session.History().RemoveListener( *this );
}

editResult_t<void> idEditorLevel::Open( std::string_view newPath ) {
	const auto opened =
		session.Documents().OpenAs<idEditMap>( std::string( newPath ) );
	if ( !opened ) {
		return std::unexpected( opened.error() );
	}

	// ids are of a document, so nothing of the old one can stay
	if ( IsOpen() ) {
		session.Documents().Release( path );
	}
	map = *opened;
	path = newPath;
	session.Documents().Hold( path );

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

void idEditorLevel::Remake( idEditorSelection &selection ) {
	const auto start = std::chrono::steady_clock::now();

	const editorChanges_t changes = geometry.Update( map );
	scene.Update( *map, geometry, changes );
	selection.Follow( changes );
	ForgetFaces( selection );
	changed = false;
	revision++;

	followTime = std::chrono::duration<double, std::milli>(
		std::chrono::steady_clock::now() - start )
					 .count();
}

// A brush with another shape can have fewer sides
void idEditorLevel::ForgetFaces( idEditorSelection &selection ) const {
	std::vector<editorItem_t> gone;
	for ( const editorItem_t &item : selection.Items() ) {
		if ( item.IsFace() && !Face( item ) ) {
			gone.push_back( item );
		}
	}
	selection.Remove( gone );
}

void idEditorLevel::Follow( idEditorSelection &selection ) {
	if ( changed ) {
		Remake( selection );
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

idBounds idEditorLevel::Start() const {
	for ( int i = 0; i < map->NumEntities(); i++ ) {
		if ( map->ClassName( i ) == "info_player_start" ) {
			return idBounds( geometry.Entities()[i].origin );
		}
	}
	return idBounds( Bounds().GetCenter() );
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

/*
==============================================================================

    Picking

==============================================================================
*/

// of a selected item, in the world
static idBounds ItemBounds( const idEditorGeometry &geometry,
	const idEditorScene &scene, const editorItem_t &item ) {
	const int index = geometry.IndexOf( item.id );
	idBounds  world;
	world.Clear();

	if ( index == -1 ) {
		return world;
	}
	if ( item.IsPrimitive() ) {
		return geometry.Shape( { index, item.primitive } ).bounds;
	}
	if ( const editorLook_t *look = scene.Look( item.id ) ) {
		world.FromTransformedBounds( look->bounds, look->origin, look->axis );
	}
	return world;
}

std::optional<idEditorLevel::face_t> idEditorLevel::Face(
	const editorItem_t &item ) const {
	const int index = geometry.IndexOf( item.id );
	if ( !item.IsFace() || index == -1 ) {
		return std::nullopt;
	}
	const editorEntity_t &entity = geometry.Entities()[index];
	if ( item.primitive >= static_cast<int>( entity.shapes.size() ) ) {
		return std::nullopt;
	}
	const editorShape_t &shape = *entity.shapes[item.primitive];
	if ( item.side >= static_cast<int>( shape.surfaces.size() )
		|| shape.surfaces[item.side].vertexes.empty() ) {
		return std::nullopt;
	}
	return face_t{ entity, shape.surfaces[item.side], shape.isPatch };
}

idBounds idEditorLevel::Bounds( const idEditorSelection &selection ) const {
	idBounds all;
	all.Clear();
	for ( const editorItem_t &item : selection.Items() ) {
		if ( const auto face = Face( item ) ) {
			for ( size_t i = 0; i < face->surface.vertexes.size(); i++ ) {
				all.AddPoint( face->Point( static_cast<int>( i ) ) );
			}
			continue;
		}
		const idBounds bounds = ItemBounds( geometry, scene, item );
		if ( !bounds.IsCleared() ) {
			all.AddBounds( bounds );
		}
	}
	return all;
}

std::vector<editorHit_t> idEditorLevel::DrawnHits(
	const editorRay_t &ray ) const {
	return EditorPicking_Hits( geometry, ray, [&]( int material ) {
		return idEditorScene::IsDrawn( geometry.Material( material ) );
	} );
}

std::optional<float> idEditorLevel::Distance( const editorRay_t &ray ) const {
	return Surface( ray ).transform(
		[]( const surface_t &surface ) { return surface.distance; } );
}

// The normal of a patch is that of its first corner, the back of it counts too
std::optional<idEditorLevel::surface_t> idEditorLevel::Surface(
	const editorRay_t &ray ) const {
	const std::vector<editorHit_t> hits = DrawnHits( ray );
	if ( hits.empty() ) {
		return std::nullopt;
	}
	const editorHit_t &hit = hits.front();

	const auto  &surface = geometry.Shape( hit.place ).surfaces[hit.surface];
	const idVec3 normal =
		surface.vertexes[0].normal * geometry.Entities()[hit.place.entity].axis;
	return surface_t{ hit.distance,
		normal * ray.direction > 0.0f ? -normal : normal };
}

std::vector<editorItem_t> idEditorLevel::PickFaces(
	const editorRay_t &ray ) const {
	std::vector<editorItem_t> faces;
	const auto add = [&]( const std::vector<editorHit_t> &hits ) {
		for ( const editorHit_t &hit : hits ) {
			faces.push_back( { geometry.Entities()[hit.place.entity].id,
				hit.place.primitive, hit.surface } );
		}
	};

	add( DrawnHits( ray ) );
	add( EditorPicking_Hits( geometry, ray, [&]( int material ) {
		return !idEditorScene::IsDrawn( geometry.Material( material ) );
	} ) );
	return faces;
}

editorItem_t idEditorLevel::ItemAt( editorPlace_t place ) const {
	const int id = geometry.Entities()[place.entity].id;
	return place.entity == 0 ? editorItem_t{ id, place.primitive }
							 : editorItem_t{ id };
}

/*
================
idEditorLevel::PickSurfaces

What the engine draws, and the boxes of what it doesn't
================
*/
std::vector<editorItem_t> idEditorLevel::PickSurfaces(
	const sight_t &sight, const editorRay_t &ray ) const {
	struct hit_t {
		float        distance;
		editorItem_t item;
	};
	std::vector<hit_t> hits;

	for ( const editorHit_t &hit : DrawnHits( ray ) ) {
		hits.push_back( { hit.distance, ItemAt( hit.place ) } );
	}

	for ( const editorEntity_t &entity : geometry.Entities() ) {
		const editorLook_t *look = scene.Look( entity.id );
		if ( !look || !entity.shapes.empty() ) {
			continue;
		}

		const auto box =
			EditorPicking_HitBox( look->bounds, look->origin, look->axis, ray );
		if ( !box ) {
			continue;
		}
		// a box around the camera is not what somebody points at
		const std::optional<float> distance = look->isPoint
			? ( sight.hasMarks && *box > 0.0f ? box : std::nullopt )
			: scene.HitModel( entity.id, ray );
		if ( distance ) {
			hits.push_back( { *distance, { entity.id } } );
		}
	}
	std::ranges::stable_sort( hits, {}, &hit_t::distance );

	std::vector<editorItem_t> items;
	items.reserve( hits.size() );
	for ( const hit_t &hit : hits ) {
		items.push_back( hit.item );
	}
	return items;
}

/*
================
idEditorLevel::PickLines

What is drawn as lines is hit near one of them. If several are as near, the
smallest is the one that is hard to hit otherwise
================
*/
std::vector<editorItem_t> idEditorLevel::PickLines(
	const sight_t &sight, kitVec_t pixel ) const {
	constexpr float REACH = 6.0f; // pixels
	constexpr float SAME = 2.0f;

	struct hit_t {
		int          step;
		float        size;
		editorItem_t item;

		bool operator<( const hit_t &other ) const {
			return std::tie( step, size ) < std::tie( other.step, other.size );
		}
	};
	std::vector<hit_t> hits;
	const auto add = [&]( float distance, float size, editorItem_t item ) {
		if ( distance <= REACH ) {
			hits.push_back(
				{ static_cast<int>( distance / SAME ), size, item } );
		}
	};

	const std::span<const editorEntity_t> entities = geometry.Entities();
	for ( size_t i = 0; i < entities.size(); i++ ) {
		const editorEntity_t &entity = entities[i];
		const editorLook_t   *look = scene.Look( entity.id );

		// in the camera with surfaces there are only lines of what has none
		const bool hasLines =
			sight.isWire || ( look && look->isGhost && sight.hasMarks );
		for ( size_t j = 0; hasLines && j < entity.shapes.size(); j++ ) {
			const editorShape_t &shape = *entity.shapes[j];

			float nearest = idMath::INFINITY;
			for ( size_t k = 0; k < shape.edges.size(); k += 2 ) {
				const auto distance = EditorPicking_LineDistance( sight.camera,
					entity.ToWorld( shape.edges[k] ),
					entity.ToWorld( shape.edges[k + 1] ), pixel );
				nearest = std::min( nearest, distance.value_or( nearest ) );
			}
			add( nearest, shape.bounds.GetRadius(),
				ItemAt( { static_cast<int>( i ), static_cast<int>( j ) } ) );
		}

		if ( look && entity.shapes.empty() && sight.isWire ) {
			const auto rect = EditorPicking_RectOf(
				sight.camera, look->bounds, look->origin, look->axis );
			if ( rect ) {
				const float x = std::max(
					{ rect->x - pixel.x, pixel.x - rect->x - rect->w, 0.0f } );
				const float y = std::max(
					{ rect->y - pixel.y, pixel.y - rect->y - rect->h, 0.0f } );
				add( kitVec_t{ x, y }.Length(), look->bounds.GetRadius(),
					{ entity.id } );
			}
		}
	}
	std::ranges::stable_sort( hits, std::less<>() );

	std::vector<editorItem_t> items;
	items.reserve( hits.size() );
	for ( const hit_t &hit : hits ) {
		items.push_back( hit.item );
	}
	return items;
}

// an entity with many brushes is hit by many of them
static std::vector<editorItem_t> EachOnce( std::vector<editorItem_t> items ) {
	std::set<editorItem_t> known;
	std::erase_if( items, [&]( const editorItem_t &item ) {
		return !known.insert( item ).second;
	} );
	return items;
}

std::vector<editorItem_t> idEditorLevel::Pick(
	const sight_t &sight, kitVec_t pixel ) const {
	std::vector<editorItem_t> items = PickLines( sight, pixel );
	if ( !sight.isWire ) {
		// the lines of a trigger are behind what is in front of them
		std::vector<editorItem_t> surfaces =
			PickSurfaces( sight, sight.camera.RayAt( pixel ) );
		surfaces.append_range( items );
		items = std::move( surfaces );
	}
	return EachOnce( std::move( items ) );
}

std::vector<editorItem_t> idEditorLevel::PickInside(
	const sight_t &sight, const kitRect_t &rect ) const {
	std::vector<editorItem_t> items;

	const auto isInside = [&]( const idBounds &bounds, const idVec3 &origin,
							  const idMat3 &axis ) {
		const auto seen =
			EditorPicking_RectOf( sight.camera, bounds, origin, axis );
		return seen && seen->x >= rect.x && seen->y >= rect.y
			&& seen->x + seen->w <= rect.x + rect.w
			&& seen->y + seen->h <= rect.y + rect.h;
	};

	const std::span<const editorEntity_t> entities = geometry.Entities();
	for ( size_t i = 0; i < entities.size(); i++ ) {
		if ( i == 0 ) {
			for ( size_t j = 0; j < entities[0].shapes.size(); j++ ) {
				const idBounds &bounds = entities[0].shapes[j]->bounds;
				if ( !bounds.IsCleared()
					&& isInside( bounds, vec3_origin, mat3_identity ) ) {
					items.push_back( ItemAt( { 0, static_cast<int>( j ) } ) );
				}
			}
			continue;
		}

		const editorLook_t *look = scene.Look( entities[i].id );
		if ( look
			&& ( sight.isWire || sight.hasMarks
				|| !( look->isPoint || look->isGhost ) )
			&& isInside( look->bounds, look->origin, look->axis ) ) {
			items.push_back( { entities[i].id } );
		}
	}
	return items;
}
