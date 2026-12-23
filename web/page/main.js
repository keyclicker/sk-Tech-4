// The page around the engine: get the game data, start, and share the mouse
// and the screen with the browser.
//
// Extra commands for the engine come from the address, for example
// ?args=+devmap game/demo_mars_city1

import {
	GAMES, checkPacks, droppedFiles, findPacks, loadPacks, removePacks,
	storePacks,
} from "./packs.js";
import { createLamp } from "./lamp.js";
import { startEngine } from "./engine.js";

const LOG_LINES = 400;

const $ = ( id ) => document.getElementById( id );

const canvas = $( "canvas" );
const stage = $( "stage" );
const lamp = createLamp( $( "lamp" ) );

let packs = [];

// what the page shows

function show( state ) {
	document.body.dataset.state = state;
}

function showBusy( title, part, detail = "" ) {
	$( "busy-title" ).textContent = title;
	$( "busy-progress" ).value = part;
	$( "busy-detail" ).textContent = detail;

	lamp.setPower( part );
	show( "busy" );
}

function showEmpty( problem ) {
	$( "pick-problem" ).textContent = problem ?? "";
	$( "pick-problem" ).hidden = !problem;

	lamp.setPower( 1 );
	show( "empty" );
}

function showReady( note = "It is kept in this browser, ready to start." ) {
	const games = Object.keys( GAMES ).filter( ( game ) =>
		packs.some( ( pack ) => pack.game === game ) );
	const size = packs.reduce( ( sum, { file } ) => sum + file.size, 0 );

	$( "ready-title" ).textContent =
		games.map( ( game ) => GAMES[ game ] ).join( " and " );
	$( "ready-detail" ).textContent = `${ megabytes( size ) }. ${ note }`;

	lamp.setPower( 1 );
	show( "ready" );
	$( "play" ).focus();
}

function showFailed( title, detail ) {
	running = null;
	$( "failed-title" ).textContent = title;
	$( "failed-detail" ).textContent = detail;
	$( "failed-log" ).textContent = log.slice( -40 ).join( "\n" );

	leaveStage();
	show( "failed" );
}

const megabytes = ( bytes ) => `${ Math.round( bytes / 1e6 ) } MB`;

// the engine's log

const log = [];
let logQueued = false;

function print( line ) {
	console.log( line );

	log.push( line );
	if ( log.length > LOG_LINES ) {
		log.shift();
	}

	if ( !logQueued ) {
		logQueued = true;
		requestAnimationFrame( () => {
			logQueued = false;
			$( "log" ).textContent = log.slice( -60 ).join( "\n" );
		} );
	}
}

// game data

async function takeFiles( files ) {
	const picked = findPacks( files );
	const problem = await checkPacks( picked );

	if ( problem ) {
		showEmpty( problem );
		return;
	}

	const total = picked.reduce( ( sum, { file } ) => sum + file.size, 0 );
	const title = "Copying the game into this browser";

	showBusy( title, 0 );
	try {
		await storePacks( picked, ( done, name ) => showBusy( title, done / total,
			`${ name }, ${ megabytes( done ) } of ${ megabytes( total ) }` ) );
	} catch ( error ) {
		console.warn( error );

		// it can still be played from the picked files
		packs = picked;
		showReady( "The browser has no room to keep it, so you will have to " +
			"choose it again next time." );
		return;
	}

	packs = await loadPacks();
	showReady();
}

for ( const kind of [ "folder", "files" ] ) {
	const input = $( `${ kind }-input` );

	document.querySelector( `[data-pick="${ kind }"]` )
		.addEventListener( "click", () => input.click() );
	input.addEventListener( "change", () => takeFiles( [ ...input.files ] ) );
}

const canDrop = () => document.body.dataset.state === "empty";

addEventListener( "dragover", ( event ) => {
	event.preventDefault();
	document.body.classList.toggle( "dropping", canDrop() );
} );

addEventListener( "dragleave", ( event ) => {
	if ( !event.relatedTarget ) {
		document.body.classList.remove( "dropping" );
	}
} );

addEventListener( "drop", async ( event ) => {
	event.preventDefault();
	document.body.classList.remove( "dropping" );

	if ( canDrop() ) {
		takeFiles( await droppedFiles( event.dataTransfer ) );
	}
} );

$( "remove" ).addEventListener( "click", async () => {
	await removePacks();
	packs = [];
	showEmpty();
} );

// the engine

let running = null;

// the page gets to show what changed before something blocks it
const painted = () => new Promise( ( resolve ) =>
	requestAnimationFrame( () => requestAnimationFrame( resolve ) ) );

$( "play" ).addEventListener( "click", async () => {
	const args = new URLSearchParams( location.search ).get( "args" ) ?? "";

	showBusy( "Loading the game", 0 );
	try {
		const engine = await startEngine( {
			canvas,
			packs,
			args: args.split( " " ).filter( Boolean ),

			onProgress: ( part ) => showBusy( "Loading the game", part ),
			onPrint: print,
			onExit,
		} );

		showBusy( "Starting the engine", 1 );
		await painted();

		// SDL measures the canvas, so it must be there
		running = engine;
		stage.classList.add( "show-log" );
		show( "running" );
		engine.run();
		shareMouse();
	} catch ( error ) {
		onCrash( error );
	}
} );

function onExit( code ) {
	if ( code ) {
		const line = log.findLast( ( text ) => text.includes( "Error:" ) );

		showFailed( "The engine stopped", line?.replace( "Sys_Error: ", "" ) ??
			"It gave no reason. The log below may tell more." );
		return;
	}

	running = null;
	leaveStage();
	show( "ended" );
}

function onCrash( error ) {
	console.error( error );
	showFailed( "The engine crashed",
		`Your saved games are kept. The browser says: ${ error?.message ?? error }` );
}

// an exception in a frame has nobody else to catch it
addEventListener( "error", ( event ) => {
	if ( running ) {
		onCrash( event.error ?? event.message );
	}
} );

// ctrl-w is a step forward while crouching
addEventListener( "beforeunload", ( event ) => {
	if ( running ) {
		event.preventDefault();
	}
} );

for ( const button of document.querySelectorAll( "[data-reload]" ) ) {
	button.addEventListener( "click", () => location.reload() );
}

// the mouse. The engine asks SDL for it, SDL asks the browser, and Esc takes
// it back without asking anyone.

const hasMouse = () => document.pointerLockElement === canvas;

function shareMouse() {
	if ( running ) {
		stage.classList.toggle( "mouse-free",
			running.isMouseWanted() && !hasMouse() );
		requestAnimationFrame( shareMouse );
	}
}

document.addEventListener( "pointerlockchange", () => {
	if ( running && !hasMouse() ) {
		running.loseMouse();
	}
} );

async function takeMouse() {
	// a button that keeps the focus would answer to Enter and space
	document.activeElement.blur();

	try {
		await canvas.requestPointerLock();
	} catch {
		// right after Esc the browser refuses, the next click will do
	}
}

$( "capture" ).addEventListener( "click", takeMouse );

canvas.addEventListener( "contextmenu", ( event ) => event.preventDefault() );

// the screen

// where the browser can do this, Esc and ctrl-w belong to the game as well
document.addEventListener( "fullscreenchange", () => {
	if ( document.fullscreenElement ) {
		navigator.keyboard?.lock();
	}
} );

function leaveStage() {
	document.exitPointerLock();
	if ( document.fullscreenElement ) {
		document.exitFullscreen();
	}
}

$( "toggle-fullscreen" ).addEventListener( "click", () => {
	takeMouse();
	running.goFullscreen();
} );

$( "toggle-log" ).addEventListener( "click", () =>
	stage.classList.toggle( "show-log" ) );

// begin

try {
	packs = await loadPacks();
	packs.length ? showReady() : showEmpty();
} catch ( error ) {
	// private windows of some browsers have no storage
	console.warn( error );
	showEmpty();
}
