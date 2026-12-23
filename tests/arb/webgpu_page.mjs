// SPDX-License-Identifier: GPL-3.0-or-later
//
// The part of the WebGPU test that runs in the browser. Playwright sends
// each function on its own, so what they share lives on globalThis, put
// there by openDevice.
//
// Layouts are built from the reflection alone, by the convention in
// ArbTranslator.h, never with layout: 'auto'. So this checks both.

export async function openDevice() {
	const TARGET_SIZE = 4;
	const COLOR_FORMAT = 'rgba32float';
	const DEPTH_FORMAT = 'depth32float';

	const adapter = await navigator.gpu?.requestAdapter();

	if ( !adapter ) {
		throw new Error( 'no WebGPU adapter' );
	}

	const device = await adapter.requestDevice();

	const TEXTURE_LAYOUTS = {
		'1D': '2d',
		'2D': '2d',
		'3D': '3d',
		CUBE: 'cube',
		RECT: '2d',
	};

	// Warnings count as errors: the WGSL must not rely on leniency.
	async function createModule( shader ) {
		const module = device.createShaderModule( { code: shader.wgsl } );
		const { messages } = await module.getCompilationInfo();

		if ( messages.length ) {
			throw new Error( messages.map( ( message ) =>
				`${message.type}: ${message.message} `
					+ `(${message.lineNum}:${message.linePos})`,
			).join( '\n' ) + `\n${shader.wgsl}` );
		}

		return module;
	}

	function createLayouts( vertex, fragment ) {
		const parameterEntries = [];
		const textureEntries = [];

		const addParameters = ( shader, binding, visibility ) => {
			if ( shader?.parameters.length ) {
				parameterEntries.push(
					{ binding, visibility, buffer: { type: 'uniform' } } );
			}
		};

		addParameters( vertex, 0, GPUShaderStage.VERTEX );
		addParameters( fragment, 1, GPUShaderStage.FRAGMENT );

		for ( const { unit, target } of fragment?.textures ?? [] ) {
			textureEntries.push( {
				binding: 2 * unit,
				visibility: GPUShaderStage.FRAGMENT,
				texture: { viewDimension: TEXTURE_LAYOUTS[target] },
			}, {
				binding: 2 * unit + 1,
				visibility: GPUShaderStage.FRAGMENT,
				sampler: {},
			} );
		}

		return [ parameterEntries, textureEntries ].map( ( entries ) =>
			device.createBindGroupLayout( { entries } ) );
	}

	function usedSlots( mask ) {
		return Array.from( { length: 16 }, ( _, slot ) => slot )
			.filter( ( slot ) => mask & ( 1 << slot ) );
	}

	async function createPipeline( { vertex, fragment }, format ) {
		const layouts = createLayouts( vertex, fragment );
		const slots = usedSlots( vertex.attributes );

		const pipeline = await device.createRenderPipelineAsync( {
			layout: device.createPipelineLayout(
				{ bindGroupLayouts: layouts } ),
			vertex: {
				module: await createModule( vertex ),
				buffers: slots.length ? [ {
					arrayStride: 16 * slots.length,
					attributes: slots.map( ( slot, i ) => ( {
						shaderLocation: slot,
						offset: 16 * i,
						format: 'float32x4',
					} ) ),
				} ] : [],
			},
			fragment: fragment && {
				module: await createModule( fragment ),
				targets: [ { format } ],
			},
			depthStencil: {
				format: DEPTH_FORMAT,
				depthWriteEnabled: true,
				depthCompare: 'always',
			},
		} );

		return { pipeline, layouts };
	}

	function createBuffer( data, usage ) {
		const buffer = device.createBuffer( {
			size: data.byteLength,
			usage: usage | GPUBufferUsage.COPY_DST,
		} );

		device.queue.writeBuffer( buffer, 0, data );
		return buffer;
	}

	function createTexture( { size, texels, mips }, target ) {
		const levels = mips ?? [ texels ];
		const texture = device.createTexture( {
			size,
			mipLevelCount: levels.length,
			dimension: target === '3D' ? '3d' : '2d',
			format: 'rgba8unorm',
			usage: GPUTextureUsage.TEXTURE_BINDING | GPUTextureUsage.COPY_DST,
		} );

		levels.forEach( ( level, mipLevel ) => {
			const width = Math.max( 1, size[0] >> mipLevel );
			const height = Math.max( 1, size[1] >> mipLevel );
			const data = new Uint8Array(
				level.flat().map( ( value ) => value * 255 ) );

			device.queue.writeTexture( { texture, mipLevel }, data,
				{ bytesPerRow: 4 * width, rowsPerImage: height },
				[ width, height, size[2] ] );
		} );

		return texture.createView(
			{ dimension: TEXTURE_LAYOUTS[target] } );
	}

	globalThis.gpu = {
		device, createPipeline, createBuffer, createTexture, usedSlots,
		TARGET_SIZE, COLOR_FORMAT, DEPTH_FORMAT,
	};

	const { vendor, architecture, description } = adapter.info;
	return `adapter: ${[ vendor, architecture, description ].join( ' ' )}`;
}

/*
Make a pipeline and throw if anything is wrong. A lone vertex program gets
one without a fragment stage, as for stencil shadows. A lone fragment
program gets a vertex shader written by hand for its varyings.
*/
export async function validate( { vertex, fragment } ) {
	if ( !vertex ) {
		const fields = globalThis.gpu.usedSlots( fragment.varyings )
			.map( ( i ) => `@location(${i}) v${i}: vec4f,` ).join( '\n' );

		vertex = {
			wgsl: `struct Output {
					@builtin(position) position: vec4f,
					${fields}
				}

				@vertex
				fn main() -> Output {
					return Output();
				}`,
			attributes: 0,
			parameters: [],
		};
	}

	await globalThis.gpu.createPipeline( { vertex, fragment },
		'rgba8unorm' );
}

// Cover the target with a triangle and read a pixel back.
export async function drawCase( test ) {
	const {
		device, createPipeline, createBuffer, createTexture, usedSlots,
		TARGET_SIZE, COLOR_FORMAT, DEPTH_FORMAT,
	} = globalThis.gpu;
	const { vertex, fragment, attributes, textures, depth, pixel } = test;

	device.pushErrorScope( 'validation' );

	const { pipeline, layouts } = await createPipeline( test, COLOR_FORMAT );

	// parameter blocks and textures
	const parameterEntries = [ vertex, fragment ]
		.map( ( { block }, binding ) => ( { block, binding } ) )
		.filter( ( { block } ) => block.length )
		.map( ( { block, binding } ) => ( {
			binding,
			resource: { buffer: createBuffer( new Float32Array( block ),
				GPUBufferUsage.UNIFORM ) },
		} ) );
	const textureEntries = fragment.textures.flatMap(
		( { unit, target } ) => [
			{
				binding: 2 * unit,
				resource: createTexture( textures[unit], target ),
			},
			{ binding: 2 * unit + 1, resource: device.createSampler() },
		] );

	// one triangle over everything, the other attributes constant
	const corners = [ [ -1, -1 ], [ 3, -1 ], [ -1, 3 ] ];
	const vertices = corners.flatMap( ( [ x, y ] ) =>
		usedSlots( vertex.attributes ).flatMap( ( slot ) => slot === 0
			? [ x, y, depth, 1 ]
			: attributes[slot] ) );

	// targets
	const [ colorTarget, depthTarget ] = [ COLOR_FORMAT, DEPTH_FORMAT ].map(
		( format ) => device.createTexture( {
			size: [ TARGET_SIZE, TARGET_SIZE ],
			format,
			usage: GPUTextureUsage.RENDER_ATTACHMENT
				| GPUTextureUsage.COPY_SRC,
		} ) );

	// draw
	const encoder = device.createCommandEncoder();
	const pass = encoder.beginRenderPass( {
		colorAttachments: [ {
			view: colorTarget.createView(),
			clearValue: [ 9, 9, 9, 9 ],
			loadOp: 'clear',
			storeOp: 'store',
		} ],
		depthStencilAttachment: {
			view: depthTarget.createView(),
			depthClearValue: 1,
			depthLoadOp: 'clear',
			depthStoreOp: 'store',
		},
	} );

	pass.setPipeline( pipeline );
	[ parameterEntries, textureEntries ].forEach( ( entries, group ) =>
		pass.setBindGroup( group, device.createBindGroup(
			{ layout: layouts[group], entries } ) ) );

	if ( vertices.length ) {
		pass.setVertexBuffer( 0, createBuffer( new Float32Array( vertices ),
			GPUBufferUsage.VERTEX ) );
	}

	pass.draw( 3 );
	pass.end();

	// read back
	const BYTES_PER_ROW = 256;
	const readbacks = [ colorTarget, depthTarget ].map( ( texture ) => {
		const buffer = device.createBuffer( {
			size: BYTES_PER_ROW * TARGET_SIZE,
			usage: GPUBufferUsage.MAP_READ | GPUBufferUsage.COPY_DST,
		} );

		encoder.copyTextureToBuffer( { texture },
			{ buffer, bytesPerRow: BYTES_PER_ROW },
			[ TARGET_SIZE, TARGET_SIZE ] );
		return buffer;
	} );

	device.queue.submit( [ encoder.finish() ] );

	const error = await device.popErrorScope();

	if ( error ) {
		throw new Error( error.message );
	}

	const [ x, y ] = pixel;
	const [ color, depths ] = await Promise.all( readbacks.map(
		async ( buffer, i ) => {
			const texelSize = i === 0 ? 16 : 4;

			await buffer.mapAsync( GPUMapMode.READ );
			return [ ...new Float32Array( buffer.getMappedRange(),
				y * BYTES_PER_ROW + x * texelSize, texelSize / 4 ) ];
		} ) );

	return { color, depth: depths[0] };
}
