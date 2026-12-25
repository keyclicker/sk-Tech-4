// A folder whose files a page may read, and nothing outside of it.
//
// A path has `/` between its parts and is looked up in the list of what is
// there, so one with `..` in it or an absolute one finds nothing. A link that
// leads out of the folder isn't in the list.

import { createHash, randomUUID } from "node:crypto";
import {
	mkdir, open, readdir, realpath, rename, rm, stat, writeFile,
} from "node:fs/promises";
import { basename, dirname, join, sep } from "node:path";

// Another one after every write, whatever the clock says
function versionOf( { dev, ino, size, mtimeNs, ctimeNs } ) {
	return createHash( "sha256" )
		.update( [ dev, ino, size, mtimeNs, ctimeNs ].join() )
		.digest( "base64url" ).slice( 0, 16 );
}

export const statOf = ( file ) => stat( file, { bigint: true } );

// Somebody else has written the file. `now` is what it is, or null
export class ChangedError extends Error {
	constructor( now ) {
		super( "somebody else has changed the file" );
		this.now = now;
	}
}

export class SharedFolder {
	files = new Map();		// what is there: path -> { path, size, ... }
	outside = [];			// links that lead out of it
	#turn = Promise.resolve();

	// `isWanted( path )` decides about files and folders, folders have a `/`
	// at the end. `isWritable( path )` is about files
	static async open(
		folder, isWanted = () => true, isWritable = () => false ) {
		const shared = new SharedFolder;
		shared.root = await realpath( folder );
		shared.isWanted = isWanted;
		shared.isWritable = isWritable;
		await shared.look();
		return shared;
	}

	// One after another: a list that is old when it is done would hide a write
	#inTurn( work ) {
		const result = this.#turn.then( work );
		this.#turn = result.catch( () => {} );
		return result;
	}

	has( file ) {
		return file === this.root || file.startsWith( this.root + sep );
	}

	// Look again what is there. Tells what somebody else has done to it
	look() {
		return this.#inTurn( async () => {
			const files = new Map();
			this.outside = [];
			await this.#walk( "", [ this.root ], files );

			const before = this.files;
			this.files = files;
			return {
				changed: [ ...files.values() ].filter( ( { path, version } ) =>
					before.get( path )?.version !== version ),
				removed: [ ...before.keys() ].filter( ( path ) =>
					!files.has( path ) ),
			};
		} );
	}

	async #walk( folder, parents, files ) {
		const entries = await readdir( parents.at( -1 ), { withFileTypes: true } )
			.catch( () => [] );		// it is gone, or not for us

		await Promise.all( entries.map( async ( entry ) => {
			const path = folder + entry.name;
			let file = join( parents.at( -1 ), entry.name );
			let isFolder = entry.isDirectory();

			try {
				if ( entry.isSymbolicLink() ) {
					file = await realpath( file );
					isFolder = ( await stat( file ) ).isDirectory();
				}
				if ( !this.isWanted( isFolder ? `${ path }/` : path ) ) {
					return;
				}
				if ( !this.has( file ) ) {
					this.outside.push( path );
				} else if ( isFolder ) {
					// a link to a folder above has no end
					if ( !parents.includes( file ) ) {
						await this.#walk(
							`${ path }/`, [ ...parents, file ], files );
					}
				} else {
					const info = await statOf( file );
					if ( info.isFile() ) {
						files.set( path, SharedFolder.describe( path, info ) );
					}
				}
			} catch {
				// it was removed while we looked
			}
		} ) );
	}

	static describe( path, info ) {
		return {
			path,
			size: Number( info.size ),
			modified: Number( info.mtimeMs ),
			version: versionOf( info ),
		};
	}

	// Some bytes of a file. Null if there is no such file, and a ChangedError
	// if it isn't this version any more
	async read( path, version, offset, length ) {
		if ( !this.files.has( path ) || !( offset >= 0 ) ) {
			return null;
		}

		const name = join( this.root, path );
		const file = await open( name ).catch( () => null );
		if ( !file ) {
			return null;
		}
		try {
			// a link may be another one since we looked
			if ( !this.has( await realpath( name ) ) ) {
				return null;
			}
			const entry = SharedFolder.describe(
				path, await file.stat( { bigint: true } ) );
			if ( entry.version !== version ) {
				throw new ChangedError( entry );
			}

			const size = Math.min( length, Math.max( 0, entry.size - offset ) );
			const bytes = Buffer.alloc( size );
			let done = 0;
			while ( done < size ) {
				const { bytesRead } =
					await file.read( bytes, done, size - done, offset + done );
				if ( !bytesRead ) {
					return null;
				}
				done += bytesRead;
			}
			return bytes;
		} finally {
			await file.close();
		}
	}

	/*
	 * Writing
	 */

	// Where a file is to be written, with the folder for it. A link stays a
	// link, what it points to is written, if that is inside. Null if it isn't
	async #place( path ) {
		if ( !SharedFolder.isPlain( path ) || !this.isWritable( path ) ) {
			return null;
		}

		const parts = path.split( "/" );
		let folder = this.root;
		for ( const part of parts.slice( 0, -1 ) ) {
			await mkdir( join( folder, part ) ).catch( ( error ) => {
				if ( error.code !== "EEXIST" ) {
					throw error;
				}
			} );
			folder = await realpath( join( folder, part ) );
			if ( !this.has( folder ) ) {
				return null;
			}
		}

		const name = join( folder, parts.at( -1 ) );
		const file = await realpath( name ).catch( () => name );
		return this.has( file ) ? file : null;
	}

	// `base` is the version that the writer has seen, "" if there was no file
	// and null if it is all the same
	async #check( file, path, base ) {
		const info = await statOf( file ).catch( () => null );
		const now = info?.isFile() ? SharedFolder.describe( path, info ) : null;
		if ( info && !now || base !== null && base !== ( now?.version ?? "" ) ) {
			throw new ChangedError( now );
		}
		return info;
	}

	// Null if it isn't allowed, or the file as it is now
	write( path, base, bytes ) {
		return this.#inTurn( async () => {
			const file = await this.#place( path );
			if ( !file ) {
				return null;
			}
			const old = await this.#check( file, path, base );

			// who reads it sees all of the old one or all of the new one
			const temporary = join( dirname( file ),
				`.${ basename( file ) }.${ randomUUID() }.tmp` );
			try {
				await writeFile( temporary, bytes, {
					flag: "wx", mode: old ? Number( old.mode ) & 0o777 : 0o666 } );
				await rename( temporary, file );
			} catch ( error ) {
				await rm( temporary, { force: true } );
				throw error;
			}

			const entry = SharedFolder.describe( path, await statOf( file ) );
			this.files.set( path, entry );
			return entry;
		} );
	}

	remove( path, base ) {
		return this.#inTurn( async () => {
			if ( !this.isWritable( path ) ) {
				return false;
			}
			if ( !this.files.has( path ) ) {
				if ( base === null ) {
					return true;
				}
				throw new ChangedError( null );
			}

			const file = await this.#place( path );
			if ( !file ) {
				return false;
			}
			await this.#check( file, path, base );
			await rm( file, { force: true } );
			this.files.delete( path );
			return true;
		} );
	}

	// A path of names, which no system takes for anything else
	static isPlain( path ) {
		return path.split( "/" ).every( ( part ) =>
			/^[^\\:*?"<>|\p{Cc}]{1,200}$/u.test( part ) && !/^\.+$/.test( part ) );
	}
}

/*
 * What of the game and of a project a page gets to see
 */

const GAMES = [ "base", "d3xp", "demo" ];
const PRIVATE = [ "doomkey", "xpkey", "savegames/" ];

const isHidden = ( path ) => /(^|\/)\./.test( path );

export function isGameData( path ) {
	const [ game, ...rest ] = path.toLowerCase().split( "/" );

	return GAMES.includes( game ) && rest.length > 0 && !isHidden( path )
		&& !PRIVATE.includes( rest.join( "/" ) );
}

// Copies of what isn't saved, see idEditRecovery
export const UNSAVED = ".sk4/unsaved/";

export const isUnsaved = ( path ) =>
	path.startsWith( UNSAVED ) && !isHidden( path.slice( UNSAVED.length ) );

// `content` is the folder of the project that the engine reads
export const isContent = ( content ) => ( path ) =>
	path.startsWith( `${ content }/` ) && !isHidden( path );
