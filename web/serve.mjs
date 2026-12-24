// Serve the page of a web build on this machine.
//
//   node web/serve.mjs [folder] [port]

import { createServer } from "node:http";
import { createReadStream } from "node:fs";
import { stat } from "node:fs/promises";
import { extname, join, normalize, resolve } from "node:path";
import { pathToFileURL } from "node:url";

const DEFAULT_FOLDER =
	join( import.meta.dirname, "../build/web-release/www" );

const TYPES = {
	".html": "text/html; charset=utf-8",
	".css": "text/css; charset=utf-8",
	".js": "text/javascript; charset=utf-8",
	".mjs": "text/javascript; charset=utf-8",
	".wasm": "application/wasm",		// else it can't compile while loading
};

// Resolves to the server when it listens. Port 0 picks a free one.
export function serve( folder, port ) {
	const server = createServer( async ( request, response ) => {
		let name;
		try {
			const { pathname } = new URL( request.url, "http://localhost" );

			// normalize keeps it inside the folder
			name = normalize( decodeURIComponent( pathname ) );
		} catch {
			response.writeHead( 400 ).end( "bad address" );
			return;
		}
		const path = join( folder, name === "/" ? "index.html" : name );

		const info = await stat( path ).catch( () => null );
		if ( !info?.isFile() ) {
			response.writeHead( 404 ).end( "not found" );
			return;
		}

		response.writeHead( 200, {
			"Content-Type": TYPES[ extname( path ) ] ?? "application/octet-stream",
			"Content-Length": info.size,
			"Cache-Control": "no-cache",
		} );
		createReadStream( path ).pipe( response );
	} );

	return new Promise( ( done, fail ) => {
		server.once( "error", fail );
		server.listen( port, "localhost", () => done( server ) );
	} );
}

if ( import.meta.url === pathToFileURL( process.argv[ 1 ] ).href ) {
	const folder = resolve( process.argv[ 2 ] ?? DEFAULT_FOLDER );
	const port = Number( process.argv[ 3 ] ?? 8080 );

	await serve( folder, port );
	console.log( `${ folder } on http://localhost:${ port }` );
}
