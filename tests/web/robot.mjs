// Uses an interface of the toolkit as a person does, with the mouse and the
// keyboard of a page. What there is comes from the tree that the toolkit tells

import { join } from "node:path";

// until it has drawn what a person has just done
const SETTLED = 150;

function* walk( node ) {
	yield node;
	for ( const child of node.children ?? [] ) {
		yield* walk( child );
	}
}

export class Robot {
	// readTree runs in the page and returns JSON. pictures is a folder, or
	// nothing
	constructor( page, readTree, { scale = 1, pictures } = {} ) {
		this.page = page;
		this.readTree = readTree;
		this.scale = scale;
		this.pictures = pictures;
	}

	settle() {
		return this.page.waitForTimeout( SETTLED );
	}

	async tree() {
		return JSON.parse( await this.page.evaluate( this.readTree ) );
	}

	async all() {
		return [ ...walk( await this.tree() ) ];
	}

	// what the program says is part of a label, the rest has to be all of it
	async find( role, label ) {
		const found = ( await this.all() ).find( ( node ) =>
			node.role === role && ( label instanceof RegExp
				? label.test( node.label ) : node.label === label ) );
		if ( !found ) {
			throw new Error( `no ${ role } "${ label }"` );
		}
		return found;
	}

	async has( role, label ) {
		return this.find( role, label ).then( () => true, () => false );
	}

	// wait until it is there
	async see( role, label, timeout = 30_000 ) {
		const end = Date.now() + timeout;
		while ( !await this.has( role, label ) ) {
			if ( Date.now() > end ) {
				await this.find( role, label );
			}
			await this.settle();
		}
	}

	async middleOf( role, label ) {
		const [ x, y, width, height ] = ( await this.find( role, label ) ).rect;
		return [ ( x + width / 2 ) / this.scale, ( y + height / 2 ) / this.scale ];
	}

	async click( role, label, options ) {
		await this.page.mouse.click(
			...await this.middleOf( role, label ), options );
		await this.settle();
	}

	async press( ...keys ) {
		for ( const key of keys ) {
			await this.page.keyboard.press( key );
		}
		await this.settle();
	}

	async takePicture( name ) {
		if ( this.pictures ) {
			await this.page.screenshot(
				{ path: join( this.pictures, `${ name }.png` ) } );
		}
	}
}
