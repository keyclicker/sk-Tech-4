// The server of the editor in a page, see "In a page" in docs/editor.md.
//
//   GET /                             the page, and what it is made of
//   POST /api/session                 work on the project, the answer has a
//     { id, insists }                 list of all files. 423 if somebody does
//   GET /api/events?session=<id>      a stream: `files` that others have
//                                     changed, `taken` if somebody insisted
//   GET /files/<data|project>/<path>?version=<v>&block=<n>
//                                     a part of a file. 409 if it isn't that
//                                     version any more, with what it is now
//   PUT /files/project/<path>?session=<id>&base=<v>
//                                     write it. 409 if it isn't that version
//                                     any more, "" stands for no file
//   DELETE                            the same
//   POST /api/jobs?session=<id>       compile a map. What the compiler prints
//     { kind, map }                   comes as it does, and its answer at the
//                                     end. It stops when nobody listens
//   GET /engine/<path>                the engine's page, to play in

import { createServer } from "node:http";
import { extname } from "node:path";
import { promisify } from "node:util";
import { gzip } from "node:zlib";

import { Access } from "./access.mjs";
import {
	ChangedError, SharedFolder, UNSAVED, isContent, isGameData, isSaved,
	isUnsaved,
} from "./files.mjs";
import { Jobs } from "./jobs.mjs";
import { Session } from "./session.mjs";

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

const LARGEST = 256 << 20;		// bytes of a file that is written
const LARGEST_QUESTION = 1 << 16;

const LOOK_AFTER = 2_000;		// ms, for what others do to the project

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

const jsonAnswer = ( status, value ) => ( {
	status, body: JSON.stringify( value ),
	headers: { "Content-Type": TYPES[ ".json" ] },
} );

async function readBody( request, largest ) {
	const parts = [];
	let size = 0;
	for await ( const part of request ) {
		size += part.length;
		if ( size > largest ) {
			throw new HttpError( 413, "this is too much" );
		}
		parts.push( part );
	}
	return Buffer.concat( parts );
}

async function readQuestion( request ) {
	try {
		const question =
			JSON.parse( await readBody( request, LARGEST_QUESTION ) );
		return question && typeof question === "object" ? question : {};
	} catch ( error ) {
		throw error instanceof HttpError
			? error : new HttpError( 400, "this is no JSON" );
	}
}

const wholeNumber = ( text ) => /^\d{1,9}$/.test( text ) ? Number( text ) : NaN;

export class EditorServer {
	#server = createServer( ( request, response ) =>
		this.#answer( request, response ) );
	#packed = new Map();		// files of the page, compressed
	#session = new Session;
	#look = setInterval( () => this.#lookAtProject(), LOOK_AFTER );

	// data: a folder with the game. project: its path and the name of its
	// folder with the content. page and engine: the folders with the built
	// pages of the editor and of the engine. sk4: the program
	static async start(
		{ data, project, page, engine, sk4, address, port, origin } ) {
		const server = new EditorServer;

		const isOfContent = isContent( project.content );
		server.folders = {
			data: await SharedFolder.open( data, isGameData ),
			project: await SharedFolder.open( project.path,
				( path ) => path === "project.json" || isOfContent( path )
					|| UNSAVED.startsWith( path ) || isUnsaved( path ),
				isSaved( project.content ) ),
		};
		server.writable = [ `${ project.content }/maps/`, UNSAVED ];
		server.page = await SharedFolder.open( page );
		server.engine = await SharedFolder.open( engine );
		server.jobs = new Jobs( { sk4, project: project.path, data } );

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
		clearInterval( this.#look );
		this.jobs.stop();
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
			if ( request.method === "GET" && url.pathname === "/api/events" ) {
				this.#checkSession( url.searchParams );
				this.#session.listen( response, PROTECTION );
				return;
			}
			if ( request.method === "POST" && url.pathname === "/api/jobs" ) {
				this.#checkSession( url.searchParams );
				await this.#startJob( request, response );
				return;
			}
			const { status = 200, body, headers } =
				await this.#route( request, url );
			send( status, body, headers );
		} catch ( error ) {
			this.#sendError( error, send );
		}
	}

	#sendError( error, send ) {
		if ( error instanceof ChangedError ) {
			send( 409, JSON.stringify( error.now ),
				{ "Content-Type": TYPES[ ".json" ] } );
		} else if ( error instanceof HttpError ) {
			send( error.status, error.message );
		} else {
			console.error( error );
			send( 500, "it broke" );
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

		const parms = url.searchParams;
		switch ( `${ request.method } ${ first }` ) {
			case "POST api":
				if ( path === "api/session" ) {
					return this.#startSession( request );
				}
				break;
			case "GET files":
				return this.#sendBlock( second, rest.join( "/" ), parms );
			case "PUT files":
			case "DELETE files":
				this.#checkSession( parms );
				if ( second === "project" ) {
					return this.#change( request, rest.join( "/" ), parms );
				}
				break;
			case "GET api":
				break;
			default:
				if ( request.method === "GET" ) {
					return first === "engine"
						? this.#sendPage( this.engine,
							[ second, ...rest ].join( "/" ), request )
						: this.#sendPage( this.page, path || "index.html", request );
				}
		}
		throw new HttpError( 404, "there is nothing here" );
	}

	/*
	 * Who works on the project, and what they hear of others
	 */

	async #startSession( request ) {
		const { id, insists } = await readQuestion( request );
		if ( !/^[\w-]{20,64}$/.test( id ) ) {
			throw new HttpError( 400, "a session needs an id" );
		}

		const isNew = !this.#session.isHeldBy( id );
		const since = this.#session.take( id, insists === true );
		if ( since !== null ) {
			return jsonAnswer( 423, { since } );
		}
		if ( isNew ) {
			this.jobs.stop();
		}

		const folders = Object.entries( this.folders );
		await Promise.all( folders.map( ( [ , folder ] ) => folder.look() ) );
		return jsonAnswer( 200, {
			blockSize: BLOCK_SIZE,
			writable: this.writable,
			folders: Object.fromEntries( folders.map( ( [ name, folder ] ) =>
				[ name, [ ...folder.files.values() ] ] ) ),
		} );
	}

	#checkSession( parms ) {
		if ( !this.#session.isHeldBy( parms.get( "session" ) ) ) {
			throw new HttpError( 410, "somebody else works on the project now" );
		}
	}

	async #lookAtProject() {
		if ( !this.#session.isWatched ) {
			return;
		}

		const { changed, removed } = await this.folders.project.look();
		const news = {
			changed: changed.filter( ( { path } ) => !isUnsaved( path ) ),
			removed: removed.filter( ( path ) => !isUnsaved( path ) ),
		};
		if ( news.changed.length || news.removed.length ) {
			this.#session.tell( "files", news );
		}
	}

	async #startJob( request, response ) {
		const command = this.jobs.commandOf( await readQuestion( request ) );
		if ( !command ) {
			throw new HttpError( 400, "there is no such job" );
		}
		if ( this.jobs.isBusy ) {
			throw new HttpError( 409, "another job is running" );
		}

		response.writeHead( 200, { ...PROTECTION, "Cache-Control": "no-store",
			"Content-Type": "text/plain; charset=utf-8" } );
		response.flushHeaders();
		this.jobs.run( command, response );
	}

	/*
	 * Files
	 */

	async #change( request, path, parms ) {
		// nobody else has a use for copies of what isn't saved
		const base = isUnsaved( path ) ? null : parms.get( "base" );
		if ( base === null && !isUnsaved( path ) ) {
			throw new HttpError( 400, "which version is it made from?" );
		}

		const { project } = this.folders;
		const bytes = await readBody( request, LARGEST );
		this.#checkSession( parms );		// it took a while
		const result = await ( request.method === "PUT"
			? project.write( path, base, bytes ) : project.remove( path, base ) );
		if ( !result ) {
			throw new HttpError( 403, "this can't be written" );
		}
		return jsonAnswer( 200, result );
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
	async #sendPage( folder, path, request ) {
		await folder.look();		// it may have been built again
		const entry = folder.files.get( path );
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
				await folder.read( path, entry.version, 0, entry.size )
					.catch( () => null );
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
