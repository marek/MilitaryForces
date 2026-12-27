/*
===========================================================================
Copyright (C) 2026 Marek Kudlacz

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

#pragma once

#include "tr_common.h"

// Sun and sky light of a map. Colours are the light on a surface that faces it, 1 = full texture brightness
struct MapLight
{
	bool	given = false;		// the map defines a sun and a sky
	vec3_t	sunDirection = {};	// direction to the sun
	vec3_t	sun = {};
	vec3_t	sky = {};			// light from above
	vec3_t	ground = {};		// light that bounces up from the ground
	bool	seen = false;		// the sun is visible in the sky
	vec3_t	seenDirection = {};	// direction in which the sun is drawn, can be lower than sunDirection

	// returns false if the key is not about light
	bool	readKey( const char *key, const char *value );
	void	skyAt( const vec3_t normal, vec3_t out ) const;
	// light on a surface with this normal, without shadows
	void	at( const vec3_t normal, vec3_t out ) const;
	// a copy of the same brightness with weaker colours, for models
	MapLight forPaint() const;
};
