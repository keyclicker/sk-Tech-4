// Rows of a matrix. The same dot products as in the shaders that renderer/arb/
// writes, or passes that test depth for equality fail.
fn transform( v: vec4f, rows: array<vec4f, 4> ) -> vec4f {
	return vec4f( dot( v, rows[0] ), dot( v, rows[1] ), dot( v, rows[2] ),
		dot( v, rows[3] ) );
}

// texture matrices only have rows for s and t
fn transformCoord( coord: vec4f, rows: array<vec4f, 2> ) -> vec2f {
	return vec2f( dot( coord, rows[0] ), dot( coord, rows[1] ) );
}

// From the clip space of OpenGL. The scene is drawn upside down.
fn clipPosition( p: vec4f ) -> vec4f {
	return vec4f( p.x, -p.y, ( p.z + p.w ) * 0.5, p.w );
}
