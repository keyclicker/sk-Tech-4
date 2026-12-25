// The level editor in a browser, for the project in a folder of this machine.
//
//   node web/edit.mjs [project] [options]
//
//   --data <folder>       the game, as for sk4
//   --port <8090>         where to listen, 0 takes any
//   --address <127.0.0.1> another one needs the token that is printed
//   --origin <https://…>  what a proxy in front of us shows to browsers
//   --tools <folder>      the build with sk4, build/linux-release
//   --pages <folder>      the build of the web, build/web-release
//
// A browser gives WebGPU only to https:// and to this machine itself. From
// another one use a tunnel, `ssh -L 8090:localhost:8090 <host>`, or a proxy.

import { execFile } from "node:child_process";
import { existsSync } from "node:fs";
import { join, resolve } from "node:path";
import { parseArgs, promisify } from "node:util";

import { EditorServer } from "./server/server.mjs";

const BUILD = join( import.meta.dirname, "../build" );

function fail( text ) {
	console.error( text );
	process.exit( 1 );
}

// sk4 knows where the game and the project are, and whether they are good
async function findProject( sk4, folder, data ) {
	const args = [ "engine", "info", "--output", "json", "--project", folder ];
	if ( data ) {
		args.push( "--data", resolve( data ) );
	}

	const { stdout } = await promisify( execFile )( sk4, args )
		.catch( ( error ) => error );
	let answer;
	try {
		answer = JSON.parse( stdout );
	} catch {
		fail( `${ sk4 } doesn't answer` );
	}
	const { data: game, project } = answer.result ?? {};
	const error = answer.error ?? game.error ?? project.error;
	if ( error ) {
		fail( [ error.message, error.hint ].filter( Boolean ).join( ". " ) );
	}
	if ( !project.path ) {
		fail( `There is no project in ${ folder }. `
			+ "`sk4 project create <folder>` makes one" );
	}
	return { data: game.path, project };
}

const { values, positionals } = parseArgs( {
	allowPositionals: true,
	options: {
		data: { type: "string" },
		port: { type: "string", default: "8090" },
		address: { type: "string", default: "127.0.0.1" },
		origin: { type: "string" },
		tools: { type: "string", default: join( BUILD, "linux-release" ) },
		pages: { type: "string", default: join( BUILD, "web-release" ) },
	},
} );

const sk4 = join( resolve( values.tools ), "sk4" );
const page = join( resolve( values.pages ), "editor-www" );
const engine = join( resolve( values.pages ), "www" );
for ( const [ file, how ] of [
	[ sk4, "build the preset linux-release, or use --tools" ],
	...[ page, engine ].map( ( folder ) => [ join( folder, "index.html" ),
		"build the preset web-release, or use --pages" ] ),
] ) {
	if ( !existsSync( file ) ) {
		fail( `There is no ${ file }: ${ how }` );
	}
}

const { data, project } =
	await findProject( sk4, resolve( positionals[ 0 ] ?? "." ), values.data );

const server = await EditorServer.start( {
	data,
	project,
	page,
	engine,
	sk4,
	address: values.address,
	port: Number( values.port ),
	origin: values.origin,
} ).catch( ( error ) => fail( error.message ) );

for ( const [ name, { outside } ] of Object.entries( server.folders ) ) {
	for ( const path of outside ) {
		console.warn( `Not for the page, as it leads out of the folder: `
			+ `${ name }/${ path }` );
	}
}
// a compiler that is running goes with us
for ( const signal of [ "SIGINT", "SIGTERM", "SIGHUP" ] ) {
	process.on( signal, () => {
		server.close();
		process.exit();
	} );
}

console.log( `${ project.name } on ${ server.url }` );
