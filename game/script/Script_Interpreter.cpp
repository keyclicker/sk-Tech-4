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

#include "../../idlib/precompiled.h"

#include "../Game_local.h"

/*
================
idInterpreter::idInterpreter()
================
*/
idInterpreter::idInterpreter() {
	localstackUsed = 0;
	terminateOnExit = true;
	debug = false;
	memset( localstack, 0, sizeof( localstack ) );
	memset( callStack, 0, sizeof( callStack ) );
	Reset();
}

/*
================
idInterpreter::Save
================
*/
void idInterpreter::Save( idSaveGame *savefile ) const {
	int i;

	savefile->WriteInt( callStackDepth );
	for ( i = 0; i < callStackDepth; i++ ) {
		savefile->WriteInt( callStack[i].s );
		if ( callStack[i].f ) {
			savefile->WriteInt(
				gameLocal.program.GetFunctionIndex( callStack[i].f ) );
		} else {
			savefile->WriteInt( -1 );
		}
		savefile->WriteInt( callStack[i].stackbase );
	}
	savefile->WriteInt( maxStackDepth );

	savefile->WriteInt( localstackUsed );
	savefile->Write( &localstack, localstackUsed );

	savefile->WriteInt( localstackBase );
	savefile->WriteInt( maxLocalstackUsed );

	if ( currentFunction ) {
		savefile->WriteInt(
			gameLocal.program.GetFunctionIndex( currentFunction ) );
	} else {
		savefile->WriteInt( -1 );
	}
	savefile->WriteInt( instructionPointer );

	savefile->WriteInt( popParms );

	if ( multiFrameEvent ) {
		savefile->WriteString( multiFrameEvent->GetName() );
	} else {
		savefile->WriteString( "" );
	}
	savefile->WriteObject( eventEntity );

	savefile->WriteObject( thread );

	savefile->WriteBool( doneProcessing );
	savefile->WriteBool( threadDying );
	savefile->WriteBool( terminateOnExit );
	savefile->WriteBool( debug );
}

/*
================
idInterpreter::Restore
================
*/
void idInterpreter::Restore( idRestoreGame *savefile ) {
	int   i;
	idStr funcname;
	int   func_index;

	savefile->ReadInt( callStackDepth );
	if ( callStackDepth < 0 || callStackDepth > MAX_STACK_DEPTH ) {
		savefile->Error( "idInterpreter::Restore: bad call stack" );
	}
	for ( i = 0; i < callStackDepth; i++ ) {
		savefile->ReadInt( callStack[i].s );

		savefile->ReadInt( func_index );
		if ( func_index >= 0 ) {
			callStack[i].f = gameLocal.program.GetFunction( func_index );
		} else {
			callStack[i].f = nullptr;
		}

		savefile->ReadInt( callStack[i].stackbase );
	}
	savefile->ReadInt( maxStackDepth );

	savefile->ReadInt( localstackUsed );
	if ( localstackUsed < 0 || localstackUsed > LOCALSTACK_SIZE ) {
		savefile->Error( "idInterpreter::Restore: bad locals stack" );
	}
	savefile->Read( &localstack, localstackUsed );

	savefile->ReadInt( localstackBase );
	savefile->ReadInt( maxLocalstackUsed );

	savefile->ReadInt( func_index );
	if ( func_index >= 0 ) {
		currentFunction = gameLocal.program.GetFunction( func_index );
	} else {
		currentFunction = nullptr;
	}
	savefile->ReadInt( instructionPointer );

	savefile->ReadInt( popParms );

	savefile->ReadString( funcname );
	if ( funcname.Length() ) {
		multiFrameEvent = idEventDef::FindEvent( funcname );
	}

	savefile->ReadObject( reinterpret_cast<idClass *&>( eventEntity ) );
	savefile->ReadObject( reinterpret_cast<idClass *&>( thread ) );

	savefile->ReadBool( doneProcessing );
	savefile->ReadBool( threadDying );
	savefile->ReadBool( terminateOnExit );
	savefile->ReadBool( debug );
}

/*
================
idInterpreter::Reset
================
*/
void idInterpreter::Reset() {
	callStackDepth = 0;
	localstackUsed = 0;
	localstackBase = 0;

	maxLocalstackUsed = 0;
	maxStackDepth = 0;

	popParms = 0;
	multiFrameEvent = nullptr;
	eventEntity = nullptr;

	currentFunction = nullptr;
	NextInstruction( 0 );

	threadDying = false;
	doneProcessing = true;
}

/*
================
idInterpreter::SetThread
================
*/
void idInterpreter::SetThread( idThread *pThread ) {
	thread = pThread;
}

/*
================
idInterpreter::CurrentLine
================
*/
int idInterpreter::CurrentLine() const {
	if ( instructionPointer < 0 ) {
		return 0;
	}
	return gameLocal.program.GetLineNumberForStatement( instructionPointer );
}

/*
================
idInterpreter::CurrentFile
================
*/
const char *idInterpreter::CurrentFile() const {
	if ( instructionPointer < 0 ) {
		return "";
	}
	return gameLocal.program.GetFilenameForStatement( instructionPointer );
}

/*
============
idInterpreter::StackTrace
============
*/
void idInterpreter::StackTrace() const {
	const function_t *f;
	int               i;
	int               top;

	if ( callStackDepth == 0 ) {
		gameLocal.Printf( "<NO STACK>\n" );
		return;
	}

	top = callStackDepth;
	if ( top >= MAX_STACK_DEPTH ) {
		top = MAX_STACK_DEPTH - 1;
	}

	if ( !currentFunction ) {
		gameLocal.Printf( "<NO FUNCTION>\n" );
	} else {
		gameLocal.Printf( "%12s : %s\n",
			gameLocal.program.GetFilename( currentFunction->filenum ),
			currentFunction->Name() );
	}

	for ( i = top; i >= 0; i-- ) {
		f = callStack[i].f;
		if ( !f ) {
			gameLocal.Printf( "<NO FUNCTION>\n" );
		} else {
			gameLocal.Printf( "%12s : %s\n",
				gameLocal.program.GetFilename( f->filenum ), f->Name() );
		}
	}
}

/*
============
idInterpreter::Error

Aborts the currently executing function
============
*/
void idInterpreter::Error( const char *fmt, ... ) const {
	va_list argptr;
	char    text[1024];

	va_start( argptr, fmt );
	idStr::vsnPrintf( text, sizeof( text ), fmt, argptr );
	va_end( argptr );

	StackTrace();

	if ( ( instructionPointer >= 0 )
		&& ( instructionPointer < gameLocal.program.NumStatements() ) ) {
		statement_t &line =
			gameLocal.program.GetStatement( instructionPointer );
		common->Error( "%s(%d): Thread '%s': %s\n",
			gameLocal.program.GetFilename( line.file ), line.linenumber,
			thread->GetThreadName(), text );
	} else {
		common->Error( "Thread '%s': %s\n", thread->GetThreadName(), text );
	}
}

/*
============
idInterpreter::Warning

Prints file and line number information with warning.
============
*/
void idInterpreter::Warning( const char *fmt, ... ) const {
	va_list argptr;
	char    text[1024];

	va_start( argptr, fmt );
	idStr::vsnPrintf( text, sizeof( text ), fmt, argptr );
	va_end( argptr );

	if ( ( instructionPointer >= 0 )
		&& ( instructionPointer < gameLocal.program.NumStatements() ) ) {
		statement_t &line =
			gameLocal.program.GetStatement( instructionPointer );
		common->Warning( "%s(%d): Thread '%s': %s",
			gameLocal.program.GetFilename( line.file ), line.linenumber,
			thread->GetThreadName(), text );
	} else {
		common->Warning( "Thread '%s' : %s", thread->GetThreadName(), text );
	}
}

/*
================
idInterpreter::DisplayInfo
================
*/
void idInterpreter::DisplayInfo() const {
	const function_t *f;
	int               i;

	gameLocal.Printf(
		" Stack depth: %d bytes, %d max\n", localstackUsed, maxLocalstackUsed );
	gameLocal.Printf(
		"  Call depth: %d, %d max\n", callStackDepth, maxStackDepth );
	gameLocal.Printf( "  Call Stack: " );

	if ( callStackDepth == 0 ) {
		gameLocal.Printf( "<NO STACK>\n" );
	} else {
		if ( !currentFunction ) {
			gameLocal.Printf( "<NO FUNCTION>\n" );
		} else {
			gameLocal.Printf( "%12s : %s\n",
				gameLocal.program.GetFilename( currentFunction->filenum ),
				currentFunction->Name() );
		}

		for ( i = callStackDepth; i > 0; i-- ) {
			gameLocal.Printf( "              " );
			f = callStack[i].f;
			if ( !f ) {
				gameLocal.Printf( "<NO FUNCTION>\n" );
			} else {
				gameLocal.Printf( "%12s : %s\n",
					gameLocal.program.GetFilename( f->filenum ), f->Name() );
			}
		}
	}
}

/*
====================
idInterpreter::ThreadCall

Copys the args from the calling thread's stack
====================
*/
void idInterpreter::ThreadCall(
	idInterpreter *source, const function_t *func, int args ) {
	Reset();

	memcpy(
		localstack, &source->localstack[source->localstackUsed - args], args );

	localstackUsed = args;
	localstackBase = 0;

	maxLocalstackUsed = localstackUsed;
	EnterFunction( func, false );

	thread->SetThreadName( currentFunction->Name() );
}

/*
================
idInterpreter::EnterObjectFunction

Calls a function on a script object.

NOTE: If this is called from within a event called by this interpreter, the
function arguments will be invalid after calling this function.
================
*/
void idInterpreter::EnterObjectFunction(
	idEntity *self, const function_t *func, bool clearStack ) {
	if ( clearStack ) {
		Reset();
	}
	if ( popParms ) {
		PopParms( popParms );
		popParms = 0;
	}
	Push( self->entityNumber + 1 );
	EnterFunction( func, false );
}

/*
====================
idInterpreter::EnterFunction

Returns the new program statement counter

NOTE: If this is called from within a event called by this interpreter, the
function arguments will be invalid after calling this function.
====================
*/
void idInterpreter::EnterFunction( const function_t *func, bool clearStack ) {
	int        c;
	prstack_t *stack;

	if ( clearStack ) {
		Reset();
	}
	if ( popParms ) {
		PopParms( popParms );
		popParms = 0;
	}

	if ( callStackDepth >= MAX_STACK_DEPTH ) {
		Error( "call stack overflow" );
	}

	stack = &callStack[callStackDepth];

	// point to the next instruction to execute
	stack->s = instructionPointer + 1;
	stack->f = currentFunction;
	stack->stackbase = localstackBase;

	callStackDepth++;
	if ( callStackDepth > maxStackDepth ) {
		maxStackDepth = callStackDepth;
	}

	if ( !func ) {
		Error( "NULL function" );
	}

	if ( debug ) {
		if ( currentFunction ) {
			gameLocal.Printf( "%d: call '%s' from '%s'(line %d)%s\n",
				gameLocal.time, func->Name(), currentFunction->Name(),
				gameLocal.program.GetStatement( instructionPointer ).linenumber,
				clearStack ? " clear stack" : "" );
		} else {
			gameLocal.Printf( "%d: call '%s'%s\n", gameLocal.time, func->Name(),
				clearStack ? " clear stack" : "" );
		}
	}

	currentFunction = func;
	assert( !func->eventdef );
	NextInstruction( func->firstStatement );

	// allocate space on the stack for locals
	// parms are already on stack
	c = func->locals - func->parmTotal;
	assert( c >= 0 );

	if ( localstackUsed + c > LOCALSTACK_SIZE ) {
		Error( "EnterFuncton: locals stack overflow\n" );
	}

	// initialize local stack variables to zero
	memset( &localstack[localstackUsed], 0, c );

	localstackUsed += c;
	localstackBase = localstackUsed - func->locals;

	if ( localstackUsed > maxLocalstackUsed ) {
		maxLocalstackUsed = localstackUsed;
	}
}

/*
====================
idInterpreter::LeaveFunction
====================
*/
void idInterpreter::LeaveFunction( idVarDef *returnDef ) {
	prstack_t *stack;

	if ( callStackDepth <= 0 ) {
		Error( "prog stack underflow" );
	}

	// return value
	if ( returnDef ) {
		switch ( returnDef->Type() ) {
			case ev_string:
				gameLocal.program.ReturnString( GetString( returnDef ) );
				break;

			case ev_vector:
				gameLocal.program.ReturnVector( Get<idVec3>( returnDef ) );
				break;

			default: gameLocal.program.ReturnInteger( Get<int>( returnDef ) );
		}
	}

	// remove locals from the stack
	PopParms( currentFunction->locals );
	assert( localstackUsed == localstackBase );

	if ( debug ) {
		statement_t &line =
			gameLocal.program.GetStatement( instructionPointer );
		gameLocal.Printf( "%d: %s(%d): exit %s", gameLocal.time,
			gameLocal.program.GetFilename( line.file ), line.linenumber,
			currentFunction->Name() );
		if ( callStackDepth > 1 ) {
			gameLocal.Printf( " return to %s(line %d)\n",
				callStack[callStackDepth - 1].f->Name(),
				gameLocal.program
					.GetStatement( callStack[callStackDepth - 1].s )
					.linenumber );
		} else {
			gameLocal.Printf( " done\n" );
		}
	}

	// up stack
	callStackDepth--;
	stack = &callStack[callStackDepth];
	currentFunction = stack->f;
	localstackBase = stack->stackbase;
	NextInstruction( stack->s );

	if ( !callStackDepth ) {
		// all done
		doneProcessing = true;
		threadDying = true;
		currentFunction = nullptr;
	}
}

/*
================
idInterpreter::FloatToString
================
*/
idStr idInterpreter::FloatToString( float value ) {
	// long enough for all digits of the largest float
	char      text[64];
	const int integer = idProgram::FloatToInt( value );

	if ( value == (float)integer ) {
		idStr::snPrintf( text, sizeof( text ), "%d", integer );
	} else {
		idStr::snPrintf( text, sizeof( text ), "%f", value );
	}
	return text;
}

/*
================
idInterpreter::ReturnNothing

A safe value for an event that nobody handles
================
*/
void idInterpreter::ReturnNothing( const idEventDef *evdef ) {
	switch ( evdef->GetReturnType() ) {
		case D_EVENT_INTEGER: gameLocal.program.ReturnInteger( 0 ); break;

		case D_EVENT_FLOAT: gameLocal.program.ReturnFloat( 0 ); break;

		case D_EVENT_VECTOR: gameLocal.program.ReturnVector( vec3_zero ); break;

		case D_EVENT_STRING: gameLocal.program.ReturnString( "" ); break;

		case D_EVENT_ENTITY:
		case D_EVENT_ENTITY_NULL:
			gameLocal.program.ReturnEntity( nullptr );
			break;

		default: break;
	}
}

/*
================
idInterpreter::GetEventArgs

The arguments on the stack as the handler of an event takes them, without
the first bytes. Returns false if there is no entity where one must be, and
the thread ends
================
*/
bool idInterpreter::GetEventArgs( const function_t *func, int argsize, int skip,
	intptr_t data[D_EVENT_MAXARGS] ) {
	const idEventDef *evdef = func->eventdef;
	const char       *format = evdef->GetArgFormat();
	const byte       *arg = &localstack[localstackUsed - argsize + skip];

	for ( int i = 0; i < evdef->GetNumArgs(); i++ ) {
		switch ( format[i] ) {
			// scripts have no integers
			case D_EVENT_INTEGER:
				data[i] = idProgram::FloatToInt( ReadValue<float>( arg ) );
				break;

			case D_EVENT_FLOAT: data[i] = ReadValue<int>( arg ); break;

			case D_EVENT_VECTOR:
			case D_EVENT_STRING:
				data[i] = reinterpret_cast<intptr_t>( arg );
				break;

			case D_EVENT_ENTITY:
			case D_EVENT_ENTITY_NULL:
				data[i] = reinterpret_cast<intptr_t>(
					GetEntity( ReadValue<int>( arg ) ) );

				if ( !data[i] && format[i] == D_EVENT_ENTITY ) {
					Warning(
						"Entity not found for event '%s'. Terminating thread.",
						evdef->GetName() );
					threadDying = true;
					PopParms( argsize );
					return false;
				}
				break;

			default:
				Error( "trace type not supported from script for '%s' event.",
					evdef->GetName() );
				break;
		}

		arg += func->parmSize[i];
	}

	return true;
}

/*
================
idInterpreter::CallEvent
================
*/
void idInterpreter::CallEvent( const function_t *func, int argsize ) {
	intptr_t data[D_EVENT_MAXARGS];

	if ( !func ) {
		Error( "NULL function" );
	}

	assert( func->eventdef );
	const idEventDef *evdef = func->eventdef;

	eventEntity =
		GetEntity( ReadValue<int>( &localstack[localstackUsed - argsize] ) );

	if ( !eventEntity || !eventEntity->RespondsTo( *evdef ) ) {
		if ( eventEntity && developer.GetBool() ) {
			// give a warning in developer mode
			Warning( "Function '%s' not supported on entity '%s'",
				evdef->GetName(), eventEntity->name.c_str() );
		}

		// always return a safe value when an object doesn't exist
		ReturnNothing( evdef );
		PopParms( argsize );
		eventEntity = nullptr;
		return;
	}

	if ( !GetEventArgs( func, argsize, type_object.Size(), data ) ) {
		return;
	}

	popParms = argsize;
	eventEntity->ProcessEventArgPtr( evdef, data );

	if ( !multiFrameEvent ) {
		if ( popParms ) {
			PopParms( popParms );
		}
		eventEntity = nullptr;
	} else {
		doneProcessing = true;
	}
	popParms = 0;
}

/*
================
idInterpreter::BeginMultiFrameEvent
================
*/
bool idInterpreter::BeginMultiFrameEvent(
	idEntity *ent, const idEventDef *event ) {
	if ( eventEntity != ent ) {
		Error( "idInterpreter::BeginMultiFrameEvent called with wrong entity" );
	}
	if ( multiFrameEvent ) {
		if ( multiFrameEvent != event ) {
			Error(
				"idInterpreter::BeginMultiFrameEvent called with wrong event" );
		}
		return false;
	}

	multiFrameEvent = event;
	return true;
}

/*
================
idInterpreter::EndMultiFrameEvent
================
*/
void idInterpreter::EndMultiFrameEvent(
	idEntity *ent, const idEventDef *event ) {
	if ( multiFrameEvent != event ) {
		Error( "idInterpreter::EndMultiFrameEvent called with wrong event" );
	}

	multiFrameEvent = nullptr;
}

/*
================
idInterpreter::MultiFrameEventInProgress
================
*/
bool idInterpreter::MultiFrameEventInProgress() const {
	return multiFrameEvent != nullptr;
}

/*
================
idInterpreter::CallSysEvent
================
*/
void idInterpreter::CallSysEvent( const function_t *func, int argsize ) {
	intptr_t data[D_EVENT_MAXARGS];

	if ( !func ) {
		Error( "NULL function" );
	}

	assert( func->eventdef );
	const idEventDef *evdef = func->eventdef;

	if ( !GetEventArgs( func, argsize, 0, data ) ) {
		return;
	}

	popParms = argsize;
	thread->ProcessEventArgPtr( evdef, data );
	if ( popParms ) {
		PopParms( popParms );
	}
	popParms = 0;
}

/*
====================
idInterpreter::Divide
====================
*/
float idInterpreter::Divide( float a, float b ) const {
	if ( b == 0.0f ) {
		Warning( "Divide by zero" );
		return idMath::INFINITY;
	}
	return a / b;
}

/*
====================
idInterpreter::Modulo

The remainder of the whole parts, or another value if that of b is zero
====================
*/
float idInterpreter::Modulo( float a, float b, float byZero ) const {
	if ( idProgram::FloatToInt( b ) == 0 ) {
		Warning( "Divide by zero" );
		return byZero;
	}
	return idProgram::Modulo( a, b );
}

/*
====================
idInterpreter::CastObject

The number of the entity if its script object is of that type, else none
====================
*/
int idInterpreter::CastObject( int entnum, const idTypeDef *type ) const {
	const idScriptObject *obj = GetScriptObject( entnum );

	return obj && obj->GetTypeDef()->Inherits( type ) ? entnum : 0;
}

/*
====================
idInterpreter::Execute
====================
*/
bool idInterpreter::Execute() {
	statement_t      *st;
	int               runaway;
	idThread         *newThread;
	idScriptObject   *obj;
	const function_t *func;
	byte             *field;
	float             a;

	if ( threadDying || !currentFunction ) {
		return true;
	}

	if ( multiFrameEvent ) {
		// move to previous instruction and call it again
		instructionPointer--;
	}

	runaway = 5000000;

	doneProcessing = false;
	while ( !doneProcessing && !threadDying ) {
		instructionPointer++;

		if ( !--runaway ) {
			Error( "runaway loop error" );
		}

		// next statement
		st = &gameLocal.program.GetStatement( instructionPointer );

		switch ( st->op ) {
			case OP_RETURN: LeaveFunction( st->a ); break;

			case OP_THREAD:
				newThread = new idThread(
					this, st->a->value.functionPtr, st->b->value.argSize );
				newThread->Start();

				// return the thread number to the script
				gameLocal.program.ReturnFloat( newThread->GetThreadNum() );
				PopParms( st->b->value.argSize );
				break;

			case OP_OBJTHREAD:
				obj = GetScriptObject( Get<int>( st->a ) );
				if ( obj ) {
					func = obj->GetTypeDef()->GetFunction(
						st->b->value.virtualFunction );
					assert( st->c->value.argSize == func->parmTotal );
					newThread = new idThread( this,
						GetEntity( Get<int>( st->a ) ), func, func->parmTotal );
					newThread->Start();

					// return the thread number to the script
					gameLocal.program.ReturnFloat( newThread->GetThreadNum() );
				} else {
					// return a null thread to the script
					gameLocal.program.ReturnFloat( 0.0f );
				}
				PopParms( st->c->value.argSize );
				break;

			case OP_CALL:
				EnterFunction( st->a->value.functionPtr, false );
				break;

			case OP_EVENTCALL:
				CallEvent( st->a->value.functionPtr, st->b->value.argSize );
				break;

			case OP_OBJECTCALL:
				obj = GetScriptObject( Get<int>( st->a ) );
				if ( obj ) {
					func = obj->GetTypeDef()->GetFunction(
						st->b->value.virtualFunction );
					EnterFunction( func, false );
				} else {
					// return a 'safe' value
					gameLocal.program.ReturnVector( vec3_zero );
					gameLocal.program.ReturnString( "" );
					PopParms( st->c->value.argSize );
				}
				break;

			case OP_SYSCALL:
				CallSysEvent( st->a->value.functionPtr, st->b->value.argSize );
				break;

			// a float or a boolean, zero is the same in both. -0 is true
			case OP_IFNOT:
				if ( Get<int>( st->a ) == 0 ) {
					NextInstruction(
						instructionPointer + st->b->value.jumpOffset );
				}
				break;

			case OP_IF:
				if ( Get<int>( st->a ) != 0 ) {
					NextInstruction(
						instructionPointer + st->b->value.jumpOffset );
				}
				break;

			case OP_GOTO:
				NextInstruction( instructionPointer + st->a->value.jumpOffset );
				break;

			//
			// arithmetic
			//
			case OP_ADD_F:
				Set( st->c, Get<float>( st->a ) + Get<float>( st->b ) );
				break;

			case OP_ADD_V:
				Set( st->c, Get<idVec3>( st->a ) + Get<idVec3>( st->b ) );
				break;

			case OP_ADD_S:
				SetString( st->c, GetString( st->a ) );
				AppendString( st->c, GetString( st->b ) );
				break;

			case OP_ADD_FS:
				SetString( st->c, FloatToString( Get<float>( st->a ) ) );
				AppendString( st->c, GetString( st->b ) );
				break;

			case OP_ADD_SF:
				SetString( st->c, GetString( st->a ) );
				AppendString( st->c, FloatToString( Get<float>( st->b ) ) );
				break;

			case OP_ADD_VS:
				SetString( st->c, Get<idVec3>( st->a ).ToString() );
				AppendString( st->c, GetString( st->b ) );
				break;

			case OP_ADD_SV:
				SetString( st->c, GetString( st->a ) );
				AppendString( st->c, Get<idVec3>( st->b ).ToString() );
				break;

			case OP_SUB_F:
				Set( st->c, Get<float>( st->a ) - Get<float>( st->b ) );
				break;

			case OP_SUB_V:
				Set( st->c, Get<idVec3>( st->a ) - Get<idVec3>( st->b ) );
				break;

			case OP_MUL_F:
				Set( st->c, Get<float>( st->a ) * Get<float>( st->b ) );
				break;

			case OP_MUL_V:
				Set<float>(
					st->c, Get<idVec3>( st->a ) * Get<idVec3>( st->b ) );
				break;

			case OP_MUL_FV:
				Set<idVec3>(
					st->c, Get<float>( st->a ) * Get<idVec3>( st->b ) );
				break;

			case OP_MUL_VF:
				Set( st->c, Get<idVec3>( st->a ) * Get<float>( st->b ) );
				break;

			case OP_DIV_F:
				Set(
					st->c, Divide( Get<float>( st->a ), Get<float>( st->b ) ) );
				break;

			case OP_MOD_F:
				a = Get<float>( st->a );
				Set( st->c, Modulo( a, Get<float>( st->b ), a ) );
				break;

			case OP_BITAND:
				Set<float>( st->c,
					idProgram::FloatToInt( Get<float>( st->a ) )
						& idProgram::FloatToInt( Get<float>( st->b ) ) );
				break;

			case OP_BITOR:
				Set<float>( st->c,
					idProgram::FloatToInt( Get<float>( st->a ) )
						| idProgram::FloatToInt( Get<float>( st->b ) ) );
				break;

			case OP_COMP_F:
				Set<float>(
					st->c, ~idProgram::FloatToInt( Get<float>( st->a ) ) );
				break;

			case OP_INT_F:
				Set<float>(
					st->c, idProgram::FloatToInt( Get<float>( st->a ) ) );
				break;

			case OP_NEG_F: Set( st->c, -Get<float>( st->a ) ); break;

			case OP_NEG_V: Set( st->c, -Get<idVec3>( st->a ) ); break;

			//
			// comparison and logic, the result is a float
			//
			case OP_GE:
				Set<float>( st->c, Get<float>( st->a ) >= Get<float>( st->b ) );
				break;

			case OP_LE:
				Set<float>( st->c, Get<float>( st->a ) <= Get<float>( st->b ) );
				break;

			case OP_GT:
				Set<float>( st->c, Get<float>( st->a ) > Get<float>( st->b ) );
				break;

			case OP_LT:
				Set<float>( st->c, Get<float>( st->a ) < Get<float>( st->b ) );
				break;

			case OP_EQ_F:
				Set<float>( st->c, Get<float>( st->a ) == Get<float>( st->b ) );
				break;

			case OP_EQ_V:
				Set<float>(
					st->c, Get<idVec3>( st->a ) == Get<idVec3>( st->b ) );
				break;

			case OP_EQ_S:
				Set<float>( st->c,
					idStr::Cmp( GetString( st->a ), GetString( st->b ) ) == 0 );
				break;

			case OP_EQ_E:
			case OP_EQ_EO:
			case OP_EQ_OE:
			case OP_EQ_OO:
				Set<float>( st->c, Get<int>( st->a ) == Get<int>( st->b ) );
				break;

			case OP_NE_F:
				Set<float>( st->c, Get<float>( st->a ) != Get<float>( st->b ) );
				break;

			case OP_NE_V:
				Set<float>(
					st->c, Get<idVec3>( st->a ) != Get<idVec3>( st->b ) );
				break;

			case OP_NE_S:
				Set<float>( st->c,
					idStr::Cmp( GetString( st->a ), GetString( st->b ) ) != 0 );
				break;

			case OP_NE_E:
			case OP_NE_EO:
			case OP_NE_OE:
			case OP_NE_OO:
				Set<float>( st->c, Get<int>( st->a ) != Get<int>( st->b ) );
				break;

			case OP_AND:
				Set<float>( st->c,
					( Get<float>( st->a ) != 0.0f )
						&& ( Get<float>( st->b ) != 0.0f ) );
				break;

			case OP_AND_BOOLF:
				Set<float>( st->c,
					( Get<int>( st->a ) != 0 )
						&& ( Get<float>( st->b ) != 0.0f ) );
				break;

			case OP_AND_FBOOL:
				Set<float>( st->c,
					( Get<float>( st->a ) != 0.0f )
						&& ( Get<int>( st->b ) != 0 ) );
				break;

			case OP_AND_BOOLBOOL:
				Set<float>( st->c,
					( Get<int>( st->a ) != 0 ) && ( Get<int>( st->b ) != 0 ) );
				break;

			case OP_OR:
				Set<float>( st->c,
					( Get<float>( st->a ) != 0.0f )
						|| ( Get<float>( st->b ) != 0.0f ) );
				break;

			case OP_OR_BOOLF:
				Set<float>( st->c,
					( Get<int>( st->a ) != 0 )
						|| ( Get<float>( st->b ) != 0.0f ) );
				break;

			case OP_OR_FBOOL:
				Set<float>( st->c,
					( Get<float>( st->a ) != 0.0f )
						|| ( Get<int>( st->b ) != 0 ) );
				break;

			case OP_OR_BOOLBOOL:
				Set<float>( st->c,
					( Get<int>( st->a ) != 0 ) || ( Get<int>( st->b ) != 0 ) );
				break;

			case OP_NOT_BOOL:
				Set<float>( st->c, Get<int>( st->a ) == 0 );
				break;

			case OP_NOT_F:
				Set<float>( st->c, Get<float>( st->a ) == 0.0f );
				break;

			case OP_NOT_V:
				Set<float>( st->c, Get<idVec3>( st->a ) == vec3_zero );
				break;

			case OP_NOT_S:
				Set<float>( st->c, GetString( st->a )[0] == '\0' );
				break;

			case OP_NOT_ENT:
				Set<float>( st->c, GetEntity( Get<int>( st->a ) ) == nullptr );
				break;

			//
			// assignments with an operator, b is changed
			//
			case OP_UADD_F:
				Set( st->b, Get<float>( st->b ) + Get<float>( st->a ) );
				break;

			case OP_UADD_V:
				Set( st->b, Get<idVec3>( st->b ) + Get<idVec3>( st->a ) );
				break;

			case OP_USUB_F:
				Set( st->b, Get<float>( st->b ) - Get<float>( st->a ) );
				break;

			case OP_USUB_V:
				Set( st->b, Get<idVec3>( st->b ) - Get<idVec3>( st->a ) );
				break;

			case OP_UMUL_F:
				Set( st->b, Get<float>( st->b ) * Get<float>( st->a ) );
				break;

			case OP_UMUL_V:
				Set( st->b, Get<idVec3>( st->b ) * Get<float>( st->a ) );
				break;

			case OP_UDIV_F:
				Set(
					st->b, Divide( Get<float>( st->b ), Get<float>( st->a ) ) );
				break;

			case OP_UDIV_V:
				a = Get<float>( st->a );
				if ( a == 0.0f ) {
					Warning( "Divide by zero" );
					Set( st->b,
						idVec3( idMath::INFINITY, idMath::INFINITY,
							idMath::INFINITY ) );
				} else {
					Set( st->b, Get<idVec3>( st->b ) / a );
				}
				break;

			case OP_UMOD_F:
				// unlike a % 0, this gives the divisor
				a = Get<float>( st->a );
				Set( st->b, Modulo( Get<float>( st->b ), a, a ) );
				break;

			case OP_UOR_F:
				Set<float>( st->b,
					idProgram::FloatToInt( Get<float>( st->b ) )
						| idProgram::FloatToInt( Get<float>( st->a ) ) );
				break;

			case OP_UAND_F:
				Set<float>( st->b,
					idProgram::FloatToInt( Get<float>( st->b ) )
						& idProgram::FloatToInt( Get<float>( st->a ) ) );
				break;

			case OP_UINC_F: Set( st->a, Get<float>( st->a ) + 1.0f ); break;

			case OP_UDEC_F: Set( st->a, Get<float>( st->a ) - 1.0f ); break;

			case OP_UINCP_F:
				field = GetField( st->a, st->b );
				if ( field ) {
					WriteValue( field, ReadValue<float>( field ) + 1.0f );
				}
				break;

			case OP_UDECP_F:
				field = GetField( st->a, st->b );
				if ( field ) {
					WriteValue( field, ReadValue<float>( field ) - 1.0f );
				}
				break;

			//
			// assignments, from a to b
			//
			case OP_STORE_F: Set( st->b, Get<float>( st->a ) ); break;

			case OP_STORE_ENT:
			case OP_STORE_OBJ:
			case OP_STORE_ENTOBJ:
			case OP_STORE_BOOL: Set( st->b, Get<int>( st->a ) ); break;

			case OP_STORE_OBJENT:
				Set( st->b, CastObject( Get<int>( st->a ), st->b->TypeDef() ) );
				break;

			case OP_STORE_S: SetString( st->b, GetString( st->a ) ); break;

			case OP_STORE_V: Set( st->b, Get<idVec3>( st->a ) ); break;

			case OP_STORE_FTOS:
				SetString( st->b, FloatToString( Get<float>( st->a ) ) );
				break;

			case OP_STORE_BTOS:
				SetString( st->b, Get<int>( st->a ) ? "true" : "false" );
				break;

			case OP_STORE_VTOS:
				SetString( st->b, Get<idVec3>( st->a ).ToString() );
				break;

			case OP_STORE_FTOBOOL:
				Set<int>( st->b, Get<float>( st->a ) != 0.0f );
				break;

			case OP_STORE_BOOLTOF:
				Set<float>( st->b, Get<int>( st->a ) );
				break;

			//
			// assignments to a variable of a script object. Its address is in
			// b, null if there is no object
			//
			case OP_ADDRESS: Set( st->c, GetField( st->a, st->b ) ); break;

			case OP_STOREP_F:
				field = Get<byte *>( st->b );
				if ( field ) {
					WriteValue( field, Get<float>( st->a ) );
				}
				break;

			case OP_STOREP_ENT:
			case OP_STOREP_OBJ:
			case OP_STOREP_FLD:
			case OP_STOREP_BOOL:
				field = Get<byte *>( st->b );
				if ( field ) {
					WriteValue( field, Get<int>( st->a ) );
				}
				break;

			case OP_STOREP_OBJENT:
				field = Get<byte *>( st->b );
				if ( field ) {
					// b is a temporary that gets its type reassigned, so the
					// real type is in c
					WriteValue( field,
						CastObject( Get<int>( st->a ), st->c->TypeDef() ) );
				}
				break;

			case OP_STOREP_S:
				field = Get<byte *>( st->b );
				if ( field ) {
					idStr::Copynz( reinterpret_cast<char *>( field ),
						GetString( st->a ), MAX_STRING_LEN );
				}
				break;

			case OP_STOREP_V:
				field = Get<byte *>( st->b );
				if ( field ) {
					WriteValue( field, Get<idVec3>( st->a ) );
				}
				break;

			case OP_STOREP_FTOS:
				field = Get<byte *>( st->b );
				if ( field ) {
					idStr::Copynz( reinterpret_cast<char *>( field ),
						FloatToString( Get<float>( st->a ) ), MAX_STRING_LEN );
				}
				break;

			case OP_STOREP_BTOS:
				field = Get<byte *>( st->b );
				if ( field ) {
					idStr::Copynz( reinterpret_cast<char *>( field ),
						Get<int>( st->a ) ? "true" : "false", MAX_STRING_LEN );
				}
				break;

			case OP_STOREP_VTOS:
				field = Get<byte *>( st->b );
				if ( field ) {
					idStr::Copynz( reinterpret_cast<char *>( field ),
						Get<idVec3>( st->a ).ToString(), MAX_STRING_LEN );
				}
				break;

			case OP_STOREP_FTOBOOL:
				field = Get<byte *>( st->b );
				if ( field ) {
					WriteValue<int>( field, Get<float>( st->a ) != 0.0f );
				}
				break;

			case OP_STOREP_BOOLTOF:
				field = Get<byte *>( st->b );
				if ( field ) {
					WriteValue<float>( field, Get<int>( st->a ) );
				}
				break;

			//
			// variables of script objects, zero if there is no object
			//
			case OP_INDIRECT_F:
				Set( st->c, GetField<float>( st->a, st->b ) );
				break;

			case OP_INDIRECT_ENT:
			case OP_INDIRECT_OBJ:
			case OP_INDIRECT_BOOL:
				Set( st->c, GetField<int>( st->a, st->b ) );
				break;

			case OP_INDIRECT_S:
				field = GetField( st->a, st->b );
				SetString( st->c,
					field ? reinterpret_cast<const char *>( field ) : "" );
				break;

			case OP_INDIRECT_V:
				field = GetField( st->a, st->b );
				Set( st->c, field ? ReadValue<idVec3>( field ) : vec3_zero );
				break;

			//
			// arguments of the next call
			//
			case OP_PUSH_F:
			case OP_PUSH_ENT:
			case OP_PUSH_OBJ:
			case OP_PUSH_OBJENT: Push( Get<int>( st->a ) ); break;

			case OP_PUSH_FTOS:
				PushString( FloatToString( Get<float>( st->a ) ) );
				break;

			case OP_PUSH_BTOF:
				Push( std::bit_cast<int>( (float)Get<int>( st->a ) ) );
				break;

			case OP_PUSH_FTOB: Push( Get<float>( st->a ) != 0.0f ); break;

			case OP_PUSH_VTOS:
				PushString( Get<idVec3>( st->a ).ToString() );
				break;

			case OP_PUSH_BTOS:
				PushString( Get<int>( st->a ) ? "true" : "false" );
				break;

			case OP_PUSH_S: PushString( GetString( st->a ) ); break;

			case OP_PUSH_V: PushVector( Get<idVec3>( st->a ) ); break;

			case OP_BREAK:
			case OP_CONTINUE:
			default: Error( "Bad opcode %i", st->op ); break;
		}
	}

	return threadDying;
}
