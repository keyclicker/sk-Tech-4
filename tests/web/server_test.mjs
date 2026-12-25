// Talks to the server of the editor as its page does, and as somebody does who
// wants more than that.
//
//   node --test tests/web/server_test.mjs

import assert from "node:assert/strict";
import { EventEmitter } from "node:events";
import {
	cp, mkdir, mkdtemp, readFile, readdir, readlink, rm, symlink, writeFile,
} from "node:fs/promises";
import { request as send } from "node:http";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { after, before, test } from "node:test";

import { Access } from "../../web/server/access.mjs";
import { EditorServer } from "../../web/server/server.mjs";
import { Session } from "../../web/server/session.mjs";

const TESTS = join( import.meta.dirname, ".." );
const SECRET = "nobody may read this";

// Tells how it was started, and takes its time for one map
const SK4 = `#!/bin/sh
echo "working" >&2
case "$3" in
	*slow*) echo $$ > "$5/pid"; sleep 60 ;;
esac
printf '%s|' "$@"
`;

let folder, project, data, server;

// `server` with other settings
const start = ( settings ) => EditorServer.start( {
	data,
	project: { path: project, content: "studio" },
	page: join( TESTS, "../web/editor" ),
	engine: join( TESTS, "../web/page" ),
	sk4: join( folder, "sk4" ),
	address: "127.0.0.1",
	port: 0,
	...settings,
} );

before( async () => {
	folder = await mkdtemp( join( tmpdir(), "sktech4-" ) );
	project = join( folder, "project" );
	data = join( folder, "data" );

	await cp( join( TESTS, "editor/studio" ), project, { recursive: true } );
	await cp( join( TESTS, "data" ), data, { recursive: true } );

	await writeFile( join( folder, "sk4" ), SK4, { mode: 0o755 } );
	await writeFile( join( folder, "secret.txt" ), SECRET );
	await writeFile( join( project, "secret.txt" ), SECRET );
	await writeFile( join( data, "base/doomkey" ), SECRET );
	await symlink( "../../secret.txt", join( project, "studio/link.txt" ) );
	await symlink( "../..", join( project, "studio/above" ) );
	await symlink( "maps", join( project, "studio/same" ) );
	await symlink( ".", join( project, "studio/loop" ) );

	server = await start();
} );

after( async () => {
	server.close();
	await rm( folder, { recursive: true } );
} );

/*
 * Requests, with a path that nobody has cleaned as fetch does
 */

function ask( path, { method = "GET", headers = {}, body, to = server } = {} ) {
	const { port } = to.access;

	return new Promise( ( done, fail ) => {
		const request = send( { host: "127.0.0.1", port, path, method,
			headers: { Host: `127.0.0.1:${ port }`, ...method !== "GET"
				&& { Origin: `http://127.0.0.1:${ port }` }, ...headers },
		}, ( response ) => {
			const parts = [];
			response.on( "data", ( part ) => parts.push( part ) );
			response.on( "end", () => done( {
				status: response.statusCode,
				headers: response.headers,
				text: Buffer.concat( parts ).toString( "latin1" ),
			} ) );
		} );
		request.on( "error", fail );
		request.end( body );
	} );
}

const ME = "0123456789-0123456789";
const OTHER = "abcdefghij-abcdefghij";

const take = ( id, { insists, ...options } = {} ) => ask( "/api/session", {
	method: "POST", body: JSON.stringify( { id, insists } ), ...options } );

const list = async () => JSON.parse( ( await take( ME ) ).text );

const fileOf = ( files, root, path ) =>
	files.folders[ root ].find( ( file ) => file.path === path );

const addressOf = ( root, path, version, block = 0 ) =>
	`/files/${ root }/${ path }?version=${ version }&block=${ block }`;

/*
 * Files
 */

test( "the page gets the files of the game and of the project", async () => {
	const files = await list();
	const map = fileOf( files, "project", "studio/maps/studio.map" );
	const answer = await ask( addressOf( "project", map.path, map.version ) );

	assert.equal( answer.status, 200 );
	assert.equal( answer.text.length, map.size );
	assert.match( answer.text, /^Version 2/ );
	assert.match( answer.headers[ "cache-control" ], /immutable/ );

	assert.ok( files.folders.data.some( ( { path } ) => path.startsWith( "base/" ) ) );
	assert.ok( fileOf( files, "project", "project.json" ) );
} );

test( "a file comes in blocks", async () => {
	const { blockSize } = await list();
	const bytes = "0123456789".repeat( blockSize / 8 );
	await writeFile( join( project, "studio/large.txt" ), bytes );

	const file = fileOf( await list(), "project", "studio/large.txt" );
	let read = "";
	for ( let block = 0; block * blockSize < file.size; block++ ) {
		read += ( await ask(
			addressOf( "project", file.path, file.version, block ) ) ).text;
	}
	assert.equal( read, bytes );
} );

test( "a version that is gone isn't another one", async () => {
	const path = join( project, "studio/changing.txt" );
	await writeFile( path, "one" );
	const before = fileOf( await list(), "project", "studio/changing.txt" );
	await writeFile( path, "three" );

	// what it is now can be read at once, whether we have looked or not
	const { status, text } =
		await ask( addressOf( "project", before.path, before.version ) );
	assert.equal( status, 409 );
	const { version, size } = JSON.parse( text );
	assert.equal( size, 5 );
	const now = await ask( addressOf( "project", before.path, version ) );
	assert.deepEqual( [ now.status, now.text ], [ 200, "three" ] );
	assert.equal(
		fileOf( await list(), "project", before.path ).version, version );
} );

test( "nothing outside of the folders is served", async () => {
	const files = await list();
	const { version } = fileOf( files, "project", "project.json" );

	assert.ok( !JSON.stringify( files ).includes( "secret" ) );
	assert.ok( !JSON.stringify( files ).includes( "link.txt" ) );
	assert.ok( !JSON.stringify( files ).includes( "above" ) );
	assert.ok( !JSON.stringify( files ).includes( "doomkey" ) );
	assert.deepEqual( server.folders.project.outside.sort(),
		[ "studio/above", "studio/link.txt" ] );

	// a link inside is a file like any other, and one in a circle ends
	assert.ok( fileOf( files, "project", "studio/same/studio.map" ) );
	assert.ok( !fileOf( files, "project", "studio/loop/loop/maps/studio.map" ) );

	for ( const path of [
		"secret.txt", "../secret.txt", "%2e%2e/secret.txt",
		"..%2fsecret.txt", "studio/../secret.txt", "studio/../../secret.txt",
		"studio/%2e%2e/%2e%2e/secret.txt", "studio/link.txt",
		"studio/above/secret.txt", "studio\\..\\..\\secret.txt",
		`${ folder }/secret.txt`, `/${ folder }/secret.txt`,
		"studio/maps/../../../secret.txt", "secret.txt%00.map",
	] ) {
		const answer = await ask( addressOf( "project", path, version ) );
		assert.ok( answer.status >= 400, path );
		assert.ok( !answer.text.includes( SECRET ), path );
	}
	for ( const path of [
		"/../server/server.mjs", "/..%2fserver%2fserver.mjs", "/etc/passwd",
		"//etc/passwd", "/files/constructor/x?version=1&block=0", "/%",
		"/files/data/base/doomkey?version=1&block=0",
	] ) {
		assert.ok( ( await ask( path ) ).status >= 400, path );
	}
} );

test( "a link that is changed later doesn't lead out", async () => {
	const link = join( project, "studio/later.txt" );
	await writeFile( join( project, "studio/target.txt" ), "fine" );
	await symlink( "target.txt", link );
	const { path, version } =
		fileOf( await list(), "project", "studio/later.txt" );

	await rm( link );
	await symlink( "../../secret.txt", link );
	const answer = await ask( addressOf( "project", path, version ) );
	assert.equal( answer.status, 404 );
	await rm( link );
} );

/*
 * Who may ask
 */

test( "only by a name of this machine", async () => {
	const { port } = server.access;

	for ( const host of [ `localhost:${ port }`, `[::1]:${ port }` ] ) {
		assert.equal( ( await ask( "/", { headers: { Host: host } } ) ).status, 200 );
	}
	for ( const host of [
		`evil.example:${ port }`, "localhost", `localhost:${ port + 1 }`,
		`localhost.evil.example:${ port }`, `x@localhost:${ port }`,
	] ) {
		const { status } = await take( ME, { headers: { Host: host } } );
		assert.equal( status, 403, host );
	}
} );

test( "only from our own page", async () => {
	const { port } = server.access;
	const ours = `http://127.0.0.1:${ port }`;
	const statusOf = async ( headers, path ) => ( await ( path
		? ask( path, { headers } ) : take( ME, { headers } ) ) ).status;

	assert.equal( await statusOf( { Origin: ours } ), 200 );
	assert.equal( await statusOf( { Origin: "http://evil.example" } ), 403 );
	assert.equal( await statusOf( { Origin: "null" } ), 403 );
	assert.equal( await statusOf( { Origin: `http://127.0.0.1:${ port + 1 }` } ), 403 );
	assert.equal( await statusOf( { "Sec-Fetch-Site": "same-origin" } ), 200 );
	assert.equal( await statusOf( { "Sec-Fetch-Site": "cross-site" } ), 403 );
	assert.equal( await statusOf( { "Sec-Fetch-Site": "same-site" } ), 403 );

	// a link to the editor is one, a frame around it isn't
	const visit = { "Sec-Fetch-Site": "cross-site", "Sec-Fetch-Dest": "document" };
	assert.equal( await statusOf( visit, "/" ), 200 );
	assert.equal( await statusOf( visit ), 403 );
	assert.equal( await statusOf(
		{ ...visit, "Sec-Fetch-Dest": "iframe" }, "/" ), 403 );
	const { headers } = await ask( "/" );
	assert.match( headers[ "content-security-policy" ], /frame-ancestors 'self'/ );
} );

test( "another name needs the token", async () => {
	const other = await start( { origin: "https://editor.example" } );
	const at = ( path, headers ) => ask( path, { to: other, headers } );
	try {
		const { token } = other.access;
		assert.ok( token.length >= 32 );
		assert.equal( other.url, `https://editor.example/?token=${ token }` );

		assert.equal( ( await at( "/" ) ).status, 401 );
		assert.equal( ( await take( ME, { to: other } ) ).status, 401 );
		assert.equal( ( await at( "/?token=wrong" ) ).status, 403 );

		const entered = await at( `/?token=${ token }` );
		assert.equal( entered.status, 303 );
		assert.equal( entered.headers.location, "/" );
		const [ cookie ] = entered.headers[ "set-cookie" ];
		assert.match( cookie, /HttpOnly; SameSite=Strict/ );
		const headers = { Cookie: cookie.split( ";" )[ 0 ] };
		assert.equal( ( await take( ME, { to: other, headers } ) ).status, 200 );
		headers.Cookie += "x";
		assert.equal(
			( await take( ME, { to: other, headers } ) ).status, 401 );
	} finally {
		other.close();
	}
} );

// without a server, as a test listens on this machine only
test( "another address needs the token", () => {
	const url = new URL( "http://localhost/api/session" );
	const check = ( access, headers ) =>
		access.check( { method: "GET", headers }, url )?.status;

	assert.equal( server.access.token, undefined );
	assert.equal( new Access( { address: "localhost", port: 1 } ).token, undefined );

	const one = new Access( { address: "192.0.2.1", port: 8090 } );
	const all = new Access( { address: "0.0.0.0", port: 8090 } );
	for ( const access of [ one, all ] ) {
		const Cookie = `${ access.cookie }=${ access.token }`;
		for ( const [ host, status ] of [
			[ "192.0.2.1:8090", undefined ], [ "localhost:8090", undefined ],
			[ "evil.example:8090", 403 ], [ "192.0.2.1:8091", 403 ],
			[ "192.0.2.2:8090", access === all ? undefined : 403 ],
		] ) {
			assert.equal( check( access, { host, cookie: Cookie } ), status, host );
			assert.equal( check( access, { host } ), status ?? 401, host );
		}
	}
} );

test( "the name that a proxy shows is ours", async () => {
	const other = await start( { origin: "https://editor.example" } );
	try {
		const headers = { Host: "editor.example" };
		const path = `/?token=${ other.access.token }`;
		const entered = await ask( path, { to: other, headers } );
		assert.equal( entered.status, 303 );
		assert.match( entered.headers[ "set-cookie" ][ 0 ], /; Secure$/ );

		assert.equal( ( await ask( path, { to: other,
			headers: { Host: "other.example" } } ) ).status, 403 );
	} finally {
		other.close();
	}
} );

/*
 * Saving
 */

const change = ( method, path, base, { body, session = ME, ...options } = {} ) =>
	ask( `/files/project/${ path }?`
		+ new URLSearchParams( { session, ...base !== undefined && { base } } ),
	{ method, body, ...options } );

const put = ( path, base, body, options ) =>
	change( "PUT", path, base, { body, ...options } );

const inProject = ( path ) => join( project, path );
const contentOf = ( path ) => readFile( inProject( path ), "utf8" );

test( "a file is saved, and is another version then", async () => {
	await take( ME );
	const path = "studio/maps/new/room.map";
	const first = await put( path, "", "one" );
	assert.equal( first.status, 200 );
	const { version } = JSON.parse( first.text );
	assert.equal( await contentOf( path ), "one" );
	assert.equal( ( await ask( addressOf( "project", path, version ) ) ).text,
		"one" );

	const second = JSON.parse( ( await put( path, version, "two" ) ).text );
	assert.equal( await contentOf( path ), "two" );
	assert.deepEqual( await readdir( inProject( "studio/maps/new" ) ),
		[ "room.map" ], "nothing else is left" );

	assert.equal( ( await change( "DELETE", path, version ) ).status, 409 );
	assert.equal( ( await change( "DELETE", path, second.version ) ).status, 200 );
	assert.deepEqual( await readdir( inProject( "studio/maps/new" ) ), [] );
} );

test( "what somebody else has written stays", async () => {
	await take( ME );
	const path = "studio/maps/shared.map";
	const { version } = JSON.parse( ( await put( path, "", "mine" ) ).text );
	await writeFile( inProject( path ), "yours" );

	const refused = await put( path, version, "mine again" );
	assert.equal( refused.status, 409 );
	assert.equal( await contentOf( path ), "yours" );

	// the answer tells what it is now
	const now = JSON.parse( refused.text );
	assert.equal( now.size, 5 );
	assert.equal( ( await put( path, now.version, "mine again" ) ).status, 200 );

	assert.equal( ( await put( path, "", "new" ) ).status, 409 );
	assert.equal( ( await put( path, undefined, "new" ) ).status, 400 );
	await rm( inProject( path ) );
	const gone = await put( path, now.version, "back" );
	assert.deepEqual( [ gone.status, gone.text ], [ 409, "null" ] );
	assert.equal( ( await change( "DELETE", path, now.version ) ).status, 409 );
} );

test( "two saves at once can't both win", async () => {
	await take( ME );
	const path = "studio/maps/race.map";
	const { version } = JSON.parse( ( await put( path, "", "0" ) ).text );
	const answers = await Promise.all( [ "1", "2", "3", "4" ].map( ( text ) =>
		put( path, version, text ) ) );
	assert.deepEqual( answers.map( ( { status } ) => status ).sort(),
		[ 200, 409, 409, 409 ] );
} );

// Neither a PUT nor a DELETE. The answer is 403, or 404 for what isn't even
// a path of the project
async function refuses( path ) {
	for ( const method of [ "PUT", "DELETE" ] ) {
		const body = method === "PUT" ? "evil" : undefined;
		const { status } = await change( method, path, "", { body } );
		assert.ok( [ 403, 404 ].includes( status ),
			`${ method } ${ path }: ${ status }` );
	}
}

test( "nothing outside of the project is written", async () => {
	await take( ME );
	const outside = join( folder, "outside" );
	await mkdir( outside );
	await writeFile( join( outside, "old.map" ), SECRET );
	for ( const [ target, link ] of [
		[ outside, "way-out" ], [ join( outside, "old.map" ), "old.map" ],
		[ join( outside, "new" ), "no-folder" ],
		[ join( outside, "new.map" ), "dangling.map" ],
	] ) {
		await symlink( target, inProject( `studio/maps/${ link }` ) );
	}

	for ( const path of [
		"../a.map", "%2e%2e/a.map", "studio/maps/../../../a.map",
		"studio/maps/%2e%2e/%2e%2e/%2e%2e/a.map",
		"studio/maps/..%2f..%2f..%2fa.map",
		"studio/maps/%2e%2e%2f%2e%2e%2f%2e%2e%2fa.map",
		"studio/maps/a%2f%2fb.map", "studio/maps\\..\\a.map",
		"studio/maps/..%5ca.map", "studio/maps/c:a.map",
		"studio/maps/a.so%00.map", "studio/maps/a%0a.map",
		".sk4/unsaved/maps/../../../../a.map",
		`${ folder }/a.map`, `/${ folder }/a.map`,
		"studio/maps/way-out/a.map", "studio/maps/way-out/new/a.map",
		"studio/maps/old.map",
	] ) {
		await refuses( path );
	}
	// a link to a folder that isn't there doesn't make one
	const { status } = await put( "studio/maps/no-folder/a.map", "", "evil" );
	assert.equal( status, 403 );
	// it points to nothing yet: the link is replaced, and not followed
	await put( "studio/maps/dangling.map", "", "mine" );

	assert.deepEqual( await readdir( outside ), [ "old.map" ] );
	assert.equal( await readFile( join( outside, "old.map" ), "utf8" ), SECRET );
	assert.ok( !( await readdir( folder ) ).includes( "a.map" ) );

	const data = await ask( "/files/data/base/maps/a.map?base=&session=" + ME,
		{ method: "PUT", body: "evil" } );
	assert.equal( data.status, 404 );
} );

test( "nothing but maps is written", async () => {
	await take( ME );
	const programs = [ "studio.so", "autoexec.cfg", "maps/script.script" ];
	for ( const name of programs ) {
		await writeFile( inProject( `studio/${ name }` ), SECRET );
	}
	const before = await contentOf( "project.json" );
	const all = async ( folder = project ) => ( await Promise.all(
		( await readdir( folder, { withFileTypes: true } ) ).map( ( entry ) => {
			const path = join( folder, entry.name );
			return entry.isDirectory() ? all( path ) : path;
		} ) ) ).flat().concat( folder ).sort();

	for ( const [ target, link ] of [
		[ "../studio.so", "library.map" ], [ "../autoexec.cfg", "config.map" ],
		[ "script.script", "script.map" ], [ "..", "up" ],
		[ "../../project.json", "project.map" ],
	] ) {
		await symlink( target, inProject( `studio/maps/${ link }` ) );
	}
	const there = await all();

	for ( const path of [
		// the engine loads and runs these
		"studio/studio.so", "studio/studio.dll", "studio/studio.dylib",
		"studio/STUDIO.SO", "studio/gamex86.so", "studio/autoexec.cfg",
		"studio/default.cfg", "studio/script/a.script", "studio/def/a.def",
		"studio/pak000.pk4",

		// not by another folder, end or case either
		"studio/maps/studio.so", "studio/maps/a.map.so", "studio/maps/a.cfg",
		"studio/maps/a.MAP", "studio/MAPS/a.map", "STUDIO/maps/a.map",
		"studio/a.map", "studio/maps", "studio/maps/", "studio/maps/.map",
		"studio/maps/.git/a.map", "maps/a.map", "a.map",
		"project.json", "secret.txt", ".sk4/project.json", ".sk4/maps/a.map",
		".sk4/unsaved/studio.so", ".sk4/unsaved/maps/a.so",
		".sk4/unsaved/INDEX.JSON", ".sk4/unsaved/maps/index.json",

		// a link has the name of a map, and is something else
		"studio/maps/library.map", "studio/maps/config.map",
		"studio/maps/script.map", "studio/maps/project.map",
		"studio/maps/up/a.map", "studio/maps/up/new/a.map",
	] ) {
		await refuses( path );
	}

	assert.deepEqual( await all(), there, "not even a folder is new" );
	assert.equal( await contentOf( "project.json" ), before );
	for ( const name of programs ) {
		assert.equal( await contentOf( `studio/${ name }` ), SECRET );
	}
} );

test( "a map behind a link is written, and the link stays", async () => {
	await take( ME );
	await writeFile( inProject( "studio/maps/real.map" ), "old" );
	await symlink( "real.map", inProject( "studio/maps/alias.map" ) );

	const path = "studio/maps/alias.map";
	const { version } = fileOf( await list(), "project", path );
	assert.equal( ( await put( path, version, "new" ) ).status, 200 );
	assert.equal( await contentOf( "studio/maps/real.map" ), "new" );
	assert.equal( await readlink( inProject( path ) ), "real.map" );
} );

test( "a copy of what isn't saved needs no version", async () => {
	await take( ME );
	for ( const name of [ "maps/game/a.map", "index.json" ] ) {
		const path = `.sk4/unsaved/${ name }`;
		assert.equal( ( await put( path, "", "1" ) ).status, 200 );
		assert.equal( ( await put( path, "", "2" ) ).status, 200 );
		assert.equal( await contentOf( path ), "2" );
		assert.ok( fileOf( await list(), "project", path ) );
		assert.equal( ( await change( "DELETE", path, "" ) ).status, 200 );
		assert.equal( ( await change( "DELETE", path, "" ) ).status, 200 );
	}
} );

test( "another page can't write", async () => {
	await take( ME );
	for ( const headers of [
		{ Origin: "http://evil.example" }, { Origin: "null" },
		{ "Sec-Fetch-Site": "cross-site" }, { Host: "evil.example" },
	] ) {
		const { status } = await put( "studio/maps/evil.map", "", "", { headers } );
		assert.equal( status, 403, JSON.stringify( headers ) );
	}
	const { port } = server.access;
	const answer = await new Promise( ( done, fail ) => send( {
		host: "127.0.0.1", port, method: "PUT",
		path: `/files/project/studio/maps/evil.map?base=&session=${ ME }`,
	}, ( response ) => done( response.resume() ) ).on( "error", fail ).end() );
	assert.equal( answer.statusCode, 403, "without an origin" );
	assert.ok( !( await readdir( inProject( "studio/maps" ) ) ).includes( "evil.map" ) );
} );

/*
 * One at a time
 */

// What a page hears, until it is closed
async function listen( id ) {
	const { port } = server.access;
	const answer = await fetch(
		`http://127.0.0.1:${ port }/api/events?session=${ id }` );
	assert.equal( answer.status, 200 );
	const reader = answer.body.pipeThrough( new TextDecoderStream ).getReader();

	let text = "";
	return {
		close: () => reader.cancel(),
		async hear( event ) {
			const wanted = new RegExp( `event: ${ event }\ndata: (.*)\n\n` );
			while ( !wanted.test( text ) ) {
				const { value, done } = await reader.read();
				assert.ok( !done, `${ event } doesn't come` );
				text += value;
			}
			const [ , data ] = text.match( wanted );
			text = "";
			return JSON.parse( data );
		},
	};
}

test( "a second one has to insist", async () => {
	await take( ME, { insists: true } );
	const page = await listen( ME );

	const refused = await take( OTHER );
	assert.equal( refused.status, 423 );
	assert.ok( JSON.parse( refused.text ).since <= Date.now() );
	assert.equal(
		( await put( "studio/maps/x.map", "", "", { session: OTHER } ) ).status, 410 );

	assert.equal( ( await take( OTHER, { insists: true } ) ).status, 200 );
	await page.hear( "taken" );
	assert.equal( ( await put( "studio/maps/x.map", "", "" ) ).status, 410 );
	assert.equal( ( await ask( `/api/events?session=${ ME }` ) ).status, 410 );
	assert.equal( ( await take( "x" ) ).status, 400 );
} );

test( "a project is free when its page is gone", async () => {
	await take( OTHER, { insists: true } );
	const page = await listen( OTHER );
	assert.equal( ( await take( ME ) ).status, 423 );

	await page.close();
	await new Promise( ( done ) => setTimeout( done, 200 ) );
	assert.equal( ( await take( ME ) ).status, 200 );
} );

// the other end may be gone without a word, then `close` comes late
test( "nothing is written to a stream that has ended", ( t ) => {
	t.mock.timers.enable( { apis: [ "setInterval" ] } );

	class Stream extends EventEmitter {
		written = 0;
		writeHead() {}
		write() {
			assert.ok( !this.isEnded, "write after end" );
			this.written++;
		}
		end() {
			this.isEnded = true;
		}
	}
	const session = new Session;
	const [ first, second, third ] = [ new Stream, new Stream, new Stream ];

	session.take( ME );
	session.listen( first, {} );
	t.mock.timers.tick( 60_000 );
	assert.ok( first.written > 1, "it pings" );

	session.listen( second, {} );
	t.mock.timers.tick( 60_000 );
	session.take( OTHER, true );
	t.mock.timers.tick( 60_000 );
	assert.ok( first.isEnded && second.isEnded );

	// the late one doesn't end the stream of today
	session.listen( third, {} );
	first.emit( "close" );
	second.emit( "close" );
	assert.ok( session.isWatched );
	third.emit( "close" );
	assert.ok( !session.isWatched );
	t.mock.timers.tick( 60_000 );
} );

test( "a page hears what others do to the files", async () => {
	await take( ME, { insists: true } );
	const page = await listen( ME );
	const path = "studio/theirs.txt";

	// its own files are no news
	await put( "studio/maps/ours.map", "", "ours" );
	await writeFile( inProject( path ), "theirs" );
	const { changed } = await page.hear( "files" );
	const paths = changed.map( ( file ) => file.path );
	assert.ok( paths.includes( path ) );
	assert.ok( !paths.includes( "studio/maps/ours.map" ) );

	await rm( inProject( path ) );
	assert.deepEqual( ( await page.hear( "files" ) ).removed, [ path ] );
	await page.close();
} );

/*
 * Jobs
 */

const job = ( question, session = ME, options ) =>
	ask( `/api/jobs?session=${ session }`,
		{ method: "POST", body: JSON.stringify( question ), ...options } );

test( "a map is compiled by sk4", async () => {
	await take( ME, { insists: true } );
	for ( const map of [ "maps/studio.map", "maps/a b/$(id);`id`&.map" ] ) {
		const { status, text } = await job( { kind: "compile", map } );
		assert.equal( status, 200 );
		assert.equal( text, "working\n" + [ "map", "compile", map,
			"--project", project, "--data", data, "" ].join( "|" ) );
	}
} );

test( "nothing else is started", async () => {
	await take( ME, { insists: true } );
	for ( const question of [
		{}, { kind: "compile" }, { kind: "run", map: "maps/a.map" },
		{ kind: "constructor", map: "maps/a.map" },
		{ kind: "compile", map: "--help" }, { kind: "compile", map: "a.map" },
		{ kind: "compile", map: "maps/../../a.map" },
		{ kind: "compile", map: "/maps/a.map" },
		{ kind: "compile", map: "maps/a.txt" },
		{ kind: "compile", map: "maps/a\n.map" },
		{ kind: "compile", map: [ "maps/a.map" ] },
	] ) {
		const { status } = await job( question );
		assert.equal( status, 400, JSON.stringify( question ) );
	}

	const good = { kind: "compile", map: "maps/a.map" };
	assert.equal( ( await job( good, OTHER ) ).status, 410 );
	assert.equal( ( await job( good, ME,
		{ headers: { Origin: "http://evil.example" } } ) ).status, 403 );
	assert.equal( ( await ask( `/api/jobs?session=${ ME }` ) ).status, 404 );
} );

test( "a job ends when nobody waits for it", async () => {
	await take( ME, { insists: true } );
	const { port } = server.access;
	const slow = { kind: "compile", map: "maps/slow.map" };
	const abort = new AbortController;
	const answer = await fetch(
		`http://127.0.0.1:${ port }/api/jobs?session=${ ME }`, {
			method: "POST", body: JSON.stringify( slow ), signal: abort.signal,
			headers: { Origin: `http://127.0.0.1:${ port }` } } );
	const { value } = await answer.body.getReader().read();
	assert.equal( Buffer.from( value ).toString(), "working\n" );
	assert.equal( ( await job( slow ) ).status, 409, "one at a time" );

	const pause = () => new Promise( ( done ) => setTimeout( done, 300 ) );
	await pause();
	const pid = Number( await contentOf( "pid" ) );
	process.kill( pid, 0 );
	abort.abort();
	await pause();
	assert.throws( () => process.kill( pid, 0 ), { code: "ESRCH" } );
	const { status } = await job( { kind: "compile", map: "maps/a.map" } );
	assert.equal( status, 200 );
} );

/*
 * The page
 */

test( "the page isn't sent twice", async () => {
	const { status, headers } = await ask( "/main.js" );
	assert.equal( status, 200 );
	assert.equal( headers[ "content-encoding" ], "gzip" );

	const again = await ask( "/main.js",
		{ headers: { "If-None-Match": headers.etag } } );
	assert.equal( again.status, 304 );
} );

