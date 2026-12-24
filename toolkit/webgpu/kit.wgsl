// All of the interface with one pipeline: a rectangle for each quad, and what
// it looks like is worked out for each pixel. See KitDrawList.h.

struct view_t {
	size: vec2f,	// pixels
}

@group( 0 ) @binding( 0 ) var<uniform> view: view_t;
@group( 0 ) @binding( 1 ) var atlas: texture_2d<f32>;
@group( 0 ) @binding( 2 ) var smooth_: sampler;
@group( 1 ) @binding( 0 ) var image: texture_2d<f32>;

const BOX = 0u;
const SHADOW = 1u;
const GLYPH = 2u;
const IMAGE = 3u;

struct quad_t {
	@location( 0 ) rect: vec4f,		// left, top, width, height
	@location( 1 ) clip: vec4i,		// left, top, right, bottom
	@location( 2 ) source: vec4u,	// in the atlas
	@location( 3 ) fill: vec4f,
	@location( 4 ) line: vec4f,
	@location( 5 ) corner: vec4u,	// clockwise from the top left one
	@location( 6 ) style: vec4u,	// line width, shape, softness, cuts
}

struct varying_t {
	@builtin( position ) position: vec4f,
	@location( 0 ) @interpolate( flat ) rect: vec4f,
	@location( 1 ) @interpolate( flat ) clip: vec4i,
	@location( 2 ) @interpolate( flat ) source: vec4u,
	@location( 3 ) @interpolate( flat ) fill: vec4f,
	@location( 4 ) @interpolate( flat ) line: vec4f,
	@location( 5 ) @interpolate( flat ) corner: vec4u,
	@location( 6 ) @interpolate( flat ) style: vec4u,
}

@vertex
fn vertexMain( @builtin( vertex_index ) index: u32, quad: quad_t ) -> varying_t {
	// a strip of two triangles
	let corner = vec2f( f32( index & 1u ), f32( index >> 1u ) );
	let pixel = quad.rect.xy + quad.rect.zw * corner;
	let at = pixel / view.size * vec2f( 2.0, -2.0 ) + vec2f( -1.0, 1.0 );

	return varying_t( vec4f( at, 0.0, 1.0 ), quad.rect, quad.clip, quad.source,
		quad.fill, quad.line, quad.corner, quad.style );
}

// How far a point is outside of a box around 0, negative inside
fn distance_( point: vec2f, half: vec2f, corner: vec4u, cuts: u32 ) -> f32 {
	let right = point.x > 0.0;
	let below = point.y > 0.0;
	let index = select( select( 0u, 1u, right ), select( 3u, 2u, right ), below );
	let size = f32( corner[ index ] );

	let edge = abs( point ) - half;
	if ( ( cuts & ( 1u << index ) ) != 0u ) {
		// the line across the corner is another edge
		let across = ( edge.x + edge.y + size ) * 0.70710678;
		return max( max( edge.x, edge.y ), across );
	}
	let inner = edge + size;
	return min( max( inner.x, inner.y ), 0.0 ) + length( max( inner, vec2f() ) )
		- size;
}

// colors are multiplied by their alpha from here on
fn premultiply( color: vec4f, coverage: f32 ) -> vec4f {
	let alpha = color.a * coverage;
	return vec4f( color.rgb * alpha, alpha );
}

fn boxColor( quad: varying_t, point: vec2f ) -> vec4f {
	let outside = distance_( point, quad.rect.zw * 0.5, quad.corner,
		quad.style.w );
	let coverage = clamp( 0.5 - outside, 0.0, 1.0 );
	let lineWidth = f32( quad.style.x );
	let inside = select( 1.0, clamp( 0.5 - outside - lineWidth, 0.0, 1.0 ),
		lineWidth > 0.0 );

	return mix( premultiply( quad.line, coverage ),
		premultiply( quad.fill, coverage ), inside );
}

fn shadowColor( quad: varying_t, point: vec2f ) -> vec4f {
	let softness = f32( quad.style.z );
	let outside = distance_( point, quad.rect.zw * 0.5 - softness, quad.corner,
		0u );
	let shade = 1.0 - smoothstep( -softness, softness, outside );

	return premultiply( quad.fill, shade * shade );
}

// Light letters on dark get thinner than dark ones on light when they are
// mixed as they are, so they get a bit more
fn glyphColor( quad: varying_t, pixel: vec2f ) -> vec4f {
	let texel = vec2u( pixel - quad.rect.xy ) + quad.source.xy;
	let coverage = textureLoad( atlas, texel, 0 ).r;
	let luminance = dot( quad.fill.rgb, vec3f( 0.3, 0.59, 0.11 ) );

	return premultiply( quad.fill,
		pow( coverage, mix( 0.95, 0.75, luminance ) ) );
}

fn imageColor( quad: varying_t, point: vec2f, pixel: vec2f ) -> vec4f {
	let outside = distance_( point, quad.rect.zw * 0.5, quad.corner, 0u );
	let at = ( pixel - quad.rect.xy ) / quad.rect.zw;
	let color = textureSampleLevel( image, smooth_, at, 0.0 );

	return color * clamp( 0.5 - outside, 0.0, 1.0 );
}

@fragment
fn fragmentMain( quad: varying_t ) -> @location( 0 ) vec4f {
	let pixel = quad.position.xy;
	let at = vec2i( pixel );
	if ( any( at < quad.clip.xy ) || any( at >= quad.clip.zw ) ) {
		discard;
	}
	let point = pixel - quad.rect.xy - quad.rect.zw * 0.5;

	switch quad.style.y {
		case SHADOW: { return shadowColor( quad, point ); }
		case GLYPH: { return glyphColor( quad, pixel ); }
		case IMAGE: { return imageColor( quad, point, pixel ); }
		default: { return boxColor( quad, point ); }
	}
}
