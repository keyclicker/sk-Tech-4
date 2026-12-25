// The part of web_toolkit.cpp that is easier in JavaScript, a library for
// Emscripten. Text is UTF-8 on the heap.

const toolkitLibrary = {
	$toolkit: {
		// what Web_Text gets, the order is that of TYPES there
		TEXT: 0,
		COMPOSE: 1,
		PASTE: 2,

		field: null,

		// the caret is an index of a JavaScript string
		send( kind, text, caret = 0 ) {
			const copy = stringToNewUTF8( text );
			const before = stringToNewUTF8( text.slice( 0, caret ) );

			_Web_Text( kind, copy, before );
			_free( copy );
			_free( before );
		},
	},
	$toolkit__deps: [ "$stringToNewUTF8", "Web_Text", "free" ],

	// Whoever calls exit() means it, whatever waits to be called back. Nothing
	// of the program runs after that, and Module.onExit gets the code. So main
	// may not return, see emscripten_exit_with_live_runtime
	$endOnExit__postset: `quit_ = ( code, reason ) => {
		if ( !ABORT ) {
			ABORT = true;
			Module[ "onExit" ]?.( code );
		}
		throw reason;
	};`,
	$endOnExit() {},

	// A field that nobody sees takes the text, as an input method and the
	// clipboard of a browser need one
	Web_OpenField() {
		const field = toolkit.field = document.createElement( "textarea" );
		field.setAttribute( "aria-label", "Text" );
		field.autocapitalize = "off";
		field.spellcheck = false;
		field.tabIndex = -1;
		field.style.cssText = "position: fixed; left: 0; top: 0; width: 1px;"
			+ "height: 1em; padding: 0; border: 0; opacity: 0; resize: none;"
			+ "pointer-events: none";
		document.body.append( field );

		const take = () => {
			const text = field.value;
			field.value = "";
			if ( text ) {
				toolkit.send( toolkit.TEXT, text );
			}
		};

		let composing = false;
		field.addEventListener( "input", () => composing || take() );
		field.addEventListener( "compositionstart", () => composing = true );
		field.addEventListener( "compositionupdate", ( { data } ) =>
			toolkit.send( toolkit.COMPOSE, data, data.length ) );
		field.addEventListener( "compositionend", () => {
			composing = false;
			toolkit.send( toolkit.COMPOSE, "" );
			take();
		} );

		addEventListener( "paste", ( event ) => {
			event.preventDefault();
			toolkit.send( toolkit.PASTE,
				event.clipboardData.getData( "text" ) );
		} );

		Module.canvas.addEventListener( "contextmenu",
			( event ) => event.preventDefault() );
	},
	Web_OpenField__deps: [ "$toolkit", "$endOnExit" ],

	// where an input method opens its window, in pixels of the page
	Web_PlaceField( x, y ) {
		toolkit.field.style.left = `${ x }px`;
		toolkit.field.style.top = `${ y }px`;
		toolkit.field.focus( { preventScroll: true } );
	},
	Web_PlaceField__deps: [ "$toolkit" ],

	Web_LeaveField() {
		toolkit.field.blur();
	},
	Web_LeaveField__deps: [ "$toolkit" ],

	// A pixel of the canvas is one of the screen, at a scale of 125 % too
	Web_WatchSize() {
		const canvas = Module.canvas;

		new ResizeObserver( ( [ entry ] ) => {
			const box = entry.devicePixelContentBoxSize?.[ 0 ];
			const { width, height } = entry.contentRect;

			canvas.width =
				box?.inlineSize ?? Math.round( width * devicePixelRatio );
			canvas.height =
				box?.blockSize ?? Math.round( height * devicePixelRatio );
			_Web_Resized();
		} ).observe( canvas );
	},
	Web_WatchSize__deps: [ "Web_Resized" ],

	Web_SetCursor( name ) {
		Module.canvas.style.cursor = UTF8ToString( name );
	},
	Web_SetCursor__deps: [ "$UTF8ToString" ],

	// The browser hides the mouse and tells only how far it moves
	Web_HoldMouse( isHeld ) {
		if ( isHeld ) {
			// it may say no, and then the mouse ends at the screen
			Module.canvas.requestPointerLock()?.catch( () => {} );
		} else {
			document.exitPointerLock();
		}
	},

	// a browser may say no
	Web_WriteClipboard( text ) {
		navigator.clipboard?.writeText( UTF8ToString( text ) )
			.catch( () => {} );
	},
	Web_WriteClipboard__deps: [ "$UTF8ToString" ],

	Web_ReadClipboard() {
		navigator.clipboard?.readText()
			.then( ( text ) => toolkit.send( toolkit.PASTE, text ), () => {} );
	},
	Web_ReadClipboard__deps: [ "$toolkit" ],

	Web_IsMac() {
		return /Mac|iP/.test( navigator.platform );
	},
};

addToLibrary( toolkitLibrary );
