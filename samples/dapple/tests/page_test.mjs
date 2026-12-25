// Plays the whole game in a browser, with the mouse: every level of the page,
// up to the end.
//
//   node page_test.mjs <folder of the page, or its address> [folder for pictures]
//
// It needs a GPU, and is skipped without.

import { mkdirSync } from "node:fs";

import { check, launch, skip } from "../../../tests/web/browser.mjs";
import { serve } from "../../../web/serve.mjs";

const VIEW = { width: 1280, height: 720 };
const PATIENCE = 30000;				// milliseconds

const [ target, pictures ] = process.argv.slice( 2 );
if ( pictures ) {
	mkdirSync( pictures, { recursive: true } );
}

let address = target;
let server = null;
if ( !target.startsWith( "http" ) ) {
	server = await serve( target, 0 );
	address = `http://localhost:${ server.address().port }/`;
}

const browser = await launch();
const page = await browser.newPage( { viewport: VIEW } );

// the game prints its state whenever something has changed

const problems = [];
let state = null;
let wakeUp = () => {};

page.on( "console", ( message ) => {
	const text = message.text();

	if ( text.startsWith( "dapple {" ) ) {
		state = JSON.parse( text.slice( "dapple ".length ) );
		wakeUp();
	} else if ( /ERROR|Error:/.test( text ) ) {
		problems.push( text );
	}
} );
page.on( "pageerror", ( error ) => problems.push( String( error ) ) );

async function until( isTrue, what ) {
	const end = Date.now() + PATIENCE;

	while ( !( state && isTrue( state ) ) ) {
		if ( Date.now() > end ) {
			throw new Error( `waited in vain: ${ what }\n` +
				`${ JSON.stringify( state ) }\n${ problems.join( "\n" ) }` );
		}
		await new Promise( ( done ) => {
			wakeUp = done;
			setTimeout( done, 200 );
		} );
	}
}

const picture = ( name ) => pictures &&
	page.screenshot( { path: `${ pictures }/${ name }.png` } );

// the hand

const toPixels = ( [ x, y ] ) => [ x * VIEW.width, y * VIEW.height ];

async function drag( from, to ) {
	const before = state;

	await page.mouse.move( ...toPixels( from ) );
	await page.waitForTimeout( 80 );
	await page.mouse.down();
	await page.waitForTimeout( 60 );
	await page.mouse.move( ...toPixels( to ), { steps: 25 } );
	await page.waitForTimeout( 80 );
	await page.mouse.up();
	await until( ( now ) => now !== before, "an answer to the mouse" );
}

function onPath( path, time ) {
	const at = time * ( path.length - 1 );
	const first = Math.min( Math.floor( at ), path.length - 2 );

	return path[ first ].map( ( from, i ) =>
		from + ( path[ first + 1 ][ i ] - from ) * ( at - first ) );
}

async function solve() {
	for ( const step of state.solution.split( "; " ) ) {
		const [ name, ...where ] = step.split( " " );

		if ( name === "sun" ) {
			await drag( state.sunScreen,
				onPath( state.sunPath, Number( where[ 0 ] ) ) );
			continue;
		}

		const [ x, y ] = where.map( Number );
		const { screen, cell } =
			state.pieces.find( ( piece ) => piece.name === name );
		const from = state.cells[ cell[ 1 ] * state.size + cell[ 0 ] ];
		const to = state.cells[ y * state.size + x ];

		await drag( screen, screen.map( ( at, i ) => at + to[ i ] - from[ i ] ) );
	}
}

// the game

try {
	await page.goto( `${ address }?args=%2Bset dapple_report 1` );
	await page.waitForFunction(
		() => [ "ready", "problem" ].includes( document.body.dataset.state ),
		null, { timeout: PATIENCE } );

	if ( await page.evaluate( async () =>
		!await navigator.gpu?.requestAdapter() ) ) {
		skip( "no WebGPU" );
	}
	await picture( "start" );
	await page.click( "#play" );
	await until( ( now ) => now.level === 0, "the title" );
	check( true, "the page starts the game" );

	const last = state.levels - 1;
	for ( let level = 0; level < last; level++ ) {
		await until( ( now ) => now.level === level && !now.won,
			`level ${ level }` );
		await page.waitForTimeout( 1700 );
		await picture( `level-${ level }` );

		await solve();
		await until( ( now ) => now.won, `level ${ level } is won` );
		await page.waitForTimeout( 500 );
		await picture( `won-${ level }` );
		check( true, `level ${ level } is solved` );
	}

	await until( ( now ) => now.level === last, "the end" );
	await page.waitForTimeout( 2500 );
	await picture( "end" );
	check( true, "the game has an end" );

	// what was played stays open after a visit
	await page.reload();
	await page.waitForFunction(
		() => document.body.dataset.state === "ready",
		null, { timeout: PATIENCE } );
	state = null;
	await page.click( "#play" );
	await until( ( now ) => now.level === 0, "the title" );
	await page.waitForTimeout( 1500 );
	await picture( "again" );
	check( state.open === last, "the levels stay open" );

	check( problems.length === 0, `no problems ${ problems.join( "\n" ) }` );
} finally {
	await browser.close();
	server?.close();
}
