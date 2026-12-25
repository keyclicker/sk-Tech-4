// A folder whose files a page may read, and nothing outside of it.
//
// A path has `/` between its parts and is looked up in the list of what is
// there, so one with `..` in it or an absolute one finds nothing. A link that
// leads out of the folder isn't in the list.

import { createHash } from "node:crypto";
import { open, readdir, realpath, stat } from "node:fs/promises";
import { join, sep } from "node:path";

// Another one after every write, whatever the clock says
function versionOf( { dev, ino, size, mtimeNs, ctimeNs } ) {
	return createHash( "sha256" )
		.update( [ dev, ino, size, mtimeNs, ctimeNs ].join() )
		.digest( "base64url" ).slice( 0, 16 );
}

export const statOf = ( file ) => stat( file, { bigint: true } );

export class SharedFolder {
	files = new Map();		// what is there: path -> { path, size, ... }
	outside = [];			// links that lead out of it

	// `isWanted( path )` decides about files and folders, folders have a `/`
	// at the end
	static async open( folder, isWanted = () => true ) {
		const shared = new SharedFolder;
		shared.root = await realpath( folder );
		shared.isWanted = isWanted;
		await shared.look();
		return shared;
	}

	has( file ) {
		return file === this.root || file.startsWith( this.root + sep );
	}

	// Look again what is there
	async look() {
		const files = new Map();
		this.outside = [];
		await this.#walk( "", [ this.root ], files );
		this.files = files;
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

	// Some bytes of a file. Null if there is no such file, or not in this
	// version any more
	async read( path, version, offset, length ) {
		const entry = this.files.get( path );
		if ( !entry || entry.version !== version || !( offset >= 0 ) ) {
			return null;
		}

		const name = join( this.root, path );
		const file = await open( name ).catch( () => null );
		if ( !file ) {
			return null;
		}
		try {
			// a link may be another one since we looked
			if ( versionOf( await file.stat( { bigint: true } ) ) !== version
				|| !this.has( await realpath( name ) ) ) {
				return null;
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

// `content` is the folder of the project that the engine reads
export const isProjectFile = ( content ) => ( path ) =>
	path === "project.json"
	|| path.startsWith( `${ content }/` ) && !isHidden( path );
