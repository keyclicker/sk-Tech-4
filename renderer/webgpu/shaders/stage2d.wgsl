// The image of stage.wgsl, after common.wgsl

@group(1) @binding(0) var image: texture_2d<f32>;
@group(1) @binding(1) var imageSampler: sampler;

fn sampleImage( coord: vec4f ) -> vec4f {
	return textureSample( image, imageSampler, coord.xy / coord.w );
}
