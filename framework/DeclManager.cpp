/*
===========================================================================

Doom 3 GPL Source Code
Copyright (C) 1999-2011 id Software LLC, a ZeniMax Media company.

This file is part of the Doom 3 GPL Source Code (?Doom 3 Source Code?).

Doom 3 Source Code is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

Doom 3 Source Code is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with Doom 3 Source Code.  If not, see <http://www.gnu.org/licenses/>.

In addition, the Doom 3 Source Code is also subject to certain additional terms.
You should have received a copy of these additional terms immediately following
the terms and conditions of the GNU General Public License which accompanied the
Doom 3 Source Code.  If not, please request a copy in writing from id Software
at the address below.

If you have questions concerning this license or the applicable additional
terms, you may contact in writing id Software LLC, c/o ZeniMax Media Inc., Suite
120, Rockville, Maryland 20850 USA.

===========================================================================
*/

#include "../idlib/precompiled.h"

#include <algorithm>
#include <iterator>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

/*

GUIs and script remain separately parsed

Following a parse, all referenced media (and other decls) will have been
touched.

sinTable and cosTable are required for the rotate material keyword to function

A new FindType on a purged decl will cause it to be reloaded, but a stale
pointer to a purged decl will look like a defaulted decl.

Moving a decl from one file to another will not be handled correctly by a
reload, the material will be defaulted.

NULL or empty decl names will always return NULL
    Should probably make a default decl for this

Decls are initially created without a textSource
A parse without textSource set should always just call MakeDefault()
A parse that has an error should internally call MakeDefault()
A purge does nothing to a defaulted decl

Should we have a "purged" media state separate from the "defaulted" media state?

reloading over a decl name that was defaulted

reloading over a decl name that was valid

missing reload over a previously explicit definition

*/

struct idDeclType {
	idStr      typeName;
	declType_t type;
	idDecl *( *allocator )();
};

struct idDeclFolder {
	idStr      folder;
	idStr      extension;
	declType_t defaultType;
};

class idDeclFile;

class idDeclLocal : public idDeclBase {
	friend class idDeclFile;
	friend class idDeclManagerLocal;

public:
	const char *GetName() const override;
	declType_t GetType() const override;
	declState_t GetState() const override;
	bool IsImplicit() const override;
	bool IsValid() const override;
	void Invalidate() override;
	void Reload() override;
	void EnsureNotPurged() override;
	int Index() const override;
	int GetLineNum() const override;
	const char *GetFileName() const override;
	size_t Size() const override;
	void GetText( char *text ) const override;
	int GetTextLength() const override;
	void SetText( const char *text ) override;
	bool ReplaceSourceFileText() override;
	bool SourceFileChanged() const override;
	void MakeDefault() override;
	bool EverReferenced() const override;

protected:
	bool SetDefaultText() override;
	const char *DefaultDefinition() const override;
	bool Parse( const char *text, const int textLength ) override;
	void FreeData() override;
	void List() const override;
	void Print() const override;

	void AllocateSelf();

	// Parses the decl definition.
	// After calling parse, a decl will be guaranteed usable.
	void ParseLocal();

	// Does a MakeDefualt, but flags the decl so that it
	// will Parse() the next time the decl is found.
	void Purge();

	// Compresses the text. A decl without text has no source.
	void SetTextLocal( const char *text, const int length );
	bool HasText() const { return !compressedText.empty(); }
	std::string Text() const;

private:
	// the part that knows the type, made when somebody asks for it
	std::unique_ptr<idDecl> self;

	idStr             name = "unnamed";
	std::vector<byte> compressedText; // decl text definition
	int               textLength = 0; // length of the text, not compressed

	// where the decl was defined
	idDeclFile *sourceFile = nullptr;
	int         sourceTextOffset = 0; // offset in source file to decl text
	int         sourceTextLength = 0; // length of decl text in source file

	// this is where the actual declaration token starts
	int sourceLine = 0;

	int         checksum = 0; // checksum of the decl text
	declType_t  type = DECL_ENTITYDEF;
	declState_t declState = DS_UNPARSED;
	int         index = 0; // index in the per-type list

	// these decls will never be purged
	bool parsedOutsideLevelLoad = false;

	// set to true if the decl was ever used
	bool everReferenced = false;

	// set to true when the decl is used for the current level
	bool referencedThisLevel = false;

	// used during file reloading to make sure a decl that has
	// its source removed will be defaulted
	bool         redefinedInReload = false;
	idDeclLocal *nextInFile = nullptr; // next decl in the decl file
};

class idDeclFile {
public:
	idDeclFile() = default;
	idDeclFile( const char *fileName, declType_t defaultType );

	void Reload( bool force );
	void LoadAndParse();

	idStr      fileName = "<implicit file>";
	declType_t defaultType = DECL_MAX_TYPES;

	ID_TIME_T timestamp = 0; // 0 before the first load
	int       checksum = 0;
	int       fileSize = 0;
	int       numLines = 0;

	idDeclLocal *decls = nullptr; // belong to the manager

private:
	bool ReadDeclType( idLexer &src, declType_t &type ) const;
	void DefineDecl( idLexer &src, declType_t type, const char *name,
		std::string_view text, int offset, int line );
	void DefaultRemovedDecls();
};

class idDeclManagerLocal : public idDeclManager {
	friend class idDeclLocal;

public:
	void Init() override;
	void Shutdown() override;
	void Reload( bool force ) override;
	void BeginLevelLoad() override;
	void EndLevelLoad() override;
	void RegisterDeclType( const char *typeName, declType_t type,
		idDecl *( *allocator )() ) override;
	void RegisterDeclFolder( const char *folder, const char *extension,
		declType_t defaultType ) override;
	int GetChecksum() const override;
	int GetNumDeclTypes() const override;
	int GetNumDecls( declType_t type ) override;
	const char *GetDeclNameFromType( declType_t type ) const override;
	declType_t GetDeclTypeFromName( const char *typeName ) const override;
	const idDecl *FindType(
		declType_t type, const char *name, bool makeDefault = true ) override;
	const idDecl *DeclByIndex(
		declType_t type, int index, bool forceParse = true ) override;

	const idDecl *FindDeclWithoutParsing(
		declType_t type, const char *name, bool makeDefault = true ) override;
	void ReloadFile( const char *filename, bool force ) override;

	void ListType( const idCmdArgs &args, declType_t type ) override;
	void PrintType( const idCmdArgs &args, declType_t type ) override;

	idDecl *CreateNewDecl(
		declType_t type, const char *name, const char *fileName ) override;

	// BSM Added for the material editors rename capabilities
	bool RenameDecl(
		declType_t type, const char *oldName, const char *newName ) override;

	void MediaPrint( const char *fmt, ... ) override
		id_attribute( ( format( printf, 2, 3 ) ) );
	void WritePrecacheCommands( idFile *f ) override;

	const idMaterial *FindMaterial(
		const char *name, bool makeDefault = true ) override;
	const idDeclSkin *FindSkin(
		const char *name, bool makeDefault = true ) override;
	const idSoundShader *FindSound(
		const char *name, bool makeDefault = true ) override;

	const idMaterial *MaterialByIndex(
		int index, bool forceParse = true ) override;
	const idDeclSkin *SkinByIndex( int index, bool forceParse = true ) override;
	const idSoundShader *SoundByIndex(
		int index, bool forceParse = true ) override;

	static idStr MakeNameCanonical( const char *name );
	idDeclLocal *FindTypeWithoutParsing(
		declType_t type, const char *name, bool makeDefault = true );

	bool IsValidType( int type ) const {
		return type >= 0 && type < std::ssize( declTypes ) && declTypes[type];
	}
	idDeclType *GetDeclType( int type ) const { return declTypes[type].get(); }
	const idDeclFile *GetImplicitDeclFile() const { return &implicitDecls; }

private:
	// all the decls of a type, in the order they were found
	struct declList_t {
		std::vector<std::unique_ptr<idDeclLocal>> decls;
		idHashIndex                               hash; // by name
	};

	idDeclLocal *FindInList( int type, const char *canonicalName ) const;
	idDeclLocal *AddToList( std::unique_ptr<idDeclLocal> decl );
	idDeclFile *FindOrAddFile( const char *fileName, declType_t defaultType );

	std::vector<std::unique_ptr<idDeclType>>   declTypes; // null if unknown
	std::vector<std::unique_ptr<idDeclFolder>> declFolders;
	std::vector<std::unique_ptr<idDeclFile>>   loadedFiles;
	declList_t                                 lists[DECL_MAX_TYPES];

	// this holds all the decls that were created because explicit
	// text definitions were not found. Decls that became default
	// because of a parse error are not in this list.
	idDeclFile implicitDecls;
	int        indent = 0; // for MediaPrint
	bool       insideLevelLoad = false;

	static idCVar decl_show;

	static void ListDecls_f( const idCmdArgs &args );
	static void ReloadDecls_f( const idCmdArgs &args );
	static void TouchDecl_f( const idCmdArgs &args );
};

idCVar idDeclManagerLocal::decl_show( "decl_show", "0", CVAR_SYSTEM,
	"set to 1 to print parses, 2 to also print references", 0, 2,
	idCmdSystem::ArgCompletion_Integer<0, 2> );

idDeclManagerLocal declManagerLocal;
idDeclManager     *declManager = &declManagerLocal;

/*
==============================================================================

 decl text huffman compression

==============================================================================
*/

const int MAX_HUFFMAN_SYMBOLS = 256;
const int MAX_HUFFMAN_BITS = 8 * 32;

struct huffmanNode_t {
	int            symbol;
	int            frequency;
	huffmanNode_t *next;
	huffmanNode_t *children[2];
};

struct huffmanCode_t {
	unsigned long bits[MAX_HUFFMAN_BITS / 32];
	int           numBits;
};

// compression ratio = 64%
// clang-format off
static int huffmanFrequencies[] = {
	0x00000001, 0x00000001, 0x00000001, 0x00000001, 0x00000001, 0x00000001,
	0x00000001, 0x00000001, 0x00000001, 0x00078fb6, 0x000352a7, 0x00000002,
	0x00000001, 0x0002795e, 0x00000001, 0x00000001, 0x00000001, 0x00000001,
	0x00000001, 0x00000001, 0x00000001, 0x00000001, 0x00000001, 0x00000001,
	0x00000001, 0x00000001, 0x00000001, 0x00000001, 0x00000001, 0x00000001,
	0x00000001, 0x00000001, 0x00049600, 0x000000dd, 0x00018732, 0x0000005a,
	0x00000007, 0x00000092, 0x0000000a, 0x00000919, 0x00002dcf, 0x00002dda,
	0x00004dfc, 0x0000039a, 0x000058be, 0x00002d13, 0x00014d8c, 0x00023c60,
	0x0002ddb0, 0x0000d1fc, 0x000078c4, 0x00003ec7, 0x00003113, 0x00006b59,
	0x00002499, 0x0000184a, 0x0000250b, 0x00004e38, 0x000001ca, 0x00000011,
	0x00000020, 0x000023da, 0x00000012, 0x00000091, 0x0000000b, 0x00000b14,
	0x0000035d, 0x0000137e, 0x000020c9, 0x00000e11, 0x000004b4, 0x00000737,
	0x000006b8, 0x00001110, 0x000006b3, 0x000000fe, 0x00000f02, 0x00000d73,
	0x000005f6, 0x00000be4, 0x00000d86, 0x0000014d, 0x00000d89, 0x0000129b,
	0x00000db3, 0x0000015a, 0x00000167, 0x00000375, 0x00000028, 0x00000112,
	0x00000018, 0x00000678, 0x0000081a, 0x00000677, 0x00000003, 0x00018112,
	0x00000001, 0x000441ee, 0x000124b0, 0x0001fa3f, 0x00026125, 0x0005a411,
	0x0000e50f, 0x00011820, 0x00010f13, 0x0002e723, 0x00003518, 0x00005738,
	0x0002cc26, 0x0002a9b7, 0x0002db81, 0x0003b5fa, 0x000185d2, 0x00001299,
	0x00030773, 0x0003920d, 0x000411cd, 0x00018751, 0x00005fbd, 0x000099b0,
	0x00009242, 0x00007cf2, 0x00002809, 0x00005a1d, 0x00000001, 0x00005a1d,
	0x00000001, 0x00000001, 0x00000001, 0x00000001, 0x00000001, 0x00000001,
	0x00000001, 0x00000001, 0x00000001, 0x00000001, 0x00000001, 0x00000001,
	0x00000001, 0x00000001, 0x00000001, 0x00000001, 0x00000001, 0x00000001,
	0x00000001, 0x00000001, 0x00000001, 0x00000001, 0x00000001, 0x00000001,
	0x00000001, 0x00000001, 0x00000001, 0x00000001, 0x00000001, 0x00000001,
	0x00000001, 0x00000001, 0x00000001, 0x00000001, 0x00000001, 0x00000001,
	0x00000001, 0x00000001, 0x00000001, 0x00000001, 0x00000001, 0x00000001,
	0x00000001, 0x00000001, 0x00000001, 0x00000001, 0x00000001, 0x00000001,
	0x00000001, 0x00000001, 0x00000001, 0x00000001, 0x00000001, 0x00000001,
	0x00000001, 0x00000001, 0x00000001, 0x00000001, 0x00000001, 0x00000001,
	0x00000001, 0x00000001, 0x00000001, 0x00000001, 0x00000001, 0x00000001,
	0x00000001, 0x00000001, 0x00000001, 0x00000001, 0x00000001, 0x00000001,
	0x00000001, 0x00000001, 0x00000001, 0x00000001, 0x00000001, 0x00000001,
	0x00000001, 0x00000001, 0x00000001, 0x00000001, 0x00000001, 0x00000001,
	0x00000001, 0x00000001, 0x00000001, 0x00000001, 0x00000001, 0x00000001,
	0x00000001, 0x00000001, 0x00000001, 0x00000001, 0x00000001, 0x00000001,
	0x00000001, 0x00000001, 0x00000001, 0x00000001, 0x00000001, 0x00000001,
	0x00000001, 0x00000001, 0x00000001, 0x00000001, 0x00000001, 0x00000001,
	0x00000001, 0x00000001, 0x00000001, 0x00000001, 0x00000001, 0x00000001,
	0x00000001, 0x00000001, 0x00000001, 0x00000001, 0x00000001, 0x00000001,
	0x00000001, 0x00000001, 0x00000001, 0x00000001, 0x00000001, 0x00000001,
	0x00000001, 0x00000001, 0x00000001, 0x00000001,
};
// clang-format on

static huffmanCode_t  huffmanCodes[MAX_HUFFMAN_SYMBOLS];
static huffmanNode_t *huffmanTree = nullptr;
static int            totalUncompressedLength = 0;
static int            totalCompressedLength = 0;
static int            maxHuffmanBits = 0;

/*
================
ClearHuffmanFrequencies
================
*/
void ClearHuffmanFrequencies() {
	int i;

	for ( i = 0; i < MAX_HUFFMAN_SYMBOLS; i++ ) {
		huffmanFrequencies[i] = 1;
	}
}

/*
================
InsertHuffmanNode
================
*/
huffmanNode_t *InsertHuffmanNode(
	huffmanNode_t *firstNode, huffmanNode_t *node ) {
	huffmanNode_t *n, *lastNode;

	lastNode = nullptr;
	for ( n = firstNode; n; n = n->next ) {
		if ( node->frequency <= n->frequency ) {
			break;
		}
		lastNode = n;
	}
	if ( lastNode ) {
		node->next = lastNode->next;
		lastNode->next = node;
	} else {
		node->next = firstNode;
		firstNode = node;
	}
	return firstNode;
}

/*
================
BuildHuffmanCode_r
================
*/
void BuildHuffmanCode_r( huffmanNode_t *node, huffmanCode_t code,
	huffmanCode_t codes[MAX_HUFFMAN_SYMBOLS] ) {
	if ( node->symbol == -1 ) {
		huffmanCode_t newCode = code;
		assert( code.numBits < MAX_HUFFMAN_BITS );
		newCode.numBits++;
		if ( code.numBits > maxHuffmanBits ) {
			maxHuffmanBits = newCode.numBits;
		}
		BuildHuffmanCode_r( node->children[0], newCode, codes );
		newCode.bits[code.numBits >> 5] |= 1 << ( code.numBits & 31 );
		BuildHuffmanCode_r( node->children[1], newCode, codes );
	} else {
		assert( code.numBits <= MAX_HUFFMAN_BITS );
		codes[node->symbol] = code;
	}
}

/*
================
FreeHuffmanTree_r
================
*/
void FreeHuffmanTree_r( huffmanNode_t *node ) {
	if ( node->symbol == -1 ) {
		FreeHuffmanTree_r( node->children[0] );
		FreeHuffmanTree_r( node->children[1] );
	}
	delete node;
}

/*
================
HuffmanHeight_r
================
*/
int HuffmanHeight_r( huffmanNode_t *node ) {
	if ( node == nullptr ) {
		return -1;
	}
	int left = HuffmanHeight_r( node->children[0] );
	int right = HuffmanHeight_r( node->children[1] );
	if ( left > right ) {
		return left + 1;
	}
	return right + 1;
}

/*
================
SetupHuffman
================
*/
void SetupHuffman() {
	int            i;
	huffmanNode_t *firstNode, *node;
	huffmanCode_t  code;

	firstNode = nullptr;
	for ( i = 0; i < MAX_HUFFMAN_SYMBOLS; i++ ) {
		node = new huffmanNode_t;
		node->symbol = i;
		node->frequency = huffmanFrequencies[i];
		node->next = nullptr;
		node->children[0] = nullptr;
		node->children[1] = nullptr;
		firstNode = InsertHuffmanNode( firstNode, node );
	}

	for ( i = 1; i < MAX_HUFFMAN_SYMBOLS; i++ ) {
		node = new huffmanNode_t;
		node->symbol = -1;
		node->frequency = firstNode->frequency + firstNode->next->frequency;
		node->next = nullptr;
		node->children[0] = firstNode;
		node->children[1] = firstNode->next;
		firstNode = InsertHuffmanNode( firstNode->next->next, node );
	}

	maxHuffmanBits = 0;
	memset( &code, 0, sizeof( code ) );
	BuildHuffmanCode_r( firstNode, code, huffmanCodes );

	huffmanTree = firstNode;

	assert( maxHuffmanBits == HuffmanHeight_r( firstNode ) );
}

/*
================
ShutdownHuffman
================
*/
void ShutdownHuffman() {
	if ( huffmanTree ) {
		FreeHuffmanTree_r( huffmanTree );
		huffmanTree = nullptr;
	}
}

/*
================
HuffmanCompressText
================
*/
int HuffmanCompressText( const char *text, int textLength, byte *compressed,
	int maxCompressedSize ) {
	int      i, j;
	idBitMsg msg;

	totalUncompressedLength += textLength;

	msg.Init( compressed, maxCompressedSize );
	msg.BeginWriting();
	for ( i = 0; i < textLength; i++ ) {
		const huffmanCode_t &code = huffmanCodes[(unsigned char)text[i]];
		for ( j = 0; j < ( code.numBits >> 5 ); j++ ) {
			msg.WriteBits( code.bits[j], 32 );
		}
		if ( code.numBits & 31 ) {
			msg.WriteBits( code.bits[j], code.numBits & 31 );
		}
	}

	totalCompressedLength += msg.GetSize();

	return msg.GetSize();
}

/*
================
HuffmanDecompressText
================
*/
int HuffmanDecompressText(
	char *text, int textLength, const byte *compressed, int compressedSize ) {
	int            i, bit;
	idBitMsg       msg;
	huffmanNode_t *node;

	msg.Init( compressed, compressedSize );
	msg.SetSize( compressedSize );
	msg.BeginReading();
	for ( i = 0; i < textLength; i++ ) {
		node = huffmanTree;
		do {
			bit = msg.ReadBits( 1 );
			node = node->children[bit];
		} while ( node->symbol == -1 );
		text[i] = node->symbol;
	}
	text[i] = '\0';
	return msg.GetReadCount();
}

/*
================
ListHuffmanFrequencies_f
================
*/
void ListHuffmanFrequencies_f( const idCmdArgs &args ) {
	int   i;
	float compression;
	compression = !totalUncompressedLength
		? 100
		: 100 * totalCompressedLength / totalUncompressedLength;
	common->Printf( "// compression ratio = %d%%\n", (int)compression );
	common->Printf( "static int huffmanFrequencies[] = {\n" );
	for ( i = 0; i < MAX_HUFFMAN_SYMBOLS; i += 8 ) {
		common->Printf( "\t0x%08x, 0x%08x, 0x%08x, 0x%08x, 0x%08x, 0x%08x, "
						"0x%08x, 0x%08x,\n",
			huffmanFrequencies[i + 0], huffmanFrequencies[i + 1],
			huffmanFrequencies[i + 2], huffmanFrequencies[i + 3],
			huffmanFrequencies[i + 4], huffmanFrequencies[i + 5],
			huffmanFrequencies[i + 6], huffmanFrequencies[i + 7] );
	}
	common->Printf( "}\n" );
}

/*
==============================================================================

 idDeclFile

==============================================================================
*/

/*
================
idDeclFile::idDeclFile
================
*/
idDeclFile::idDeclFile( const char *fileName, declType_t defaultType ) {
	this->fileName = fileName;
	this->defaultType = defaultType;
}

/*
================
idDeclFile::Reload

ForceReload will cause it to reload even if the timestamp hasn't changed
================
*/
void idDeclFile::Reload( bool force ) {
	// check for an unchanged timestamp
	if ( !force && timestamp != 0 ) {
		ID_TIME_T testTimeStamp;
		fileSystem->ReadFile( fileName, nullptr, &testTimeStamp );

		if ( testTimeStamp == timestamp ) {
			return;
		}
	}

	// parse the text
	LoadAndParse();
}

/*
================
idDeclFile::ReadDeclType

Reads the type before the name, which may be left out in a file that has a
default type. The type is DECL_MAX_TYPES if there was something else to skip.
Returns false at the end of the file.
================
*/
bool idDeclFile::ReadDeclType( idLexer &src, declType_t &type ) const {
	idToken token;
	if ( !src.ReadToken( &token ) ) {
		return false;
	}

	type = declManagerLocal.GetDeclTypeFromName( token );
	if ( type != DECL_MAX_TYPES ) {
		return true;
	}

	if ( token.Icmp( "{" ) == 0 ) {
		// if we ever see an open brace, we somehow missed the [type] <name>
		// prefix
		src.Warning( "Missing decl name" );
		src.SkipBracedSection( false );
	} else if ( defaultType == DECL_MAX_TYPES ) {
		src.Warning( "No type" );
	} else {
		src.UnreadToken( &token );
		type = defaultType;
	}
	return true;
}

/*
================
idDeclFile::DefineDecl
================
*/
void idDeclFile::DefineDecl( idLexer &src, declType_t type, const char *name,
	std::string_view text, int offset, int line ) {
	bool reparse = false;

	// look it up, possibly getting a newly created default decl
	idDeclLocal *decl =
		declManagerLocal.FindTypeWithoutParsing( type, name, false );
	if ( decl ) {
		// update the existing copy
		if ( decl->sourceFile != this || decl->redefinedInReload ) {
			src.Warning( "%s '%s' previously defined at %s:%i",
				declManagerLocal.GetDeclNameFromType( type ), name,
				decl->GetFileName(), decl->sourceLine );
			return;
		}
		reparse = decl->declState != DS_UNPARSED;
	} else {
		// allow it to be created as a default, then add it to the per-file
		// list
		decl = declManagerLocal.FindTypeWithoutParsing( type, name, true );
		decl->nextInFile = decls;
		decls = decl;
	}

	decl->redefinedInReload = true;
	decl->SetTextLocal( text.data(), text.size() );
	decl->sourceFile = this;
	decl->sourceTextOffset = offset;
	decl->sourceTextLength = text.size();
	decl->sourceLine = line;
	decl->declState = DS_UNPARSED;

	// if it is currently in use, reparse it immedaitely
	if ( reparse ) {
		decl->ParseLocal();
	}
}

/*
================
idDeclFile::DefaultRemovedDecls

Any defs that weren't redefined by a reload should now be defaulted
================
*/
void idDeclFile::DefaultRemovedDecls() {
	for ( idDeclLocal *decl = decls; decl; decl = decl->nextInFile ) {
		if ( !decl->redefinedInReload ) {
			decl->MakeDefault();
			decl->sourceTextOffset = fileSize;
			decl->sourceTextLength = 0;
			decl->sourceLine = numLines;
		}
	}
}

/*
================
idDeclFile::LoadAndParse

This is used during both the initial load, and any reloads
================
*/
void idDeclFile::LoadAndParse() {
	// load the text
	common->DPrintf( "...loading '%s'\n", fileName.c_str() );

	char     *buffer;
	ID_TIME_T newTimestamp;
	const int length =
		fileSystem->ReadFile( fileName, (void **)&buffer, &newTimestamp );

	if ( length == -1 ) {
		if ( timestamp == 0 ) {
			common->FatalError( "couldn't load %s", fileName.c_str() );
		}

		// a file that is gone in a reload leaves its decls as they are
		common->Warning( "couldn't reload %s", fileName.c_str() );
		return;
	}

	timestamp = newTimestamp;
	fileSize = length;
	checksum = MD5_BlockChecksum( buffer, length );

	idLexer src( DECL_LEXER_FLAGS );
	src.LoadMemory( buffer, length, fileName );

	// mark all the defs that were from the last reload of this file
	for ( idDeclLocal *decl = decls; decl; decl = decl->nextInFile ) {
		decl->redefinedInReload = false;
	}

	// scan through, identifying each individual declaration
	while ( true ) {
		const int startMarker = src.GetFileOffset();
		const int sourceLine = src.GetLineNum();

		declType_t type;
		if ( !ReadDeclType( src, type ) ) {
			break;
		}
		if ( type == DECL_MAX_TYPES ) {
			continue;
		}

		// now parse the name
		idToken token;
		if ( !src.ReadToken( &token ) ) {
			src.Warning( "Type without definition at end of file" );
			break;
		}

		if ( !token.Icmp( "{" ) ) {
			// if we ever see an open brace, we somehow missed the [type] <name>
			// prefix
			src.Warning( "Missing decl name" );
			src.SkipBracedSection( false );
			continue;
		}

		// export decls are only for the model exporter
		if ( type == DECL_MODELEXPORT ) {
			src.SkipBracedSection();
			continue;
		}

		const idStr name = token;

		// make sure there's a '{'
		if ( !src.ReadToken( &token ) ) {
			src.Warning( "Type without definition at end of file" );
			break;
		}
		if ( token != "{" ) {
			src.Warning( "Expecting '{' but found '%s'", token.c_str() );
			continue;
		}
		src.UnreadToken( &token );

		// now take everything until a matched closing brace
		src.SkipBracedSection();
		const int size = src.GetFileOffset() - startMarker;

		DefineDecl( src, type, name, { buffer + startMarker, (size_t)size },
			startMarker, sourceLine );
	}

	numLines = src.GetLineNum();

	fileSystem->FreeFile( buffer );

	DefaultRemovedDecls();
}

/*
==============================================================================

 idDeclManagerLocal

==============================================================================
*/

const char *listDeclStrings[] = { "current", "all", "ever", nullptr };

/*
===================
idDeclManagerLocal::Init
===================
*/
void idDeclManagerLocal::Init() {
	common->Printf( "----- Initializing Decls -----\n" );

	SetupHuffman();

	// decls used throughout the engine
	RegisterDeclType( "table", DECL_TABLE, idDeclAllocator<idDeclTable> );
	RegisterDeclType( "material", DECL_MATERIAL, idDeclAllocator<idMaterial> );
	RegisterDeclType( "skin", DECL_SKIN, idDeclAllocator<idDeclSkin> );
	RegisterDeclType( "sound", DECL_SOUND, idDeclAllocator<idSoundShader> );

	RegisterDeclType(
		"entityDef", DECL_ENTITYDEF, idDeclAllocator<idDeclEntityDef> );
	RegisterDeclType( "mapDef", DECL_MAPDEF, idDeclAllocator<idDeclEntityDef> );
	RegisterDeclType( "fx", DECL_FX, idDeclAllocator<idDeclFX> );
	RegisterDeclType(
		"particle", DECL_PARTICLE, idDeclAllocator<idDeclParticle> );
	RegisterDeclType( "articulatedFigure", DECL_AF, idDeclAllocator<idDeclAF> );
	RegisterDeclType( "pda", DECL_PDA, idDeclAllocator<idDeclPDA> );
	RegisterDeclType( "email", DECL_EMAIL, idDeclAllocator<idDeclEmail> );
	RegisterDeclType( "video", DECL_VIDEO, idDeclAllocator<idDeclVideo> );
	RegisterDeclType( "audio", DECL_AUDIO, idDeclAllocator<idDeclAudio> );

	RegisterDeclFolder( "materials", ".mtr", DECL_MATERIAL );
	RegisterDeclFolder( "skins", ".skin", DECL_SKIN );
	RegisterDeclFolder( "sound", ".sndshd", DECL_SOUND );

	// add console commands
	cmdSystem->AddCommand(
		"listDecls", ListDecls_f, CMD_FL_SYSTEM, "lists all decls" );

	cmdSystem->AddCommand(
		"reloadDecls", ReloadDecls_f, CMD_FL_SYSTEM, "reloads decls" );
	cmdSystem->AddCommand(
		"touch", TouchDecl_f, CMD_FL_SYSTEM, "touches a decl" );

	cmdSystem->AddCommand( "listTables", idListDecls_f<DECL_TABLE>,
		CMD_FL_SYSTEM, "lists tables",
		idCmdSystem::ArgCompletion_String<listDeclStrings> );
	cmdSystem->AddCommand( "listMaterials", idListDecls_f<DECL_MATERIAL>,
		CMD_FL_SYSTEM, "lists materials",
		idCmdSystem::ArgCompletion_String<listDeclStrings> );
	cmdSystem->AddCommand( "listSkins", idListDecls_f<DECL_SKIN>, CMD_FL_SYSTEM,
		"lists skins", idCmdSystem::ArgCompletion_String<listDeclStrings> );
	cmdSystem->AddCommand( "listSoundShaders", idListDecls_f<DECL_SOUND>,
		CMD_FL_SYSTEM, "lists sound shaders",
		idCmdSystem::ArgCompletion_String<listDeclStrings> );

	cmdSystem->AddCommand( "listEntityDefs", idListDecls_f<DECL_ENTITYDEF>,
		CMD_FL_SYSTEM, "lists entity defs",
		idCmdSystem::ArgCompletion_String<listDeclStrings> );
	cmdSystem->AddCommand( "listFX", idListDecls_f<DECL_FX>, CMD_FL_SYSTEM,
		"lists FX systems",
		idCmdSystem::ArgCompletion_String<listDeclStrings> );
	cmdSystem->AddCommand( "listParticles", idListDecls_f<DECL_PARTICLE>,
		CMD_FL_SYSTEM, "lists particle systems",
		idCmdSystem::ArgCompletion_String<listDeclStrings> );
	cmdSystem->AddCommand( "listAF", idListDecls_f<DECL_AF>, CMD_FL_SYSTEM,
		"lists articulated figures",
		idCmdSystem::ArgCompletion_String<listDeclStrings> );

	cmdSystem->AddCommand( "listPDAs", idListDecls_f<DECL_PDA>, CMD_FL_SYSTEM,
		"lists PDAs", idCmdSystem::ArgCompletion_String<listDeclStrings> );
	cmdSystem->AddCommand( "listEmails", idListDecls_f<DECL_EMAIL>,
		CMD_FL_SYSTEM, "lists Emails",
		idCmdSystem::ArgCompletion_String<listDeclStrings> );
	cmdSystem->AddCommand( "listVideos", idListDecls_f<DECL_VIDEO>,
		CMD_FL_SYSTEM, "lists Videos",
		idCmdSystem::ArgCompletion_String<listDeclStrings> );
	cmdSystem->AddCommand( "listAudios", idListDecls_f<DECL_AUDIO>,
		CMD_FL_SYSTEM, "lists Audios",
		idCmdSystem::ArgCompletion_String<listDeclStrings> );

	cmdSystem->AddCommand( "printTable", idPrintDecls_f<DECL_TABLE>,
		CMD_FL_SYSTEM, "prints a table",
		idCmdSystem::ArgCompletion_Decl<DECL_TABLE> );
	cmdSystem->AddCommand( "printMaterial", idPrintDecls_f<DECL_MATERIAL>,
		CMD_FL_SYSTEM, "prints a material",
		idCmdSystem::ArgCompletion_Decl<DECL_MATERIAL> );
	cmdSystem->AddCommand( "printSkin", idPrintDecls_f<DECL_SKIN>,
		CMD_FL_SYSTEM, "prints a skin",
		idCmdSystem::ArgCompletion_Decl<DECL_SKIN> );
	cmdSystem->AddCommand( "printSoundShader", idPrintDecls_f<DECL_SOUND>,
		CMD_FL_SYSTEM, "prints a sound shader",
		idCmdSystem::ArgCompletion_Decl<DECL_SOUND> );

	cmdSystem->AddCommand( "printEntityDef", idPrintDecls_f<DECL_ENTITYDEF>,
		CMD_FL_SYSTEM, "prints an entity def",
		idCmdSystem::ArgCompletion_Decl<DECL_ENTITYDEF> );
	cmdSystem->AddCommand( "printFX", idPrintDecls_f<DECL_FX>, CMD_FL_SYSTEM,
		"prints an FX system", idCmdSystem::ArgCompletion_Decl<DECL_FX> );
	cmdSystem->AddCommand( "printParticle", idPrintDecls_f<DECL_PARTICLE>,
		CMD_FL_SYSTEM, "prints a particle system",
		idCmdSystem::ArgCompletion_Decl<DECL_PARTICLE> );
	cmdSystem->AddCommand( "printAF", idPrintDecls_f<DECL_AF>, CMD_FL_SYSTEM,
		"prints an articulated figure",
		idCmdSystem::ArgCompletion_Decl<DECL_AF> );

	cmdSystem->AddCommand( "printPDA", idPrintDecls_f<DECL_PDA>, CMD_FL_SYSTEM,
		"prints an PDA", idCmdSystem::ArgCompletion_Decl<DECL_PDA> );
	cmdSystem->AddCommand( "printEmail", idPrintDecls_f<DECL_EMAIL>,
		CMD_FL_SYSTEM, "prints an Email",
		idCmdSystem::ArgCompletion_Decl<DECL_EMAIL> );
	cmdSystem->AddCommand( "printVideo", idPrintDecls_f<DECL_VIDEO>,
		CMD_FL_SYSTEM, "prints a Audio",
		idCmdSystem::ArgCompletion_Decl<DECL_VIDEO> );
	cmdSystem->AddCommand( "printAudio", idPrintDecls_f<DECL_AUDIO>,
		CMD_FL_SYSTEM, "prints an Video",
		idCmdSystem::ArgCompletion_Decl<DECL_AUDIO> );

	cmdSystem->AddCommand( "listHuffmanFrequencies", ListHuffmanFrequencies_f,
		CMD_FL_SYSTEM, "lists decl text character frequencies" );

	common->Printf( "------------------------------\n" );
}

/*
===================
idDeclManagerLocal::Shutdown
===================
*/
void idDeclManagerLocal::Shutdown() {
	// free decls
	for ( declList_t &list : lists ) {
		for ( const auto &decl : list.decls ) {
			if ( decl->self ) {
				decl->self->FreeData();
			}
		}
		list.decls.clear();
		list.hash.Free();
	}

	// free decl files, types and folders
	loadedFiles.clear();
	declTypes.clear();
	declFolders.clear();

	ShutdownHuffman();
}

/*
===================
idDeclManagerLocal::Reload
===================
*/
void idDeclManagerLocal::Reload( bool force ) {
	for ( const auto &file : loadedFiles ) {
		file->Reload( force );
	}
}

/*
===================
idDeclManagerLocal::BeginLevelLoad
===================
*/
void idDeclManagerLocal::BeginLevelLoad() {
	insideLevelLoad = true;

	// clear all the referencedThisLevel flags and purge all the data
	// so the next reference will cause a reparse
	for ( const declList_t &list : lists ) {
		// making a decl a default one may add decls to the list
		const size_t num = list.decls.size();
		for ( size_t i = 0; i < num; i++ ) {
			list.decls[i]->Purge();
		}
	}
}

/*
===================
idDeclManagerLocal::EndLevelLoad
===================
*/
void idDeclManagerLocal::EndLevelLoad() {
	insideLevelLoad = false;

	// we don't need to do anything here, but the image manager, model manager,
	// and sound sample manager will need to free media that was not referenced
}

/*
===================
idDeclManagerLocal::RegisterDeclType
===================
*/
void idDeclManagerLocal::RegisterDeclType(
	const char *typeName, declType_t type, idDecl *( *allocator )() ) {
	if ( IsValidType( type ) ) {
		common->Warning(
			"idDeclManager::RegisterDeclType: type '%s' already exists",
			typeName );
		return;
	}

	if ( type >= std::ssize( declTypes ) ) {
		declTypes.resize( type + 1 );
	}

	declTypes[type] = std::make_unique<idDeclType>( typeName, type, allocator );
}

/*
===================
idDeclManagerLocal::FindOrAddFile
===================
*/
idDeclFile *idDeclManagerLocal::FindOrAddFile(
	const char *fileName, declType_t defaultType ) {
	for ( const auto &file : loadedFiles ) {
		if ( file->fileName.Icmp( fileName ) == 0 ) {
			return file.get();
		}
	}

	loadedFiles.push_back(
		std::make_unique<idDeclFile>( fileName, defaultType ) );
	return loadedFiles.back().get();
}

/*
===================
idDeclManagerLocal::RegisterDeclFolder
===================
*/
void idDeclManagerLocal::RegisterDeclFolder(
	const char *folder, const char *extension, declType_t defaultType ) {
	// check whether this folder / extension combination already exists
	const bool isKnown =
		std::ranges::any_of( declFolders, [folder, extension]( const auto &f ) {
			return f->folder.Icmp( folder ) == 0
				&& f->extension.Icmp( extension ) == 0;
		} );
	if ( !isKnown ) {
		declFolders.push_back(
			std::make_unique<idDeclFolder>( folder, extension, defaultType ) );
	}

	// scan for decl files
	idFileList *fileList = fileSystem->ListFiles( folder, extension, true );

	// load and parse decl files
	for ( int i = 0; i < fileList->GetNumFiles(); i++ ) {
		const idStr fileName = idStr( folder ) + "/" + fileList->GetFile( i );
		FindOrAddFile( fileName, defaultType )->LoadAndParse();
	}

	fileSystem->FreeFileList( fileList );
}

/*
===================
idDeclManagerLocal::GetChecksum
===================
*/
int idDeclManagerLocal::GetChecksum() const {
	std::vector<int> checksumData;

	for ( int i = 0; i < DECL_MAX_TYPES; i++ ) {
		// PDAs and associated decls are localized and should not be checksummed
		if ( i == DECL_PDA || i == DECL_VIDEO || i == DECL_AUDIO
			|| i == DECL_EMAIL ) {
			continue;
		}

		for ( const auto &decl : lists[i].decls ) {
			if ( decl->sourceFile == &implicitDecls ) {
				continue;
			}

			// the place in the list counts too
			checksumData.push_back( checksumData.size() / 2 );
			checksumData.push_back( decl->checksum );
		}
	}

	LittleRevBytes( checksumData.data(), sizeof( int ), checksumData.size() );
	return MD5_BlockChecksum(
		checksumData.data(), checksumData.size() * sizeof( int ) );
}

/*
===================
idDeclManagerLocal::GetNumDeclTypes
===================
*/
int idDeclManagerLocal::GetNumDeclTypes() const {
	return declTypes.size();
}

/*
===================
idDeclManagerLocal::GetDeclNameFromType
===================
*/
const char *idDeclManagerLocal::GetDeclNameFromType( declType_t type ) const {
	if ( !IsValidType( type ) ) {
		common->FatalError(
			"idDeclManager::GetDeclNameFromType: bad type: %i", type );
	}
	return declTypes[type]->typeName;
}

/*
===================
idDeclManagerLocal::GetDeclTypeFromName
===================
*/
declType_t idDeclManagerLocal::GetDeclTypeFromName(
	const char *typeName ) const {
	for ( const auto &declType : declTypes ) {
		if ( declType && declType->typeName.Icmp( typeName ) == 0 ) {
			return declType->type;
		}
	}
	return DECL_MAX_TYPES;
}

/*
=================
idDeclManagerLocal::FindType

External users will always cause the decl to be parsed before returning
=================
*/
const idDecl *idDeclManagerLocal::FindType(
	declType_t type, const char *name, bool makeDefault ) {
	if ( !name || !name[0] ) {
		name = "_emptyName";
	}

	idDeclLocal *decl = FindTypeWithoutParsing( type, name, makeDefault );
	if ( !decl ) {
		return nullptr;
	}

	decl->AllocateSelf();

	// if it hasn't been parsed yet, parse it now
	if ( decl->declState == DS_UNPARSED ) {
		decl->ParseLocal();
	}

	// mark it as referenced
	decl->referencedThisLevel = true;
	decl->everReferenced = true;
	if ( insideLevelLoad ) {
		decl->parsedOutsideLevelLoad = false;
	}

	return decl->self.get();
}

/*
===============
idDeclManagerLocal::FindDeclWithoutParsing
===============
*/
const idDecl *idDeclManagerLocal::FindDeclWithoutParsing(
	declType_t type, const char *name, bool makeDefault ) {
	idDeclLocal *decl;
	decl = FindTypeWithoutParsing( type, name, makeDefault );
	if ( decl ) {
		return decl->self.get();
	}
	return nullptr;
}

/*
===============
idDeclManagerLocal::ReloadFile
===============
*/
void idDeclManagerLocal::ReloadFile( const char *filename, bool force ) {
	for ( const auto &file : loadedFiles ) {
		if ( file->fileName.Icmp( filename ) == 0 ) {
			file->Reload( force );
		}
	}
}

/*
===================
idDeclManagerLocal::GetNumDecls
===================
*/
int idDeclManagerLocal::GetNumDecls( declType_t type ) {
	if ( !IsValidType( type ) ) {
		common->FatalError( "idDeclManager::GetNumDecls: bad type: %i", type );
	}
	return lists[type].decls.size();
}

/*
===================
idDeclManagerLocal::DeclByIndex
===================
*/
const idDecl *idDeclManagerLocal::DeclByIndex(
	declType_t type, int index, bool forceParse ) {
	if ( !IsValidType( type ) ) {
		common->FatalError( "idDeclManager::DeclByIndex: bad type: %i", type );
	}
	if ( index < 0 || index >= std::ssize( lists[type].decls ) ) {
		common->Error( "idDeclManager::DeclByIndex: out of range" );
	}
	idDeclLocal *decl = lists[type].decls[index].get();

	decl->AllocateSelf();

	if ( forceParse && decl->declState == DS_UNPARSED ) {
		decl->ParseLocal();
	}

	return decl->self.get();
}

/*
===================
idDeclManagerLocal::ListType

list*
Lists decls currently referenced

list* ever
Lists decls that have been referenced at least once since app launched

list* all
Lists every decl declared, even if it hasn't been referenced or parsed

FIXME: alphabetized, wildcards?
===================
*/
void idDeclManagerLocal::ListType( const idCmdArgs &args, declType_t type ) {
	const bool all = !idStr::Icmp( args.Argv( 1 ), "all" );
	const bool ever = !idStr::Icmp( args.Argv( 1 ), "ever" );

	common->Printf( "--------------------\n" );
	int printed = 0;
	for ( const auto &decl : lists[type].decls ) {
		if ( !all && decl->declState == DS_UNPARSED ) {
			continue;
		}

		if ( !all && !ever && !decl->referencedThisLevel ) {
			continue;
		}

		if ( decl->referencedThisLevel ) {
			common->Printf( "*" );
		} else if ( decl->everReferenced ) {
			common->Printf( "." );
		} else {
			common->Printf( " " );
		}
		if ( decl->declState == DS_DEFAULTED ) {
			common->Printf( "D" );
		} else {
			common->Printf( " " );
		}
		common->Printf( "%4i: ", decl->index );
		printed++;
		if ( decl->declState == DS_UNPARSED ) {
			// doesn't have any type specific data yet
			common->Printf( "%s\n", decl->GetName() );
		} else {
			decl->self->List();
		}
	}

	common->Printf( "--------------------\n" );
	common->Printf( "%i of %i %s\n", printed, GetNumDecls( type ),
		declTypes[type]->typeName.c_str() );
}

/*
===================
idDeclManagerLocal::PrintType
===================
*/
void idDeclManagerLocal::PrintType( const idCmdArgs &args, declType_t type ) {
	// individual decl types may use additional command parameters
	if ( args.Argc() < 2 ) {
		common->Printf(
			"USAGE: Print<decl type> <decl name> [type specific parms]\n" );
		return;
	}

	// look it up, skipping the public path so it won't parse or reference
	idDeclLocal *decl = FindTypeWithoutParsing( type, args.Argv( 1 ), false );
	if ( !decl ) {
		common->Printf( "%s '%s' not found.\n",
			declTypes[type]->typeName.c_str(), args.Argv( 1 ) );
		return;
	}

	// print information common to all decls
	common->Printf(
		"%s %s:\n", declTypes[type]->typeName.c_str(), decl->name.c_str() );
	common->Printf( "source: %s:%i\n", decl->sourceFile->fileName.c_str(),
		decl->sourceLine );
	common->Printf( "----------\n" );
	if ( decl->HasText() ) {
		common->Printf( "%s\n", decl->Text().c_str() );
	} else {
		common->Printf( "NO SOURCE\n" );
	}
	common->Printf( "----------\n" );
	switch ( decl->declState ) {
		case DS_UNPARSED: common->Printf( "Unparsed.\n" ); break;
		case DS_DEFAULTED: common->Printf( "<DEFAULTED>\n" ); break;
		case DS_PARSED: common->Printf( "Parsed.\n" ); break;
	}

	if ( decl->referencedThisLevel ) {
		common->Printf( "Currently referenced this level.\n" );
	} else if ( decl->everReferenced ) {
		common->Printf( "Referenced in a previous level.\n" );
	} else {
		common->Printf( "Never referenced.\n" );
	}

	// allow type-specific data to be printed
	if ( decl->self != nullptr ) {
		decl->self->Print();
	}
}

/*
===================
idDeclManagerLocal::CreateNewDecl
===================
*/
idDecl *idDeclManagerLocal::CreateNewDecl(
	declType_t type, const char *name, const char *_fileName ) {
	if ( !IsValidType( type ) ) {
		common->FatalError(
			"idDeclManager::CreateNewDecl: bad type: %i", type );
	}

	// see if it already exists
	const idStr canonicalName = MakeNameCanonical( name );
	if ( idDeclLocal *decl = FindInList( type, canonicalName ) ) {
		decl->AllocateSelf();
		return decl->self.get();
	}

	// find existing source file or create a new one
	idStr fileName = _fileName;
	fileName.BackSlashesToSlashes();
	idDeclFile *sourceFile = FindOrAddFile( fileName, type );

	auto newDecl = std::make_unique<idDeclLocal>();
	newDecl->name = canonicalName;
	newDecl->type = type;
	newDecl->AllocateSelf();

	const idStr text = declTypes[type]->typeName + " " + canonicalName + " "
		+ newDecl->self->DefaultDefinition();

	idDeclLocal *decl = AddToList( std::move( newDecl ) );
	decl->SetTextLocal( text, text.Length() );
	decl->sourceFile = sourceFile;
	decl->sourceTextOffset = sourceFile->fileSize;
	decl->sourceLine = sourceFile->numLines;

	decl->ParseLocal();

	// add this decl to the source file list
	decl->nextInFile = sourceFile->decls;
	sourceFile->decls = decl;

	return decl->self.get();
}

/*
===============
idDeclManagerLocal::RenameDecl
===============
*/
bool idDeclManagerLocal::RenameDecl(
	declType_t type, const char *oldName, const char *newName ) {
	// make sure it already exists
	idDeclLocal *decl = FindInList( type, MakeNameCanonical( oldName ) );
	if ( !decl ) {
		return false;
	}

	idHashIndex &hash = lists[type].hash;
	hash.Remove( hash.GenerateKey( decl->name, false ), decl->index );

	decl->name = MakeNameCanonical( newName );
	hash.Add( hash.GenerateKey( decl->name, false ), decl->index );

	return true;
}

/*
===================
idDeclManagerLocal::MediaPrint

This is just used to nicely indent media caching prints
===================
*/
void idDeclManagerLocal::MediaPrint( const char *fmt, ... ) {
	if ( !decl_show.GetInteger() ) {
		return;
	}
	for ( int i = 0; i < indent; i++ ) {
		common->Printf( "    " );
	}
	va_list argptr;
	char    buffer[1024];
	va_start( argptr, fmt );
	idStr::vsnPrintf( buffer, sizeof( buffer ), fmt, argptr );
	va_end( argptr );
	buffer[sizeof( buffer ) - 1] = '\0';

	common->Printf( "%s", buffer );
}

/*
===================
idDeclManagerLocal::WritePrecacheCommands
===================
*/
void idDeclManagerLocal::WritePrecacheCommands( idFile *f ) {
	for ( const auto &declType : declTypes ) {
		if ( !declType ) {
			continue;
		}

		for ( const auto &decl : lists[declType->type].decls ) {
			if ( !decl->referencedThisLevel ) {
				continue;
			}

			const idStr command =
				"touch " + declType->typeName + " " + decl->name + "\n";
			common->Printf( "%s", command.c_str() );
			f->Write( command.c_str(), command.Length() );
		}
	}
}

/********************************************************************/

const idMaterial *idDeclManagerLocal::FindMaterial(
	const char *name, bool makeDefault ) {
	return static_cast<const idMaterial *>(
		FindType( DECL_MATERIAL, name, makeDefault ) );
}

const idMaterial *idDeclManagerLocal::MaterialByIndex(
	int index, bool forceParse ) {
	return static_cast<const idMaterial *>(
		DeclByIndex( DECL_MATERIAL, index, forceParse ) );
}

/********************************************************************/

const idDeclSkin *idDeclManagerLocal::FindSkin(
	const char *name, bool makeDefault ) {
	return static_cast<const idDeclSkin *>(
		FindType( DECL_SKIN, name, makeDefault ) );
}

const idDeclSkin *idDeclManagerLocal::SkinByIndex(
	int index, bool forceParse ) {
	return static_cast<const idDeclSkin *>(
		DeclByIndex( DECL_SKIN, index, forceParse ) );
}

/********************************************************************/

const idSoundShader *idDeclManagerLocal::FindSound(
	const char *name, bool makeDefault ) {
	return static_cast<const idSoundShader *>(
		FindType( DECL_SOUND, name, makeDefault ) );
}

const idSoundShader *idDeclManagerLocal::SoundByIndex(
	int index, bool forceParse ) {
	return static_cast<const idSoundShader *>(
		DeclByIndex( DECL_SOUND, index, forceParse ) );
}

/*
===================
idDeclManagerLocal::MakeNameCanonical

Lower case with slashes, and without an extension.
===================
*/
idStr idDeclManagerLocal::MakeNameCanonical( const char *name ) {
	std::string_view stem = name;
	stem = stem.substr( 0, stem.rfind( '.' ) );

	idStr result;
	for ( const char c : stem ) {
		result += c == '\\' ? '/' : idStr::ToLower( c );
	}
	return result;
}

/*
================
idDeclManagerLocal::ListDecls_f
================
*/
void idDeclManagerLocal::ListDecls_f( const idCmdArgs &args ) {
	int totalDecls = 0;
	int totalText = 0;
	int totalStructs = 0;

	for ( const auto &declType : declManagerLocal.declTypes ) {
		if ( !declType ) {
			continue;
		}

		const auto &decls = declManagerLocal.lists[declType->type].decls;
		const int   num = decls.size();
		totalDecls += num;

		int size = 0;
		for ( const auto &decl : decls ) {
			size += decl->Size();
			if ( decl->self ) {
				size += decl->self->Size();
			}
		}
		totalStructs += size;

		common->Printf(
			"%4ik %4i %s\n", size >> 10, num, declType->typeName.c_str() );
	}

	for ( const auto &file : declManagerLocal.loadedFiles ) {
		totalText += file->fileSize;
	}

	common->Printf( "%i total decls in %zu decl files\n", totalDecls,
		declManagerLocal.loadedFiles.size() );
	common->Printf( "%iKB in text, %iKB in structures\n", totalText >> 10,
		totalStructs >> 10 );
}

/*
===================
idDeclManagerLocal::ReloadDecls_f

Reload will not find any new files created in the directories, it
will only reload existing files.

A reload will never cause anything to be purged.
===================
*/
void idDeclManagerLocal::ReloadDecls_f( const idCmdArgs &args ) {
	const bool force = !idStr::Icmp( args.Argv( 1 ), "all" );

	common->Printf( "reloading %s decl files:\n", force ? "all" : "changed" );

	soundSystem->SetMute( true );

	declManagerLocal.Reload( force );

	soundSystem->SetMute( false );
}

/*
===================
idDeclManagerLocal::TouchDecl_f
===================
*/
void idDeclManagerLocal::TouchDecl_f( const idCmdArgs &args ) {
	if ( args.Argc() != 3 ) {
		common->Printf( "usage: touch <type> <name>\n" );
		common->Printf( "valid types: " );
		for ( const auto &declType : declManagerLocal.declTypes ) {
			if ( declType ) {
				common->Printf( "%s ", declType->typeName.c_str() );
			}
		}
		common->Printf( "\n" );
		return;
	}

	const declType_t type =
		declManagerLocal.GetDeclTypeFromName( args.Argv( 1 ) );
	if ( type == DECL_MAX_TYPES ) {
		common->Printf( "unknown decl type '%s'\n", args.Argv( 1 ) );
		return;
	}

	if ( !declManagerLocal.FindType( type, args.Argv( 2 ), false ) ) {
		common->Printf( "%s '%s' not found\n",
			declManagerLocal.GetDeclNameFromType( type ), args.Argv( 2 ) );
	}
}

/*
===================
idDeclManagerLocal::FindInList
===================
*/
idDeclLocal *idDeclManagerLocal::FindInList(
	int type, const char *canonicalName ) const {
	const auto &[decls, hash] = lists[type];

	const int key = hash.GenerateKey( canonicalName, false );
	for ( int i = hash.First( key ); i >= 0; i = hash.Next( i ) ) {
		if ( decls[i]->name.Icmp( canonicalName ) == 0 ) {
			return decls[i].get();
		}
	}
	return nullptr;
}

/*
===================
idDeclManagerLocal::AddToList
===================
*/
idDeclLocal *idDeclManagerLocal::AddToList(
	std::unique_ptr<idDeclLocal> decl ) {
	auto &[decls, hash] = lists[decl->type];

	decl->index = decls.size();
	hash.Add( hash.GenerateKey( decl->name, false ), decl->index );

	decls.push_back( std::move( decl ) );
	return decls.back().get();
}

/*
===================
idDeclManagerLocal::FindTypeWithoutParsing

This finds or creats the decl, but does not cause a parse.  This is only used
internally.
===================
*/
idDeclLocal *idDeclManagerLocal::FindTypeWithoutParsing(
	declType_t type, const char *name, bool makeDefault ) {
	if ( !IsValidType( type ) ) {
		common->FatalError(
			"idDeclManager::FindTypeWithoutParsing: bad type: %i", type );
	}

	// see if it already exists
	const idStr canonicalName = MakeNameCanonical( name );
	if ( idDeclLocal *decl = FindInList( type, canonicalName ) ) {
		// only print these when decl_show is set to 2, because it can be a
		// lot of clutter
		if ( decl_show.GetInteger() > 1 ) {
			MediaPrint( "referencing %s %s\n",
				declTypes[type]->typeName.c_str(), name );
		}
		return decl;
	}

	if ( !makeDefault ) {
		return nullptr;
	}

	auto decl = std::make_unique<idDeclLocal>();
	decl->name = canonicalName;
	decl->type = type;
	decl->sourceFile = &implicitDecls;
	decl->parsedOutsideLevelLoad = !insideLevelLoad;

	return AddToList( std::move( decl ) );
}

/*
==============================================================================

    idDeclLocal

==============================================================================
*/

/*
=================
idDeclLocal::GetName
=================
*/
const char *idDeclLocal::GetName() const {
	return name.c_str();
}

/*
=================
idDeclLocal::GetType
=================
*/
declType_t idDeclLocal::GetType() const {
	return type;
}

/*
=================
idDeclLocal::GetState
=================
*/
declState_t idDeclLocal::GetState() const {
	return declState;
}

/*
=================
idDeclLocal::IsImplicit
=================
*/
bool idDeclLocal::IsImplicit() const {
	return ( sourceFile == declManagerLocal.GetImplicitDeclFile() );
}

/*
=================
idDeclLocal::IsValid
=================
*/
bool idDeclLocal::IsValid() const {
	return ( declState != DS_UNPARSED );
}

/*
=================
idDeclLocal::Invalidate
=================
*/
void idDeclLocal::Invalidate() {
	declState = DS_UNPARSED;
}

/*
=================
idDeclLocal::EnsureNotPurged
=================
*/
void idDeclLocal::EnsureNotPurged() {
	if ( declState == DS_UNPARSED ) {
		ParseLocal();
	}
}

/*
=================
idDeclLocal::Index
=================
*/
int idDeclLocal::Index() const {
	return index;
}

/*
=================
idDeclLocal::GetLineNum
=================
*/
int idDeclLocal::GetLineNum() const {
	return sourceLine;
}

/*
=================
idDeclLocal::GetFileName
=================
*/
const char *idDeclLocal::GetFileName() const {
	return ( sourceFile ) ? sourceFile->fileName.c_str() : "*invalid*";
}

/*
=================
idDeclLocal::Size
=================
*/
size_t idDeclLocal::Size() const {
	return sizeof( *this ) + name.Allocated() + compressedText.capacity();
}

/*
=================
idDeclLocal::GetText
=================
*/
void idDeclLocal::GetText( char *text ) const {
	HuffmanDecompressText(
		text, textLength, compressedText.data(), compressedText.size() );
}

/*
=================
idDeclLocal::Text
=================
*/
std::string idDeclLocal::Text() const {
	std::string text( textLength, '\0' );
	GetText( text.data() );
	return text;
}

/*
=================
idDeclLocal::GetTextLength
=================
*/
int idDeclLocal::GetTextLength() const {
	return textLength;
}

/*
=================
idDeclLocal::SetText
=================
*/
void idDeclLocal::SetText( const char *text ) {
	SetTextLocal( text, idStr::Length( text ) );
}

/*
=================
idDeclLocal::SetTextLocal
=================
*/
void idDeclLocal::SetTextLocal( const char *text, const int length ) {
	checksum = MD5_BlockChecksum( text, length );
	textLength = length;

	const int maxBytesPerCode = ( maxHuffmanBits + 7 ) >> 3;
	compressedText.resize( length * maxBytesPerCode );

	const int size = HuffmanCompressText(
		text, length, compressedText.data(), compressedText.size() );
	compressedText.resize( size );
	compressedText.shrink_to_fit();
}

/*
=================
idDeclLocal::ReplaceSourceFileText
=================
*/
bool idDeclLocal::ReplaceSourceFileText() {
	common->Printf( "Writing \'%s\' to \'%s\'...\n", GetName(), GetFileName() );

	if ( IsImplicit() ) {
		common->Warning( "Can't save implicit declaration %s.", GetName() );
		return false;
	}

	// read original file
	std::string text;
	if ( sourceFile->fileSize ) {
		char     *buffer;
		ID_TIME_T timestamp;
		const int length =
			fileSystem->ReadFile( GetFileName(), (void **)&buffer, &timestamp );
		if ( length < 0 ) {
			common->Warning( "Couldn't open %s for reading.", GetFileName() );
			return false;
		}

		text.assign( buffer, length );
		fileSystem->FreeFile( buffer );

		if ( length != sourceFile->fileSize
			|| timestamp != sourceFile->timestamp
			|| static_cast<int>( MD5_BlockChecksum( text.data(), length ) )
				!= sourceFile->checksum ) {
			common->Warning(
				"The file %s has been modified outside of the engine.",
				GetFileName() );
			return false;
		}
	}

	// insert new text
	text.replace( sourceTextOffset, sourceTextLength, Text() );

	// write out new file
	idFile *file = fileSystem->OpenFileWrite( GetFileName(), "fs_devpath" );
	if ( !file ) {
		common->Warning( "Couldn't open %s for writing.", GetFileName() );
		return false;
	}
	file->Write( text.data(), text.size() );
	fileSystem->CloseFile( file );

	// set new file size, checksum and timestamp
	sourceFile->fileSize = text.size();
	sourceFile->checksum = MD5_BlockChecksum( text.data(), text.size() );
	fileSystem->ReadFile( GetFileName(), nullptr, &sourceFile->timestamp );

	// move all decls in the same file
	for ( idDeclLocal *decl = sourceFile->decls; decl;
		decl = decl->nextInFile ) {
		if ( decl->sourceTextOffset > sourceTextOffset ) {
			decl->sourceTextOffset += textLength - sourceTextLength;
		}
	}

	// set new size of text in source file
	sourceTextLength = textLength;

	return true;
}

/*
=================
idDeclLocal::SourceFileChanged
=================
*/
bool idDeclLocal::SourceFileChanged() const {
	int       newLength;
	ID_TIME_T newTimestamp;

	if ( sourceFile->fileSize <= 0 ) {
		return false;
	}

	newLength = fileSystem->ReadFile( GetFileName(), nullptr, &newTimestamp );

	if ( newLength != sourceFile->fileSize
		|| newTimestamp != sourceFile->timestamp ) {
		return true;
	}

	return false;
}

/*
=================
idDeclLocal::MakeDefault
=================
*/
void idDeclLocal::MakeDefault() {
	static int  recursionLevel;
	const char *defaultText;

	declManagerLocal.MediaPrint( "DEFAULTED\n" );
	declState = DS_DEFAULTED;

	AllocateSelf();

	defaultText = self->DefaultDefinition();

	// a parse error inside a DefaultDefinition() string could
	// cause an infinite loop, but normal default definitions could
	// still reference other default definitions, so we can't
	// just dump out on the first recursion
	if ( ++recursionLevel > 100 ) {
		common->FatalError(
			"idDecl::MakeDefault: bad DefaultDefinition(): %s", defaultText );
	}

	// always free data before parsing
	self->FreeData();

	// parse
	self->Parse( defaultText, strlen( defaultText ) );

	// we could still eventually hit the recursion if we have enough Error()
	// calls inside Parse...
	--recursionLevel;
}

/*
=================
idDeclLocal::SetDefaultText
=================
*/
bool idDeclLocal::SetDefaultText() {
	return false;
}

/*
=================
idDeclLocal::DefaultDefinition
=================
*/
const char *idDeclLocal::DefaultDefinition() const {
	return "{ }";
}

/*
=================
idDeclLocal::Parse
=================
*/
bool idDeclLocal::Parse( const char *text, const int textLength ) {
	idLexer src;

	src.LoadMemory( text, textLength, GetFileName(), GetLineNum() );
	src.SetFlags( DECL_LEXER_FLAGS );
	src.SkipUntilString( "{" );
	src.SkipBracedSection( false );
	return true;
}

/*
=================
idDeclLocal::FreeData
=================
*/
void idDeclLocal::FreeData() {}

/*
=================
idDeclLocal::List
=================
*/
void idDeclLocal::List() const {
	common->Printf( "%s\n", GetName() );
}

/*
=================
idDeclLocal::Print
=================
*/
void idDeclLocal::Print() const {}

/*
=================
idDeclLocal::Reload
=================
*/
void idDeclLocal::Reload() {
	this->sourceFile->Reload( false );
}

/*
=================
idDeclLocal::AllocateSelf
=================
*/
void idDeclLocal::AllocateSelf() {
	if ( !self ) {
		self.reset( declManagerLocal.GetDeclType( type )->allocator() );
		self->base = this;
	}
}

/*
=================
idDeclLocal::ParseLocal
=================
*/
void idDeclLocal::ParseLocal() {
	bool generatedDefaultText = false;

	AllocateSelf();

	// always free data before parsing
	self->FreeData();

	declManagerLocal.MediaPrint( "parsing %s %s\n",
		declManagerLocal.declTypes[type]->typeName.c_str(), name.c_str() );

	// if no text source try to generate default text
	if ( !HasText() ) {
		generatedDefaultText = self->SetDefaultText();
	}

	// indent for DEFAULTED or media file references
	declManagerLocal.indent++;

	// no text immediately causes a MakeDefault()
	if ( !HasText() ) {
		MakeDefault();
		declManagerLocal.indent--;
		return;
	}

	declState = DS_PARSED;

	// parse
	const std::string text = Text();
	self->Parse( text.c_str(), text.size() );

	// free generated text
	if ( generatedDefaultText ) {
		compressedText.clear();
		textLength = 0;
	}

	declManagerLocal.indent--;
}

/*
=================
idDeclLocal::Purge
=================
*/
void idDeclLocal::Purge() {
	// never purge things that were referenced outside level load,
	// like the console and menu graphics
	if ( parsedOutsideLevelLoad ) {
		return;
	}

	referencedThisLevel = false;
	MakeDefault();

	// the next Find() for this will re-parse the real data
	declState = DS_UNPARSED;
}

/*
=================
idDeclLocal::EverReferenced
=================
*/
bool idDeclLocal::EverReferenced() const {
	return everReferenced;
}
