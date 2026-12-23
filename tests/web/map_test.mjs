// Loads the first map of the demo in the headless web build under Node,
// plays, saves, and loads the save.
//
//   SKTECH4_DATA=<folder with demo/demo00.pk4> \
//       node tests/web/map_test.mjs <engine.mjs>
//
// Skipped without the data, which can't be in the repository.

import { spawnSync } from "node:child_process";
import { mkdtempSync, rmSync } from "node:fs";
import { tmpdir } from "node:os";
import { join } from "node:path";

const SKIPPED = 77;

const engine = process.argv[ 2 ];
const data = process.env.SKTECH4_DATA;

if ( !data ) {
	console.log( "SKTECH4_DATA is not set, skipped" );
	process.exit( SKIPPED );
}

const save = mkdtempSync( join( tmpdir(), "sktech4-" ) );
const runner = join( import.meta.dirname, "../../web/node.mjs" );

const { stdout, stderr, status } = spawnSync( process.execPath, [
	runner, engine, data, save,
	"+set", "com_fixedTic", "1",
	"+map", "game/demo_mars_city1", "+wait", "200",
	"+saveGame", "test", "+wait", "5",
	"+loadGame", "test", "+wait", "100",
	"+quit",
], { encoding: "utf8", maxBuffer: 1 << 26 } );

rmSync( save, { recursive: true } );

// each must appear, in this order
const milestones = [
	"...1969 entities spawned",
	"Saved test",
	"Game Map Init SaveGame",
	"msec to load game/demo_mars_city1",
	"engine exited with 0",
];

const log = stdout + stderr;
let position = 0;

for ( const milestone of milestones ) {
	position = log.indexOf( milestone, position );

	if ( position < 0 ) {
		console.log( log );
		console.log( `FAILED: no '${ milestone }' in the log` );
		process.exit( 1 );
	}
}

if ( status !== 0 ) {
	console.log( log );
}
process.exit( status ?? 1 );
