// Run the headless web build in Node, with folders of the disk mounted
// where the page mounts its own.
//
//   node web/node.mjs <engine.mjs> <base folder> <save folder> [+command ...]

import { resolve } from "node:path";
import { mkdirSync } from "node:fs";
import { pathToFileURL } from "node:url";

const [ enginePath, basePath, savePath, ...args ] = process.argv.slice( 2 );

if ( !savePath ) {
	console.error( "usage: node web/node.mjs <engine.mjs> <base folder> " +
		"<save folder> [+command ...]" );
	process.exit( 2 );
}

mkdirSync( savePath, { recursive: true } );

const { default: createEngine } =
	await import( pathToFileURL( resolve( enginePath ) ) );

const engine = await createEngine( {
	arguments: args,

	preRun: [ ( { FS, NODEFS } ) => {
		const mounts = { "/data": basePath, "/save": savePath };

		for ( const [ path, folder ] of Object.entries( mounts ) ) {
			FS.mkdir( path );
			FS.mount( NODEFS, { root: resolve( folder ) }, path );
		}
	} ],

	onExit: ( code ) => {
		console.log( `heap: ${ engine.HEAPU8.length >> 20 } MB` );
		console.log( `engine exited with ${ code }` );
	},
} );
