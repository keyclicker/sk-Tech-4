// SPDX-License-Identifier: GPL-3.0-or-later
//
// Lines as wide as they say in pixels, with soft edges, and triangles of one
// color. The target is upside down, and so is everything here.

struct view_t {
	rows: mat4x4f, // from the world into clip space, z as in OpenGL
	size: vec2f,   // pixels
	closer: f32,   // for lines that lie on what they outline
	fade: f32,
}

@group( 0 ) @binding( 0 ) var<uniform> view: view_t;

struct line_t {
	@location( 0 ) start: vec3f,
	@location( 1 ) color: vec4f,
	@location( 2 ) end: vec3f,
	@location( 3 ) width: f32,
}

struct between_t {
	@builtin( position ) position: vec4f,
	@location( 0 ) @interpolate( flat ) color: vec4f,
	@location( 1 ) @interpolate( linear ) across: f32,
	@location( 2 ) @interpolate( flat ) halfWidth: f32,
}

fn toClip( point: vec3f ) -> vec4f {
	return vec4f( point, 1.0 ) * view.rows;
}

// In the target y goes up from the first row, z from 0 to 1
fn toTarget( clip: vec4f ) -> vec4f {
	let z = ( clip.z + clip.w ) * 0.5;
	return vec4f( clip.x, -clip.y, z - view.closer * clip.w, clip.w );
}

const NEAR = 1.0; // nearer than the near plane of the engine

@vertex
fn lineVertex( line: line_t, @builtin( vertex_index ) index: u32 )
	-> between_t {
	var start = toClip( line.start );
	var end = toClip( line.end );

	// what is behind the eye has no place on the screen
	if ( start.w < NEAR && end.w < NEAR ) {
		return between_t( vec4f( 0.0, 0.0, 2.0, 1.0 ), vec4f( 0.0 ), 0.0, 0.0 );
	}
	if ( start.w < NEAR ) {
		start = mix( start, end, ( NEAR - start.w ) / ( end.w - start.w ) );
	} else if ( end.w < NEAR ) {
		end = mix( end, start, ( NEAR - end.w ) / ( start.w - end.w ) );
	}

	let toPixels = view.size * 0.5;
	let first = start.xy / start.w * toPixels;
	let last = end.xy / end.w * toPixels;
	var along = last - first;
	let pixelsLong = length( along );
	along = select(
		vec2f( 1.0, 0.0 ), along / pixelsLong, pixelsLong > 0.001 );
	let side = vec2f( -along.y, along.x );

	// one pixel more on every side, where it fades
	let halfWidth = line.width * 0.5;
	let reach = halfWidth + 1.0;
	let isEnd = ( index & 1u ) == 1u;
	let across = select( -reach, reach, ( index & 2u ) != 0u );

	var clip = select( start, end, isEnd );
	let pixels = select( first, last, isEnd ) + side * across
		+ along * select( -halfWidth, halfWidth, isEnd );
	clip = vec4f( pixels / toPixels * clip.w, clip.z, clip.w );

	return between_t( toTarget( clip ),
		vec4f( line.color.rgb, line.color.a * view.fade ), across, halfWidth );
}

@fragment
fn lineFragment( in: between_t ) -> @location( 0 ) vec4f {
	let cover = clamp( in.halfWidth + 0.5 - abs( in.across ), 0.0, 1.0 );
	return vec4f( in.color.rgb, in.color.a * cover );
}

struct corner_t {
	@builtin( position ) position: vec4f,
	@location( 0 ) color: vec4f,
}

@vertex
fn solidVertex( @location( 0 ) point: vec3f, @location( 1 ) color: vec4f )
	-> corner_t {
	return corner_t( toTarget( toClip( point ) ),
		vec4f( color.rgb, color.a * view.fade ) );
}

@fragment
fn solidFragment( in: corner_t ) -> @location( 0 ) vec4f {
	return in.color;
}
