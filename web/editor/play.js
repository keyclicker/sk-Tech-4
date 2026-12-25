// The game, in a frame that web/editor/jobs.js opens over the editor. The
// engine and the way to start it are those of its own page.

import { startEngine } from "./engine/engine.js";
import { Mouse } from "./engine/mouse.js";

const FAILED = 1;

const $ = ( id ) => document.getElementById( id );

let job;
let engine = null;

const mouse = new Mouse( $( "canvas" ), ( isFree ) => {
	$( "capture" ).hidden = !isFree;
	$( "leave" ).hidden = document.pointerLockElement !== null;
} );
$( "capture" ).addEventListener( "click", () => mouse.take() );
$( "canvas" ).addEventListener( "contextmenu", ( event ) =>
	event.preventDefault() );

async function leave( code ) {
	mouse.share( null );
	document.exitPointerLock();
	await engine?.keepSaves();
	job.onEnd( code );
}

$( "leave" ).addEventListener( "click", () => leave( 0 ) );

// nobody else catches what is thrown in a frame, or in an answer of WebGPU
function crash( error ) {
	console.error( error );
	job.onLine( `ERROR: The game crashed: ${ error?.message ?? error }` );
	leave( FAILED );
}
addEventListener( "error", ( { error, message } ) => crash( error ?? message ) );
addEventListener( "unhandledrejection", ( { reason } ) => crash( reason ) );

// game: args, files, onLine( text ), onEnd( code )
window.play = async ( game ) => {
	job = game;

	// each project has saves and settings of its own
	const [ , content ] =
		game.args.slice( game.args.indexOf( "fs_game" ) );
	const saves = `/save/${ content }`;

	const print = ( line ) => {
		console.log( line );
		game.onLine( line );
	};
	engine = await startEngine( {
		canvas: $( "canvas" ),
		args: [ ...game.args, "+set", "fs_savepath", saves ],
		saves,
		mountGame: ( FS ) => game.files.mount( FS ),
		onPrint: print,
		onExit: leave,
	} );

	$( "message" ).hidden = true;
	engine.run();
	mouse.share( engine );
};
