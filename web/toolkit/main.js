// Starts the gallery of the toolkit on the canvas

import createGallery from "./sktech4-toolkit.mjs";

function show( problem ) {
	const paragraph = document.getElementById( "problem" );
	paragraph.textContent = problem;
	paragraph.hidden = false;
}

if ( await navigator.gpu?.requestAdapter() ) {
	const canvas = document.getElementById( "canvas" );

	// for tests, and for whoever is curious
	window.gallery = await createGallery( { canvas } );
} else {
	show( "This page draws with WebGPU, which this browser doesn't have or "
		+ "doesn't let it use. A new Chrome, Edge or Safari does." );
}
