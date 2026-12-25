// Who works on the project. One at a time: two would save over each other.
//
// A page makes up an id, takes the project with it and keeps a stream open, on
// which it hears of what others do. While the stream is there nobody else gets
// the project, unless they insist.

const JUST_NOW = 5_000;		// ms, in which a page opens its stream
const PING = 15_000;		// finds out that the other end is gone

export class Session {
	#holder = null;

	// Null if the project is taken now, or since when it is
	take( id, insists ) {
		const holder = this.#holder;
		if ( holder && holder.id !== id ) {
			const isBusy = holder.stream
				|| !holder.wasHere && Date.now() - holder.since < JUST_NOW;
			if ( isBusy && !insists ) {
				return holder.since;
			}
			this.tell( "taken", {} );
			Session.#hangUp( holder );
		}
		if ( holder?.id !== id ) {
			this.#holder = { id, since: Date.now(), stream: null, ping: null };
		}
		return null;
	}

	isHeldBy( id ) {
		return this.#holder !== null && this.#holder.id === id;
	}

	get isWatched() {
		return Boolean( this.#holder?.stream );
	}

	// Server-sent events, until one side ends it
	listen( response, headers ) {
		const holder = this.#holder;
		Session.#hangUp( holder );
		holder.stream = response;
		holder.wasHere = true;

		response.writeHead( 200, { ...headers,
			"Content-Type": "text/event-stream", "Cache-Control": "no-store" } );
		response.write( ": welcome\n\n" );

		holder.ping =
			setInterval( () => response.write( ": ping\n\n" ), PING );
		response.on( "close", () => {
			if ( holder.stream === response ) {
				Session.#hangUp( holder );
			}
		} );
	}

	// Nothing may be written after the end, and it can take long until the
	// stream is closed
	static #hangUp( holder ) {
		clearInterval( holder.ping );
		holder.stream?.end();
		holder.stream = null;
	}

	tell( event, data ) {
		this.#holder?.stream?.write(
			`event: ${ event }\ndata: ${ JSON.stringify( data ) }\n\n` );
	}
}
