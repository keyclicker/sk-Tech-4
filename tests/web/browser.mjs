// What the tests in a browser share

import { existsSync } from "node:fs";

const SKIPPED = 77;

// Chromium has WebGPU off without a window, and on Linux
const WEBGPU = [
	"--enable-unsafe-webgpu", "--enable-features=Vulkan",
	"--use-angle=vulkan", "--ignore-gpu-blocklist",
];

export function skip( why ) {
	console.log( `${ why }, skipped` );
	process.exit( SKIPPED );
}

export function check( condition, what ) {
	if ( !condition ) {
		throw new Error( `not true: ${ what }` );
	}
	console.log( `ok: ${ what }` );
}

// SKTECH4_CHROMIUM names a browser to use instead of Playwright's own
export async function launch( ...args ) {
	const { chromium } = await import( "playwright-core" )
		.catch( () => skip( "no playwright-core in tests/web" ) );

	const executablePath =
		process.env.SKTECH4_CHROMIUM ?? chromium.executablePath();

	if ( !existsSync( executablePath ) ) {
		skip( "no browser" );
	}
	return chromium.launch( {
		executablePath,
		args: [ "--mute-audio", ...WEBGPU, ...args ],
	} );
}
