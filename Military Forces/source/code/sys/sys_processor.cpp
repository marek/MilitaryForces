/*
===========================================================================
This file is part of Military Forces.

Military Forces is free software; you can redistribute it
and/or modify it under the terms of the GNU General Public License as
published by the Free Software Foundation; either version 2 of the License,
or (at your option) any later version.

Military Forces is distributed in the hope that it will be
useful, but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with Military Forces; if not, write to the Free Software
Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA  02110-1301  USA
===========================================================================
*/

// no AVX2 in this file, it must run on old processors

#if defined(__x86_64__) && defined(__GNUC__)

#include <cstdio>
#include <cstdlib>

#ifdef _WIN32
#include <windows.h>
#endif

__attribute__((constructor(101))) static void Sys_CheckProcessor()
{
	__builtin_cpu_init();
	if( __builtin_cpu_supports( "avx2" ) && __builtin_cpu_supports( "fma" ) && __builtin_cpu_supports( "bmi2" ) )
		return;

	const char* const message = "This processor is too old for Military Forces. It needs one with AVX2: Intel from 2013 on, AMD from 2015 on.";
	fprintf( stderr, "%s\n", message );
#if defined(_WIN32) && !defined(DEDICATED)
	MessageBoxA( nullptr, message, "Military Forces", MB_OK | MB_ICONERROR );
#endif
	_Exit( 1 );
}

#endif
