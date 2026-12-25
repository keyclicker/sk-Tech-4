// The page of the game: fetch it, start the engine, get out of the way.
//
// Extra commands for the engine come from the address, for example
// ?args=+set dapple_report 1

import { mountPacks, startEngine } from "./engine.js";

const PACK = "dapple.pk4";
const NUM_PETALS = 9;

const $ = ( id ) => document.getElementById( id );

const canvas = $( "canvas" );
const log = [];

function show( state, text ) {
	document.body.dataset.state = state;
	$( "text" ).textContent = text;
}

// Something went wrong. All that is left to do is to begin again
function fail( error, text = "The garden fell asleep. The browser says: " +
	( error?.message ?? error ) ) {
	console.error( error, log.slice( -30 ).join( "\n" ) );

	$( "play" ).textContent = "Try again";
	$( "play" ).onclick = () => location.reload();
	show( "problem", text );
}

// the picture

for ( let i = 0; i < NUM_PETALS; i++ ) {
	const petal =
		document.createElementNS( "http://www.w3.org/2000/svg", "ellipse" );

	petal.setAttribute( "class", "petal" );
	petal.setAttribute( "cy", -17 );
	petal.setAttribute( "rx", 7 );
	petal.setAttribute( "ry", 12 );
	$( "flower" ).append( petal );
}

$( "flower" ).insertAdjacentHTML( "beforeend",
	`<circle class="middle" r="11"/>
	<circle class="ink" cx="-4" cy="-1" r="1.6"/>
	<circle class="ink" cx="4" cy="-1" r="1.6"/>
	<path class="smile" d="M -3 4 q 3 3 6 0"/>` );

// The sun on its way, from 0 to 1. The flower opens with it
function showProgress( part ) {
	const way = $( "way" );
	const { x, y } = way.getPointAtLength( way.getTotalLength() * part * 0.5 );
	$( "sun" ).setAttribute( "transform", `translate( ${ x } ${ y } )` );

	document.querySelectorAll( ".petal" ).forEach( ( petal, i ) => {
		const angle = ( i - ( NUM_PETALS - 1 ) / 2 ) * 360 / NUM_PETALS;
		petal.style.transform = `rotate( ${ angle * ( 0.12 + 0.88 * part ) }deg )`;
	} );
}

// the game

async function checkWebGPU() {
	if ( !navigator.gpu ) {
		return "This browser has no WebGPU, which draws the garden. Current " +
			"versions of Chrome, Edge, Safari and Firefox do, on most systems.";
	}

	const adapter = await navigator.gpu.requestAdapter().catch( () => null );
	return adapter ? null : "The browser found no graphics card for WebGPU. " +
		"Turn hardware acceleration on in its settings, or update the driver.";
}

async function download( url, onProgress ) {
	const response = await fetch( url );
	if ( !response.ok ) {
		throw new Error( `${ url }: ${ response.status }` );
	}

	const total = Number( response.headers.get( "Content-Length" ) );
	const chunks = [];
	let done = 0;

	for await ( const chunk of response.body ) {
		chunks.push( chunk );
		done += chunk.length;
		onProgress( total ? Math.min( done / total, 1 ) : 0.5 );
	}
	return new Blob( chunks );
}

async function load() {
	const file = await download( PACK, ( part ) => showProgress( part * 0.6 ) );
	const args = new URLSearchParams( location.search ).get( "args" ) ?? "";

	const engine = await startEngine( {
		canvas,
		saves: "/save",
		mountGame: ( FS ) => mountPacks( FS,
			[ { game: "dapple", name: PACK, file } ],
			( part ) => showProgress( 0.6 + part * 0.4 ) ),
		args: [ "+set", "fs_game", "dapple",
			...args.split( " " ).filter( Boolean ) ],

		onPrint( line ) {
			console.log( line );
			log.push( line );
		},
		onExit: () => fail( "The engine stopped" ),
	} );

	showProgress( 1 );
	return engine;
}

function play( engine ) {
	// SDL measures the canvas, so it must be there
	show( "playing", "" );
	canvas.focus();

	// an error of a frame has nobody else to catch it
	addEventListener( "error", ( event ) => fail( event.error ) );
	addEventListener( "unhandledrejection", ( event ) => fail( event.reason ) );
	try {
		engine.run();
	} catch ( error ) {
		fail( error );
	}
}

canvas.addEventListener( "contextmenu", ( event ) => event.preventDefault() );

$( "fullscreen" ).addEventListener( "click", () => {
	if ( document.fullscreenElement ) {
		document.exitFullscreen();
	} else {
		document.documentElement.requestFullscreen();
	}
	canvas.focus();
} );

// begin

showProgress( 0 );
const problem = await checkWebGPU();

if ( problem ) {
	fail( problem, problem );
} else {
	try {
		const engine = await load();

		// a click, or the browser keeps the sound off
		$( "play" ).onclick = () => play( engine );
		show( "ready", "Everybody is awake" );
		$( "play" ).focus();
	} catch ( error ) {
		fail( error );
	}
}
