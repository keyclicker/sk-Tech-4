// Loads the editor and gives it the files of the server, see "In a page" in
// docs/editor.md. The map to open may be in the address, ?map=game/room

import createEditor from "./sktech4-editor.mjs";
import { ServerFiles } from "./files.js";

const $ = ( id ) => document.getElementById( id );

const map = new URLSearchParams( location.search ).get( "map" ) ?? "";
const log = [];

function show( title, text = "" ) {
	$( "message" ).hidden = false;
	$( "title" ).textContent = title;
	$( "text" ).textContent = text;
}

// Nothing goes on after that
function end( title, text ) {
	$( "canvas" ).hidden = true;
	$( "again" ).hidden = false;
	show( title, text );
}

$( "again" ).addEventListener( "click", () => location.reload() );

function print( line ) {
	console.log( line );
	log.push( line );
}

// Why it couldn't draw, in words for the user, or null
async function webgpuProblem() {
	if ( !isSecureContext ) {
		return "Browsers only let a page use the graphics card if it is on "
			+ "this machine or its address starts with https://. A tunnel "
			+ `helps: ssh -L ${ location.port }:localhost:${ location.port } `
			+ location.hostname;
	}
	if ( !await navigator.gpu?.requestAdapter() ) {
		return "This page draws with WebGPU, which this browser doesn't have "
			+ "or doesn't let it use. A new Chrome, Edge or Safari does.";
	}
	return null;
}

async function ask( address ) {
	const answer = await fetch( address );
	if ( !answer.ok ) {
		throw new Error( await answer.text() );
	}
	return answer.json();
}

// What was read of the files until the level was there: about the same as the
// next time
const memory = {
	key: `blocks ${ map }`,
	after: 10_000,		// ms, the page stands still while a level opens

	read() {
		return JSON.parse( localStorage.getItem( this.key ) ?? "[]" );
	},
	write( used ) {
		localStorage.setItem( this.key, JSON.stringify( used ) );
	},
};

async function start() {
	const problem = await webgpuProblem();
	if ( problem ) {
		end( "The editor can't draw here", problem );
		return;
	}

	show( "Loading the editor" );
	const [ editor, files ] = await Promise.all( [
		createEditor( {
			canvas: $( "canvas" ),
			noInitialRun: true,
			print,
			printErr: print,
			onExit: ( code ) => code
				? end( "The editor has stopped", log.slice( -10 ).join( "\n" ) )
				: end( "The editor is closed" ),
		} ),
		ask( "api/files" ).then( async ( list ) => {
			const files = new ServerFiles( list );
			await files.load( memory.read(), ( part ) =>
				show( "Loading the game", `${ Math.round( part * 100 ) } %` ) );
			return files;
		} ),
	] );

	files.mount( editor.FS );
	$( "message" ).hidden = true;
	editor.callMain( map ? [ map ] : [] );

	setTimeout( () => memory.write( files.used ), memory.after );

	// for tests, and for whoever is curious
	window.editor = editor;
	window.files = files;
}

const crash = ( { reason, error, message } ) => {
	end( "The editor has crashed",
		`The browser says: ${ reason ?? error ?? message }` );
};
addEventListener( "error", crash );
addEventListener( "unhandledrejection", crash );

await start();
