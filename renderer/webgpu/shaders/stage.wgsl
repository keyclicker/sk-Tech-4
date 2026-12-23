// A material stage without programs, after common.wgsl and one of the
// stage2d.wgsl and stagecube.wgsl

struct Stage {
	mvp: array<vec4f, 4>,
	textureMatrix: array<vec4f, 2>,

	// ( vertex color * modulate + add ) * color
	modulate: vec4f,
	add: vec4f,
	color: vec4f,

	screen: f32,				// 1 for texture coordinates from the screen
}

@group(0) @binding(0)
var<uniform> stage: Stage;

struct Varyings {
	@invariant @builtin(position) position: vec4f,
	@location(0) color: vec4f,
	@location(1) coord: vec4f,
}

@vertex
fn vertexMain( @location(0) position: vec4f, @location(3) color: vec4f,
	@location(8) texCoord: vec4f ) -> Varyings {
	let clip = transform( position, stage.mvp );
	let screen = vec4f( clip.xy, 0.0, clip.w );
	let coord = select( texCoord, screen, stage.screen != 0.0 );
	let st = transformCoord( coord, stage.textureMatrix );

	var output: Varyings;
	output.position = clipPosition( clip );
	output.color = ( color * stage.modulate + stage.add ) * stage.color;
	output.coord = vec4f( st, coord.zw );
	return output;
}

@fragment
fn fragmentMain( input: Varyings ) -> @location(0) vec4f {
	return sampleImage( input.coord ) * input.color;
}
