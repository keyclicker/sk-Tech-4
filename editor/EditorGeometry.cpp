// SPDX-License-Identifier: GPL-3.0-or-later

#include "precompiled.h"

#include <numeric>

#include "../edit/EditShape.h"
#include "EditorGeometry.h"

/*
==============================================================================

    Shapes

==============================================================================
*/

int idEditorGeometry::MaterialNumber( const std::string &name ) {
	const auto [known, isNew] =
		materialNumbers.try_emplace( name, NumMaterials() );
	if ( isNew ) {
		materials.push_back( name );
	}
	return known->second;
}

// One of two opposite directions. The points of two sides differ by a rounding,
// so what is next to nothing doesn't count
static bool GoesUp( const idVec3 &direction ) {
	for ( int i = 0; i < 3; i++ ) {
		if ( idMath::Fabs( direction[i] ) > ON_EPSILON ) {
			return direction[i] > 0.0f;
		}
	}
	return false;
}

/*
================
idEditorGeometry::AddBrush
================
*/
void idEditorGeometry::AddBrush(
	editorShape_t &shape, const editBrush_t &brush, const idVec3 &origin ) {
	const std::vector<idFixedWinding> windings =
		EditBrush_SharpWindings( brush );

	for ( size_t i = 0; i < windings.size(); i++ ) {
		const idFixedWinding &winding = windings[i];
		const editSide_t     &side = brush.sides[i];
		const int             numPoints = winding.GetNumPoints();

		editorSurface_t &surface = shape.surfaces.emplace_back();
		surface.material = MaterialNumber( side.material );

		// textures are laid out in the world, wherever the entity is
		idVec3 axis[2];
		idMapBrushSide::ComputeAxisBase(
			side.plane.Normal(), axis[0], axis[1] );
		idVec3 vectors[2];
		for ( int j = 0; j < 2; j++ ) {
			vectors[j] =
				axis[0] * side.texture[j][0] + axis[1] * side.texture[j][1];
		}

		for ( int j = 0; j < numPoints; j++ ) {
			const idVec3 point = winding[j].ToVec3();
			const idVec3 world = point + origin;

			surface.vertexes.push_back( { point, side.plane.Normal(),
				idVec2( vectors[0] * world + side.texture[0][2],
					vectors[1] * world + side.texture[1][2] ) } );
			shape.bounds.AddPoint( point );

			// two sides share an edge and see it in opposite directions
			const idVec3 next = winding[( j + 1 ) % numPoints].ToVec3();
			if ( GoesUp( next - point ) ) {
				shape.edges.insert( shape.edges.end(), { point, next } );
			}
		}
		for ( int j = 2; j < numPoints; j++ ) {
			surface.indexes.insert( surface.indexes.end(), { 0, j - 1, j } );
		}
	}
}

/*
================
idEditorGeometry::AddPatch

With as many subdivisions as the compiler makes
================
*/
void idEditorGeometry::AddPatch(
	editorShape_t &shape, const editPatch_t &patch ) {
	idSurface_Patch mesh( patch.width, patch.height );
	mesh.SetSize( patch.width, patch.height );

	for ( int row = 0; row < patch.height; row++ ) {
		for ( int column = 0; column < patch.width; column++ ) {
			const editPoint_t &point =
				patch.points[column * patch.height + row];
			idDrawVert &vertex = mesh[row * patch.width + column];

			vertex.Clear();
			vertex.xyz = point.xyz;
			vertex.st = point.st;
		}
	}

	if ( patch.horzSubdivisions || patch.vertSubdivisions ) {
		mesh.SubdivideExplicit(
			patch.horzSubdivisions, patch.vertSubdivisions, true );
	} else {
		mesh.Subdivide( DEFAULT_CURVE_MAX_ERROR, DEFAULT_CURVE_MAX_ERROR,
			DEFAULT_CURVE_MAX_LENGTH, true );
	}

	editorSurface_t &surface = shape.surfaces.emplace_back();
	surface.material = MaterialNumber( patch.material );
	for ( int i = 0; i < mesh.GetNumVertices(); i++ ) {
		const idDrawVert &vertex = mesh[i];
		surface.vertexes.push_back( { vertex.xyz, vertex.normal, vertex.st } );
		shape.bounds.AddPoint( vertex.xyz );
	}
	surface.indexes.assign(
		mesh.GetIndexes(), mesh.GetIndexes() + mesh.GetNumIndexes() );

	// the lines of the control points are what a designer knows it by
	const auto point = [&]( int column, int row ) {
		return patch.points[column * patch.height + row].xyz;
	};
	for ( int row = 0; row < patch.height; row++ ) {
		for ( int column = 0; column < patch.width; column++ ) {
			if ( column + 1 < patch.width ) {
				shape.edges.insert( shape.edges.end(),
					{ point( column, row ), point( column + 1, row ) } );
			}
			if ( row + 1 < patch.height ) {
				shape.edges.insert( shape.edges.end(),
					{ point( column, row ), point( column, row + 1 ) } );
			}
		}
	}
}

/*
================
idEditorGeometry::MakeShape
================
*/
editorShapePtr_t idEditorGeometry::MakeShape(
	const idEditMap &map, int entity, int primitive, size_t hash ) {
	auto shape = std::make_shared<editorShape_t>();
	shape->hash = hash;
	shape->isPatch = map.IsPatch( entity, primitive );
	shape->bounds.Clear();

	// what is damaged has no surface, map.check tells of it
	if ( shape->isPatch ) {
		const auto patch = map.Patch( entity, primitive );
		if ( patch && EditPatch_Check( *patch ).empty() ) {
			AddPatch( *shape, *patch );
		}
	} else if ( const auto brush = map.Brush( entity, primitive ) ) {
		AddBrush( *shape, *brush, map.Origin( entity ) );
	}
	return shape;
}

/*
==============================================================================

    Entities

==============================================================================
*/

idBounds editorEntity_t::Bounds() const {
	idBounds all;
	all.Clear();

	for ( const editorShapePtr_t &shape : shapes ) {
		if ( !shape->bounds.IsCleared() ) {
			idBounds world;
			world.FromTransformedBounds( shape->bounds, origin, axis );
			all.AddBounds( world );
		}
	}
	return all;
}

static idVec3 ToVec3( const editVector_t &vector ) {
	return idVec3( static_cast<float>( vector[0] ),
		static_cast<float>( vector[1] ), static_cast<float>( vector[2] ) );
}

/*
================
idEditorGeometry::Read

Shapes of the old entity are taken over where the text is the same
================
*/
editorEntity_t idEditorGeometry::Read(
	const idEditMap &map, int entity, const editorEntity_t *old ) {
	editorEntity_t read;
	read.id = map.IdOf( entity );

	const idEditTransform toWorld = map.ToWorld( entity );
	read.origin = ToVec3( toWorld.Offset() );
	for ( int i = 0; i < 3; i++ ) {
		editVector_t unit = {};
		unit[i] = 1.0;
		read.axis[i] = ToVec3( toWorld.Direction( unit ) );
	}

	const int numPrimitives = map.NumPrimitives( entity );
	read.shapes.reserve( numPrimitives );

	// Another origin changes texture coordinates, and the points of patches,
	// which the file has in the world
	const size_t seed = numPrimitives
		? std::hash<std::string_view>()( map.Value( entity, "origin" ) )
		: 0;

	std::unordered_map<size_t, const editorShapePtr_t *> known;
	const auto findOld = [&]( int primitive, size_t hash ) {
		if ( !old ) {
			return editorShapePtr_t();
		}

		// nearly always it is where it was
		const auto &shapes = old->shapes;
		if ( primitive < static_cast<int>( shapes.size() )
			&& shapes[primitive]->hash == hash ) {
			return shapes[primitive];
		}
		if ( known.empty() ) {
			for ( const editorShapePtr_t &shape : shapes ) {
				known.emplace( shape->hash, &shape );
			}
		}
		const auto found = known.find( hash );
		return found != known.end() ? *found->second : editorShapePtr_t();
	};

	for ( int i = 0; i < numPrimitives; i++ ) {
		const size_t hash =
			std::hash<std::string_view>()( map.PrimitiveText( entity, i ) )
			^ seed;
		editorShapePtr_t shape = findOld( i, hash );
		read.shapes.push_back(
			shape ? std::move( shape ) : MakeShape( map, entity, i, hash ) );
	}
	return read;
}

/*
================
FindNumbers

Where the shapes of an entity are now. Those whose text is there once before
and after show the way. What is between two of them was changed, unless there
are fewer than before: then nobody knows which
================
*/
static std::vector<int> FindNumbers(
	const std::vector<editorShapePtr_t> &before,
	const std::vector<editorShapePtr_t> &after ) {
	struct place_t {
		int  number;
		bool isOnly;
	};
	const auto read = []( const std::vector<editorShapePtr_t> &shapes ) {
		std::unordered_map<size_t, place_t> places;
		for ( int i = 0; i < static_cast<int>( shapes.size() ); i++ ) {
			const auto [place, isNew] =
				places.try_emplace( shapes[i]->hash, i, true );
			place->second.isOnly &= isNew;
		}
		return places;
	};
	const auto from = read( before );
	const auto to = read( after );

	std::vector<int> numbers( before.size(), -1 );
	int              nextOld = 0;
	int              nextNew = 0;
	const auto       fillGap = [&]( int oldEnd, int newEnd ) {
        if ( newEnd - nextNew >= oldEnd - nextOld ) {
            std::iota(
                numbers.begin() + nextOld, numbers.begin() + oldEnd, nextNew );
        }
	};

	for ( int i = 0; i < static_cast<int>( before.size() ); i++ ) {
		const auto found = to.find( before[i]->hash );
		if ( found == to.end() || !found->second.isOnly
			|| !from.at( before[i]->hash ).isOnly
			|| found->second.number < nextNew ) {
			continue;
		}
		fillGap( i, found->second.number );
		numbers[i] = found->second.number;
		nextOld = i + 1;
		nextNew = found->second.number + 1;
	}
	fillGap(
		static_cast<int>( before.size() ), static_cast<int>( after.size() ) );
	return numbers;
}

/*
================
idEditorGeometry::Update
================
*/
editorChanges_t idEditorGeometry::Update( const idEditMap *map ) {
	const std::vector<editorEntity_t>  before = std::move( entities );
	const std::unordered_map<int, int> oldIndexes = std::move( indexes );
	const int                          num = map ? map->NumEntities() : 0;

	editorChanges_t changes;
	entities.clear();
	entities.reserve( num );
	indexes.clear();

	for ( int i = 0; i < num; i++ ) {
		const int    id = map->IdOf( i );
		const size_t hash =
			std::hash<std::string_view>()( map->EntityText( i ) );

		const auto            found = oldIndexes.find( id );
		const editorEntity_t *old =
			found != oldIndexes.end() ? &before[found->second] : nullptr;

		if ( old && old->hash == hash ) {
			entities.push_back( *old );
		} else {
			entities.push_back( Read( *map, i, old ) );
			entities.back().hash = hash;
			changes.changed.push_back( id );

			const auto &shapes = entities.back().shapes;
			if ( old && old->shapes.size() != shapes.size() ) {
				changes.renumbered.push_back(
					{ id, FindNumbers( old->shapes, shapes ) } );
			}
		}
		indexes.emplace( id, i );
	}

	for ( const editorEntity_t &old : before ) {
		if ( !indexes.contains( old.id ) ) {
			changes.removed.push_back( old.id );
		}
	}
	return changes;
}

int idEditorGeometry::IndexOf( int id ) const {
	const auto found = indexes.find( id );
	return found != indexes.end() ? found->second : -1;
}
