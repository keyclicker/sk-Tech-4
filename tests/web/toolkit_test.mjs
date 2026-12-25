// Uses the gallery of the toolkit in a real browser: with the mouse, the
// keyboard and the clipboard that a person has.
//
//   npm install --prefix tests/web
//   node tests/web/toolkit_test.mjs <toolkit-www folder> [folder for pictures]
//
// Skipped without Playwright or a graphics card for WebGPU, see browser.mjs.

import { serve } from "../../web/serve.mjs";
import { check, launch, skip } from "./browser.mjs";
import { Robot } from "./robot.mjs";

const SCALE = 1.25;

const [ www, pictures ] = process.argv.slice( 2 );

const server = await serve( www, 0 );

// a real scale, the canvas doesn't hear of the one that Playwright emulates
const browser = await launch(
	`--force-device-scale-factor=${ SCALE }`, "--window-size=1280,800" );
const context = await browser.newContext( {
	viewport: null,
	permissions: [ "clipboard-read", "clipboard-write" ],
} );
const page = await context.newPage();

const problems = [];
page.on( "pageerror", ( error ) => problems.push( error.stack ) );
page.on( "console", ( message ) => {
	if ( [ "error", "warning" ].includes( message.type() ) ) {
		problems.push( message.text() );
	}
} );

/*
 * The interface as the toolkit tells it
 */

const robot = new Robot( page, () =>
	window.gallery.UTF8ToString( window.gallery._Gallery_Tree() ),
	{ scale: SCALE, pictures } );

const frames = () => page.evaluate( () =>
	window.gallery._Gallery_NumFrames() );

async function use() {
	await page.goto( `http://localhost:${ server.address().port }/` );
	await page.waitForFunction( () => window.gallery
		|| !document.getElementById( "problem" ).hidden );
	if ( !await page.evaluate( () => !!window.gallery ) ) {
		skip( "no WebGPU" );
	}
	await page.waitForFunction( () =>
		window.gallery._Gallery_NumFrames() > 0 );
	await robot.settle();
	await robot.takePicture( "web-dark" );

	const pixels = () => page.evaluate( () =>
		Math.round( innerWidth * devicePixelRatio ) );
	const width = ( await robot.tree() ).rect[ 2 ];
	check( width === await pixels(),
		"a pixel of the canvas is one of the screen" );

	// the mouse
	await robot.click( "toggle", "Light" );
	check( ( await robot.find( "toggle", "Light" ) ).state?.includes( "checked" ),
		"the mouse presses a button" );
	await robot.takePicture( "web-light" );
	await robot.click( "toggle", "Dark" );

	const rowOf = async () => ( await robot.all() )
		.find( ( node ) => node.role === "row" ).label;
	const first = await rowOf();
	await page.mouse.move( 100, 400 );
	await page.mouse.wheel( 0, 1000 );
	await robot.settle();
	check( await rowOf() !== first, "the wheel scrolls" );

	// the keyboard, an input method and the clipboard
	await robot.click( "text-field", "Search" );
	await page.keyboard.type( "light_00" );
	await robot.settle();
	check( ( await robot.find( "text-field", "Search" ) ).value === "light_00",
		"typing goes into a field" );

	await robot.click( "text-field", "Name" );
	await page.keyboard.press( "Control+a" );
	await page.keyboard.insertText( "Їжак" );
	await page.keyboard.press( "Enter" );
	await robot.settle();
	check( ( await robot.find( "text-field", "Name" ) ).value === "Їжак",
		"and so does text that no key has" );

	await page.evaluate( () => navigator.clipboard.writeText( "from outside" ) );
	await robot.click( "text-field", "Name" );
	await page.keyboard.press( "Control+a" );
	await page.keyboard.press( "Control+v" );
	await robot.settle();
	await page.keyboard.press( "Control+a" );
	await page.keyboard.press( "Control+c" );
	await page.keyboard.press( "Enter" );
	await robot.settle();
	check( ( await robot.find( "text-field", "Name" ) ).value === "from outside",
		"it takes what was copied elsewhere" );
	check( await page.evaluate( () => navigator.clipboard.readText() )
		=== "from outside", "and copies" );

	// another size
	const devtools = await context.newCDPSession( page );
	const { windowId } = await devtools.send( "Browser.getWindowForTarget" );
	await devtools.send( "Browser.setWindowBounds",
		{ windowId, bounds: { width: 900, height: 600 } } );
	await robot.settle();
	const smaller = ( await robot.tree() ).rect[ 2 ];
	check( smaller < width && smaller === await pixels(),
		"it follows the size of the window" );

	// nothing is drawn when nothing happens
	await page.waitForTimeout( 1000 );
	const before = await frames();
	await page.waitForTimeout( 1000 );
	check( await frames() === before, "it sleeps when nobody is there" );

	check( problems.length === 0, "no errors in the page" );
}

let failed = false;
try {
	await use();
} catch ( error ) {
	console.log( problems.join( "\n" ) );
	console.log( `FAILED: ${ error.message }` );
	failed = true;
}

await browser.close();
server.close();
process.exit( failed ? 1 : 0 );
