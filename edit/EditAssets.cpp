// SPDX-License-Identifier: GPL-3.0-or-later

#include "precompiled.h"

#include <algorithm>
#include <optional>

#include "EditAssets.h"
#include "EditLexer.h"
#include "EditMedia.h"
#include "EditReferences.h"

static bool HasPrefix( std::string_view text, std::string_view prefix ) {
	return EditText_Equal( text.substr( 0, prefix.size() ), prefix );
}

static bool HasSuffix( std::string_view text, std::string_view suffix ) {
	return text.size() >= suffix.size()
		&& EditText_Equal( text.substr( text.size() - suffix.size() ), suffix );
}

static bool IsAnyOf( const char *word, std::span<const char *const> words ) {
	return std::ranges::any_of( words,
		[&]( const char *known ) { return !idStr::Icmp( word, known ); } );
}

// what is behind the last dot, unless that is in the name of a folder
static std::string_view ExtensionOf( std::string_view name ) {
	const size_t dot = name.rfind( '.' );

	return dot == std::string_view::npos
			|| name.find_first_of( "/\\", dot ) != std::string_view::npos
		? std::string_view()
		: name.substr( dot );
}

editAsset_t EditAsset_Make( std::string_view type, std::string_view name ) {
	if ( type != ASSET_FILE && type != ASSET_UNKNOWN ) {
		return { type, EditDecl_CanonicalName( name ) };
	}

	std::string path;
	for ( const char c : name ) {
		path += c == '\\' ? '/' : idStr::ToLower( c );
	}
	return { type, std::move( path ) };
}

/*
==============================================================================

    Which word is followed by the name of what

==============================================================================
*/

// not a type: a model is a decl, a particle or a file, its extension tells
static constexpr std::string_view ANY_MODEL = "?model";
// nor this: a sound shader, or the key of an entity that has its name
static constexpr std::string_view ANY_SOUND = "?sound";

struct keyRule_t {
	const char      *key;
	bool             isPrefix;
	std::string_view type;
};

// idGameLocal::CacheDictionaryMedia. The first that fits counts
static constexpr keyRule_t dictRules[] = {
	{ "model", true, ANY_MODEL },
	{ "s_shader", false, "sound" },
	{ "snd", true, "sound" },
	{ "gui_noninteractive", false, ASSET_UNKNOWN },
	{ "gui_parm", true, ASSET_UNKNOWN },
	{ "gui_inventory", false, ASSET_UNKNOWN },
	{ "gui", true, ASSET_FILE },
	{ "texture", false, "material" },
	{ "mtr", true, "material" },
	{ "inv_icon", true, "material" },
	{ "fx", true, "fx" },
	{ "smoke", true, "particle" },
	{ "skin", true, "skin" },
	{ "def", true, "entityDef" },
	{ "pda_name", true, "pda" },
	{ "video", true, "video" },
	{ "audio", true, "audio" },
	// not loaded early, but looked up
	{ "inherit", true, "entityDef" },
	{ "classname", false, "entityDef" },
	{ "articulatedFigure", false, "articulatedFigure" },
	{ "ragdoll", false, "articulatedFigure" },
	{ "clipmodel", false, ANY_MODEL },
	{ "editor_material", false, "material" },
	{ "editor_model", false, ANY_MODEL },
};

// Words in the text of a decl or a GUI that are followed by one name

static constexpr keyRule_t skinRules[] = {
	{ "model", false, ANY_MODEL },
};

static constexpr keyRule_t soundRules[] = {
	{ "altSound", false, "sound" },
};

static constexpr keyRule_t particleRules[] = {
	{ "material", false, "material" },
};

static constexpr keyRule_t fxRules[] = {
	{ "light", false, "material" },
	{ "attachlight", false, "material" },
	{ "model", false, ANY_MODEL },
	{ "attachentity", false, ANY_MODEL },
	{ "particle", false, "particle" },
	{ "decal", false, "material" },
	{ "sound", false, "sound" },
	{ "launch", false, "entityDef" },
	{ "shockwave", false, "entityDef" },
};

static constexpr keyRule_t pdaRules[] = {
	{ "icon", false, "material" },
	{ "pda_email", false, "email" },
	{ "pda_audio", false, "audio" },
	{ "pda_video", false, "video" },
	{ "image", false, "material" },
	{ "preview", false, "material" },
	{ "video", false, "material" },
	{ "audio", false, "sound" },
};

static constexpr keyRule_t modelRules[] = {
	{ "inherit", false, "model" },
	{ "skin", false, "skin" },
	{ "mesh", false, ASSET_FILE },
	// idAnim::AddFrameCommand
	{ "sound", true, ANY_SOUND },
	{ "fx", false, "fx" },
	{ "triggerSmokeParticle", false, "particle" },
	{ "melee", false, "entityDef" },
	{ "direct_damage", false, "entityDef" },
	{ "attack_begin", false, "entityDef" },
	{ "launch_projectile", false, "entityDef" },
};

static constexpr keyRule_t guiRules[] = {
	{ "background", false, "material" },
	{ "thumbShader", false, "material" },
	{ "barImage", false, "material" },
	{ "markerMat", false, "material" },
	{ "markerStop", false, "material" },
	{ "model", false, ANY_MODEL },
	{ "skin", false, "skin" },
	{ "localSound", false, "sound" },
	{ "include", false, ASSET_FILE },
};

static constexpr const char *imageKeys[] = {
	"map",
	"cubeMap",
	"cameraCubeMap",
	"diffusemap",
	"bumpmap",
	"specularmap",
	"lightFalloffImage",
	"qer_editorimage",
};

static const keyRule_t *FindRule(
	std::span<const keyRule_t> rules, std::string_view key ) {
	const auto found = std::ranges::find_if( rules, [&]( const auto &rule ) {
		return rule.isPrefix ? HasPrefix( key, rule.key )
							 : EditText_Equal( key, rule.key );
	} );
	return found != rules.end() ? &*found : nullptr;
}

static std::string_view TypeOfModel( std::string_view name ) {
	const std::string_view extension = ExtensionOf( name );

	if ( extension.empty() ) {
		return "model";
	}
	return EditText_Equal( extension, ".prt" ) ? std::string_view( "particle" )
											   : ASSET_FILE;
}

editAsset_t EditAsset_OfModel( std::string_view name ) {
	return EditAsset_Make( TypeOfModel( name ), name );
}

editAsset_t EditAsset_OfKind( std::string_view kind, std::string_view name ) {
	return kind == "model" ? EditAsset_OfModel( name )
						   : EditAsset_Make( kind, name );
}

std::optional<std::string> EditAsset_InKey(
	std::string_view key, std::string_view kind, const std::string &name ) {
	const keyRule_t *rule = FindRule( dictRules, key );
	if ( rule && rule->type == ANY_MODEL && kind == "particle" ) {
		return name + ".prt";
	}
	const bool isModel = rule && rule->type == ANY_MODEL && kind == "model";
	return isModel || ( rule && rule->type == kind ) ? std::optional( name )
													 : std::nullopt;
}

/*
================
EditAssets_Find

Decls first, and then the files
================
*/
std::vector<std::string> EditAssets_Find( const idEditDecls &decls,
	std::string_view kind, std::string_view pattern ) {
	const declType_t         type = EditDecl_TypeFromName( kind );
	std::vector<std::string> names;

	for ( const editDeclPlace_t &place : decls.Decls() ) {
		if ( place.decl->type == type
			&& EditFiles_Matches( place.decl->name, pattern ) ) {
			names.push_back( place.decl->name );
		}
	}
	if ( kind == "model" ) {
		for ( const char *extension : { ".lwo", ".ase", ".ma", ".md5mesh" } ) {
			for ( std::string &path : EditFiles_Tree( "models", extension ) ) {
				if ( EditFiles_Matches( path, pattern ) ) {
					names.push_back( std::move( path ) );
				}
			}
		}
	}
	return names;
}

/*
==============================================================================

    idReferenceFinder

    Walks through one text. One function for each kind of text.

==============================================================================
*/

class idReferenceFinder {
public:
	explicit idReferenceFinder( const std::string &text ) : text( text ) {}

	void AddOwner( std::string name ) {
		references.owners.push_back( std::move( name ) );
	}

	void Decl( const idEditDeclFile &file, const editDecl_t &decl );
	void Map();
	void Gui();
	void Strings();
	void Md5Mesh();
	void AseModel();
	void LwoModel();

	editReferences_t Take() { return std::move( references ); }

private:
	const std::string &text;
	editReferences_t   references;

	void Add( std::string_view type, std::string_view name, mapRange_t range,
		std::string_view key );
	void AddToken( std::string_view type, const idToken &token,
		const idEditLexer &src, std::string_view key );
	void AddKey(
		std::string_view key, std::string_view value, mapRange_t range );

	void Words( idEditLexer &src, std::span<const keyRule_t> rules );
	void Material( idEditLexer &src );
	void Image( idEditLexer &src, std::string_view key );
	void Skin( idEditLexer &src );
	void Sound( idEditLexer &src );
	void Figure( idEditLexer &src );
	void Model( idEditLexer &src );
};

/*
================
idReferenceFinder::Add

The range is that of the token, or of what is in its quotes
================
*/
void idReferenceFinder::Add( std::string_view type, std::string_view name,
	mapRange_t range, std::string_view key ) {
	if ( name.empty() ) {
		return;
	}
	if ( type == ANY_MODEL ) {
		type = TypeOfModel( name );
	}

	if ( range.Length() >= 2 && text[range.begin] == '"' ) {
		range.begin++;
		range.end--;
	}
	if ( range.In( text ) != name ) {
		range = {}; // of several strings, for one
	} else if ( type != ASSET_FILE && type != ASSET_UNKNOWN ) {
		range.end = range.begin + std::min( name.rfind( '.' ), name.size() );
	}

	references.list.push_back( { .asset = EditAsset_Make( type, name ),
		.key = std::string( key ),
		.owner = (int)references.owners.size() - 1,
		.range = range } );
}

void idReferenceFinder::AddToken( std::string_view type, const idToken &token,
	const idEditLexer &src, std::string_view key ) {
	Add( type, token.c_str(), src.Range(), key );
}

/*
================
idReferenceFinder::AddKey

A key of an entity or an entityDef
================
*/
void idReferenceFinder::AddKey(
	std::string_view key, std::string_view value, mapRange_t range ) {
	const keyRule_t *rule = FindRule( dictRules, key );

	// the particle and how long it lives: "smoke.prt-2.5"
	if ( rule && rule->type == "particle" ) {
		if ( const size_t dash = value.find( '-' );
			dash != std::string_view::npos && dash > 0 ) {
			range.begin += text[range.begin] == '"';
			range.end = range.begin + dash;
			value = value.substr( 0, dash );
		}
	}
	Add( rule ? rule->type : ASSET_UNKNOWN, value, range, key );
}

/*
================
idReferenceFinder::Words

Names behind words of a list. Other strings may be names, too
================
*/
void idReferenceFinder::Words(
	idEditLexer &src, std::span<const keyRule_t> rules ) {
	idToken token;

	while ( src.Read( token ) ) {
		if ( token.type == TT_STRING ) {
			AddToken( ASSET_UNKNOWN, token, src, "" );
			continue;
		}

		const keyRule_t *rule = FindRule( rules, token.c_str() );
		if ( !rule || token.type != TT_NAME ) {
			continue;
		}

		const std::string key = token.c_str();
		if ( !src.ReadOnLine( token ) ) {
			continue;
		}
		if ( token.type != TT_STRING && token.type != TT_NAME ) {
			src.Unread( token );
			continue;
		}

		std::string_view type = rule->type;
		if ( type == ANY_SOUND ) {
			// the engine compares these with case
			type = std::string_view( token.c_str() ).starts_with( "snd_" )
				? ASSET_UNKNOWN
				: std::string_view( "sound" );
		}
		AddToken( type, token, src, key );
	}
}

/*
================
idReferenceFinder::Image

An image, or a program that makes one of others: R_ParsePastImageProgram
================
*/
void idReferenceFinder::Image( idEditLexer &src, std::string_view key ) {
	static constexpr const char *oneImage[] = { "heightmap", "smoothnormals",
		"scale", "invertAlpha", "invertColor", "makeIntensity", "makeAlpha" };
	static constexpr const char *twoImages[] = { "addnormals", "add" };
	idToken                      token;

	if ( !src.Read( token ) ) {
		return;
	}

	const bool hasTwo = IsAnyOf( token, twoImages );
	if ( !hasTwo && !IsAnyOf( token, oneImage ) ) {
		if ( token.type == TT_PUNCTUATION ) {
			src.Unread( token );
		} else {
			AddToken( ASSET_IMAGE, token, src, key );
		}
		return;
	}

	if ( !src.Read( token ) || !idEditLexer::IsSign( token, '(' ) ) {
		return;
	}
	Image( src, key );
	if ( hasTwo && src.Read( token ) && idEditLexer::IsSign( token, ',' ) ) {
		Image( src, key );
	}
	while ( src.Read( token ) && !idEditLexer::IsSign( token, ')' ) ) {}
}

/*
================
idReferenceFinder::Material
================
*/
void idReferenceFinder::Material( idEditLexer &src ) {
	static constexpr const char *mapOptions[] = { "cubeMap", "cameraCubeMap",
		"nearest", "linear", "clamp", "noclamp", "zeroclamp", "alphazeroclamp",
		"forceHighQuality", "uncompressed", "highquality", "nopicmip" };
	idToken                      token;
	idToken    last; // a table is known by the [ behind its name
	mapRange_t lastRange;

	while ( src.Read( token ) ) {
		if ( idEditLexer::IsSign( token, '[' ) && last.type == TT_NAME ) {
			Add( "table", last.c_str(), lastRange, "[" );
		}
		last = token;
		lastRange = src.Range();

		const std::string key = token.c_str();
		if ( token.type != TT_NAME ) {
			continue;
		}

		if ( !token.Icmp( "blend" ) ) {
			// `blend bumpmap`, which is no image
			src.Read( token );
		} else if ( IsAnyOf( token, imageKeys ) ) {
			Image( src, key );
		} else if ( !token.Icmp( "fragmentMap" ) ) {
			src.Read( token ); // which one
			while ( src.Read( token ) && IsAnyOf( token, mapOptions ) ) {}
			src.Unread( token );
			Image( src, key );
		} else if ( !token.Icmp( "videoMap" ) ) {
			if ( src.Read( token ) && !token.Icmp( "loop" ) ) {
				src.Read( token );
			}
			AddToken( ASSET_FILE, token, src, key );
		} else if ( !token.Icmp( "guisurf" ) ) {
			// or `entity`, `entity2`, `entity3`
			if ( src.ReadOnLine( token )
				&& !HasPrefix( token.c_str(), "entity" ) ) {
				AddToken( ASSET_FILE, token, src, key );
			}
		} else if ( !token.Icmp( "megaTexture" ) ) {
			if ( src.ReadOnLine( token ) ) {
				AddToken( ASSET_FILE, token, src, key );
			}
		} else if ( !token.Icmp( "renderbump" )
			|| !token.Icmp( "description" ) ) {
			// what the maps were made of, long ago
			src.SkipLine();
		}
	}
}

/*
================
idReferenceFinder::Skin

Pairs of materials, `*` is all others
================
*/
void idReferenceFinder::Skin( idEditLexer &src ) {
	idToken token;

	src.Read( token ); // the brace
	while ( src.Read( token ) && !idEditLexer::IsSign( token, '}' ) ) {
		const std::string key = token.c_str();

		if ( !token.Icmp( "model" ) ) {
			if ( src.Read( token ) ) {
				AddToken( ANY_MODEL, token, src, key );
			}
			continue;
		}
		if ( key != "*" ) {
			AddToken( "material", token, src, "from" );
		}
		if ( src.Read( token ) ) {
			AddToken( "material", token, src, "to" );
		}
	}
}

/*
================
idReferenceFinder::Sound
================
*/
void idReferenceFinder::Sound( idEditLexer &src ) {
	idToken token;

	while ( src.Read( token ) ) {
		if ( HasSuffix( token.c_str(), ".wav" )
			|| HasSuffix( token.c_str(), ".ogg" ) ) {
			AddToken( ASSET_FILE, token, src, "" );
		} else if ( !token.Icmp( "leadin" ) ) {
			if ( src.Read( token ) ) {
				AddToken( ASSET_FILE, token, src, "leadin" );
			}
		} else if ( !token.Icmp( "altSound" ) ) {
			if ( src.Read( token ) ) {
				AddToken( "sound", token, src, "altSound" );
			}
		} else if ( !token.Icmp( "description" ) ) {
			src.Read( token );
		}
	}
}

/*
================
idReferenceFinder::Figure

A `model` of a body is a shape, only the one of the settings is a name
================
*/
void idReferenceFinder::Figure( idEditLexer &src ) {
	idToken token;

	while ( src.Read( token ) ) {
		std::string_view  type;
		const std::string key = token.c_str();

		if ( !token.Icmp( "model" ) ) {
			type = ANY_MODEL;
		} else if ( !token.Icmp( "skin" ) ) {
			type = "skin";
		} else if ( !token.Icmp( "mesh" ) || !token.Icmp( "anim" ) ) {
			type = ASSET_FILE;
		} else {
			continue;
		}
		if ( token.type == TT_NAME && src.Read( token )
			&& token.type == TT_STRING ) {
			AddToken( type, token, src, key );
		}
	}
}

/*
================
idReferenceFinder::Model

idDeclModelDef::Parse and ParseAnim: `anim <name> <file>, <file>...`
================
*/
void idReferenceFinder::Model( idEditLexer &src ) {
	idToken token;

	while ( src.Read( token ) ) {
		const std::string key = token.c_str();

		if ( !token.Icmp( "anim" ) ) {
			src.Read( token ); // its name

			while ( src.ReadOnLine( token ) ) {
				if ( token.type == TT_PUNCTUATION ) {
					if ( !idEditLexer::IsSign( token, ',' ) ) {
						src.Unread( token );
						break;
					}
					continue;
				}
				AddToken( ASSET_FILE, token, src, key );
			}
			continue;
		}

		// the joint comes first
		if ( !token.Icmp( "trigger_fx" ) ) {
			src.ReadOnLine( token );
			if ( src.ReadOnLine( token ) ) {
				AddToken( "fx", token, src, key );
			}
			continue;
		}
		if ( !token.Icmp( "start_emitter" ) ) {
			src.ReadOnLine( token );
			src.ReadOnLine( token );
			if ( src.ReadOnLine( token ) ) {
				AddToken( "particle", token, src, key );
			}
			continue;
		}

		const keyRule_t *rule = FindRule( modelRules, token.c_str() );
		if ( !rule || !src.ReadOnLine( token )
			|| token.type == TT_PUNCTUATION ) {
			continue;
		}
		if ( rule->type != ANY_SOUND ) {
			AddToken( rule->type, token, src, key );
		} else if ( !token.Icmpn( "snd_", 4 ) ) {
			// a key of the entity, which has the name
			continue;
		} else {
			AddToken( "sound", token, src, key );
		}
	}
}

/*
================
idReferenceFinder::Decl
================
*/
void idReferenceFinder::Decl(
	const idEditDeclFile &file, const editDecl_t &decl ) {
	if ( decl.type == DECL_ENTITYDEF || decl.type == DECL_MAPDEF ) {
		for ( const editDeclKey_t &key : file.KeysOf( decl ) ) {
			AddKey( key.key, key.value, key.valueRange );
		}
		return;
	}

	idEditLexer src( text, decl.body.begin, decl.body.end );

	switch ( decl.type ) {
		case DECL_MATERIAL: Material( src ); break;
		case DECL_SKIN: Skin( src ); break;
		case DECL_SOUND: Sound( src ); break;
		case DECL_FX: Words( src, fxRules ); break;
		case DECL_PARTICLE: Words( src, particleRules ); break;
		case DECL_AF: Figure( src ); break;
		case DECL_MODELDEF: Model( src ); break;
		case DECL_PDA:
		case DECL_EMAIL:
		case DECL_VIDEO:
		case DECL_AUDIO: Words( src, pdaRules ); break;
		default: break;
	}
}

/*
================
idReferenceFinder::Map

Keys of entities, and the materials of brushes and patches
================
*/
void idReferenceFinder::Map() {
	idEditMapParser          parser( text );
	float                    version = 0.0f;
	std::vector<mapEntity_t> entities;

	references.isCutOff = !parser.ParseMap( version, entities );

	for ( size_t i = 0; i < entities.size(); i++ ) {
		const mapEntity_t &entity = entities[i];
		std::string        name = "#" + std::to_string( i );

		const auto at = [&]( size_t base, mapRange_t range ) {
			return mapRange_t{ base + range.begin, base + range.end };
		};
		const auto textOf = [&]( mapRange_t range ) {
			return EditText_Unquoted( range.In( text ) );
		};

		for ( const mapKey_t &key : entity.keys ) {
			if ( EditText_Equal(
					 textOf( at( entity.range.begin, key.key ) ), "name" ) ) {
				name = textOf( at( entity.range.begin, key.value ) );
			}
		}
		AddOwner( "entity " + name );

		for ( const mapKey_t &key : entity.keys ) {
			const mapRange_t value = at( entity.range.begin, key.value );
			AddKey( textOf( at( entity.range.begin, key.key ) ),
				textOf( value ), value );
		}

		for ( const mapPrimitive_t &primitive : entity.primitives ) {
			const mapRange_t range = at( entity.range.begin, primitive.range );
			idEditMapParser  inside( range.In( text ) );
			mapPrimitive_t   parsed;
			mapPrimitiveBody_t body;

			if ( !inside.ParsePrimitive( parsed, body ) ) {
				continue;
			}

			// maps from before version 2 leave out the folder
			const auto addMaterial = [&]( mapRange_t material ) {
				const mapRange_t       inText = at( range.begin, material );
				const std::string_view name = textOf( inText );

				if ( version < 2.0f ) {
					Add( "material", "textures/" + std::string( name ), inText,
						"material" );
				} else {
					Add( "material", name, inText, "material" );
				}
			};
			if ( body.IsPatch() ) {
				addMaterial( body.material );
			}
			for ( const mapFace_t &face : body.faces ) {
				addMaterial( face.material );
			}
		}
	}
}

/*
================
idReferenceFinder::Gui

`background "x"`, `set "window::background" "x"`, and #include
================
*/
void idReferenceFinder::Gui() {
	idEditLexer src( text, 0, text.size() );
	idToken     token;
	bool        isVariable = false; // behind `set`

	while ( src.Read( token ) ) {
		std::string key = token.c_str();
		const bool  wasSet = std::exchange(
            isVariable, token.type == TT_NAME && !token.Icmp( "set" ) );

		if ( const size_t colons = key.rfind( "::" );
			colons != std::string::npos ) {
			key.erase( 0, colons + 2 );
		} else if ( token.type == TT_STRING && !wasSet ) {
			AddToken( ASSET_UNKNOWN, token, src, "" );
			continue;
		}

		const keyRule_t *rule = FindRule( guiRules, key );
		if ( !rule || !src.ReadOnLine( token ) ) {
			continue;
		}
		if ( token.type != TT_STRING ) {
			src.Unread( token );
			continue;
		}

		// "$other::background" and "gui::image" are variables
		const std::string_view value = token.c_str();
		const bool             isName =
			!value.starts_with( '$' ) && !value.contains( "::" );
		AddToken( isName ? rule->type : ASSET_UNKNOWN, token, src, key );
	}
	references.isCutOff = src.IsStuck();
}

/*
================
idReferenceFinder::Strings

A script says nowhere what a string is
================
*/
void idReferenceFinder::Strings() {
	idEditLexer src( text, 0, text.size() );
	idToken     token;

	while ( src.Read( token ) ) {
		if ( token.type == TT_STRING ) {
			AddToken( ASSET_UNKNOWN, token, src, "" );
		}
	}
	references.isCutOff = src.IsStuck();
}

/*
==============================================================================

    Models have the names of their materials in them. Nobody writes these
    files but the program they come from, so the names have no range.

==============================================================================
*/

void idReferenceFinder::Md5Mesh() {
	idEditLexer src( text, 0, text.size() );
	idToken     token;

	while ( src.Read( token ) ) {
		if ( !token.Icmp( "shader" ) && src.Read( token ) ) {
			Add( "material", token.c_str(), {}, "shader" );
		}
	}
}

// The path of an artist: "//server/doom/base/textures/a.tga"
void idReferenceFinder::AseModel() {
	const std::string_view word = "*BITMAP";

	for ( size_t at = text.find( word ); at != std::string::npos;
		at = text.find( word, at + 1 ) ) {
		const std::string_view line =
			std::string_view( text ).substr( at, text.find( '\n', at ) - at );
		const size_t open = line.find( '"' );
		const size_t close = line.rfind( '"' );

		if ( open == close ) {
			continue;
		}

		const std::string path = EditAsset_Make(
			ASSET_FILE, line.substr( open + 1, close - open - 1 ) )
									 .name;
		if ( const size_t game = path.find( "/" BASE_GAMEDIR "/" );
			game != std::string::npos ) {
			Add( "material",
				path.substr( game + strlen( "/" BASE_GAMEDIR "/" ) ), {},
				"*BITMAP" );
		}
	}
}

/*
================
idReferenceFinder::LwoModel

A FORM with chunks: a name of four letters, the size with the first byte first,
and the data, padded to two bytes. The name of a surface is a material
================
*/
void idReferenceFinder::LwoModel() {
	const size_t header = 8;

	const auto sizeAt = [&]( size_t offset ) {
		size_t size = 0;
		for ( int i = 0; i < 4; i++ ) {
			size = size << 8 | (byte)text[offset + i];
		}
		return size;
	};

	for ( size_t at = header + 4; at + header <= text.size(); ) {
		const size_t data = at + header;
		const size_t size = std::min( sizeAt( at + 4 ), text.size() - data );

		if ( text.compare( at, 4, "SURF" ) == 0 ) {
			const std::string_view chunk( text.data() + data, size );
			Add( "material", chunk.substr( 0, chunk.find( '\0' ) ), {},
				"surface" );
		}
		at = data + size + size % 2;
	}
}

/*
==============================================================================

    Files

==============================================================================
*/

static std::string OwnerName( const editDecl_t &decl ) {
	return std::string( EditDecl_TypeName( decl.type ) ) + " " + decl.name;
}

editReferences_t EditAssets_InDecl(
	const idEditDeclFile &file, const editDecl_t &decl ) {
	idReferenceFinder finder( file.Text().Bytes() );

	finder.AddOwner( OwnerName( decl ) );
	finder.Decl( file, decl );
	return finder.Take();
}

editReferences_t EditAssets_InFile(
	const std::string &path, const std::string &text ) {
	idReferenceFinder finder( text );

	if ( EditDecl_FolderForPath( path ) ) {
		idEditDeclFile file;

		// damaged files as well
		if ( !file.Open( idEditText( text ), path ) ) {
			return finder.Take();
		}
		for ( const editDecl_t &decl : file.Decls() ) {
			finder.AddOwner( OwnerName( decl ) );
			finder.Decl( file, decl );
		}
	} else if ( HasSuffix( path, ".map" ) ) {
		finder.Map();
	} else if ( HasSuffix( path, ".script" ) ) {
		finder.Strings();
	} else if ( HasSuffix( path, ".md5mesh" ) ) {
		finder.Md5Mesh();
	} else if ( HasSuffix( path, ".ase" ) ) {
		finder.AseModel();
	} else if ( HasSuffix( path, ".lwo" ) ) {
		finder.LwoModel();
	} else if ( HasPrefix( path, "guis/" ) ) {
		finder.Gui();
	}
	return finder.Take();
}

std::vector<std::string> EditAssets_Limits() {
	return {
		"scripts: a string that is the name is in `maybe`, one that a script "
		"puts together is not found",
		"the code of the game and the engine, which knows some names",
		"compiled maps (.proc, .cm, .aas48) and other models than .lwo, .ase "
		"and .md5mesh are not searched",
	};
}

/*
==============================================================================

    idEditAssets

==============================================================================
*/

bool idEditAssets::HasFile( const std::string &path ) const {
	return documents.FindChanged( path ) || EditFiles_Open( path );
}

bool idEditAssets::Exists( const editAsset_t &asset ) const {
	if ( asset.type == ASSET_FILE ) {
		// an .ogg takes the place of a .wav
		return HasFile( asset.name )
			|| ( asset.name.ends_with( ".wav" )
				&& HasFile(
					asset.name.substr( 0, asset.name.size() - 4 ) + ".ogg" ) );
	}
	if ( asset.type != ASSET_IMAGE ) {
		return decls.FindCanonical(
			EditDecl_TypeFromName( asset.type ), asset.name );
	}

	if ( asset.name.starts_with( '_' ) ) {
		return true;
	}

	// a cube has six
	for ( const char *side : { "", "_px", "_forward" } ) {
		for ( const char *extension : { ".tga", ".jpg" } ) {
			if ( HasFile( asset.name + side + extension ) ) {
				return true;
			}
		}
	}
	return HasFile( "dds/" + asset.name + ".dds" );
}

editAsset_t idEditAssets::Resolve( const editAsset_t &asset ) const {
	if ( asset.type == "material" && !Exists( asset ) ) {
		return { ASSET_IMAGE, asset.name };
	}
	if ( asset.type == "sound" && !Exists( asset ) ) {
		return { ASSET_FILE, asset.name + ".wav" };
	}
	return asset;
}

/*
================
idEditAssets::MissingOf
================
*/
std::vector<editReference_t> idEditAssets::MissingOf(
	const editReferences_t &references ) const {
	std::vector<editReference_t> missing;

	for ( const editReference_t &reference : references.list ) {
		if ( reference.asset.type != ASSET_UNKNOWN
			&& !EditText_Equal( reference.key, "qer_editorimage" )
			&& !Exists( Resolve( reference.asset ) ) ) {
			missing.push_back( reference );
		}
	}
	return missing;
}

/*
================
idEditAssets::ImagesOf

As idMaterial::GetEditorImage
================
*/
std::vector<std::string> idEditAssets::ImagesOf(
	std::string_view material ) const {
	const editAsset_t asset = EditAsset_Make( "material", material );

	const editDeclPlace_t *place =
		decls.FindCanonical( DECL_MATERIAL, asset.name );
	if ( !place ) {
		return { asset.name };
	}

	const auto rank = []( const editReference_t &reference ) {
		constexpr const char *order[] = { "qer_editorimage", "diffusemap",
			"map" };

		return std::ranges::find_if( order, [&]( const char *key ) {
			return EditText_Equal( reference.key, key );
		} ) - std::begin( order );
	};
	constexpr int NUM_RANKS = 3;

	editReferences_t references =
		EditAssets_InDecl( *place->source->file, *place->decl );
	std::erase_if( references.list, [&]( const editReference_t &reference ) {
		return reference.asset.type != ASSET_IMAGE
			|| rank( reference ) == NUM_RANKS;
	} );
	std::ranges::stable_sort( references.list, {}, rank );

	std::vector<std::string> images;
	images.reserve( references.list.size() );
	for ( const editReference_t &reference : references.list ) {
		images.push_back( reference.asset.name );
	}
	return images;
}

/*
================
idEditAssets::TextureSizeOf
================
*/
std::optional<editTextureSize_t> idEditAssets::TextureSizeOf(
	std::string_view material ) const {
	for ( const std::string &image : ImagesOf( material ) ) {
		for ( const std::string &path : EditImage_Paths( image ) ) {
			const std::unique_ptr<idFile> file = EditFiles_Open( path );
			const auto bytes = file ? EditFiles_Read( *file ) : std::string();
			if ( !bytes || bytes->empty() ) {
				continue;
			}

			const editImageHeader_t header =
				EditImage_ReadHeader( path, *bytes );
			if ( header.problem.empty() ) {
				constexpr float SCALE = editTextureSize_t::TEXELS_PER_UNIT;

				return editTextureSize_t{ static_cast<float>( header.width )
						/ SCALE,
					static_cast<float>( header.height ) / SCALE };
			}
		}
	}
	return std::nullopt;
}

/*
================
idEditAssets::FilesToSearch
================
*/
std::vector<std::string> idEditAssets::FilesToSearch() const {
	std::vector<std::string> files;

	for ( const editDeclSource_t &source : decls.Sources() ) {
		files.push_back( source.path );
	}

	const struct {
		const char *folder;
		const char *extension;
	} others[] = {
		{ "guis", "" },
		{ "maps", ".map" },
		{ "maps", ".script" },
		{ "script", ".script" },
		{ "models", ".lwo" },
		{ "models", ".ase" },
		{ "models", ".md5mesh" },
	};
	for ( const auto &other : others ) {
		for ( std::string &path :
			EditFiles_Tree( other.folder, other.extension ) ) {
			// next to the text there are images
			if ( !HasSuffix( path, ".tga" ) ) {
				files.push_back( std::move( path ) );
			}
		}
	}

	// those that nobody has saved yet
	for ( const std::string &path : documents.ChangedPaths() ) {
		const bool isKnown =
			std::ranges::any_of( files, [&]( const std::string &file ) {
				return EditText_Equal( file, path );
			} );
		if ( !isKnown ) {
			files.push_back( path );
		}
	}
	return files;
}

/*
================
idEditAssets::UsersOf
================
*/
editResult_t<std::vector<editUser_t>> idEditAssets::UsersOf(
	const editAsset_t &asset ) const {
	std::vector<editUser_t> users;

	// Most files don't have the name in them, and aren't looked at closer. In
	// front of the last part there may be a / or a backslash
	const std::string_view name = asset.name;
	std::string            word( name.substr( name.rfind( '/' ) + 1 ) );
	const bool             isSoundFile =
		asset.type == ASSET_FILE && HasSuffix( name, ".wav" );
	if ( isSoundFile ) {
		word.resize( word.size() - 4 );
	}

	for ( const std::string &path : FilesToSearch() ) {
		std::string text;

		if ( const idEditDocument *document = documents.FindChanged( path ) ) {
			text = document->Text().Bytes();
		} else if ( const auto file = EditFiles_Open( path ) ) {
			editResult_t<std::string> bytes = EditFiles_Read( *file );
			if ( !bytes ) {
				return std::unexpected( bytes.error() );
			}
			text = std::move( *bytes );
		}

		const auto found = std::ranges::search(
			text, word, {}, []( char c ) { return idStr::ToLower( c ); } );
		if ( found.empty() ) {
			continue;
		}

		editReferences_t references = EditAssets_InFile( path, text );
		std::erase_if(
			references.list, [&]( const editReference_t &reference ) {
				const editAsset_t &other = reference.asset;

				if ( other.type == ASSET_UNKNOWN ) {
					return EditAsset_Make( asset.type, other.name ) != asset;
				}
				return other != asset
					&& ( !name.starts_with( other.name )
						|| Resolve( other ) != asset );
			} );
		if ( !references.list.empty() || references.isCutOff ) {
			users.push_back(
				{ path, std::move( text ), std::move( references ) } );
		}
	}
	return users;
}

static std::string OwnerOf(
	const editReferences_t &references, const editReference_t &reference ) {
	return reference.owner >= 0 ? references.owners[reference.owner] : "";
}

/*
================
AddUser

A wall has its material on every brush, once is enough
================
*/
static void AddUser( const editUser_t &user, idJson &certain, idJson &maybe ) {
	struct place_t {
		std::string            owner;
		const editReference_t *first;
		int                    line;
		int                    count;
	};
	std::vector<place_t> places;
	const idEditText     text( user.text );

	for ( const editReference_t &reference : user.references.list ) {
		const std::string owner = OwnerOf( user.references, reference );
		const auto        known =
			std::ranges::find_if( places, [&]( const auto &old ) {
				return old.owner == owner && old.first->key == reference.key
					&& old.first->asset.type == reference.asset.type;
			} );

		if ( known != places.end() ) {
			known->count++;
			continue;
		}
		places.push_back( { owner, &reference,
			reference.range.Length()
				? text.PlaceOf( reference.range.begin ).line
				: 0,
			1 } );
	}

	for ( const place_t &place : places ) {
		idJson entry = idJson::Object( { { "file", user.path } } );

		if ( place.line ) {
			entry.Set( "line", place.line );
		}
		if ( !place.owner.empty() ) {
			entry.Set( "in", place.owner );
		}
		if ( !place.first->key.empty() ) {
			entry.Set( "key", place.first->key );
		}
		if ( place.count > 1 ) {
			entry.Set( "count", place.count );
		}

		const bool isMaybe = place.first->asset.type == ASSET_UNKNOWN;
		( isMaybe ? maybe : certain ).Append( std::move( entry ) );
	}
}

void EditAssets_SetUsers(
	idJson &result, const std::vector<editUser_t> &users ) {
	idJson usedBy = idJson::Array();
	idJson maybe = idJson::Array();
	idJson cutOff = idJson::Array();

	for ( const editUser_t &user : users ) {
		AddUser( user, usedBy, maybe );
		if ( user.references.isCutOff ) {
			cutOff.Append( user.path );
		}
	}
	result.Set( "usedBy", std::move( usedBy ) );
	result.Set( "maybe", std::move( maybe ) );
	result.Set( "cutOff", std::move( cutOff ) );
}
