// Uses the level editor in a real browser, on a level of our own.
//
//   npm install --prefix tests/web
//   node tests/web/editor_test.mjs <editor-www folder> [folder for pictures]
//
// Skipped without Playwright or a graphics card for WebGPU, see browser.mjs.

import {
	cpSync, existsSync, mkdtempSync, readFileSync, rmSync, writeFileSync,
} from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";

import { EditorServer } from "../../web/server/server.mjs";
import { check, launch, skip } from "./browser.mjs";
import { Robot } from "./robot.mjs";

const TESTS = join( import.meta.dirname, ".." );
const [ www, pictures ] = process.argv.slice( 2 );

// the server has the native programs, the page only has a test
const sk4 = join( www, "../../linux-release/sk4" );

const folder = mkdtempSync( join( tmpdir(), "sktech4-" ) );
process.on( "exit", () => rmSync( folder, { recursive: true } ) );
const project = join( folder, "studio" );
cpSync( join( TESTS, "editor/studio" ), project, { recursive: true } );

const settings = {
	data: join( TESTS, "data" ),
	project: { path: project, content: "studio" },
	page: www,
	engine: join( www, "../www" ),
	sk4,
	address: "127.0.0.1",
	port: 0,
};
let server = await EditorServer.start( settings );

const browser = await launch();
const problems = [];

// A page with a level in it, as `robot` of it and what the editor says
async function visit( map ) {
	const page = await browser.newPage(
		{ viewport: { width: 1280, height: 800 } } );
	page.on( "pageerror", ( error ) => problems.push( error.stack ) );
	page.on( "console", ( message ) => {
		// to be refused is one of the tests
		if ( message.type() === "error" && !/ (409|423) /.test( message.text() ) ) {
			problems.push( message.text() );
		}
	} );

	await page.goto( new URL( `?map=${ map }`, server.url ).href );
	await page.waitForFunction( () => window.editor
		|| document.querySelector( "button:not( [hidden] )" ) );
	return new Robot( page, () =>
		window.editor.UTF8ToString( window.editor._Editor_Tree() ), { pictures } );
}

const frames = ( { page } ) => page.evaluate( () =>
	window.editor._Editor_NumFrames() );

const hasUnsaved = ( { page } ) => page.evaluate( () =>
	Boolean( window.editor._Editor_HasUnsaved() ) );

let robot;		// of the page that is in use

async function look() {
	robot = await visit( "studio" );
	const { page } = robot;
	if ( !await page.evaluate( () => !!window.editor ) ) {
		skip( "no WebGPU" );
	}
	await robot.see( "label", opened );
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
	await robot.press( "Escape" );
	check( !await robot.has( "menu-item", "Duplicate" ), "Esc closes it" );

	// nothing is drawn when nothing happens
	await page.waitForTimeout( 1000 );
	const drawn = await frames( robot );
	await page.waitForTimeout( 1000 );
	check( await frames( robot ) === drawn, "it sleeps when nobody is there" );
}

const opened = "Opened maps/studio.map";
const mapFile = join( project, "studio/maps/studio.map" );
const readMap = () => readFileSync( mapFile, "utf8" );

async function removeAll( label ) {
	await robot.click( "row", label );
	await robot.press( "Delete" );
	check( await hasUnsaved( robot ), `${ label } is removed` );
}

async function save() {
	check( readMap().includes( '"target_null"' ), "the file has an entity" );
	await removeAll( "target_null" );
	await robot.press( "Control+s" );
	check( !await hasUnsaved( robot ), "it is saved" );
	check( !readMap().includes( '"target_null"' ), "the file doesn't have it" );

	// somebody else writes a file that isn't changed here
	writeFileSync( mapFile, `${ readMap() }// theirs\n` );
	await robot.see( "label", /^Somebody else has changed/ );
	check( true, "changes of others are read" );

	// at the same moment as we do
	await removeAll( "studio_door" );
	const theirs = `${ readMap() }// and more\n`;
	writeFileSync( mapFile, theirs );
	await robot.press( "Control+s" );
	check( readMap() === theirs, "a save doesn't write over them" );
	await robot.see( "button", "Keep mine" );
	await robot.takePicture( "conflict" );
	await robot.click( "button", "Keep mine" );
	await robot.press( "Control+s" );
	check( !readMap().includes( '"studio_door"' ), "unless one says so" );
}

// F7 compiles, F5 plays
async function play() {
	if ( !existsSync( sk4 ) ) {
		console.log( "no sk4 in build/linux-release, nothing is compiled" );
		return;
	}

	const { page } = robot;
	await robot.press( "F7" );
	await robot.see( "label", "Compiling is done" );
	check( existsSync( mapFile.replace( ".map", ".proc" ) ), "it compiles" );

	await robot.press( "F5" );
	const game = page.frameLocator( "#game" );
	const inGame = ( test ) => page.waitForFunction( test, null,
		{ timeout: 60_000 } );
	await inGame( () => document.getElementById( "game" )
		?.contentDocument.pointerLockElement );
	await page.waitForTimeout( 1000 );
	const before = await page.screenshot();
	await page.mouse.move( 900, 400, { steps: 8 } );
	await robot.settle();
	await robot.takePicture( "play" );
	check( !before.equals( await page.screenshot() ), "the level is played" );

	// as Esc of the browser does, which a robot can't press
	await page.evaluate( () => document.getElementById( "game" )
		.contentDocument.exitPointerLock() );
	await game.locator( "#capture" ).waitFor();
	await robot.takePicture( "pause" );
	await game.locator( "#leave" ).click();
	await robot.see( "label", "Playing is done" );
	check( await page.locator( "#game" ).count() === 0,
		"the editor is back after it" );
}

async function recover() {
	await removeAll( "light" );
	const copy = join( project, ".sk4/unsaved/index.json" );
	for ( let i = 0; i < 100 && !existsSync( copy ); i++ ) {
		await robot.page.waitForTimeout( 200 );
	}
	check( existsSync( copy ), "there is a copy of what isn't saved" );

	const asked = robot.page.waitForEvent( "dialog" );
	const left = robot.page.reload( { timeout: 2_000 } )
		.then( () => true, () => false );
	const dialog = await asked;
	check( dialog.type() === "beforeunload", "a page asks before it goes" );
	await dialog.dismiss();
	check( !await left, "and stays if one wants to" );

	// as in a crash: nobody asks
	await robot.page.close();
	robot = await visit( "studio" );
	await robot.see( "button", "Take them back" );
	await robot.takePicture( "recover" );
	await robot.click( "button", "Take them back" );
	check( await hasUnsaved( robot ) && !await robot.has( "row", "light" ),
		"the next one gets it back" );
	await robot.press( "Control+s" );
	check( !readMap().includes( '"light"' ), "and can save it" );
	await robot.page.waitForTimeout( 500 );
}

async function share() {
	const first = robot;
	robot = await visit( "studio" );
	const { page } = robot;
	check( await page.isVisible( "text=Somebody is working on this project" ),
		"a second page has to ask" );
	await robot.takePicture( "second" );
	await page.click( "#insist" );
	await robot.page.waitForFunction( () => window.editor );
	await robot.see( "label", opened );
	check( await first.page.isVisible( "text=Somebody else has taken over" ),
		"the first one knows that it is over" );
	await first.takePicture( "first" );
	await first.page.close();
}

async function reconnect() {
	const { port } = server.access;
	server.close();
	await robot.page.waitForSelector( "#banner:visible" );
	check( true, "it tells when the server is away" );
	await robot.takePicture( "away" );

	server = await EditorServer.start( { ...settings, port } );
	await robot.page.waitForSelector( "#banner", { state: "hidden" } );
	await removeAll( "info_player_start" );
	await robot.press( "Control+s" );
	check( !readMap().includes( '"info_player_start"' ),
		"and goes on when it is back" );
}

let failed = false;
try {
	await look();
	await play();
	await save();
	await recover();
	await share();
	check( problems.length === 0, "no errors in the page" );
	await reconnect();
} catch ( error ) {
	console.log( problems.join( "\n" ) );
	console.log( `FAILED: ${ error.stack }` );
	await robot.takePicture( "failed" );
	failed = true;
}

await browser.close();
server.close();
process.exit( failed ? 1 : 0 );
