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

// 64-bit and portability fixes from dhewm3, https://github.com/dhewm/dhewm3

#include "../idlib/precompiled.h"

#include "Unzip.h"

#include <algorithm>
#include <string>

static constexpr int MAX_PRINT_MSG = 4096;

// strings are read in steps, a damaged length must not take all the memory
static constexpr int STRING_READ_SIZE = 65536;

/*
=================
AppendFormatted

One value, in the format that the caller has checked
=================
*/
template<typename type>
static void AppendFormatted( idStr &out, const char *format, type value ) {
	char buffer[MAX_PRINT_MSG];

	idStr::snPrintf( buffer, sizeof( buffer ), format, value );
	out += buffer;
}

/*
=================
AppendFloat

Many digits, but no zeros at the end
=================
*/
static void AppendFloat( idStr &out, double value ) {
	char buffer[MAX_PRINT_MSG];

	idStr::snPrintf( buffer, sizeof( buffer ), "%1.10f", value );

	idStr text = buffer;
	text.StripTrailing( '0' );
	text.StripTrailing( '.' );
	out += text;
}

/*
=================
FormatFloatString

Like vsprintf(), except that a plain %f has all its digits
=================
*/
static idStr FormatFloatString( const char *fmt, va_list argPtr ) {
	idStr out;

	while ( *fmt ) {
		if ( *fmt == '\\' ) {
			fmt++;
			switch ( *fmt ) {
				case 't': out += '\t'; break;
				case 'v': out += '\v'; break;
				case 'n': out += '\n'; break;
				case '\\': out += '\\'; break;
				default:
					common->Error( "idFile::WriteFloatString: unknown escape "
								   "character \'%c\'",
						*fmt );
					break;
			}
			fmt++;
			continue;
		}

		if ( *fmt != '%' ) {
			out += *fmt++;
			continue;
		}

		idStr format( *fmt++ );
		while ( ( *fmt >= '0' && *fmt <= '9' ) || *fmt == '.' || *fmt == '-'
			|| *fmt == '+' || *fmt == '#' ) {
			format += *fmt++;
		}
		format += *fmt;

		switch ( *fmt ) {
			case 'f':
			case 'e':
			case 'E':
			case 'g':
			case 'G': {
				const double value = va_arg( argPtr, double );
				if ( format.Length() <= 2 ) {
					AppendFloat( out, value );
				} else {
					AppendFormatted( out, format, value );
				}
				break;
			}
			case 'd':
			case 'i':
			case 'c':
				AppendFormatted( out, format, va_arg( argPtr, int ) );
				break;
			case 'u':
			case 'o':
			case 'x':
			case 'X':
				AppendFormatted( out, format, va_arg( argPtr, unsigned int ) );
				break;
			case 's':
				// a plain string may be longer than any number
				if ( format.Length() <= 2 ) {
					out += va_arg( argPtr, const char * );
				} else {
					AppendFormatted(
						out, format, va_arg( argPtr, const char * ) );
				}
				break;
			case '%': out += format; break;
			default:
				common->Error( "idFile::WriteFloatString: invalid format %s",
					format.c_str() );
				break;
		}
		fmt++;
	}
	return out;
}

/*
==============================================================================

idFile

==============================================================================
*/

/*
=================
idFile::GetName
=================
*/
const char *idFile::GetName() {
	return "";
}

/*
=================
idFile::GetFullPath
=================
*/
const char *idFile::GetFullPath() {
	return "";
}

/*
=================
idFile::Read
=================
*/
int idFile::Read( void *buffer, int len ) {
	common->FatalError( "idFile::Read: cannot read from idFile" );
	return 0;
}

/*
=================
idFile::Write
=================
*/
int idFile::Write( const void *buffer, int len ) {
	common->FatalError( "idFile::Write: cannot write to idFile" );
	return 0;
}

/*
=================
idFile::Length
=================
*/
int idFile::Length() {
	return 0;
}

/*
=================
idFile::Timestamp
=================
*/
ID_TIME_T idFile::Timestamp() {
	return 0;
}

/*
=================
idFile::Tell
=================
*/
int idFile::Tell() {
	return 0;
}

/*
=================
idFile::ForceFlush
=================
*/
void idFile::ForceFlush() {}

/*
=================
idFile::Flush
=================
*/
void idFile::Flush() {}

/*
=================
idFile::Seek
=================
*/
int idFile::Seek( long offset, fsOrigin_t origin ) {
	return -1;
}

/*
=================
idFile::Rewind
=================
*/
void idFile::Rewind() {
	Seek( 0, FS_SEEK_SET );
}

/*
=================
idFile::Printf
=================
*/
int idFile::Printf( const char *fmt, ... ) {
	char    buf[MAX_PRINT_MSG];
	va_list argptr;

	va_start( argptr, fmt );
	idStr::vsnPrintf( buf, sizeof( buf ), fmt, argptr );
	va_end( argptr );

	// so notepad formats the lines correctly
	idStr work( buf );
	work.Replace( "\n", "\r\n" );

	return Write( work.c_str(), work.Length() );
}

/*
=================
idFile::VPrintf
=================
*/
int idFile::VPrintf( const char *fmt, va_list args ) {
	char buf[MAX_PRINT_MSG];

	// a text that is too long is cut off
	idStr::vsnPrintf( buf, sizeof( buf ), fmt, args );
	return Write( buf, idStr::Length( buf ) );
}

/*
=================
idFile::WriteFloatString
=================
*/
int idFile::WriteFloatString( const char *fmt, ... ) {
	va_list argPtr;

	va_start( argPtr, fmt );
	const idStr text = FormatFloatString( fmt, argPtr );
	va_end( argPtr );

	return Write( text.c_str(), text.Length() );
}

/*
 =================
 idFile::ReadInt
 =================
 */
int idFile::ReadInt( int &value ) {
	value = 0;
	int result = Read( &value, sizeof( value ) );
	value = LittleLong( value );
	return result;
}

/*
 =================
 idFile::ReadUnsignedInt
 =================
 */
int idFile::ReadUnsignedInt( unsigned int &value ) {
	value = 0;
	int result = Read( &value, sizeof( value ) );
	value = LittleLong( value );
	return result;
}

/*
 =================
 idFile::ReadShort
 =================
 */
int idFile::ReadShort( short &value ) {
	value = 0;
	int result = Read( &value, sizeof( value ) );
	value = LittleShort( value );
	return result;
}

/*
 =================
 idFile::ReadUnsignedShort
 =================
 */
int idFile::ReadUnsignedShort( unsigned short &value ) {
	value = 0;
	int result = Read( &value, sizeof( value ) );
	value = LittleShort( value );
	return result;
}

/*
 =================
 idFile::ReadChar
 =================
 */
int idFile::ReadChar( char &value ) {
	value = 0;
	return Read( &value, sizeof( value ) );
}

/*
 =================
 idFile::ReadUnsignedChar
 =================
 */
int idFile::ReadUnsignedChar( unsigned char &value ) {
	value = 0;
	return Read( &value, sizeof( value ) );
}

/*
 =================
 idFile::ReadFloat
 =================
 */
int idFile::ReadFloat( float &value ) {
	value = 0;
	int result = Read( &value, sizeof( value ) );
	value = LittleFloat( value );
	return result;
}

/*
 =================
 idFile::ReadBool
 =================
 */
int idFile::ReadBool( bool &value ) {
	unsigned char c;
	int           result = ReadUnsignedChar( c );
	value = c ? true : false;
	return result;
}

/*
 =================
 idFile::ReadString
 =================
 */
int idFile::ReadString( idStr &string ) {
	int len;
	int result = 0;

	ReadInt( len );
	if ( len < 0 ) {
		return 0;
	}

	std::string text;
	while ( result < len ) {
		const int size = std::min( len - result, STRING_READ_SIZE );

		text.resize( result + size );
		const int count = Read( &text[result], size );
		if ( count <= 0 ) {
			break;
		}
		result += count;
	}

	string.Fill( ' ', result );
	memcpy( &string[0], text.data(), result );
	return result;
}

/*
 =================
 idFile::ReadVec2
 =================
 */
int idFile::ReadVec2( idVec2 &vec ) {
	int result = Read( &vec, sizeof( vec ) );
	LittleRevBytes( &vec, sizeof( float ), sizeof( vec ) / sizeof( float ) );
	return result;
}

/*
 =================
 idFile::ReadVec3
 =================
 */
int idFile::ReadVec3( idVec3 &vec ) {
	int result = Read( &vec, sizeof( vec ) );
	LittleRevBytes( &vec, sizeof( float ), sizeof( vec ) / sizeof( float ) );
	return result;
}

/*
 =================
 idFile::ReadVec4
 =================
 */
int idFile::ReadVec4( idVec4 &vec ) {
	int result = Read( &vec, sizeof( vec ) );
	LittleRevBytes( &vec, sizeof( float ), sizeof( vec ) / sizeof( float ) );
	return result;
}

/*
 =================
 idFile::ReadVec6
 =================
 */
int idFile::ReadVec6( idVec6 &vec ) {
	int result = Read( &vec, sizeof( vec ) );
	LittleRevBytes( &vec, sizeof( float ), sizeof( vec ) / sizeof( float ) );
	return result;
}

/*
 =================
 idFile::ReadMat3
 =================
 */
int idFile::ReadMat3( idMat3 &mat ) {
	int result = Read( &mat, sizeof( mat ) );
	LittleRevBytes( &mat, sizeof( float ), sizeof( mat ) / sizeof( float ) );
	return result;
}

/*
 =================
 idFile::WriteInt
 =================
 */
int idFile::WriteInt( const int value ) {
	int v = LittleLong( value );
	return Write( &v, sizeof( v ) );
}

/*
 =================
 idFile::WriteUnsignedInt
 =================
 */
int idFile::WriteUnsignedInt( const unsigned int value ) {
	unsigned int v = LittleLong( value );
	return Write( &v, sizeof( v ) );
}

/*
 =================
 idFile::WriteShort
 =================
 */
int idFile::WriteShort( const short value ) {
	short v = LittleShort( value );
	return Write( &v, sizeof( v ) );
}

/*
 =================
 idFile::WriteUnsignedShort
 =================
 */
int idFile::WriteUnsignedShort( const unsigned short value ) {
	unsigned short v = LittleShort( value );
	return Write( &v, sizeof( v ) );
}

/*
 =================
 idFile::WriteChar
 =================
 */
int idFile::WriteChar( const char value ) {
	return Write( &value, sizeof( value ) );
}

/*
 =================
 idFile::WriteUnsignedChar
 =================
 */
int idFile::WriteUnsignedChar( const unsigned char value ) {
	return Write( &value, sizeof( value ) );
}

/*
 =================
 idFile::WriteFloat
 =================
 */
int idFile::WriteFloat( const float value ) {
	float v = LittleFloat( value );
	return Write( &v, sizeof( v ) );
}

/*
 =================
 idFile::WriteBool
 =================
 */
int idFile::WriteBool( const bool value ) {
	unsigned char c = value;
	return WriteUnsignedChar( c );
}

/*
 =================
 idFile::WriteString
 =================
 */
int idFile::WriteString( const char *value ) {
	int len;

	len = strlen( value );
	WriteInt( len );
	return Write( value, len );
}

/*
 =================
 idFile::WriteVec2
 =================
 */
int idFile::WriteVec2( const idVec2 &vec ) {
	idVec2 v = vec;
	LittleRevBytes( &v, sizeof( float ), sizeof( v ) / sizeof( float ) );
	return Write( &v, sizeof( v ) );
}

/*
 =================
 idFile::WriteVec3
 =================
 */
int idFile::WriteVec3( const idVec3 &vec ) {
	idVec3 v = vec;
	LittleRevBytes( &v, sizeof( float ), sizeof( v ) / sizeof( float ) );
	return Write( &v, sizeof( v ) );
}

/*
 =================
 idFile::WriteVec4
 =================
 */
int idFile::WriteVec4( const idVec4 &vec ) {
	idVec4 v = vec;
	LittleRevBytes( &v, sizeof( float ), sizeof( v ) / sizeof( float ) );
	return Write( &v, sizeof( v ) );
}

/*
 =================
 idFile::WriteVec6
 =================
 */
int idFile::WriteVec6( const idVec6 &vec ) {
	idVec6 v = vec;
	LittleRevBytes( &v, sizeof( float ), sizeof( v ) / sizeof( float ) );
	return Write( &v, sizeof( v ) );
}

/*
 =================
 idFile::WriteMat3
 =================
 */
int idFile::WriteMat3( const idMat3 &mat ) {
	idMat3 v = mat;
	LittleRevBytes( &v, sizeof( float ), sizeof( v ) / sizeof( float ) );
	return Write( &v, sizeof( v ) );
}

/*
==============================================================================

idFile_Memory

==============================================================================
*/

/*
=================
idFile_Memory::idFile_Memory
=================
*/
idFile_Memory::idFile_Memory() {
	name = "*unknown*";
	maxSize = 0;
	fileSize = 0;
	allocated = 0;
	granularity = 16384;

	mode = ( 1 << FS_WRITE );
	filePtr = nullptr;
	curPtr = nullptr;
}

/*
=================
idFile_Memory::idFile_Memory
=================
*/
idFile_Memory::idFile_Memory( const char *name ) {
	this->name = name;
	maxSize = 0;
	fileSize = 0;
	allocated = 0;
	granularity = 16384;

	mode = ( 1 << FS_WRITE );
	filePtr = nullptr;
	curPtr = nullptr;
}

/*
=================
idFile_Memory::idFile_Memory
=================
*/
idFile_Memory::idFile_Memory( const char *name, char *data, int length ) {
	this->name = name;
	maxSize = length;
	fileSize = 0;
	allocated = length;
	granularity = 16384;

	mode = ( 1 << FS_WRITE );
	filePtr = data;
	curPtr = data;
}

/*
=================
idFile_Memory::idFile_Memory
=================
*/
idFile_Memory::idFile_Memory( const char *name, const char *data, int length ) {
	this->name = name;
	maxSize = 0;
	fileSize = length;
	allocated = 0;
	granularity = 16384;

	mode = ( 1 << FS_READ );
	filePtr = const_cast<char *>( data );
	curPtr = const_cast<char *>( data );
}

/*
=================
idFile_Memory::~idFile_Memory
=================
*/
idFile_Memory::~idFile_Memory() {
	if ( filePtr && allocated > 0 && maxSize == 0 ) {
		Mem_Free( filePtr );
	}
}

/*
=================
idFile_Memory::Read
=================
*/
int idFile_Memory::Read( void *buffer, int len ) {
	if ( !( mode & ( 1 << FS_READ ) ) ) {
		common->FatalError(
			"idFile_Memory::Read: %s not opened in read mode", name.c_str() );
		return 0;
	}

	len = std::min( len, fileSize - Tell() );
	if ( len <= 0 ) {
		return 0;
	}

	memcpy( buffer, curPtr, len );
	curPtr += len;
	return len;
}

/*
=================
idFile_Memory::Write
=================
*/
int idFile_Memory::Write( const void *buffer, int len ) {
	if ( !( mode & ( 1 << FS_WRITE ) ) ) {
		common->FatalError(
			"idFile_Memory::Write: %s not opened in write mode", name.c_str() );
		return 0;
	}
	if ( len <= 0 ) {
		return 0;
	}

	// need room for len+1
	int alloc = ( curPtr - filePtr ) + len + 1 - allocated;
	if ( alloc > 0 ) {
		if ( maxSize != 0 ) {
			common->Error(
				"idFile_Memory::Write: exceeded maximum size %d", maxSize );
			return 0;
		}
		int   extra = granularity * ( 1 + alloc / granularity );
		char *newPtr = (char *)Mem_Alloc( allocated + extra );
		if ( allocated ) {
			memcpy( newPtr, filePtr, allocated );
		}
		allocated += extra;
		curPtr = newPtr + ( curPtr - filePtr );
		if ( filePtr ) {
			Mem_Free( filePtr );
		}
		filePtr = newPtr;
	}
	memcpy( curPtr, buffer, len );
	curPtr += len;

	// after a Seek() it may have been in the middle
	if ( Tell() > fileSize ) {
		fileSize = Tell();
		filePtr[fileSize] = 0; // len + 1
	}
	return len;
}

/*
=================
idFile_Memory::Length
=================
*/
int idFile_Memory::Length() {
	return fileSize;
}

/*
=================
idFile_Memory::Timestamp
=================
*/
ID_TIME_T idFile_Memory::Timestamp() {
	return 0;
}

/*
=================
idFile_Memory::Tell
=================
*/
int idFile_Memory::Tell() {
	return ( curPtr - filePtr );
}

/*
=================
idFile_Memory::ForceFlush
=================
*/
void idFile_Memory::ForceFlush() {}

/*
=================
idFile_Memory::Flush
=================
*/
void idFile_Memory::Flush() {}

/*
=================
idFile_Memory::Seek

  returns zero on success and -1 on failure
=================
*/
int idFile_Memory::Seek( long offset, fsOrigin_t origin ) {
	int64_t pos;

	switch ( origin ) {
		case FS_SEEK_CUR: pos = int64_t( Tell() ) + offset; break;
		case FS_SEEK_END: pos = int64_t( fileSize ) - offset; break;
		case FS_SEEK_SET: pos = offset; break;
		default:
			common->FatalError(
				"idFile_Memory::Seek: bad origin for %s\n", name.c_str() );
			return -1;
	}

	curPtr = filePtr + std::clamp<int64_t>( pos, 0, fileSize );
	return Tell() == pos ? 0 : -1;
}

/*
=================
idFile_Memory::MakeReadOnly
=================
*/
void idFile_Memory::MakeReadOnly() {
	mode = ( 1 << FS_READ );
	Rewind();
}

/*
=================
idFile_Memory::Clear
=================
*/
void idFile_Memory::Clear( bool freeMemory ) {
	fileSize = 0;
	granularity = 16384;
	if ( freeMemory ) {
		allocated = 0;
		Mem_Free( filePtr );
		filePtr = nullptr;
		curPtr = nullptr;
	} else {
		curPtr = filePtr;
	}
}

/*
=================
idFile_Memory::SetData
=================
*/
void idFile_Memory::SetData( const char *data, int length ) {
	maxSize = 0;
	fileSize = length;
	allocated = 0;
	granularity = 16384;

	mode = ( 1 << FS_READ );
	filePtr = const_cast<char *>( data );
	curPtr = const_cast<char *>( data );
}

/*
==============================================================================

idFile_BitMsg

==============================================================================
*/

/*
=================
idFile_BitMsg::idFile_BitMsg
=================
*/
idFile_BitMsg::idFile_BitMsg( idBitMsg &msg ) {
	name = "*unknown*";
	mode = ( 1 << FS_WRITE );
	this->msg = &msg;
}

/*
=================
idFile_BitMsg::idFile_BitMsg
=================
*/
idFile_BitMsg::idFile_BitMsg( const idBitMsg &msg ) {
	name = "*unknown*";
	mode = ( 1 << FS_READ );
	this->msg = const_cast<idBitMsg *>( &msg );
}

/*
=================
idFile_BitMsg::~idFile_BitMsg
=================
*/
idFile_BitMsg::~idFile_BitMsg() = default;

/*
=================
idFile_BitMsg::Read
=================
*/
int idFile_BitMsg::Read( void *buffer, int len ) {
	if ( !( mode & ( 1 << FS_READ ) ) ) {
		common->FatalError(
			"idFile_BitMsg::Read: %s not opened in read mode", name.c_str() );
		return 0;
	}

	return msg->ReadData( buffer, len );
}

/*
=================
idFile_BitMsg::Write
=================
*/
int idFile_BitMsg::Write( const void *buffer, int len ) {
	if ( !( mode & ( 1 << FS_WRITE ) ) ) {
		common->FatalError(
			"idFile_Memory::Write: %s not opened in write mode", name.c_str() );
		return 0;
	}

	msg->WriteData( buffer, len );
	return len;
}

/*
=================
idFile_BitMsg::Length
=================
*/
int idFile_BitMsg::Length() {
	return msg->GetSize();
}

/*
=================
idFile_BitMsg::Timestamp
=================
*/
ID_TIME_T idFile_BitMsg::Timestamp() {
	return 0;
}

/*
=================
idFile_BitMsg::Tell
=================
*/
int idFile_BitMsg::Tell() {
	if ( mode & ( 1 << FS_READ ) ) {
		return msg->GetReadCount();
	} else {
		return msg->GetSize();
	}
}

/*
=================
idFile_BitMsg::ForceFlush
=================
*/
void idFile_BitMsg::ForceFlush() {}

/*
=================
idFile_BitMsg::Flush
=================
*/
void idFile_BitMsg::Flush() {}

/*
=================
idFile_BitMsg::Seek

  returns zero on success and -1 on failure
=================
*/
int idFile_BitMsg::Seek( long offset, fsOrigin_t origin ) {
	return -1;
}

/*
==============================================================================

idFile_Permanent

==============================================================================
*/

/*
=================
idFile_Permanent::idFile_Permanent
=================
*/
idFile_Permanent::idFile_Permanent() {
	name = "invalid";
	o = nullptr;
	mode = 0;
	fileSize = 0;
	handleSync = false;
}

/*
=================
idFile_Permanent::~idFile_Permanent
=================
*/
idFile_Permanent::~idFile_Permanent() {
	if ( o ) {
		fclose( o );
	}
}

/*
=================
idFile_Permanent::Read
=================
*/
int idFile_Permanent::Read( void *buffer, int len ) {
	if ( !( mode & ( 1 << FS_READ ) ) ) {
		common->FatalError(
			"idFile_Permanent::Read: %s not opened in read mode",
			name.c_str() );
		return 0;
	}

	if ( !o || len <= 0 ) {
		return 0;
	}

	const int read = static_cast<int>( fread( buffer, 1, len, o ) );
	fileSystem->AddToReadCount( read );
	return read;
}

/*
=================
idFile_Permanent::Write

Returns 0 if not all of it could be written
=================
*/
int idFile_Permanent::Write( const void *buffer, int len ) {
	if ( !( mode & ( 1 << FS_WRITE ) ) ) {
		common->FatalError(
			"idFile_Permanent::Write: %s not opened in write mode",
			name.c_str() );
		return 0;
	}

	if ( !o || len <= 0 ) {
		return 0;
	}

	const int written = static_cast<int>( fwrite( buffer, 1, len, o ) );
	fileSize += written;
	if ( written < len ) {
		common->Printf( "idFile_Permanent::Write: %d of %d bytes written to "
						"%s: %s\n",
			written, len, name.c_str(), strerror( errno ) );
		return 0;
	}

	if ( handleSync ) {
		fflush( o );
	}
	return len;
}

/*
=================
idFile_Permanent::ForceFlush
=================
*/
void idFile_Permanent::ForceFlush() {
	setvbuf( o, nullptr, _IONBF, 0 );
}

/*
=================
idFile_Permanent::Flush
=================
*/
void idFile_Permanent::Flush() {
	fflush( o );
}

/*
=================
idFile_Permanent::Tell
=================
*/
int idFile_Permanent::Tell() {
	return ftell( o );
}

/*
================
idFile_Permanent::Length
================
*/
int idFile_Permanent::Length() {
	return fileSize;
}

/*
================
idFile_Permanent::Timestamp
================
*/
ID_TIME_T idFile_Permanent::Timestamp() {
	return Sys_FileTimeStamp( o );
}

/*
=================
idFile_Permanent::Seek

  returns zero on success and -1 on failure
=================
*/
int idFile_Permanent::Seek( long offset, fsOrigin_t origin ) {
	int _origin;

	switch ( origin ) {
		case FS_SEEK_CUR: {
			_origin = SEEK_CUR;
			break;
		}
		case FS_SEEK_END: {
			_origin = SEEK_END;
			break;
		}
		case FS_SEEK_SET: {
			_origin = SEEK_SET;
			break;
		}
		default: {
			_origin = SEEK_CUR;
			common->FatalError(
				"idFile_Permanent::Seek: bad origin for %s\n", name.c_str() );
			break;
		}
	}

	return fseek( o, offset, _origin );
}

/*
==============================================================================

idFile_InZip

==============================================================================
*/

/*
=================
idFile_InZip::idFile_InZip
=================
*/
idFile_InZip::idFile_InZip( const char *name, const char *fullPath,
	int fileSize, std::unique_ptr<idZipStream> stream )
	: name( name ),
	  fullPath( fullPath ),
	  fileSize( fileSize ),
	  stream( std::move( stream ) ) {}

/*
=================
idFile_InZip::~idFile_InZip
=================
*/
idFile_InZip::~idFile_InZip() = default;

/*
=================
idFile_InZip::Read
=================
*/
int idFile_InZip::Read( void *buffer, int len ) {
	const int read = stream->Read( buffer, len );

	fileSystem->AddToReadCount( read );
	return read;
}

/*
=================
idFile_InZip::Write
=================
*/
int idFile_InZip::Write( const void *buffer, int len ) {
	common->FatalError(
		"idFile_InZip::Write: cannot write to the zipped file %s",
		name.c_str() );
	return 0;
}

/*
=================
idFile_InZip::ForceFlush
=================
*/
void idFile_InZip::ForceFlush() {
	common->FatalError(
		"idFile_InZip::ForceFlush: cannot flush the zipped file %s",
		name.c_str() );
}

/*
=================
idFile_InZip::Flush
=================
*/
void idFile_InZip::Flush() {
	common->FatalError(
		"idFile_InZip::Flush: cannot flush the zipped file %s", name.c_str() );
}

/*
=================
idFile_InZip::Tell
=================
*/
int idFile_InZip::Tell() {
	return stream->Tell();
}

/*
================
idFile_InZip::Length
================
*/
int idFile_InZip::Length() {
	return fileSize;
}

/*
================
idFile_InZip::Timestamp
================
*/
ID_TIME_T idFile_InZip::Timestamp() {
	return 0;
}

/*
=================
idFile_InZip::Seek

  returns zero on success and -1 on failure
=================
*/
int idFile_InZip::Seek( long offset, fsOrigin_t origin ) {
	int64_t pos;

	switch ( origin ) {
		case FS_SEEK_CUR: pos = int64_t( Tell() ) + offset; break;
		case FS_SEEK_END: pos = int64_t( fileSize ) - offset; break;
		case FS_SEEK_SET: pos = offset; break;
		default:
			common->FatalError(
				"idFile_InZip::Seek: bad origin for %s\n", name.c_str() );
			return -1;
	}

	// packed data can only be read forward
	if ( pos < Tell() ) {
		stream->Rewind();
	}

	while ( Tell() < pos ) {
		byte      skipped[1 << 15];
		const int size = static_cast<int>(
			std::min<int64_t>( pos - Tell(), sizeof( skipped ) ) );

		if ( stream->Read( skipped, size ) < size ) {
			return -1;
		}
	}
	return Tell() == pos ? 0 : -1;
}
