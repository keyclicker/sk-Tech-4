// Who may talk to the server.
//
// It writes files and starts programs for the page that it has sent, and other
// pages that are open in the same browser can send requests as well. So:
//
// - The host has to be a name of ours, or a page of somebody else could give
//   its own name our address and be the same origin.
// - What the browser says about where a request comes from has to be our page.
// - From another machine nothing works without the token.

import { createHash, randomBytes, timingSafeEqual } from "node:crypto";
import { isIP } from "node:net";

const LOOPBACK = [ "127.0.0.1", "::1", "localhost" ];
const ANY = [ "0.0.0.0", "::" ];

const digest = ( text ) => createHash( "sha256" ).update( text ).digest();

const inBrackets = ( address ) =>
	isIP( address ) === 6 ? `[${ address }]` : address;

export class Access {
	// `origin` is what a proxy in front of us shows to browsers, like
	// https://editor.example
	constructor( { address, port, origin } ) {
		this.address = address;
		this.port = port;
		this.origin = origin ? new URL( origin ) : null;

		if ( origin || !LOOPBACK.includes( address ) ) {
			this.token = randomBytes( 24 ).toString( "base64url" );
		}
		this.cookie = `sktech4-${ port }`;
	}

	// The address for the user
	get url() {
		const host = ANY.includes( this.address ) ? "localhost" : this.address;
		const url = this.origin
			?? new URL( `http://${ inBrackets( host ) }:${ this.port }/` );
		return this.token ? `${ url.origin }/?token=${ this.token }` : url.href;
	}

	// Our origin as the sender of a request sees it, null if it isn't us
	#originFor( host = "" ) {
		if ( this.origin && host === this.origin.host ) {
			return this.origin.origin;
		}

		// a name and a port, and nothing else that an address can have
		if ( !/^[\w.:[\]-]+$/.test( host ) || !URL.canParse( `http://${ host }` ) ) {
			return null;
		}
		const url = new URL( `http://${ host }` );
		const name = url.hostname.replace( /^\[|\]$/g, "" );
		const isOurs = LOOPBACK.includes( name ) || name === this.address
			// nobody can point a number somewhere else
			|| ANY.includes( this.address ) && isIP( name );
		return isOurs && Number( url.port || 80 ) === this.port
			? url.origin : null;
	}

	#knowsToken( token ) {
		return timingSafeEqual( digest( token ?? "" ), digest( this.token ) );
	}

	// Nothing if the request may go on. Otherwise an answer: a status with a
	// text, or headers for another try
	check( request, url ) {
		const { headers, method } = request;
		const origin = this.#originFor( headers.host );
		if ( !origin ) {
			return { status: 403, text: "this is not a name of this server" };
		}

		// a link to the editor is fine anywhere
		const site = headers[ "sec-fetch-site" ] ?? "none";
		const isVisit = method === "GET" && url.pathname === "/"
			&& headers[ "sec-fetch-dest" ] === "document";
		const isForeign = ![ "none", "same-origin" ].includes( site ) && !isVisit
			|| headers.origin !== undefined && headers.origin !== origin
			|| method !== "GET" && headers.origin === undefined;
		if ( isForeign ) {
			return { status: 403, text: "only the page of the editor may do this" };
		}

		if ( !this.token ) {
			return null;
		}
		if ( url.pathname === "/" && url.searchParams.has( "token" ) ) {
			if ( !this.#knowsToken( url.searchParams.get( "token" ) ) ) {
				return { status: 403, text: "the token is wrong" };
			}

			// out of the address, and of what the browser remembers
			const secure = origin.startsWith( "https:" ) ? "; Secure" : "";
			return { status: 303, text: "", headers: {
				Location: "/",
				"Set-Cookie": `${ this.cookie }=${ this.token }; Path=/; `
					+ `HttpOnly; SameSite=Strict${ secure }`,
			} };
		}
		const cookies = ( headers.cookie ?? "" ).split( /; */ );
		const token = cookies.find( ( text ) =>
			text.startsWith( `${ this.cookie }=` ) );
		return this.#knowsToken( token?.slice( this.cookie.length + 1 ) ) ? null : {
			status: 401,
			text: "open the address that the server has printed, with its token",
		};
	}
}
