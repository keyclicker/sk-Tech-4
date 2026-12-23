// The game data: which of the picked files are packs, and keeping them in the
// browser's private file system (OPFS), so that the next visit needs no files.

const STORE = "packs";

// where the engine looks for a pack: packs/<game>/<name>
export const GAMES = { demo: "Doom 3 demo", base: "Doom 3" };

const PACK_MAGIC = 0x04034b50;		// a zip file

// Sort picked files into packs of the games. Returns [ { game, name, file } ]
export function findPacks( files ) {
	const packs = [];

	for ( const file of files ) {
		const path = ( file.webkitRelativePath || file.name ).toLowerCase();
		const [ name, folder ] = path.split( "/" ).reverse();

		if ( !name.endsWith( ".pk4" ) ) {
			continue;
		}

		if ( name.startsWith( "demo" ) ) {
			packs.push( { game: "demo", name, file } );
		} else if ( !folder || folder === "base" ) {
			packs.push( { game: "base", name, file } );
		}
	}
	return packs;
}

// What is wrong with the picked packs, in words for the player, or null
export async function checkPacks( packs ) {
	if ( !packs.length ) {
		return "There are no Doom 3 packs among these files. Choose the folder " +
			"the game is installed in, or the pk4 files themselves.";
	}

	for ( const { name, file } of packs ) {
		const head = await file.slice( 0, 4 ).arrayBuffer();

		if ( head.byteLength < 4 ||
			new DataView( head ).getUint32( 0, true ) !== PACK_MAGIC ) {
			return `${ name } is damaged or isn't a pack. Copy it again from ` +
				"where you got the game.";
		}
	}

	const hasBase = packs.some( ( { game } ) => game === "base" );
	const hasMain = packs.some( ( { game, name } ) =>
		game === "demo" || name === "pak000.pk4" );

	if ( hasBase && !hasMain ) {
		return "pak000.pk4 is missing. The full game needs every pack of its " +
			"base folder.";
	}
	return null;
}

async function openStore() {
	const root = await navigator.storage.getDirectory();
	return root.getDirectoryHandle( STORE, { create: true } );
}

// The packs that are kept, in the same shape as findPacks returns
export async function loadPacks() {
	const packs = [];
	const store = await openStore();

	for await ( const [ game, folder ] of store.entries() ) {
		for await ( const [ name, handle ] of folder.entries() ) {
			packs.push( { game, name, file: await handle.getFile() } );
		}
	}
	return packs.sort( ( a, b ) => a.name.localeCompare( b.name ) );
}

// Keep the packs. A pack appears whole or not at all. Reports the bytes that
// are done.
export async function storePacks( packs, onProgress ) {
	// ask the browser not to throw them away when the disk fills up
	await navigator.storage.persist?.();

	const store = await openStore();
	let done = 0;

	for ( const { game, name, file } of packs ) {
		const folder = await store.getDirectoryHandle( game, { create: true } );
		const handle = await folder.getFileHandle( name, { create: true } );

		const count = new TransformStream( {
			transform( chunk, controller ) {
				done += chunk.byteLength;
				onProgress( done, name );
				controller.enqueue( chunk );
			},
		} );

		try {
			await file.stream().pipeThrough( count )
				.pipeTo( await handle.createWritable() );
		} catch ( error ) {
			// the empty file that waited for the data
			await folder.removeEntry( name );
			throw error;
		}
	}
}

export async function removePacks() {
	const root = await navigator.storage.getDirectory();
	await root.removeEntry( STORE, { recursive: true } );
}

// The whole pack in memory, read in parts to show progress
export async function readPack( file, onProgress ) {
	const PART = 32 << 20;
	const bytes = new Uint8Array( file.size );

	for ( let at = 0; at < file.size; at += PART ) {
		const part = await file.slice( at, at + PART ).arrayBuffer();

		bytes.set( new Uint8Array( part ), at );
		onProgress( part.byteLength );
	}
	return bytes;
}

// Files of a drop, folders included
export async function droppedFiles( dataTransfer ) {
	const files = [];

	const walk = async ( entry, path ) => {
		if ( entry.isFile ) {
			const file = await new Promise( ( resolve, reject ) =>
				entry.file( resolve, reject ) );

			// a dropped file doesn't know its folder, findPacks wants to
			Object.defineProperty( file, "webkitRelativePath",
				{ value: path + entry.name } );
			files.push( file );
			return;
		}

		// hands out 100 entries at a time
		const reader = entry.createReader();
		let entries;
		do {
			entries = await new Promise( ( resolve, reject ) =>
				reader.readEntries( resolve, reject ) );

			for ( const child of entries ) {
				await walk( child, `${ path }${ entry.name }/` );
			}
		} while ( entries.length );
	};

	// the list is gone after the first await
	const entries = Array.from( dataTransfer.items,
		( item ) => item.webkitGetAsEntry() ).filter( Boolean );

	for ( const entry of entries ) {
		await walk( entry, "" );
	}
	return files;
}
