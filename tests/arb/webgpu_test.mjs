// SPDX-License-Identifier: GPL-3.0-or-later
//
// Compiles translated programs with a real WebGPU, draws with them and
// compares what they compute with cases.mjs. See CMakeLists.txt for the
// environment.
//
//	node webgpu_test.mjs path/to/arb2wgsl

import { spawnSync } from 'node:child_process';
import { mkdtempSync, readdirSync, readFileSync, rmSync, writeFileSync }
	from 'node:fs';
import { createRequire } from 'node:module';
import { tmpdir } from 'node:os';
import { join } from 'node:path';

import { CASES } from './cases.mjs';
import { drawCase, openDevice, validate } from './webgpu_page.mjs';

const SKIPPED = 77;
const TOLERANCE = 1e-3;

const [ , , ARB2WGSL ] = process.argv;
const CHROMIUM = process.env.ARB_TEST_CHROMIUM;
const SOFTWARE = process.env.ARB_TEST_SOFTWARE;
const GLPROGS = process.env.ARB_TEST_GLPROGS;

const CHROMIUM_FLAGS = [
	'--enable-unsafe-webgpu',
	...( SOFTWARE ? [ '--use-webgpu-adapter=swiftshader' ] : [
		'--enable-features=Vulkan',
		'--use-angle=vulkan',
		'--ignore-gpu-blocklist',
	] ),
];

const VERTEX_ONLY = '!!ARBvp1.0 MOV result.position, vertex.position; END';

const IDENTITY = {
	'state.matrix.mvp.row[0]': [ 1, 0, 0, 0 ],
	'state.matrix.mvp.row[1]': [ 0, 1, 0, 0 ],
	'state.matrix.mvp.row[2]': [ 0, 0, 1, 0 ],
	'state.matrix.mvp.row[3]': [ 0, 0, 0, 1 ],
	'render target size': [ 4, 4, 0, 0 ],
};

function skip( reason ) {
	console.log( `skipped: ${reason}` );
	process.exit( SKIPPED );
}

// NODE_PATH works for require only.
function loadPlaywright() {
	try {
		return createRequire( import.meta.url )( 'playwright-core' );
	} catch {
		return skip( 'the playwright-core package is not found' );
	}
}

function translate( ...args ) {
	const { status, stdout, stderr } = spawnSync( ARB2WGSL, args,
		{ encoding: 'utf8' } );

	if ( status !== 0 ) {
		throw new Error( stderr.trim() || `arb2wgsl exited with ${status}` );
	}

	return JSON.parse( stdout );
}

function programText( program, header ) {
	return typeof program === 'string'
		? `${header}\n${program}\nEND\n`
		: program.text;
}

function translateCase( test, directory ) {
	const vertexFile = join( directory, 'test.vp' );
	const fragmentFile = join( directory, 'test.fp' );

	writeFileSync( vertexFile,
		programText( test.vertex ?? { text: VERTEX_ONLY }, '!!ARBvp1.0' ) );
	writeFileSync( fragmentFile,
		programText( test.fragment, '!!ARBfp1.0' ) );

	const pair = translate( ...( test.flags ?? [] ),
		'pair', vertexFile, fragmentFile );
	const values = { ...IDENTITY, ...test.parameters };

	// fill the parameter blocks the way a backend does
	for ( const shader of [ pair.vertex, pair.fragment ] ) {
		shader.block = shader.parameters.flatMap( ( { name, value } ) => {
			const data = value ?? values[name];

			if ( !data ) {
				throw new Error( `the case has no value for ${name}` );
			}

			return data;
		} );
	}

	return pair;
}

function matches( actual, expected ) {
	if ( expected === null || expected === undefined ) {
		return true;
	}

	if ( typeof expected === 'function' ) {
		return expected( actual );
	}

	return Math.abs( actual - expected )
		<= TOLERANCE * Math.max( 1, Math.abs( expected ) );
}

async function testCase( page, test, directory ) {
	const shaders = translateCase( test, directory );
	const { color, depth } = await page.evaluate( drawCase, {
		...shaders,
		attributes: test.attributes ?? {},
		textures: test.textures ?? {},
		depth: test.depth ?? 0,
		pixel: test.pixel ?? [ 0, 0 ],
	} );

	if ( !color.every( ( value, i ) => matches( value, test.expect[i] ) ) ) {
		throw new Error( `got ${color}, expected ${test.expect}` );
	}

	if ( !matches( depth, test.expectDepth ) ) {
		throw new Error( `got depth ${depth}, expected ${test.expectDepth}` );
	}
}

async function testGameProgram( page, file ) {
	const text = readFileSync( file, 'latin1' );
	const hasVertex = text.includes( '!!ARBvp1.0' );
	const hasFragment = text.includes( '!!ARBfp1.0' );

	const mode = hasVertex && hasFragment
		? [ 'pair', file, file ]
		: [ hasVertex ? 'vertex' : 'fragment', file ];

	await page.evaluate( validate, translate( ...mode ) );
}

async function main() {
	if ( !CHROMIUM ) {
		skip( 'ARB_TEST_CHROMIUM is not set' );
	}

	const { chromium } = loadPlaywright();
	const browser = await chromium.launch( {
		executablePath: CHROMIUM,
		args: CHROMIUM_FLAGS,
	} );
	const directory = mkdtempSync( join( tmpdir(), 'arb-wgsl-' ) );

	const results = { passed: 0, failed: 0 };
	const run = async ( name, test ) => {
		try {
			await test();
			results.passed++;
		} catch ( error ) {
			results.failed++;
			console.log( `FAILED ${name}\n\t${error.message}` );
		}
	};

	try {
		const page = await browser.newPage();

		// WebGPU needs a secure origin, any will do
		await page.route( '**/*', ( route ) => route.fulfill(
			{ contentType: 'text/html', body: '' } ) );
		await page.goto( 'https://arb.test/' );
		console.log( await page.evaluate( openDevice ) );

		for ( const test of CASES ) {
			await run( test.name, () => testCase( page, test, directory ) );
		}

		console.log( `cases: ${results.passed} passed, `
			+ `${results.failed} failed` );

		if ( GLPROGS ) {
			const files = readdirSync( GLPROGS )
				.filter( ( name ) => /\.(vfp|vp|fp|txt)$/i.test( name ) );
			const before = results.passed;

			for ( const name of files ) {
				await run( name, () => testGameProgram( page,
					join( GLPROGS, name ) ) );
			}

			console.log( `game programs: ${results.passed - before} of `
				+ `${files.length} make a pipeline` );
		}
	} finally {
		await browser.close();
		rmSync( directory, { recursive: true } );
	}

	process.exitCode = results.failed ? 1 : 0;
}

await main();
