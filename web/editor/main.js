// Loads the editor and gives it the files of the server, see "In a page" in
// docs/editor.md. The map to open may be in the address, ?map=game/room

import createEditor from "./sktech4-editor.mjs";
import { ServerFiles } from "./files.js";
import { Jobs } from "./jobs.js";
import { Session, TakenError } from "./session.js";

const $ = ( id ) => document.getElementById( id );

const map = new URLSearchParams( location.search ).get( "map" ) ?? "";
const session = new Session;
const log = [];
let isOver = false;
let jobs = null;

function show( title, text = "" ) {
	$( "message" ).hidden = false;
	$( "title" ).textContent = title;
	$( "text" ).textContent = text;
}

// Nothing goes on after that
function end( title, text ) {
	isOver = true;
	jobs?.stop();
	$( "canvas" ).hidden = true;
	$( "banner" ).hidden = true;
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

// Take the project. If somebody has it, the user decides
async function takeProject() {
	try {
		return await session.take();
	} catch ( error ) {
		if ( !( error instanceof TakenError ) ) {
			throw error;
		}

		show( "Somebody is working on this project",
			`Another page has it open since ${ error.since.toLocaleString() }. `
			+ "If you take over, that page can't save any more. What isn't "
			+ "saved there is offered to you, up to its last copy." );
		$( "insist" ).hidden = false;
		await new Promise( ( done ) =>
			$( "insist" ).addEventListener( "click", done, { once: true } ) );
		$( "insist" ).hidden = true;
		return session.take( true );
	}
}

function followServer( files ) {
	const banner = $( "banner" );

	session.listen( {
		onFiles: ( news ) => files.apply( news ),
		onAway( why ) {
			banner.textContent = "The server doesn't answer, so nothing can be "
				+ `saved until it does. Keep this page open. (${ why })`;
			banner.hidden = isOver;
		},
		onBack( all ) {
			banner.hidden = true;
			files.applyAll( all );
			files.sendCopies();
		},
		onTaken: () => end( "Somebody else has taken over",
			"This page can't save any more. A copy of what wasn't saved is "
			+ "offered to whoever has the project now." ),
	} );
}

// Closing a page is so easy that it has to ask, and it may just vanish
function followEditor( editor ) {
	addEventListener( "beforeunload", ( event ) => {
		// ctrl-w is a step forward while crouching
		if ( !isOver && ( editor._Editor_HasUnsaved() || jobs.isPlaying ) ) {
			event.preventDefault();
		}
	} );
	document.addEventListener( "visibilitychange", () => {
		if ( !isOver && document.hidden ) {
			editor._Editor_KeepCopy();
		}
	} );

	// the address opens the same level again
	let shown = "";
	setInterval( () => {
		const path = isOver ? "" : editor.UTF8ToString( editor._Editor_Map() );
		if ( path && path !== shown ) {
			shown = path;
			const name = path.replace( /^maps\//, "" ).replace( /\.map$/, "" );
			document.title = `${ name } - sk-Tech 4 editor`;
			history.replaceState( null, "",
				`?map=${ encodeURIComponent( name ).replaceAll( "%2F", "/" ) }` );
		}
	}, 1_000 );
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
		takeProject().then( async ( folders ) => {
			const files = new ServerFiles( session.id, folders );
			followServer( files );
			await files.load( memory.read(), ( part ) =>
				show( "Loading the game", `${ Math.round( part * 100 ) } %` ) );
			return files;
		} ),
	] );

	if ( isOver ) {
		return;
	}
	jobs = editor.jobs = new Jobs( session, files, $( "canvas" ) );
	files.mount( editor.FS );
	$( "message" ).hidden = true;
	editor.callMain( map ? [ map ] : [] );
	followEditor( editor );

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
