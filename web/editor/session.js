// Works on the project of the server, as the only one: takes it, hears what
// others do to its files, and takes it again when the server was away.

const AGAIN = 2_000;			// ms, between two tries
const LEAVING = 3_000;			// ms, until a page that was just closed is gone

const pause = ( ms ) => new Promise( ( done ) => setTimeout( done, ms ) );

// Somebody else has the project, since then
export class TakenError extends Error {
	constructor( since ) {
		super( "somebody works on the project" );
		this.since = new Date( since );
	}
}

export class Session {
	id = crypto.randomUUID();

	// Returns what the server knows of the files
	async take( insists = false ) {
		const start = Date.now();
		for ( ;; ) {
			const answer = await fetch( "api/session", {
				method: "POST",
				body: JSON.stringify( { id: this.id, insists } ),
			} );
			if ( answer.ok ) {
				return answer.json();
			}
			if ( answer.status !== 423 ) {
				throw new Error( await answer.text() );
			}

			// it may be this page, before it was loaded again
			if ( Date.now() - start > LEAVING ) {
				throw new TakenError( ( await answer.json() ).since );
			}
			await pause( 500 );
		}
	}

	// One of the jobs of the server, until it is over or the signal ends it.
	// Tells what is printed, line by line
	async run( job, signal, onLine ) {
		const answer = await fetch( `api/jobs?session=${ this.id }`, {
			method: "POST", body: JSON.stringify( job ), signal } );
		if ( !answer.ok ) {
			throw new Error( await answer.text() );
		}

		let rest = "";
		const text = answer.body.pipeThrough( new TextDecoderStream );
		for ( const reader = text.getReader(); ; ) {
			const { value, done } = await reader.read();
			if ( done ) {
				break;
			}
			const lines = ( rest + value ).split( "\n" );
			rest = lines.pop();
			lines.forEach( onLine );
		}
		onLine( rest );
	}

	/*
	 * Hear of it from now on:
	 *
	 *   onFiles( { changed, removed } )   what others did
	 *   onAway( why )                     the server doesn't answer
	 *   onBack( files )                   it does again, as from `take`
	 *   onTaken()                         that was it
	 */
	listen( on ) {
		const events = new EventSource( `api/events?session=${ this.id }` );
		events.addEventListener( "files", ( { data } ) =>
			on.onFiles( JSON.parse( data ) ) );
		events.addEventListener( "taken", () => {
			events.close();
			on.onTaken();
		} );
		events.addEventListener( "error", () => {
			events.close();
			this.#comeBack( on );
		} );
	}

	async #comeBack( on ) {
		for ( ;; ) {
			try {
				const files = await this.take();
				on.onBack( files );
				this.listen( on );
				return;
			} catch ( error ) {
				if ( error instanceof TakenError ) {
					on.onTaken();
					return;
				}
				on.onAway( error.message );
			}
			await pause( AGAIN );
		}
	}
}
