// The server of the editor in a page, see "In a page" in docs/editor.md.
//
//   GET /                             the page, and what it is made of
//   GET /api/files                    what is in the game and in the project
//   GET /files/<data|project>/<path>?version=<v>&block=<n>
//                                     a part of a file

import { createServer } from "node:http";
import { extname } from "node:path";
import { promisify } from "node:util";
import { gzip } from "node:zlib";

import { Access } from "./access.mjs";
import { SharedFolder, isGameData, isProjectFile } from "./files.mjs";

const TYPES = {
	".html": "text/html; charset=utf-8",
	".css": "text/css; charset=utf-8",
	".js": "text/javascript; charset=utf-8",
	".mjs": "text/javascript; charset=utf-8",
	".json": "application/json",
	".wasm": "application/wasm",		// else it can't compile while loading
};

// A file goes to the page in parts of this size, and only those that it asks
// for. The browser keeps them: a version never has other bytes
const BLOCK_SIZE = 1 << 18;
const FOREVER = "private, max-age=31536000, immutable";

const PROTECTION = {
	"Content-Security-Policy": "default-src 'self'; "
		+ "script-src 'self' 'wasm-unsafe-eval'; img-src 'self' data:; "
		+ "object-src 'none'; base-uri 'none'; form-action 'none'; "
		+ "frame-ancestors 'self'",
	"Cross-Origin-Resource-Policy": "same-origin",
	"Referrer-Policy": "no-referrer",
	"X-Content-Type-Options": "nosniff",
};

// What a client did wrong, with the status that it gets
class HttpError extends Error {
	constructor( status, text ) {
		super( text );
		this.status = status;
	}
}

const wholeNumber = ( text ) => /^\d{1,9}$/.test( text ) ? Number( text ) : NaN;

export class EditorServer {
	#server = createServer( ( request, response ) =>
		this.#answer( request, response ) );
	#packed = new Map();		// files of the page, compressed

	// data: a folder with the game. project: its path and the name of its
	// folder with the content. page: the folder with the built page
	static async start( { data, project, page, address, port, origin } ) {
		const server = new EditorServer;

		server.folders = {
			data: await SharedFolder.open( data, isGameData ),
			project: await SharedFolder.open(
				project.path, isProjectFile( project.content ) ),
		};
		server.page = await SharedFolder.open( page );

		await new Promise( ( done, fail ) => {
			server.#server.once( "error", fail );
			server.#server.listen( port, address, done );
		} );
		server.access = new Access(
			{ address, origin, port: server.#server.address().port } );
		return server;
	}

	get url() {
		return this.access.url;
	}

	close() {
		this.#server.closeAllConnections();
		this.#server.close();
	}

	async #answer( request, response ) {
		const send = ( status, body, headers = {} ) => response
			.writeHead( status, { ...PROTECTION, "Cache-Control": "no-store",
				"Content-Type": "text/plain; charset=utf-8", ...headers } )
			.end( body );

		try {
			let url;
			try {
				url = new URL( request.url, "http://localhost" );
			} catch {
				throw new HttpError( 400, "bad address" );
			}

			const refused = this.access.check( request, url );
			if ( refused ) {
				send( refused.status, refused.text, refused.headers );
				return;
			}
			const { status = 200, body, headers } =
				await this.#route( request, url );
			send( status, body, headers );
		} catch ( error ) {
			if ( !( error instanceof HttpError ) ) {
				console.error( error );
			}
			send( error.status ?? 500, error.status ? error.message : "it broke" );
		}
	}

	async #route( request, url ) {
		let path;
		try {
			path = decodeURIComponent( url.pathname ).slice( 1 );
		} catch {
			throw new HttpError( 400, "bad address" );
		}
		const [ first, second, ...rest ] = path.split( "/" );

		if ( request.method === "GET" && first === "files" ) {
			return this.#sendBlock( second, rest.join( "/" ), url.searchParams );
		}
		if ( request.method === "GET" && path === "api/files" ) {
			return this.#sendList();
		}
		if ( request.method === "GET" && first !== "api" ) {
			return this.#sendPage( path || "index.html", request );
		}
		throw new HttpError( 404, "there is nothing here" );
	}

	async #sendList() {
		const folders = Object.entries( this.folders );
		await Promise.all( folders.map( ( [ , folder ] ) => folder.look() ) );

		return {
			body: JSON.stringify( {
				blockSize: BLOCK_SIZE,
				folders: Object.fromEntries( folders.map( ( [ name, folder ] ) =>
					[ name, [ ...folder.files.values() ] ] ) ),
			} ),
			headers: { "Content-Type": TYPES[ ".json" ] },
		};
	}

	async #sendBlock( name, path, parms ) {
		const folder =
			Object.hasOwn( this.folders, name ) ? this.folders[ name ] : null;
		const block = wholeNumber( parms.get( "block" ) );
		const bytes = await folder?.read(
			path, parms.get( "version" ), block * BLOCK_SIZE, BLOCK_SIZE );
		if ( !bytes ) {
			throw new HttpError( 404, "there is no such version of a file" );
		}
		return { body: bytes, headers: {
			"Content-Type": "application/octet-stream",
			"Cache-Control": FOREVER,
		} };
	}

	// They go compressed, and only if the browser has another version
	async #sendPage( path, request ) {
		await this.page.look();		// it may have been built again
		const entry = this.page.files.get( path );
		if ( !entry ) {
			throw new HttpError( 404, "there is no such page" );
		}

		const headers = {
			"Content-Type": TYPES[ extname( path ) ] ?? "application/octet-stream",
			"Cache-Control": "no-cache",
			ETag: `"${ entry.version }"`,
		};
		if ( request.headers[ "if-none-match" ] === headers.ETag ) {
			return { status: 304, headers };
		}

		if ( !this.#packed.has( entry.version ) ) {
			const bytes =
				await this.page.read( path, entry.version, 0, entry.size );
			if ( !bytes ) {
				throw new HttpError( 503, "it is being built" );
			}
			this.#packed.set(
				entry.version, await promisify( gzip )( bytes, { level: 6 } ) );
		}
		return {
			body: this.#packed.get( entry.version ),
			headers: { ...headers, "Content-Encoding": "gzip" },
		};
	}
}
