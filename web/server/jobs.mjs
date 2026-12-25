// The programs that a page can start, which is sk4 and nothing else.
//
// A page chooses a line of the table and a map. There is no shell, and a map
// can't be taken for an option: it begins with `maps/`.

import { spawn } from "node:child_process";

import { SharedFolder } from "./files.mjs";

const COMMANDS = {
	compile: ( map ) => [ "map", "compile", map ],
};

const isMap = ( map ) => typeof map === "string" && /^maps\/.+\.map$/.test( map )
	&& SharedFolder.isPlain( map );

export class Jobs {
	#sk4;
	#folders;
	#child = null;

	// `project` and `data` are folders
	constructor( { sk4, project, data } ) {
		this.#sk4 = sk4;
		this.#folders = [ "--project", project, "--data", data ];
	}

	get isBusy() {
		return this.#child !== null;
	}

	// The arguments of sk4, null if this can't be started
	commandOf( { kind, map } ) {
		return Object.hasOwn( COMMANDS, kind ) && isMap( map )
			? [ ...COMMANDS[ kind ]( map ), ...this.#folders ] : null;
	}

	// Send what it prints as it comes, and its answer as the last line. If
	// nobody listens any more it ends
	run( command, response ) {
		const child = this.#child = spawn( this.#sk4, command, {
			stdio: [ "ignore", "pipe", "pipe" ],
			detached: true,		// a group, for the programs that it starts
		} );

		const answer = [];
		child.stdout.on( "data", ( part ) => answer.push( part ) );
		child.stderr.pipe( response, { end: false } );

		response.on( "close", () => this.#kill( child ) );
		child.on( "error", ( error ) => {
			console.error( error );
			this.#kill( child );
			response.end();
		} );
		child.on( "close", () => {
			this.#child = this.#child === child ? null : this.#child;
			response.end( Buffer.concat( answer ) );
		} );
	}

	#kill( child ) {
		if ( this.#child !== child ) {
			return;
		}
		this.#child = null;
		try {
			process.kill( -child.pid, "SIGKILL" );
		} catch {
			// it has ended by itself, or never began
		}
	}

	stop() {
		if ( this.#child ) {
			this.#kill( this.#child );
		}
	}
}
