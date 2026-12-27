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

#include "tr_maplight.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <numbers>

namespace
{
	void directionFrom( float azimuth, float elevation, vec3_t out )
	{
		azimuth *= std::numbers::pi_v<float> / 180.0f;
		elevation *= std::numbers::pi_v<float> / 180.0f;
		VectorSet( out, std::cos( azimuth ) * std::cos( elevation ), std::sin( azimuth ) * std::cos( elevation ), std::sin( elevation ) );
	}
}

bool MapLight::readKey( const char *key, const char *value )
{
	if ( !Q_stricmp( key, "_sunlight" ) ) {
		float azimuth, elevation;
		if ( sscanf( value, "%f %f %f %f %f", &sun[0], &sun[1], &sun[2], &azimuth, &elevation ) != 5 ) {
			ri.Printf( PRINT_WARNING, "WARNING: _sunlight needs red green blue azimuth elevation, not '%s'\n", value );
			return true;
		}
		directionFrom( azimuth, elevation, sunDirection );
		given = true;
		return true;
	}
	if ( !Q_stricmp( key, "_visiblesun" ) ) {
		float azimuth, elevation;
		seen = sscanf( value, "%f %f", &azimuth, &elevation ) == 2;
		if ( seen )
			directionFrom( azimuth, elevation, seenDirection );
		else
			ri.Printf( PRINT_WARNING, "WARNING: _visiblesun needs azimuth elevation, not '%s'\n", value );
		return true;
	}
	if ( !Q_stricmp( key, "_skylight" ) ) {
		sscanf( value, "%f %f %f", &sky[0], &sky[1], &sky[2] );
		return true;
	}
	if ( !Q_stricmp( key, "_groundlight" ) ) {
		sscanf( value, "%f %f %f", &ground[0], &ground[1], &ground[2] );
		return true;
	}
	return false;
}

void MapLight::skyAt( const vec3_t normal, vec3_t out ) const
{
	const float up = 0.5f + 0.5f * normal[2];
	for ( int i = 0; i < 3; i++ )
		out[i] = ground[i] + ( sky[i] - ground[i] ) * up;
}

void MapLight::at( const vec3_t normal, vec3_t out ) const
{
	const float facing = std::max( 0.0f, DotProduct( normal, sunDirection ) );
	skyAt( normal, out );
	VectorMA( out, facing, sun, out );
}

MapLight MapLight::forPaint() const
{
	constexpr float colourKept = 0.25f;		// fraction of the light's colour that is kept, so a low sun still looks warm
	constexpr vec3_t brightness = { 0.2126f, 0.7152f, 0.0722f };
	MapLight pale = *this;
	for ( float *light : { pale.sun, pale.sky, pale.ground } ) {
		const float bright = DotProduct( light, brightness );
		for ( int i = 0; i < 3; i++ )
			light[i] = bright + ( light[i] - bright ) * colourKept;
	}
	return pale;
}
