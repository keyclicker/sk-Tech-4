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

#pragma once

/*
==============================================================================

    Numerical solvers for ordinary differential equations.

    Moves a state, which is an array of floats, from t0 to t1 with the
    function that tells its derivatives. The rigid body physics uses it.

==============================================================================
*/

//===============================================================
//
//	idODE
//
//===============================================================

using deriveFunction_t = void ( * )( const float t, const void *userData,
	const float *state, float *derivatives );

class idODE {
public:
	virtual ~idODE() = default;

	virtual float Evaluate(
		const float *state, float *newState, float t0, float t1 ) = 0;

protected:
	int              dimension; // dimension in floats allocated for
	deriveFunction_t derive;    // derive function
	const void      *userData;  // client data
};

//===============================================================
//
//	idODE_Euler - one step with the derivatives at t0
//
//===============================================================

class idODE_Euler : public idODE {
public:
	idODE_Euler( const int dim, const deriveFunction_t dr, const void *ud );
	~idODE_Euler() override;

	float Evaluate(
		const float *state, float *newState, float t0, float t1 ) override;

protected:
	float *derivatives; // space to store derivatives
};

//===============================================================
//
//	idODE_Midpoint - one step with the derivatives in the middle
//
//===============================================================

class idODE_Midpoint : public idODE {
public:
	idODE_Midpoint( const int dim, const deriveFunction_t dr, const void *ud );
	~idODE_Midpoint() override;

	float Evaluate(
		const float *state, float *newState, float t0, float t1 ) override;

protected:
	float *tmpState;
	float *derivatives; // space to store derivatives
};

//===============================================================
//
//	idODE_RK4 - fourth order Runge-Kutta
//
//===============================================================

class idODE_RK4 : public idODE {
public:
	idODE_RK4( const int dim, const deriveFunction_t dr, const void *ud );
	~idODE_RK4() override;

	float Evaluate(
		const float *state, float *newState, float t0, float t1 ) override;

protected:
	float *tmpState;
	float *d1; // derivatives
	float *d2;
	float *d3;
	float *d4;
};

//===============================================================
//
//	idODE_RK4Adaptive - fourth order Runge-Kutta with a step size that
//	adapts to the error. It may stop before t1.
//
//===============================================================

class idODE_RK4Adaptive : public idODE {
public:
	idODE_RK4Adaptive(
		const int dim, const deriveFunction_t dr, const void *ud );
	~idODE_RK4Adaptive() override;

	float Evaluate(
		const float *state, float *newState, float t0, float t1 ) override;
	void SetMaxError( const float err );

protected:
	float  maxError; // maximum allowed error
	float *tmpState;
	float *d1;       // derivatives
	float *midState; // after the first half step
	float *d1half;
	float *d2;
	float *d3;
	float *d4;
};
