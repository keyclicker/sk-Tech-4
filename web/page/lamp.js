// The engine's name on a wall, lit by a lamp that follows the pointer.
//
// The shadows are made as the engine makes its own: every edge of a letter
// is extruded away from the light, and what the volume covers stays dark.

const WALL = [ "#57503f", "#38352f", "#1b1c20", "#090b10" ];
const SHADOW = WALL.at( -1 );

const LETTER_HEIGHT = 6;
const LETTER_GAP = 1;

const box = ( x0, y0, x1, y1 ) =>
	[ [ x0, y0 ], [ x1, y0 ], [ x1, y1 ], [ x0, y1 ] ];

// width, and convex pieces, as only those can be extruded edge by edge
const LETTERS = {
	s: [ 4,
		[ [ 0.7, 0 ], [ 4, 0 ], [ 4, 1 ], [ 0, 1 ], [ 0, 0.7 ] ],
		box( 0, 1, 1, 2.5 ),
		box( 0, 2.5, 4, 3.5 ),
		box( 3, 3.5, 4, 5 ),
		[ [ 0, 5 ], [ 4, 5 ], [ 4, 5.3 ], [ 3.3, 6 ], [ 0, 6 ] ],
	],
	k: [ 4.2,
		box( 0, 0, 1, 6 ),
		[ [ 1, 2.6 ], [ 2.8, 0 ], [ 4, 0 ], [ 1.9, 3 ], [ 1, 3.4 ] ],
		[ [ 1, 2.6 ], [ 1.9, 2.4 ], [ 4.2, 6 ], [ 3, 6 ], [ 1, 3.4 ] ],
	],
	"-": [ 2, box( 0, 2.5, 2, 3.5 ) ],
	t: [ 4, box( 0, 0, 4, 1 ), box( 1.5, 1, 2.5, 6 ) ],
	e: [ 3.6,
		box( 0, 0, 1, 6 ),
		box( 1, 0, 3.6, 1 ), box( 1, 2.5, 3.1, 3.5 ), box( 1, 5, 3.6, 6 ),
	],
	c: [ 3.8,
		[ [ 0.7, 0 ], [ 3.8, 0 ], [ 3.8, 1 ], [ 0, 1 ], [ 0, 0.7 ] ],
		box( 0, 1, 1, 5 ),
		[ [ 0, 5 ], [ 3.8, 5 ], [ 3.8, 6 ], [ 0.7, 6 ], [ 0, 5.3 ] ],
	],
	h: [ 4, box( 0, 0, 1, 6 ), box( 3, 0, 4, 6 ), box( 1, 2.5, 3, 3.5 ) ],
	" ": [ 1.2 ],
	4: [ 4.2, box( 0, 0, 1, 2.7 ), box( 0, 2.7, 4.2, 3.7 ), box( 2.4, 0, 3.4, 6 ) ],
};

// every piece of the word in letter units, and how wide the word is
function layOut( word ) {
	const pieces = [];
	let x = 0;

	for ( const letter of word ) {
		const [ width, ...shapes ] = LETTERS[ letter ];

		for ( const shape of shapes ) {
			pieces.push( shape.map( ( [ px, py ] ) => [ px + x, py ] ) );
		}
		x += width + LETTER_GAP;
	}
	return { pieces, width: x - LETTER_GAP };
}

const word = layOut( "sk-tech 4" );

export function createLamp( canvas ) {
	const context = canvas.getContext( "2d" );

	// parts of the window; under the word, so that light fans out between
	// the letters
	const light = { x: 0.68, y: 0.6, power: 1 };
	let queued = false;

	function fill( points ) {
		context.beginPath();
		for ( const [ x, y ] of points ) {
			context.lineTo( x, y );
		}
		context.closePath();
		context.fill();
		context.stroke();		// closes the seams between neighbours
	}

	function draw() {
		queued = false;

		const width = canvas.clientWidth;
		const height = canvas.clientHeight;
		if ( !width || !height ) {
			return;
		}

		const density = devicePixelRatio;
		canvas.width = width * density;
		canvas.height = height * density;
		context.scale( density, density );

		const lightX = light.x * width;
		const lightY = light.y * height;
		const reach = Math.hypot( width, height ) * ( 0.25 + 0.6 * light.power );

		// the wall
		const glow = context.createRadialGradient(
			lightX, lightY, 0, lightX, lightY, reach );
		WALL.forEach( ( colour, i ) =>
			glow.addColorStop( [ 0, 0.3, 0.65, 1 ][ i ], colour ) );
		context.fillStyle = glow;
		context.fillRect( 0, 0, width, height );

		// the same margins as the panel's
		const margin = Math.min( Math.max( 20, width * 0.06 ), 96 );
		const unit = Math.min( ( width - 2 * margin ) / word.width,
			height * 0.3 / LETTER_HEIGHT );
		const top = Math.max( margin, height * 0.12 );

		const pieces = word.pieces.map( ( piece ) => piece.map(
			( [ x, y ] ) => [ margin + x * unit, top + y * unit ] ) );

		// shadow volumes, far enough to leave the window
		const away = ( [ x, y ] ) => {
			const dx = x - lightX;
			const dy = y - lightY;
			const scale = 2 * ( width + height ) / ( Math.hypot( dx, dy ) || 1 );
			return [ x + dx * scale, y + dy * scale ];
		};

		context.fillStyle = context.strokeStyle = SHADOW;
		for ( const piece of pieces ) {
			piece.forEach( ( from, i ) => {
				const to = piece[ ( i + 1 ) % piece.length ];
				fill( [ from, to, away( to ), away( from ) ] );
			} );
		}

		// the letters stand in front of the wall and catch more light
		const face = context.createRadialGradient(
			lightX, lightY, 0, lightX, lightY, reach * 1.1 );
		face.addColorStop( 0, "#fff3d6" );
		face.addColorStop( 0.35, "#d9c08d" );
		face.addColorStop( 1, "#3a362f" );

		context.fillStyle = context.strokeStyle = face;
		pieces.forEach( fill );
	}

	function redraw() {
		if ( !queued ) {
			queued = true;
			requestAnimationFrame( draw );
		}
	}

	addEventListener( "resize", redraw );
	addEventListener( "pointermove", ( event ) => {
		light.x = event.clientX / innerWidth;
		light.y = event.clientY / innerHeight;
		redraw();
	} );
	redraw();

	return {
		// 0 to 1: the lamp warms up while something loads
		setPower( power ) {
			light.power = power;
			redraw();
		},
	};
}
