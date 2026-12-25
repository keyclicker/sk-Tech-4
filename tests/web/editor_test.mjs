// Uses the level editor in a real browser, on a level of our own.
//
//   npm install --prefix tests/web
//   node tests/web/editor_test.mjs <editor-www folder> [folder for pictures]
//
// Skipped without Playwright or a graphics card for WebGPU, see browser.mjs.

import { cpSync, mkdtempSync, rmSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";

import { EditorServer } from "../../web/server/server.mjs";
import { check, launch, skip } from "./browser.mjs";
import { Robot } from "./robot.mjs";

const TESTS = join( import.meta.dirname, ".." );
const [ www, pictures ] = process.argv.slice( 2 );

const folder = mkdtempSync( join( tmpdir(), "sktech4-" ) );
process.on( "exit", () => rmSync( folder, { recursive: true } ) );
const project = join( folder, "studio" );
cpSync( join( TESTS, "editor/studio" ), project, { recursive: true } );

const server = await EditorServer.start( {
	data: join( TESTS, "data" ),
	project: { path: project, content: "studio" },
	page: www,
	address: "127.0.0.1",
	port: 0,
} );

const browser = await launch();
const page = await browser.newPage(
	{ viewport: { width: 1280, height: 800 } } );

const problems = [];
page.on( "pageerror", ( error ) => problems.push( error.stack ) );
page.on( "console", ( message ) => {
	if ( message.type() === "error" ) {
		problems.push( message.text() );
	}
} );

const robot = new Robot( page, () =>
	window.editor.UTF8ToString( window.editor._Editor_Tree() ), { pictures } );

const frames = () => page.evaluate( () =>
	window.editor._Editor_NumFrames() );

const visit = async ( map ) => {
	await page.goto( new URL( `?map=${ map }`, server.url ).href );
	await page.waitForFunction( () => window.editor
		|| !document.getElementById( "again" ).hidden );
};

async function look() {
	await visit( "studio" );
	if ( !await page.evaluate( () => !!window.editor ) ) {
		skip( "no WebGPU" );
	}
	await robot.see( "label", "Opened maps/studio.map" );
	await robot.takePicture( "editor" );
	check( true, "it opens a level" );

	// what a view shows is another picture than an empty one
	const camera = await robot.find( "image", "Camera" );
	const clip = Object.fromEntries( [ "x", "y", "width", "height" ]
		.map( ( name, i ) => [ name, camera.rect[ i ] ] ) );
	const shot = () => page.screenshot( { clip } );
	const before = await shot();
	check( before.length > 20_000, "the level is drawn" );

	// a flight goes on where the canvas ends
	const [ x, y ] = await robot.middleOf( "image", "Camera" );
	await page.mouse.move( x, y );
	await page.mouse.down( { button: "right" } );
	await page.mouse.move( x + 40, y, { steps: 4 } );
	await robot.settle();
	check( await page.evaluate( () => !!document.pointerLockElement ),
		"flying takes the mouse" );
	await page.keyboard.down( "w" );
	await page.waitForTimeout( 300 );
	check( await robot.has( "label", /units a second/ ), "it flies" );
	await page.keyboard.up( "w" );
	await page.mouse.up( { button: "right" } );
	await robot.settle();
	check( await page.evaluate( () => !document.pointerLockElement ),
		"and gives it back" );
	check( !before.equals( await shot() ), "the camera has moved" );
	check( !await robot.has( "menu-item", "Duplicate" ), "without a menu" );

	await robot.click( "image", "Camera", { button: "right" } );
	check( await robot.has( "menu-item", "Select nothing" )
		|| await robot.has( "menu-item", "Duplicate" ),
		"a click without a drag opens the menu" );
	await robot.click( "label", "Opened maps/studio.map" );

	// nothing is drawn when nothing happens
	await page.waitForTimeout( 1000 );
	const drawn = await frames();
	await page.waitForTimeout( 1000 );
	check( await frames() === drawn, "it sleeps when nobody is there" );
}

let failed = false;
try {
	await look();
	check( problems.length === 0, "no errors in the page" );
} catch ( error ) {
	console.log( problems.join( "\n" ) );
	console.log( `FAILED: ${ error.stack }` );
	await robot.takePicture( "failed" );
	failed = true;
}

await browser.close();
server.close();
process.exit( failed ? 1 : 0 );
