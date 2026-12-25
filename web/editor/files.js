// The files of the server as a file system of Emscripten.
//
// The engine reads a pack here and there, and waits for each read. So a file is
// loaded in blocks when somebody reads them, with a request that waits as well.
// What was needed the last time is loaded before, all at once. The browser's
// cache keeps the blocks, their address has the version of the file.

// how many requests are open at the same time, a browser has six by itself
const PARALLEL = 6;

// Of blocks in memory. What is dropped comes from the browser's cache again
const MOST_BLOCKS = 2048;

// from errno.h of Emscripten
const EACCES = 2;
const EIO = 29;
const ENOENT = 44;
const EROFS = 69;

const FOLDER_MODE = 0o40555;
const FILE_MODE = 0o100444;

const addressOf = ( { root, path, version }, block ) =>
	`files/${ root }/${ path.split( "/" ).map( encodeURIComponent ).join( "/" ) }`
		+ `?version=${ version }&block=${ block }`;

// Wait for some bytes. A page may only ask for text then: this one has a
// character for each byte
function requestBytes( address ) {
	const request = new XMLHttpRequest;
	request.open( "GET", address, false );
	request.overrideMimeType( "text/plain; charset=x-user-defined" );
	request.send();
	if ( request.status !== 200 ) {
		throw new Error( `${ address }: ${ request.status }` );
	}

	const text = request.responseText;
	const bytes = new Uint8Array( text.length );
	for ( let i = 0; i < bytes.length; i++ ) {
		bytes[ i ] = text.charCodeAt( i );
	}
	return bytes;
}

export class ServerFiles {
	#blockSize;
	#folders;
	#blocks = new Map();		// address -> bytes, the last used one at the end
	#used = new Map();			// address -> what to ask for the next time
	#FS;
	#missing;		// the error for it, as the engine tries many names

	// what the server has told, see api/files
	constructor( { blockSize, folders } ) {
		this.#blockSize = blockSize;
		this.#folders = folders;
		for ( const [ root, files ] of Object.entries( folders ) ) {
			for ( const file of files ) {
				file.root = root;
			}
		}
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

	#block( file, number ) {
		const address = addressOf( file, number );
		if ( !this.#used.has( address ) ) {
			this.#used.set( address, [ file.root, file.path, number ] );
		}
		return this.#keep( address,
			this.#blocks.get( address ) ?? requestBytes( address ) );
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
				wanted.push( addressOf( file, block ) );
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
	 * The file system
	 */

	// Each folder of the server at `/<name>`
	mount( FS ) {
		this.#FS = FS;
		for ( const [ root, files ] of Object.entries( this.#folders ) ) {
			FS.mkdir( `/${ root }` );
			FS.mount( { mount: () => this.#tree( files ) }, {}, `/${ root }` );
		}
	}

	#fail( error ) {
		return new this.#FS.ErrnoError( error );
	}

	#tree( files ) {
		const top = this.#node( null, "/", FOLDER_MODE );
		for ( const file of files ) {
			const parts = file.path.split( "/" );
			const name = parts.pop();
			let folder = top;
			for ( const part of parts ) {
				folder = folder.children.get( part )
					?? this.#node( folder, part, FOLDER_MODE );
			}
			this.#node( folder, name, FILE_MODE ).file = file;
		}
		return top;
	}

	#node( parent, name, mode ) {
		const node = this.#FS.createNode( parent, name, mode, 0 );
		node.node_ops = this.#nodeOps;
		node.stream_ops = this.#streamOps;
		if ( this.#FS.isDir( mode ) ) {
			node.children = new Map();
		}
		parent?.children.set( name, node );
		return node;
	}

	#nodeOps = {
		getattr: ( { id, mode, file } ) => {
			const time = new Date( file?.modified ?? 0 );
			const size = file?.size ?? 0;
			return {
				dev: 1, ino: id, mode, nlink: 1, uid: 0, gid: 0, rdev: 0, size,
				atime: time, mtime: time, ctime: time,
				blksize: 4096, blocks: Math.ceil( size / 4096 ),
			};
		},
		// those that are there are known to FS already
		lookup: () => {
			throw this.#missing ??= this.#fail( ENOENT );
		},
		readdir: ( { children } ) => [ ".", "..", ...children.keys() ],
		mknod: () => {
			throw this.#fail( EROFS );
		},
	};

	#streamOps = {
		llseek: ( stream, offset, whence ) => offset
			+ [ 0, stream.position, stream.node.file?.size ][ whence ],

		read: ( { node: { file } }, buffer, offset, length, position ) => {
			const end = Math.min( position + length, file.size );
			let at = position;
			while ( at < end ) {
				const start = at % this.#blockSize;
				let block;
				try {
					block = this.#block( file, ( at - start ) / this.#blockSize );
				} catch ( error ) {
					console.error( error );
					throw this.#fail( EIO );
				}
				const part = block.subarray( start, start + end - at );
				buffer.set( part, offset + at - position );
				at += part.length;
			}
			return Math.max( 0, end - position );
		},
		write: () => {
			throw this.#fail( EACCES );
		},
	};
}
