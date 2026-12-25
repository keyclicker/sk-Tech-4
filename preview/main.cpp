// SPDX-License-Identifier: GPL-3.0-or-later
//
// Draws pictures of assets for the program that started it, which is sk4. It
// can't be used by hand: requests and answers go through an inherited channel,
// see docs/cli.md.
//
//   sktech4-preview +set fs_basepath <folder> ...
//
// A request is a line of JSON:
//
//   { "file": "/tmp/a.png", "size": 192, "title": "...", "columns": 8,
//     "assets": [ { "type": "material", "name": "textures/a", ... } ] }
//
// Without `columns` it is one picture without texts. The answer has what each
// asset turned out to be, in the order of the request.

#include "../edit/precompiled.h"

#include "../host/HostEngine.h"
#include "../host/webgpu/HostDevice.h"
#include "../sys/sys_channel.h"
#include "../sys/sys_tool.h"
#include "webgpu/PreviewDrawing.h"
#include "webgpu/PreviewSheet.h"

/*
==============================================================================

    JSON

==============================================================================
*/

static std::string GetText( const idJson &json, const char *name ) {
	const idJson *text = json.Find( name );
	return text ? text->GetText().value() : std::string();
}

/*
================
ReadAsset
================
*/
static previewAsset_t ReadAsset( const idJson &json ) {
	const std::string type = GetText( json, "type" );

	previewAsset_t asset = {
		.type = type == "material" ? previewType_t::MATERIAL
			: type == "model"      ? previewType_t::MODEL
			: type == "entityDef"  ? previewType_t::ENTITY
								   : previewType_t::PARTICLE,
		.name = GetText( json, "name" ),
		.skin = GetText( json, "skin" ),
		.animation = GetText( json, "animation" ),
	};
	if ( const idJson *size = json.Find( "size" ) ) {
		asset.size.x = static_cast<float>( size->GetArray()[0].GetNumber() );
		asset.size.y = static_cast<float>( size->GetArray()[1].GetNumber() );
	}
	if ( const idJson *time = json.Find( "time" ) ) {
		asset.seconds = static_cast<float>( time->GetNumber() );
	}
	return asset;
}

/*
================
FactsToJson
================
*/
static idJson FactsToJson(
	const previewAsset_t &asset, const previewFacts_t &facts ) {
	idJson json = idJson::Object();

	// what isn't as it should be
	if ( facts.isBroken ) {
		json.Set( "broken", true );
		return json;
	}
	if ( facts.lacksImages ) {
		json.Set( "lacksImages", true );
	}

	if ( asset.type == previewType_t::MATERIAL ) {
		json.Set( "surface", facts.surface );
		json.Set( "look", facts.look );
		return json;
	}

	json.Set( "bounds",
		idJson::Object( {
			{ "min", facts.bounds[0] },
			{ "max", facts.bounds[1] },
		} ) );
	json.Set( "size", facts.bounds[1] - facts.bounds[0] );
	if ( facts.isMarker ) {
		json.Set( "marker", true );
	} else if ( asset.type != previewType_t::PARTICLE ) {
		json.Set( "triangles", facts.numTriangles );
		json.Set( "from", facts.from );
	}
	return json;
}

/*
================
MakeNote

The same for a person, in a line that fits below a small picture
================
*/
static std::string MakeNote(
	const previewAsset_t &asset, const previewFacts_t &facts ) {
	const auto number = []( float value ) {
		return std::to_string( idMath::Ftoi( value + 0.5f ) );
	};

	if ( facts.isBroken ) {
		return "broken";
	}
	if ( facts.lacksImages ) {
		return "lacks images";
	}
	if ( asset.type == previewType_t::MATERIAL ) {
		if ( facts.look == "light" || facts.look == "fog" ) {
			return facts.look;
		}
		std::string note =
			number( asset.size.x ) + " x " + number( asset.size.y );
		for ( const std::string &word : { facts.surface, facts.look } ) {
			if ( word != "none" && word != "opaque" ) {
				note += " " + word;
			}
		}
		return note;
	}

	const idVec3 size = facts.bounds[1] - facts.bounds[0];
	std::string  note =
		number( size.x ) + " x " + number( size.y ) + " x " + number( size.z );
	if ( facts.isMarker ) {
		note += " no model";
	} else if ( asset.type != previewType_t::PARTICLE ) {
		note += ", " + std::to_string( facts.numTriangles ) + " tris";
	}
	return note;
}

/*
==============================================================================

    The program

==============================================================================
*/

class idPreviewProgram {
public:
	idPreviewProgram( const idKitDevice &device, idHostEngine &engine )
		: device( device ), engine( engine ) {}

	// The answer to one line
	idJson Answer( const std::string &line );

private:
	const idKitDevice         &device;
	idHostEngine              &engine;
	std::unique_ptr<idPreview> preview; // from the first request on

	editResult_t<idJson> Draw( const idJson &request );
};

/*
================
idPreviewProgram::Draw
================
*/
editResult_t<idJson> idPreviewProgram::Draw( const idJson &request ) {
	// edges are smooth if there are more pixels than needed
	constexpr int FINER = 2;

	const int size = static_cast<int>( request.Find( "size" )->GetNumber() );
	previewSheet_t sheet = { .title = GetText( request, "title" ),
		.size = size };
	idJson         results = idJson::Array();

	if ( !preview ) {
		preview = std::make_unique<idPreview>();
	}
	for ( const idJson &json : request.Find( "assets" )->GetArray() ) {
		const previewAsset_t asset = ReadAsset( json );
		const previewFacts_t facts = preview->Show( asset );

		auto picture = std::make_unique<idKitPicture>(
			device, size * FINER, size * FINER );
		PreviewDrawing_Draw( *preview, *picture );

		sheet.tiles.push_back( { std::move( picture ),
			json.Find( "label" ) ? json.Find( "label" )->GetUTF8() : "",
			MakeNote( asset, facts ) } );
		results.Append( FactsToJson( asset, facts ) );
	}

	std::unique_ptr<idKitPicture> page;
	if ( const idJson *columns = request.Find( "columns" ) ) {
		sheet.columns = static_cast<int>( columns->GetNumber() );
		page = PreviewSheet_Draw( device, sheet );
	} else {
		page = PreviewSheet_Shrink( device, *sheet.tiles[0].picture, size );
	}

	const std::string file = request.Find( "file" )->GetUTF8();
	const bool        isWritten = page->WritePng( file );
	if ( !device.Error().empty() ) {
		common->FatalError( "WebGPU: %s", device.Error().c_str() );
	}
	if ( !isWritten ) {
		return EditFail( EDIT_FILE_ERROR, "can't write the picture", file );
	}
	return idJson::Object( {
		{ "width", page->Width() },
		{ "height", page->Height() },
		{ "assets", results },
	} );
}

/*
================
idPreviewProgram::Answer
================
*/
idJson idPreviewProgram::Answer( const std::string &line ) {
	editAnswer_t answer;

	const auto request = idJson::Parse( line );
	if ( !request ) {
		answer.result = EditFail( EDIT_BAD_JSON, "the request is no JSON" );
		return answer.ToJson();
	}

	try {
		answer.result = Draw( *request );
	} catch ( const idException &error ) {
		answer.result = std::unexpected(
			EditError_FromEngine( EDIT_PREVIEW_FAILED, error.error ) );
	}
	for ( const std::string &warning : engine.TakeWarnings() ) {
		answer.warnings.push_back( EditWarning_FromEngine( warning ) );
	}
	return answer.ToJson();
}

/*
================
Serve

Until nobody asks any more
================
*/
static int Serve( idSysChannel &channel, const idKitDevice &device,
	const editVariables_t &variables ) {
	HostDevice_Share( device );
	idHostEngine engine( true );

	std::string line;
	try {
		engine.Start( EDIT_NEEDS_DECLS, variables ).value();
	} catch ( const idException &error ) {
		// whatever the first request was
		channel.Receive( line );
		channel.Send( editAnswer_t{ std::unexpected( EditError_FromEngine(
										EDIT_PREVIEW_FAILED, error.error ) ),
			{} }.ToJson()
				.Write() );
		return EXIT_FAILURE;
	}
	engine.TakeWarnings(); // of the content as a whole, not of an asset

	idPreviewProgram program( device, engine );
	while ( channel.Receive( line ) == CHANNEL_LINE ) {
		channel.Send( program.Answer( line ).Write() );
	}
	return EXIT_SUCCESS;
}

/*
================
Run
================
*/
static int Run( std::span<char *> arguments ) {
	const std::unique_ptr<idSysChannel> channel = idSysChannel::ToParent();
	if ( !channel ) {
		fprintf( stderr,
			"`sk4 asset picture` and `sk4 asset sheet` start this program\n" );
		return EXIT_FAILURE;
	}

	editVariables_t variables;
	for ( size_t i = 0; i + 2 < arguments.size(); i += 3 ) {
		variables.emplace_back( arguments[i + 1], arguments[i + 2] );
	}

	int result = EXIT_FAILURE;
	idKitDevice::Request(
		[&]( std::unique_ptr<idKitDevice> device, const std::string &error ) {
			if ( device ) {
				result = Serve( *channel, *device, variables );
				return;
			}
			const editAnswer_t answer = {
				EditFail( EDIT_NO_GPU, "this machine can't draw: " + error ), {}
			};
			std::string line;
			channel->Receive( line );
			channel->Send( answer.ToJson().Write() );
		} );
	return result;
}

int main( int argc, char **argv ) {
	Sys_InitTool();
	Sys_ExitTool( Run( { argv + 1, argv + argc } ) );
}
