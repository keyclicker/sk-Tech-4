// The mouse of a game in a page. The engine asks SDL for it, SDL asks the
// browser, and Esc takes it back without asking anyone.

export class Mouse {
	#canvas;
	#onChange;
	#engine = null;

	// onChange( isFree ) hears whether the player has to click to go on
	constructor( canvas, onChange ) {
		this.#canvas = canvas;
		this.#onChange = onChange;

		document.addEventListener( "pointerlockchange", () => {
			if ( !this.#isTaken ) {
				this.#engine?.loseMouse();
			}
		} );
	}

	get #isTaken() {
		return document.pointerLockElement === this.#canvas;
	}

	// With an engine that runs, or null when it has ended
	share( engine ) {
		this.#engine = engine;
		this.#follow();
	}

	#follow() {
		if ( this.#engine ) {
			this.#onChange( this.#engine.isMouseWanted() && !this.#isTaken );
			requestAnimationFrame( () => this.#follow() );
		}
	}

	async take() {
		// a button that keeps the focus would answer to Enter and space
		document.activeElement.blur();

		try {
			await this.#canvas.requestPointerLock();
		} catch {
			// right after Esc the browser refuses, the next click will do
		}
	}
}
