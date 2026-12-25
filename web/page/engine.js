// Starts the engine on a canvas, with the packs and the saved files mounted
// where it looks for them, see sys/web/web_public.h.

import createEngine from "./sktech4.mjs";
import { readPack } from "./packs.js";

const DATA = "/data";

// Packs go to the in-memory file system. canOwn makes it keep the very buffer
// it is given, so half a gigabyte of game stays out of the wasm heap.
export async function mountPacks( FS, packs, onProgress ) {
	const total = packs.reduce( ( sum, { file } ) => sum + file.size, 0 );
	let done = 0;

	for ( const { game, name, file } of packs ) {
		const bytes = await readPack( file, ( count ) => {
			done += count;
			onProgress( done / total );
		} );

		FS.mkdirTree( `${ DATA }/${ game }` );
		FS.writeFile( `${ DATA }/${ game }/${ name }`, bytes, { canOwn: true } );
	}
}

// Saved games and settings live in IndexedDB, which gets every file that the
// engine writes as soon as it's closed.
async function mountSaves( { FS, IDBFS }, folder ) {
	FS.mkdirTree( folder );
	FS.mount( IDBFS, { autoPersist: true }, folder );

	await new Promise( ( resolve, reject ) =>
		FS.syncfs( true, ( error ) => error ? reject( error ) : resolve() ) );
}

// options: canvas, args, mountGame( FS ), saves, a folder that the browser
// keeps, onPrint( line ), onExit( code )
export async function startEngine( options ) {
	const engine = await createEngine( {
		noInitialRun: true,
		canvas: options.canvas,

		print: options.onPrint,
		printErr: options.onPrint,
		onExit: options.onExit,

		// SDL puts its own here when it has the canvas
		requestFullscreen() {},
	} );

	await options.mountGame( engine.FS );
	await mountSaves( engine, options.saves );

	return {
		// blocks the page for the second that the engine needs to start,
		// then runs on by itself, a frame at a time
		run: () => engine.callMain( options.args ),

		isMouseWanted: () => Boolean( engine._Web_IsMouseWanted() ),
		loseMouse: () => engine._Web_LoseMouse(),
		goFullscreen: () => engine.requestFullscreen(),

		// before the page goes away
		keepSaves: () => new Promise( ( done ) =>
			engine.FS.syncfs( false, done ) ),
	};
}
