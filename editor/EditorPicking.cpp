// SPDX-License-Identifier: GPL-3.0-or-later

#include "precompiled.h"

#include <algorithm>

#include "EditorPicking.h"

static std::optional<float> HitBounds(
	const idBounds &bounds, const editorRay_t &ray ) {
	float enter = 0.0f;
	float leave = idMath::INFINITY;

	for ( int i = 0; i < 3; i++ ) {
		if ( idMath::Fabs( ray.direction[i] ) < 1e-9f ) {
			if ( ray.start[i] < bounds[0][i] || ray.start[i] > bounds[1][i] ) {
				return std::nullopt;
			}
			continue;
		}
		const float a = ( bounds[0][i] - ray.start[i] ) / ray.direction[i];
		const float b = ( bounds[1][i] - ray.start[i] ) / ray.direction[i];
		enter = std::max( enter, std::min( a, b ) );
		leave = std::min( leave, std::max( a, b ) );
	}
	return enter <= leave ? std::optional( enter ) : std::nullopt;
}

// Möller and Trumbore
static std::optional<float> HitTriangle( const idVec3 &a, const idVec3 &b,
	const idVec3 &c, const editorRay_t &ray ) {
	const idVec3 ab = b - a;
	const idVec3 ac = c - a;
	const idVec3 across = ray.direction.Cross( ac );
	const float  volume = ab * across;
	if ( idMath::Fabs( volume ) < 1e-9f ) {
		return std::nullopt;
	}

	const idVec3 toStart = ray.start - a;
	const float  u = ( toStart * across ) / volume;
	const idVec3 around = toStart.Cross( ab );
	const float  v = ( ray.direction * around ) / volume;
	if ( u < 0.0f || v < 0.0f || u + v > 1.0f ) {
		return std::nullopt;
	}

	const float distance = ( ac * around ) / volume;
	return distance >= 0.0f ? std::optional( distance ) : std::nullopt;
}

static editorRay_t ToLocal(
	const editorRay_t &ray, const idVec3 &origin, const idMat3 &axis ) {
	const idMat3 back = axis.Transpose();
	return { ( ray.start - origin ) * back, ray.direction * back };
}

std::optional<float> EditorPicking_HitBox( const idBounds &bounds,
	const idVec3 &origin, const idMat3 &axis, const editorRay_t &ray ) {
	return HitBounds( bounds, ToLocal( ray, origin, axis ) );
}

/*
================
HitShape

The nearest surface. A brush is hit only from outside, as the game draws it
================
*/
static std::optional<editorHit_t> HitShape( const editorShape_t &shape,
	const editorRay_t &ray, const editorCanHit_t &canHit ) {
	std::optional<editorHit_t> nearest;

	for ( size_t i = 0; i < shape.surfaces.size(); i++ ) {
		const editorSurface_t &surface = shape.surfaces[i];
		if ( surface.indexes.empty()
			|| ( !shape.isPatch
				&& surface.vertexes[0].normal * ray.direction >= 0.0f )
			|| !canHit( surface.material ) ) {
			continue;
		}

		for ( size_t j = 0; j < surface.indexes.size(); j += 3 ) {
			const auto distance =
				HitTriangle( surface.vertexes[surface.indexes[j]].xyz,
					surface.vertexes[surface.indexes[j + 1]].xyz,
					surface.vertexes[surface.indexes[j + 2]].xyz, ray );
			if ( distance && ( !nearest || *distance < nearest->distance ) ) {
				nearest = { .surface = static_cast<int>( i ),
					.distance = *distance };
			}
		}
	}
	return nearest;
}

std::vector<editorHit_t> EditorPicking_Hits( const idEditorGeometry &geometry,
	const editorRay_t &ray, const editorCanHit_t &canHit ) {
	std::vector<editorHit_t> hits;

	const std::span<const editorEntity_t> entities = geometry.Entities();
	for ( size_t i = 0; i < entities.size(); i++ ) {
		const editorEntity_t &entity = entities[i];
		if ( entity.shapes.empty() ) {
			continue;
		}
		const editorRay_t local = ToLocal( ray, entity.origin, entity.axis );

		for ( size_t j = 0; j < entity.shapes.size(); j++ ) {
			const editorShape_t &shape = *entity.shapes[j];
			if ( shape.bounds.IsCleared()
				|| !HitBounds( shape.bounds, local ) ) {
				continue;
			}
			if ( auto hit = HitShape( shape, local, canHit ) ) {
				hit->place = { static_cast<int>( i ), static_cast<int>( j ) };
				hits.push_back( *hit );
			}
		}
	}

	std::ranges::sort( hits, {}, &editorHit_t::distance );
	return hits;
}

/*
==============================================================================

    In pixels

==============================================================================
*/

std::optional<float> EditorPicking_LineDistance( const idEditorCamera &camera,
	const idVec3 &from, const idVec3 &to, kitVec_t pixel ) {
	std::optional<kitVec_t> start = camera.Project( from );
	std::optional<kitVec_t> end = camera.Project( to );
	if ( !start && !end ) {
		return std::nullopt;
	}

	// a little in front of the camera, where the line leaves it
	if ( !start || !end ) {
		const idVec3 forward = camera.Axis()[0];
		const idVec3 inside = start ? from : to;
		const idVec3 outside = start ? to : from;
		const float  depthInside = forward * ( inside - camera.Origin() );
		const float  depthOutside = forward * ( outside - camera.Origin() );
		const float  part = ( depthInside - idEditorCamera::NEAR_PLANE )
			/ ( depthInside - depthOutside );
		const auto cut =
			camera.Project( inside + ( outside - inside ) * part * 0.999f );
		if ( !cut ) {
			return std::nullopt;
		}
		( start ? end : start ) = cut;
	}

	const kitVec_t along = *end - *start;
	const kitVec_t offset = pixel - *start;
	const float    lengthSqr = along.x * along.x + along.y * along.y;
	const float    part = lengthSqr > 0.0f
		   ? std::clamp( ( offset.x * along.x + offset.y * along.y ) / lengthSqr,
				 0.0f, 1.0f )
		   : 0.0f;
	return ( offset - along * part ).Length();
}

std::optional<kitRect_t> EditorPicking_RectOf( const idEditorCamera &camera,
	const idBounds &bounds, const idVec3 &origin, const idMat3 &axis ) {
	kitVec_t low = { idMath::INFINITY, idMath::INFINITY };
	kitVec_t high = { -idMath::INFINITY, -idMath::INFINITY };

	for ( int i = 0; i < 8; i++ ) {
		const idVec3 corner( bounds[i & 1].x, bounds[( i >> 1 ) & 1].y,
			bounds[( i >> 2 ) & 1].z );
		const auto   pixel = camera.Project( corner * axis + origin );
		if ( !pixel ) {
			return std::nullopt;
		}
		low = { std::min( low.x, pixel->x ), std::min( low.y, pixel->y ) };
		high = { std::max( high.x, pixel->x ), std::max( high.y, pixel->y ) };
	}
	return kitRect_t{ low.x, low.y, high.x - low.x, high.y - low.y };
}
