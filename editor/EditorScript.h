// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "EditorStart.h"

// The modes without a window, see main.cpp. They return an exit code
int Editor_RunScript( const editorStart_t &start, const char *path );
int Editor_Measure( const editorStart_t &start );
