// The files of the server as a file system of Emscripten.
//
// The engine reads a pack here and there, and waits for each read. So a file is
// loaded in blocks when somebody reads them, with a request that waits as well.
// What was needed the last time is loaded before, all at once. The browser's
// cache keeps the blocks, their address has the version of the file.
//
// A file that is written goes to the server when it is closed. It waits for the
// answer, so that a save that has worked is on the disk there.

// how many requests are open at the same time, a browser has six by itself
const PARALLEL = 6;

// Of blocks in memory. What is dropped comes from the browser's cache again
const MOST_BLOCKS = 2048;

// Copies of what isn't saved. Nobody waits for them
const COPIES = ".sk4/";

// Bytes that a browser still sends for a page that is closed, a bit less
const KEPT_ALIVE = 60_000;

// from errno.h of Emscripten
const EACCES = 2;
const EBUSY = 10;
const EIO = 29;
const ENOENT = 44;
const ENOTEMPTY = 55;

const FOLDER = 0o40000;
const FILE = 0o100000;

const encode = ( path ) =>
	path.split( "/" ).map( encodeURIComponent ).join( "/" );

const blockAddress = ( root, { path, version }, block ) =>
	`files/${ root }/${ encode( path ) }?version=${ version }&block=${ block }`;

// Wait for an answer. A page may only ask for text then: this one has a
// character for each byte
function request( method, address, body ) {
	const request = new XMLHttpRequest;
	request.open( method, address, false );
	request.overrideMimeType( "text/plain; charset=x-user-defined" );
	request.send( body );
	return request;
}

function bytesOf( text ) {
	const bytes = new Uint8Array( text.length );
	for ( let i = 0; i < bytes.length; i++ ) {
		bytes[ i ] = text.charCodeAt( i );
	}
	return bytes;
}

const jsonOf = ( text ) =>
	JSON.parse( new TextDecoder().decode( bytesOf( text ) ) );

/*
 * A node of a file has
 *
 *   file    what the server knows of it: { path, size, modified, version }.
 *           Nothing if it isn't there
 *   bytes   what was written here, with room at the end, and
 *   size    how much of it counts
 */
const sizeOf = ( node ) => node.bytes ? node.size : node.file?.size ?? 0;

export class ServerFiles {
	#blockSize;
	#folders;
	#writable;
	#session;
	#blocks = new Map();		// address -> bytes, the last used one at the end
	#used = new Map();			// address -> what to ask for the next time
	#copies = new Map();		// path -> bytes, or null for none. To be sent
	#sending = null;
	#roots = new Map();			// nodes, by name
	#FS;
	#missing;		// the error for it, as the engine tries many names

	// what the server has told about a session
	constructor( session, { blockSize, folders, writable } ) {
		this.#session = session;
		this.#blockSize = blockSize;
		this.#folders = folders;
		this.#writable = writable;
	}

	// The same for another program, with the files as they are now
	forAnother( { folders } ) {
		const files = new ServerFiles( this.#session,
			{ blockSize: this.#blockSize, folders, writable: [] } );
		files.#blocks = this.#blocks;
		return files;
	}

	/*
	 * Blocks
	 */

	#keep( address, bytes ) {
		this.#blocks.delete( address );
		this.#blocks.set( address, bytes );
		if ( this.#blocks.size > MOST_BLOCKS ) {
			this.#blocks.delete( this.#blocks.keys().next().value );
		}
		return bytes;
	}

	// If somebody has written the file just now, it is the block of the new one
	#block( node, number ) {
		for ( ;; ) {
			const { root, file } = node;
			const address = blockAddress( root, file, number );
			if ( !this.#used.has( address ) ) {
				this.#used.set( address, [ root, file.path, number ] );
			}
			if ( this.#blocks.has( address ) ) {
				return this.#keep( address, this.#blocks.get( address ) );
			}

			const { status, responseText } = request( "GET", address );
			if ( status === 200 ) {
				return this.#keep( address, bytesOf( responseText ) );
			}
			if ( status !== 409 || root !== "project" ) {
				throw new Error( `${ address }: ${ status }` );
			}
			this.apply( { changed: [ jsonOf( responseText ) ], removed: [] } );
		}
	}

	// [ root, path, block ] of all that was read until now
	get used() {
		return [ ...this.#used.values() ];
	}

	// Load what is in such a list, if it is still there. Tells the part that is
	// done, 0 to 1
	async load( used, onProgress ) {
		const wanted = [];
		for ( const [ root, path, block ] of used ) {
			const file = this.#folders[ root ]?.find( ( file ) =>
				file.path === path );
			if ( file && block * this.#blockSize < file.size ) {
				wanted.push( blockAddress( root, file, block ) );
			}
		}

		let done = 0;
		const queue = wanted.values();
		const work = async () => {
			for ( const address of queue ) {
				const answer = await fetch( address );
				if ( answer.ok ) {		// or whoever needs it asks again
					this.#keep( address,
						new Uint8Array( await answer.arrayBuffer() ) );
				}
				onProgress( ++done / wanted.length );
			}
		};
		await Promise.all( Array.from( { length: PARALLEL }, work ) );
	}

	/*
	 * Nodes
	 */

	// Each folder of the server at `/<name>`
	mount( FS ) {
		this.#FS = FS;
		for ( const [ root, files ] of Object.entries( this.#folders ) ) {
			const mount = () => {
				const top = this.#node( null, "/", FOLDER, root );
				this.#roots.set( root, top );
				for ( const file of files ) {
					this.#add( top, file );
				}
				return top;
			};
			FS.mkdir( `/${ root }` );
			FS.mount( { mount }, {}, `/${ root }` );
		}
	}

	#fail( error ) {
		return new this.#FS.ErrnoError( error );
	}

	#node( parent, name, mode, root = parent.root ) {
		const access = root === "project" ? 0o777 : 0o555;
		const node = this.#FS.createNode( parent, name, mode | access, 0 );
		node.root = root;
		node.node_ops = this.#nodeOps;
		node.stream_ops = this.#streamOps;
		if ( mode === FOLDER ) {
			node.children = new Map();
		}
		parent?.children.set( name, node );
		return node;
	}

	// A file that the server has told of, which may be there already
	#add( top, file ) {
		const parts = file.path.split( "/" );
		const name = parts.pop();
		let folder = top;
		for ( const part of parts ) {
			folder = folder.children.get( part )
				?? this.#node( folder, part, FOLDER );
		}

		const node = folder.children.get( name ) ?? this.#node( folder, name, FILE );
		if ( node.file?.version !== file.version ) {
			node.file = file;
			node.bytes = null;
		}
	}

	#remove( top, path ) {
		let node = top;
		for ( const part of path.split( "/" ) ) {
			node = node?.children?.get( part );
		}
		if ( node?.file ) {
			node.parent.children.delete( node.name );
			this.#FS.hashRemoveNode( node );
		}
	}

	#pathOf( node ) {
		return node.parent === node
			? "" : [ this.#pathOf( node.parent ), node.name ]
				.filter( Boolean ).join( "/" );
	}

	/*
	 * What others have changed
	 */

	// Copies are ours alone, and may be newer here
	apply( { changed, removed } ) {
		const top = this.#roots.get( "project" );
		if ( !top ) {
			const others = this.#folders.project.filter( ( { path } ) =>
				!removed.includes( path )
					&& !changed.some( ( file ) => file.path === path ) );
			this.#folders.project = [ ...others, ...changed ];
			return;
		}

		for ( const file of changed ) {
			if ( !file.path.startsWith( COPIES ) ) {
				this.#add( top, file );
			}
		}
		for ( const path of removed ) {
			if ( !path.startsWith( COPIES ) ) {
				this.#remove( top, path );
			}
		}
	}

	// All files of the project as they are now, after a time without news
	applyAll( { folders: { project } } ) {
		if ( !this.#roots.size ) {
			this.#folders.project = project;
			return;
		}

		const there = new Set( project.map( ( { path } ) => path ) );
		const removed = [];
		const walk = ( node ) => {
			if ( node.file && !there.has( node.file.path ) ) {
				removed.push( node.file.path );
			}
			node.children?.forEach( walk );
		};
		walk( this.#roots.get( "project" ) );
		this.apply( { changed: project, removed } );
	}

	/*
	 * Writing
	 */

	#changeAddress( path, base ) {
		return `files/project/${ encode( path ) }?`
			+ new URLSearchParams( { session: this.#session, base } );
	}

	// PUT or DELETE a file that was `base` before. Returns what the server says
	// it is now, or fails like a disk
	#change( method, path, base, bytes ) {
		if ( !this.#writable.some( ( folder ) => path.startsWith( folder ) ) ) {
			throw this.#fail( EACCES );
		}
		if ( path.startsWith( COPIES ) ) {
			this.#copies.delete( path );		// the order counts
			this.#copies.set( path, bytes?.slice() ?? null );
			this.#sending ??= this.#sendCopies();
			return null;
		}

		let answer;
		try {
			answer = request(
				method, this.#changeAddress( path, base?.version ?? "" ), bytes );
		} catch ( error ) {
			console.warn( error );
			throw this.#fail( EIO );
		}

		const { status, responseText } = answer;
		if ( status === 409 ) {
			// the editor will see that it is another one now, and ask
			const now = jsonOf( responseText );
			this.apply( now ? { changed: [ now ], removed: [] }
				: { changed: [], removed: [ path ] } );
			throw this.#fail( EBUSY );
		}
		if ( status !== 200 ) {
			console.warn( `${ path }: ${ responseText }` );
			throw this.#fail( EIO );
		}
		return jsonOf( responseText );
	}

	async #sendCopies() {
		while ( this.#copies.size ) {
			const [ path, bytes ] = this.#copies.entries().next().value;
			const answer = await fetch( this.#changeAddress( path, "" ), {
				method: bytes ? "PUT" : "DELETE",
				body: bytes,
				keepalive: !bytes || bytes.length < KEPT_ALIVE,
			} ).catch( () => null );

			// without the server it stays for the next time
			if ( !answer || answer.status === 410 ) {
				break;
			}
			if ( this.#copies.get( path ) === bytes ) {
				this.#copies.delete( path );
			}
		}
		this.#sending = null;
	}

	// The server is back
	sendCopies() {
		this.#sending ??= this.#sendCopies();
	}

	#save( node ) {
		const path = this.#pathOf( node );
		node.file = this.#change( "PUT", path, node.file,
			node.bytes.subarray( 0, node.size ) )
			?? { path, size: node.size, modified: Date.now() };
		node.isChanged = false;
	}

	// The bytes in memory, with room for so many
	#open( node, size ) {
		if ( !node.bytes ) {
			const old = node.file && size ? node.file.size : 0;
			const bytes = new Uint8Array( Math.max( old, size ) );
			node.size = this.#read( node, bytes, 0, old, 0 );
			node.bytes = bytes;
		}
		if ( node.bytes.length < size ) {
			const larger = new Uint8Array( Math.max( size, node.size * 2 ) );
			larger.set( node.bytes.subarray( 0, node.size ) );
			node.bytes = larger;
		}
	}

	// Returns how much there was, a file may be shorter by now
	#read( node, buffer, offset, length, position ) {
		const end = position + length;
		let at = position;
		while ( at < end ) {
			const start = at % this.#blockSize;
			let block;
			try {
				block = this.#block( node, ( at - start ) / this.#blockSize );
			} catch ( error ) {
				console.error( error );
				throw this.#fail( EIO );
			}
			const part = block.subarray( start, start + end - at );
			if ( !part.length ) {
				break;
			}
			buffer.set( part, offset + at - position );
			at += part.length;
		}
		return at - position;
	}

	/*
	 * What Emscripten asks
	 */

	#nodeOps = {
		getattr: ( node ) => {
			const time = new Date( node.file?.modified ?? 0 );
			const size = sizeOf( node );
			return {
				dev: 1, ino: node.id, mode: node.mode, nlink: 1, uid: 0, gid: 0,
				rdev: 0, size, atime: time, mtime: time, ctime: time,
				blksize: 4096, blocks: Math.ceil( size / 4096 ),
			};
		},
		setattr: ( node, { size } ) => {
			if ( size !== undefined ) {
				this.#open( node, size );
				node.bytes.fill( 0, node.size, size );
				node.size = size;
				node.isChanged = true;
			}
		},

		// those that are there are known to FS already
		lookup: () => {
			throw this.#missing ??= this.#fail( ENOENT );
		},
		readdir: ( { children } ) => [ ".", "..", ...children.keys() ],

		mknod: ( parent, name, mode ) => {
			const isFolder = ( mode & 0o170000 ) === FOLDER;
			const node = this.#node( parent, name, isFolder ? FOLDER : FILE );
			if ( !isFolder ) {
				this.#open( node, 0 );
				node.isChanged = true;
			}
			return node;
		},

		// How a file is saved: a new one with another name takes its place
		rename: ( node, folder, name ) => {
			const old = folder.children.get( name );
			if ( node.children || old?.children ) {
				throw this.#fail( EACCES );
			}

			const path = this.#pathOf( { parent: folder, name } );
			this.#open( node, sizeOf( node ) );
			const file = this.#change( "PUT", path, old?.file,
				node.bytes.subarray( 0, node.size ) );
			if ( node.file ) {
				this.#change( "DELETE", node.file.path, node.file );
			}

			node.file = file ?? { path, size: node.size, modified: Date.now() };
			node.isChanged = false;
			node.parent.children.delete( node.name );
			folder.children.set( name, node );
			node.name = name;
		},

		unlink: ( folder, name ) => {
			const { file } = folder.children.get( name );
			if ( file ) {
				this.#change( "DELETE", file.path, file );
			}
			folder.children.delete( name );
		},
		rmdir: ( folder, name ) => {
			if ( folder.children.get( name ).children.size ) {
				throw this.#fail( ENOTEMPTY );
			}
			folder.children.delete( name );
		},
	};

	#streamOps = {
		llseek: ( { position, node }, offset, whence ) =>
			offset + [ 0, position, sizeOf( node ) ][ whence ],

		read: ( { node }, buffer, offset, length, position ) => {
			const count =
				Math.max( 0, Math.min( length, sizeOf( node ) - position ) );
			if ( !node.bytes ) {
				return this.#read( node, buffer, offset, count, position );
			}
			buffer.set(
				node.bytes.subarray( position, position + count ), offset );
			return count;
		},
		write: ( { node }, buffer, offset, length, position ) => {
			this.#open( node, position + length );
			node.bytes.set( buffer.subarray( offset, offset + length ), position );
			node.size = Math.max( node.size, position + length );
			node.isChanged = true;
			return length;
		},

		// One that is about to be renamed is nobody else's business
		close: ( { node } ) => {
			if ( node.isChanged && !node.name.endsWith( ".tmp" ) ) {
				this.#save( node );
			}
		},
	};
}
