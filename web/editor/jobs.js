// What the editor starts: a compile on the server, and the game in a frame over
// the editor. See editor/web/EditorPageJobs.cpp.

// what sk4 and a game answer to `exit`
const FAILED = 1;

export class Jobs {
	#session;
	#files;
	#canvas;		// of the editor, which gets the keys back
	#current = null;

	constructor( session, files, canvas ) {
		this.#session = session;
		this.#files = files;
		this.#canvas = canvas;
	}

	get isPlaying() {
		return Boolean( this.#current?.frame );
	}

	// job: kind, map, args for the game, onLine( text ), onEnd( code )
	async start( job ) {
		this.stop();
		const current = this.#current = { abort: new AbortController };
		const isStopped = () => this.#current !== current;

		const tell = ( line ) => isStopped() || job.onLine( line );
		const end = ( code ) => {
			if ( !isStopped() ) {
				this.#close();
				job.onEnd( code );
			}
		};
		try {
			if ( job.kind === "compile" ) {
				const { kind, map } = job;
				await this.#session.run(
					{ kind, map }, current.abort.signal, tell );
			}

			// what the compiler has written, or somebody else just now
			const now = await this.#session.take();
			if ( isStopped() ) {
				return;
			}
			this.#files.applyAll( now );

			if ( job.kind === "play" ) {
				this.#play( current, {
					args: job.args,
					files: this.#files.forAnother( now ),
					onLine: tell,
					onEnd: end,
				} );
			} else {
				end( 0 );
			}
		} catch ( error ) {
			tell( JSON.stringify(
				{ ok: false, error: { message: error.message } } ) );
			end( FAILED );
		}
	}

	#play( current, game ) {
		const frame = current.frame = document.createElement( "iframe" );
		frame.id = "game";
		frame.title = "The game";
		frame.allow = "autoplay; fullscreen; keyboard-lock";
		frame.src = "play.html";
		frame.addEventListener( "load", () => {
			frame.focus();
			frame.contentWindow.play( game );
		} );
		document.body.append( frame );
	}

	#close() {
		const { abort, frame } = this.#current;
		this.#current = null;
		abort.abort();
		if ( frame ) {
			frame.remove();
			this.#canvas.focus();
		}
	}

	stop() {
		if ( this.#current ) {
			this.#close();
		}
	}
}
