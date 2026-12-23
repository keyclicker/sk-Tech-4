// Plays the demo in the page, in a real browser: picks the data, walks, looks
// around, saves, loses the graphics device, comes back in a second visit and
// loads the save.
//
//   npm install --prefix tests/web
//   SKTECH4_DATA=<folder with demo/demo00.pk4> \
//       node tests/web/page_test.mjs <www folder>
//
// SKTECH4_CHROMIUM names a browser to use instead of Playwright's own.
// Skipped without the data, Playwright or a graphics card for WebGPU.

import { existsSync } from "node:fs";
import { join } from "node:path";

import { serve } from "../../web/serve.mjs";

const SKIPPED = 77;
const TIMEOUT = 60_000;
const MAP = "game/demo_mars_city1";

// Chromium has WebGPU off without a window, and on Linux
const WEBGPU = [
	"--enable-unsafe-webgpu", "--enable-features=Vulkan",
	"--use-angle=vulkan", "--ignore-gpu-blocklist",
];

const www = process.argv[ 2 ];
const data = process.env.SKTECH4_DATA;

function skip( why ) {
	console.log( `${ why }, skipped` );
	process.exit( SKIPPED );
}

if ( !data ) {
	skip( "SKTECH4_DATA is not set" );
}

const { chromium } = await import( "playwright-core" )
	.catch( () => skip( "no playwright-core in tests/web" ) );

const executablePath =
	process.env.SKTECH4_CHROMIUM ?? chromium.executablePath();

if ( !existsSync( executablePath ) ) {
	skip( "no browser" );
}

// the page's console, which is the engine's

const log = [];
let read = 0;			// lines before it have been looked at

// The next line that matches, new or not looked at yet
async function line( pattern ) {
	const end = Date.now() + TIMEOUT;

	while ( Date.now() < end ) {
		for ( ; read < log.length; read++ ) {
			const match = log[ read ].match( pattern );
			if ( match ) {
				read++;
				return match;
			}
		}
		await new Promise( ( resolve ) => setTimeout( resolve, 20 ) );
	}
	throw new Error( `no ${ pattern } in the log` );
}

function check( condition, what ) {
	if ( !condition ) {
		throw new Error( `not true: ${ what }` );
	}
	console.log( `ok: ${ what }` );
}

const server = await serve( www, 0 );
const browser = await chromium.launch( {
	executablePath,
	args: [ "--mute-audio", ...WEBGPU ],
} );
const page = await browser.newPage();

page.on( "console", ( message ) => log.push( ...message.text().split( "\n" ) ) );
page.on( "pageerror", ( error ) => log.push( `page error: ${ error.stack }` ) );
page.on( "dialog", ( dialog ) => dialog.accept() );

const state = ( name ) =>
	page.waitForSelector( `body[data-state="${ name }"]`, { timeout: TIMEOUT } );

async function visit( ...args ) {
	const address = new URL( `http://localhost:${ server.address().port }/` );

	address.searchParams.set( "args",
		[ "+set com_allowConsole 1", ...args ].join( " " ) );
	await page.goto( address.href );
}

// through the keyboard and the engine's console
async function command( text ) {
	await page.keyboard.press( "Backquote" );
	await page.waitForTimeout( 300 );
	await page.keyboard.type( text );
	await page.keyboard.press( "Enter" );
	await page.keyboard.press( "Backquote" );
	await page.waitForTimeout( 300 );
}

async function viewPosition() {
	await command( "getviewpos" );

	const match = await line( /^\((\S+) (\S+) \S+\) (\S+)$/ );
	const [ x, y, yaw ] = match.slice( 1 ).map( Number );
	return { x, y, yaw };
}

// How much there is to see: the mean brightness, of 255, and the number of
// different colors
async function picture() {
	const png = ( await page.screenshot() ).toString( "base64" );

	return page.evaluate( async ( png ) => {
		const image = new Image();
		image.src = `data:image/png;base64,${ png }`;
		await image.decode();

		const context = new OffscreenCanvas( image.width, image.height )
			.getContext( "2d" );
		context.drawImage( image, 0, 0 );
		const { data } = context.getImageData( 0, 0, image.width, image.height );

		const colors = new Set();
		let sum = 0;
		for ( let i = 0; i < data.length; i += 4 ) {
			sum += data[ i ] + data[ i + 1 ] + data[ i + 2 ];
			colors.add( data[ i ] << 16 | data[ i + 1 ] << 8 | data[ i + 2 ] );
		}
		return { brightness: sum / data.length * 4 / 3, colors: colors.size };
	}, png );
}

async function checkPicture( what ) {
	const { brightness, colors } = await picture();

	console.log( `${ what }: brightness ${ brightness.toFixed( 1 ) }, ` +
		`${ colors } colors` );
	check( brightness > 2 && colors > 1000, `${ what } is drawn` );
}

const distance = ( a, b ) => Math.hypot( a.x - b.x, a.y - b.y );

async function play() {
	// the first visit: no data, so the page asks
	await visit( `+devmap ${ MAP }` );
	await state( "empty" ).catch( () => state( "unsupported" )
		.then( () => skip( "no WebGPU" ) ) );
	await page.setInputFiles( "#files-input", join( data, "demo/demo00.pk4" ) );
	await state( "ready" );

	await page.click( "#play" );
	await line( /1969 entities spawned/ );
	const [ , loadTime ] = await line( /(\d+) msec to load game/ );
	console.log( `map loaded in ${ loadTime } ms` );

	await page.waitForFunction( () => document.pointerLockElement );

	// out of the intro, which holds the player
	await page.waitForTimeout( 3000 );
	await page.keyboard.press( "Escape" );
	await page.waitForTimeout( 1000 );
	const start = await viewPosition();

	await page.keyboard.down( "w" );
	await page.waitForTimeout( 1000 );
	await page.keyboard.up( "w" );
	await page.waitForTimeout( 300 );
	const walked = await viewPosition();
	check( distance( start, walked ) > 50, "W walks" );

	await page.mouse.move( 300, 300 );
	await page.mouse.move( 500, 300, { steps: 10 } );
	const turned = await viewPosition();
	check( Math.abs( turned.yaw - walked.yaw ) > 5, "the mouse turns" );

	await checkPicture( "the map" );

	await command( "savegame smoke" );
	await line( /Saved smoke/ );

	await command( "loseDevice" );
	await line( /device was lost/ );
	await line( /WebGPU, / );
	await page.waitForTimeout( 3000 );
	await checkPicture( "the map on a new device" );

	// what Esc does: the browser takes the mouse, the menu opens
	await page.evaluate( () => document.exitPointerLock() );
	await page.waitForSelector( "#stage.mouse-free" );
	await page.click( "#capture" );
	await page.waitForSelector( "#stage:not( .mouse-free )" );
	check( true, "the mouse comes and goes" );

	// the second visit: the data and the save are still there
	await visit( "+loadgame smoke" );
	await state( "ready" );
	await page.click( "#play" );
	await line( /Game Map Init SaveGame/ );
	await line( /msec to load game/ );
	const loaded = await viewPosition();
	check( distance( loaded, turned ) < 5, "the save has the player's place" );
	await checkPicture( "the loaded map" );

	await command( "quit" );
	await state( "ended" );
	check( !log.some( ( text ) => text.startsWith( "page error" ) ),
		"no errors in the page" );
	check( !log.some( ( text ) =>
		/WebGPU, 1 of|WebGPU can't use|GPUValidationError/.test( text ) ),
		"no errors of WebGPU" );
}

let failed = false;
try {
	await play();
} catch ( error ) {
	console.log( log.slice( -200 ).join( "\n" ) );
	console.log( `FAILED: ${ error.message }` );
	failed = true;
}

await browser.close();
server.close();
process.exit( failed ? 1 : 0 );
