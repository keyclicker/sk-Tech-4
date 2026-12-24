// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstdio>
#include <string>

/*
==============================================================================

    What a program for the command line wants of the system, beside what the
    engine wants

==============================================================================
*/

// Set the process up. Call it first of all
void Sys_InitTool();

// The stream for the results. From now on everything else that is printed goes
// to stderr, whoever prints it
FILE *Sys_TakeStdout();

// is there a person at the other end?
bool Sys_IsTerminal( FILE *file );

// What a crash writes to the file before the process ends with this code. The
// text has to stay
void Sys_SetCrashAnswer( FILE *file, const std::string &text, int exitCode );

// End here and now, with everything written (decision 40)
[[noreturn]] void Sys_ExitTool( int exitCode );

// the folder where a user keeps the configuration of programs, may be empty
std::string Sys_ConfigFolder();
