// SPDX-License-Identifier: GPL-3.0-or-later

#include "precompiled.h"

#include <algorithm>
#include <functional>

#include "AssetPictures.h"
#include "EditAssets.h"
#include "EditIngredients.h"
#include "EditModels.h"
#include "EditReferences.h"
#include "EditSession.h"

namespace fs = std::filesystem;

// What a picture is of, and the types of its decls. A model may be a file, too
static const std::vector<const char *> pictureTypes = { "material", "model",
	"entityDef", "particle" };

// models that the renderer can load
static constexpr const char *modelExtensions[] = { ".lwo", ".ase", ".ma",
	".md5mesh" };

/*
==============================================================================

    Where pictures go

    Into `.sk4/previews`, and there they stay. The name of a file is made from
    what was asked for and the state of all that is in the picture, so one that
    is there is right. The answer is in a .json beside it. Without a project
    there is only the file that somebody asks for.

==============================================================================
*/

struct pictureStore_t {
	fs::path folder;
	bool     isKept; // for the next time
};

static editResult_t<pictureStore_t> OpenStore(
	idEditSession &session, const std::optional<fs::path> &path ) {
	pictureStore_t store = { .isKept = !session.GetSettings().project.empty() };

	if ( store.isKept ) {
		const auto project = session.GetProject();
		if ( !project ) {
			return std::unexpected( project.error() );
		}
		store.folder =
			( *project )->folder / idEditProject::LOCAL_FOLDER / "previews";
	} else if ( path ) {
		store.folder = path->parent_path();
	} else {
		return std::unexpected( editError_t{ .code = EDIT_NO_PROJECT,
			.message = "there is no project to keep the picture in",
			.hint = "`path` says where it goes" } );
	}

	std::error_code error;
	fs::create_directories( store.folder, error );
	if ( error ) {
		return EditFail( EDIT_FILE_ERROR,
			"can't make the folder: " + error.message(),
			store.folder.string() );
	}
	return store;
}

/*
================
DropOldest

Whoever wants to keep a picture for good says where
================
*/
static void DropOldest( const fs::path &folder ) {
	constexpr size_t MAX_FILES = 1000; // two for each picture

	std::vector<std::pair<fs::file_time_type, fs::path>> files;
	std::error_code                                      error;
	for ( const fs::directory_entry &entry :
		fs::directory_iterator( folder, error ) ) {
		files.emplace_back( entry.last_write_time( error ), entry.path() );
	}
	if ( files.size() <= MAX_FILES ) {
		return;
	}

	std::ranges::sort( files );
	files.resize( files.size() - MAX_FILES / 2 );
	for ( const auto &[time, path] : files ) {
		fs::remove( path, error );
	}
}

static std::optional<idJson> ReadAnswer( const fs::path &path ) {
	std::ifstream file( path, std::ios::binary );
	if ( !file ) {
		return std::nullopt;
	}

	auto answer = idJson::Parse(
		std::string( std::istreambuf_iterator<char>( file ), {} ) );
	return answer ? std::optional( *std::move( answer ) ) : std::nullopt;
}

/*
================
NameFor

Something to read, and a number that is another one for another picture
================
*/
static std::string NameFor( const idEditSession &session, std::string name,
	const idJson &request, const editStates_t &ingredients ) {
	std::string all = request.Write();
	for ( const auto &[ingredient, state] : ingredients ) {
		all.append( "\n" ).append( ingredient ).append( "\n" ).append( state );
	}

	// another program may draw it in another way
	all += EditFiles_Written(
		idEditPreviewer::Program( session.GetSettings().programs ) );

	name = name.substr( name.rfind( '/' ) + 1 );
	std::ranges::replace_if(
		name,
		[]( char c ) {
			return !idStr::CharIsAlpha( c ) && !idStr::CharIsNumeric( c );
		},
		'_' );
	return name
		+ va( "-%016llx",
			static_cast<unsigned long long>(
				std::hash<std::string>()( all ) ) );
}

/*
================
Draw

Fill in the answer to a request, from the store or by the program that draws.
`name` is for a person who looks into the folder
================
*/
static editResult_t<idJson> Draw( idEditSession &session,
	const idEditParms &parms, const std::string &name, idJson request,
	const editStates_t &ingredients ) {
	std::optional<fs::path> path;
	if ( parms.Has( "path" ) ) {
		path = fs::absolute( parms.GetPath( "path" ) ).lexically_normal();
	}
	const auto store = OpenStore( session, path );
	if ( !store ) {
		return std::unexpected( store.error() );
	}

	const fs::path base =
		store->folder / NameFor( session, name, request, ingredients );
	const fs::path picture = store->isKept ? fs::path( base ) += ".png" : *path;
	const fs::path notes = fs::path( base ) += ".json";
	std::error_code error;

	std::optional<idJson> answer;
	if ( store->isKept && fs::exists( picture, error ) ) {
		answer = ReadAnswer( notes );
	}
	const bool isCached = answer.has_value();

	if ( !isCached ) {
		// nobody shall find half of a picture
		const fs::path part =
			store->folder / ( EditPreviewer_UniqueName() + ".part" );
		request.Set( "file", idJson::FromUTF8( part.string() ) );

		auto drawn =
			session.AskPreviewer( request, ingredients, store->folder );
		if ( !drawn ) {
			fs::remove( part, error );
			return drawn;
		}
		fs::rename( part, picture, error );
		if ( error ) {
			return EditFail( EDIT_FILE_ERROR,
				"can't write the picture: " + error.message(),
				picture.string() );
		}
		answer = *std::move( drawn );

		if ( store->isKept ) {
			std::ofstream( part, std::ios::binary ) << answer->Write();
			fs::rename( part, notes, error );
			DropOldest( store->folder );
		}
	}

	if ( path && *path != picture ) {
		fs::copy_file(
			picture, *path, fs::copy_options::overwrite_existing, error );
		if ( error ) {
			return EditFail( EDIT_FILE_ERROR,
				"can't write the picture: " + error.message(), path->string() );
		}
	}
	answer->Set(
		"file", idJson::FromUTF8( path.value_or( picture ).string() ) );
	answer->Set( "cached", isCached );
	return *std::move( answer );
}

/*
==============================================================================

    What is in a picture

==============================================================================
*/

static editResult_t<void> CheckSize( int size ) {
	if ( size < 16 || size > 2048 ) {
		return EditFail(
			EDIT_INVALID_PARAMETER, "\"size\" has to be from 16 to 2048" );
	}
	return {};
}

static editAsset_t AssetOf( const std::string &type, const std::string &name ) {
	return type == "model" ? EditAsset_OfModel( name )
						   : EditAsset_Make( type, name );
}

/*
================
CheckSheet

The device can't draw a page that is larger
================
*/
static editResult_t<void> CheckSheet(
	int size, int limit, int columns, int offset ) {
	constexpr int MAX_PAGE = 8192;
	constexpr int TEXTS = 80; // around a picture and above all

	if ( const auto checked = CheckSize( size ); !checked ) {
		return checked;
	}
	if ( limit < 1 || columns < 1 || offset < 0 ) {
		return EditFail( EDIT_INVALID_PARAMETER,
			"\"limit\" and \"columns\" have to be 1 or more, \"offset\" 0 "
			"or more" );
	}

	const int numColumns = std::min( columns, limit );
	const int numRows = ( limit + numColumns - 1 ) / numColumns;
	if ( std::max( numColumns, numRows + 1 ) > MAX_PAGE / ( size + TEXTS ) ) {
		return EditFail( EDIT_INVALID_PARAMETER,
			"so many pictures of this size don't fit on a page of 8192 "
			"pixels" );
	}
	return {};
}

/*
================
MakeRequest

One asset, and what the program can't know about it
================
*/
static idJson MakeRequest( const idEditAssets &assets, const std::string &type,
	const std::string &name ) {
	idJson request = idJson::Object( {
		{ "type", type },
		{ "name", name },
	} );

	if ( type == "material" ) {
		if ( const auto size = assets.TextureSizeOf( name ) ) {
			idJson units = idJson::Array();
			units.Append( size->width );
			units.Append( size->height );
			request.Set( "size", std::move( units ) );
		}
	}
	return request;
}

/*
================
Describe

An asset of a request with what it turned out to be
================
*/
static void Describe(
	idJson &result, const idJson &request, const idJson &facts ) {
	// the image of a light covers whatever the light does
	const idJson *look = facts.Find( "look" );
	const bool    isLight =
		look && ( look->GetUTF8() == "light" || look->GetUTF8() == "fog" );

	for ( const char *name : { "type", "name" } ) {
		result.Set( name, *request.Find( name ) );
	}
	if ( const idJson *size = request.Find( "size" ); size && !isLight ) {
		result.Set( "size", *size );
	}
	for ( const auto &[name, value] : facts.GetObject() ) {
		result.Set( name, value );
	}
}

/*
================
FindAnimation

The file for an animation of a model, which may be named itself
================
*/
static editResult_t<std::string> FindAnimation( const idEditDecls &decls,
	const std::string &model, const std::string &animation ) {
	std::string file = EditAsset_Make( ASSET_FILE, animation ).name;
	if ( file.ends_with( ".md5anim" ) ) {
		if ( !EditFiles_Open( file ) ) {
			return EditFail(
				EDIT_NOT_FOUND, "there is no file \"" + file + "\"" );
		}
		return file;
	}

	const auto known = EditModel_AnimationsOf( decls, model );
	const auto found = std::ranges::find_if( known, [&]( const auto &its ) {
		return EditText_Equal( its.name, animation );
	} );
	if ( found != known.end() ) {
		return found->file;
	}

	std::string names;
	for ( const editAnimation_t &its : known ) {
		names += ( names.empty() ? "" : ", " ) + its.name;
	}
	return std::unexpected( editError_t{ .code = EDIT_NOT_FOUND,
		.message = "the model \"" + model + "\" has no animation \"" + animation
			+ "\"",
		.hint = names.empty() ? "a decl of the type `model` has some, for a "
								"file it is the path of an .md5anim"
							  : "it has " + names } );
}

/*
================
AssetPicture
================
*/
static editResult_t<idJson> AssetPicture(
	idEditSession &session, const idEditParms &parms ) {
	const auto opened = session.Decls();
	if ( !opened ) {
		return std::unexpected( opened.error() );
	}
	const idEditDecls &decls = **opened;
	const idEditAssets assets( session.Documents(), decls );

	const std::string type = parms.GetString( "type" );
	const std::string name = parms.GetString( "name" );
	const editAsset_t asset = AssetOf( type, name );
	const int         size = parms.GetInteger( "size" );

	if ( const auto checked = CheckSize( size ); !checked ) {
		return std::unexpected( checked.error() );
	}
	if ( !assets.Exists( assets.Resolve( asset ) ) ) {
		return std::unexpected( editError_t{ .code = EDIT_NOT_FOUND,
			.message = "there is no " + type + " \"" + name + "\"",
			.hint = "`sk4 asset sheet " + type
				+ " <pattern>` shows all that fit" } );
	}

	idEditIngredients ingredients( decls, assets );
	ingredients.Add( asset );
	idJson request = MakeRequest( assets, type, name );

	for ( const char *option : { "skin", "animation" } ) {
		if ( parms.Has( option ) && type != "model" ) {
			return EditFail( EDIT_INVALID_PARAMETER,
				std::string( "\"" ) + option + "\" is for a model" );
		}
	}
	if ( parms.Has( "skin" ) ) {
		const std::string skin = parms.GetString( "skin" );
		if ( !decls.Find( DECL_SKIN, skin ) ) {
			return std::unexpected( editError_t{ .code = EDIT_NOT_FOUND,
				.message = "there is no skin \"" + skin + "\"",
				.hint = "`sk4 asset references model " + name
					+ "` and `sk4 decl list --type skin` look for one" } );
		}
		ingredients.Add( EditAsset_Make( "skin", skin ) );
		request.Set( "skin", skin );
	}
	if ( parms.Has( "animation" ) ) {
		const auto file =
			FindAnimation( decls, name, parms.GetString( "animation" ) );
		if ( !file ) {
			return std::unexpected( file.error() );
		}
		ingredients.Add( { ASSET_FILE, *file } );
		request.Set( "animation", *file );
	}
	if ( parms.Has( "time" ) ) {
		if ( parms.GetNumber( "time" ) < 0.0 ) {
			return EditFail(
				EDIT_INVALID_PARAMETER, "\"time\" has to be 0 or more" );
		}
		request.Set( "time", parms.GetNumber( "time" ) );
	}

	idJson list = idJson::Array();
	list.Append( request );
	const auto drawn = Draw( session, parms, name,
		idJson::Object( { { "size", size }, { "assets", list } } ),
		ingredients.States() );
	if ( !drawn ) {
		return drawn;
	}

	idJson result = idJson::Object();
	for ( const char *member : { "file", "width", "height", "cached" } ) {
		result.Set( member, *drawn->Find( member ) );
	}
	Describe( result, request, drawn->Find( "assets" )->GetArray()[0] );
	return result;
}

/*
==============================================================================

    Many in one picture

==============================================================================
*/

/*
================
FindAll

The names that a pattern fits to. Models are decls, and then the files
================
*/
static std::vector<std::string> FindAll( const idEditDecls &decls,
	const std::string &type, const std::string &pattern ) {
	const declType_t         declType = EditDecl_TypeFromName( type );
	std::vector<std::string> names;

	for ( const editDeclPlace_t &place : decls.Decls() ) {
		if ( place.decl->type == declType
			&& EditFiles_Matches( place.decl->name, pattern ) ) {
			names.push_back( place.decl->name );
		}
	}
	if ( type == "model" ) {
		for ( const char *extension : modelExtensions ) {
			for ( std::string &path : EditFiles_Tree( "models", extension ) ) {
				if ( EditFiles_Matches( path, pattern ) ) {
					names.push_back( std::move( path ) );
				}
			}
		}
	}
	return names;
}

// what is in front of the last slash that all names have in common
static std::string CommonFolder( const std::vector<std::string> &names ) {
	std::string common = names[0];

	for ( const std::string &name : names ) {
		const auto end = std::ranges::mismatch( common, name ).in1;
		common.erase( end, common.end() );
	}
	common.resize( common.rfind( '/' ) + 1 );
	return common;
}

/*
================
AssetSheet
================
*/
static editResult_t<idJson> AssetSheet(
	idEditSession &session, const idEditParms &parms ) {
	const auto opened = session.Decls();
	if ( !opened ) {
		return std::unexpected( opened.error() );
	}
	const idEditDecls &decls = **opened;
	const idEditAssets assets( session.Documents(), decls );

	const std::string type = parms.GetString( "type" );
	const std::string pattern = parms.GetString( "pattern" );
	const int         size = parms.GetInteger( "size" );
	const int         offset = parms.GetInteger( "offset" );
	const int         limit = parms.GetInteger( "limit" );
	const int         columns = parms.GetInteger( "columns" );

	if ( const auto checked = CheckSheet( size, limit, columns, offset );
		!checked ) {
		return std::unexpected( checked.error() );
	}

	const std::vector<std::string> found = FindAll( decls, type, pattern );
	if ( found.empty() ) {
		return std::unexpected( editError_t{ .code = EDIT_NOT_FOUND,
			.message = "no " + type + " fits to \"" + pattern + "\"",
			.hint = "a pattern is for the whole name, `*pipe*` finds all with "
					"a pipe in it" } );
	}

	// there is nothing to see in one that lacks its images
	idEditIngredients        ingredients( decls, assets );
	std::vector<std::string> shown;
	int                      numSkipped = 0;
	size_t                   next = offset;
	for ( ; next < found.size() && std::ssize( shown ) < limit; next++ ) {
		if ( ingredients.Add( AssetOf( type, found[next] ) ) ) {
			shown.push_back( found[next] );
		} else {
			numSkipped++;
		}
	}

	idJson counts = idJson::Object( {
		{ "total", found.size() },
		{ "skipped", numSkipped },
	} );
	if ( next < found.size() ) {
		counts.Set( "next", next );
	}
	if ( shown.empty() ) {
		return std::unexpected( editError_t{ .code = EDIT_NOT_FOUND,
			.message = "there is nothing to show",
			.hint = "`skipped` in `details` are those that lack an image or a "
					"mesh",
			.details = std::move( counts ) } );
	}

	const std::string folder = CommonFolder( shown );
	idJson            list = idJson::Array();
	for ( const std::string &name : shown ) {
		idJson request = MakeRequest( assets, type, name );
		request.Set( "label", name.substr( folder.size() ) );
		list.Append( std::move( request ) );
	}

	const std::string title = type + " " + pattern + ": "
		+ std::to_string( offset + 1 ) + " to " + std::to_string( next )
		+ " of " + std::to_string( found.size() )
		+ ( numSkipped ? ", without " + std::to_string( numSkipped )
					+ " that lack files"
					   : "" )
		+ ( folder.empty() ? "" : ", all in " + folder );
	const auto drawn = Draw( session, parms, "sheet_" + type,
		idJson::Object( {
			{ "title", title },
			{ "size", size },
			{ "columns", std::min<int>( columns, std::ssize( shown ) ) },
			{ "assets", list },
		} ),
		ingredients.States() );
	if ( !drawn ) {
		return drawn;
	}

	idJson result = idJson::Object();
	for ( const char *member : { "file", "width", "height", "cached" } ) {
		result.Set( member, *drawn->Find( member ) );
	}
	for ( const auto &[name, value] : counts.GetObject() ) {
		result.Set( name, value );
	}

	idJson described = idJson::Array();
	for ( size_t i = 0; i < shown.size(); i++ ) {
		idJson one = idJson::Object();
		Describe(
			one, list.GetArray()[i], drawn->Find( "assets" )->GetArray()[i] );
		described.Append( std::move( one ) );
	}
	result.Set( "assets", std::move( described ) );
	return result;
}

/*
================
Asset_AddPictures
================
*/
void Asset_AddPictures( idEditOperationTable &table ) {
	const editParm_t typeParm = { .name = "type",
		.help = "what it is. A `model` is a decl or a file",
		.type = EDIT_ENUM,
		.required = true,
		.positional = true,
		.values = pictureTypes };
	const editParm_t pathParm = { .name = "path",
		.help = "the PNG to write, in `.sk4/previews` of the project if there "
				"is none",
		.type = EDIT_PATH };

	table.Add( {
		.name = "asset.picture",
		.help = "Draw an asset into a PNG, and tell its size in units, its "
				"triangles, what kind of surface it is. A material is on a "
				"flat square under a lamp, with a checker behind if one can "
				"look through; a light is what it throws on a white floor. "
				"This needs a GPU, but no window.",
		.parms = {
			typeParm,
			{ .name = "name",
				.help = "of the decl, or the path of a model",
				.required = true,
				.positional = true },
			pathParm,
			{ .name = "size",
				.help = "of the picture in pixels, it is square",
				.type = EDIT_INTEGER,
				.defaultValue = 512 },
			{ .name = "skin", .help = "a skin for a model" },
			{ .name = "animation",
				.help = "let a model take a pose of this animation: a name "
						"that its decl has, or an .md5anim" },
			{ .name = "time",
				.help = "seconds since it began, for an animation, a particle "
						"and materials that move. Without it there is "
						"something to see",
				.type = EDIT_NUMBER },
		},
		.needs = EDIT_NEEDS_FILES,
		.function = AssetPicture,
	} );

	table.Add( {
		.name = "asset.sheet",
		.help = "Draw all assets that a pattern finds into one PNG, with their "
				"names and sizes, to choose by the look. Those that lack an "
				"image or a mesh are left out, `skipped` counts them.",
		.parms = {
			typeParm,
			{ .name = "pattern",
				.help = "for the whole name, `*` is any text and `?` any "
						"character",
				.defaultValue = "*",
				.positional = true },
			pathParm,
			{ .name = "limit",
				.help = "no more pictures than this. If there are more assets, "
						"`next` is the `offset` for the rest",
				.type = EDIT_INTEGER,
				.defaultValue = 48 },
			{ .name = "offset",
				.help = "how many assets to leave out at the beginning",
				.type = EDIT_INTEGER,
				.defaultValue = 0 },
			{ .name = "columns",
				.help = "how many are in a row",
				.type = EDIT_INTEGER,
				.defaultValue = 8 },
			{ .name = "size",
				.help = "of each picture, in pixels",
				.type = EDIT_INTEGER,
				.defaultValue = 192 },
		},
		.needs = EDIT_NEEDS_FILES,
		.function = AssetSheet,
	} );
}
