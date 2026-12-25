// Talks to the server of the editor as its page does, and as somebody does who
// wants more than that.
//
//   node --test tests/web/server_test.mjs

import assert from "node:assert/strict";
import { cp, mkdtemp, rm, symlink, writeFile } from "node:fs/promises";
import { request as send } from "node:http";
import { tmpdir } from "node:os";
import { join } from "node:path";
import { after, before, test } from "node:test";

import { Access } from "../../web/server/access.mjs";
import { EditorServer } from "../../web/server/server.mjs";

const TESTS = join( import.meta.dirname, ".." );
const SECRET = "nobody may read this";

let folder, project, data, server;

// `server` with other settings
const start = ( settings ) => EditorServer.start( {
	data,
	project: { path: project, content: "studio" },
	page: join( TESTS, "../web/editor" ),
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
			headers: { Host: `127.0.0.1:${ port }`, ...headers } }, ( response ) => {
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

const list = async () => JSON.parse( ( await ask( "/api/files" ) ).text );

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
	await writeFile( path, "two" );

	const address = addressOf( "project", before.path, before.version );
	assert.equal( ( await ask( address ) ).status, 404 );
	const after = fileOf( await list(), "project", "studio/changing.txt" );
	assert.notEqual( after.version, before.version );
	assert.equal( ( await ask( address ) ).status, 404 );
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
		const { status } = await ask( "/api/files", { headers: { Host: host } } );
		assert.equal( status, 403, host );
	}
} );

test( "only from our own page", async () => {
	const { port } = server.access;
	const ours = `http://127.0.0.1:${ port }`;
	const statusOf = async ( headers, path = "/api/files" ) =>
		( await ask( path, { headers } ) ).status;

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
		assert.equal( ( await at( "/api/files" ) ).status, 401 );
		assert.equal( ( await at( "/?token=wrong" ) ).status, 403 );

		const entered = await at( `/?token=${ token }` );
		assert.equal( entered.status, 303 );
		assert.equal( entered.headers.location, "/" );
		const [ cookie ] = entered.headers[ "set-cookie" ];
		assert.match( cookie, /HttpOnly; SameSite=Strict/ );
		const headers = { Cookie: cookie.split( ";" )[ 0 ] };
		assert.equal( ( await at( "/api/files", headers ) ).status, 200 );
		assert.equal( ( await at( "/api/files",
			{ Cookie: `${ headers.Cookie }x` } ) ).status, 401 );
	} finally {
		other.close();
	}
} );

// without a server, as a test listens on this machine only
test( "another address needs the token", () => {
	const url = new URL( "http://localhost/api/files" );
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

