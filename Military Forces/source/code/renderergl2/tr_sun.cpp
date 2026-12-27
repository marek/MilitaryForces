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

#include "tr_sun.h"

#include <algorithm>
#include <utility>

namespace
{
	constexpr float pictureSize = 0.1f;			// half the size of the picture / its distance (11 degrees across)
	constexpr float middleSize = 0.19f;			// size of the bright middle, as a fraction of the picture
	constexpr float colourKept = 0.5f;			// how much of the sunlight's colour the picture takes, 0 = white
	constexpr float fullFrom = 0.4f;			// visible fraction of the middle from which the sun has its full brightness
	constexpr float fadeSeconds = 0.25f;
	constexpr float farthest = 1.0f, nearest = 0.0f;
}

VisibleSun visibleSun;

void VisibleSun::createQueries()
{
	qglGenQueries( NUM_QUERIES, queries );
	asked = false;
	askedFrame = -1;
	unhidden = brightness = 1.0f;
	fadeTime = 0;
}

void VisibleSun::deleteQueries()
{
	qglDeleteQueries( NUM_QUERIES, queries );
	asked = false;
}

bool VisibleSun::inThisView() const
{
	return r_visibleSun->asInt() && tr.mapLight.seen && backEnd.skyRenderedThisView
		&& DotProduct( tr.mapLight.seenDirection, backEnd.viewParms.or.axis[0] ) > 0.0f;
}

// the result is a view or two old, because this never waits for the graphics card
void VisibleSun::readMeasure()
{
	if ( !asked )
		return;
	GLint ready = 0;
	qglGetQueryObjectiv( queries[WHOLE], GL_QUERY_RESULT_AVAILABLE, &ready );
	if ( !ready )
		return;
	GLuint free = 0, whole = 0;
	qglGetQueryObjectuiv( queries[UNHIDDEN], GL_QUERY_RESULT, &free );
	qglGetQueryObjectuiv( queries[WHOLE], GL_QUERY_RESULT, &whole );
	asked = false;
	if ( whole )		// 0 = off screen, keep the last result
		unhidden = std::min( 1.0f, static_cast<float>( free ) / static_cast<float>( whole ) );
}

void VisibleSun::fade()
{
	const float wanted = std::min( 1.0f, unhidden / fullFrom );
	const float step = std::clamp( ( backEnd.refdef.time - fadeTime ) * 0.001f / fadeSeconds, 0.0f, 1.0f );
	fadeTime = backEnd.refdef.time;
	brightness = std::clamp( wanted, brightness - step, brightness + step );
}

void VisibleSun::draw()
{
	if ( !inThisView() )
		return;
	if ( glRefConfig.occlusionQuery ) {
		readMeasure();
		fade();
	}
	if ( brightness <= 0.0f )
		return;

	const float *light = tr.mapLight.sun;
	const float brightest = std::max( { light[0], light[1], light[2], 0.001f } );
	vec4_t colour = { 0, 0, 0, 1 };
	for ( int i = 0; i < 3; i++ )
		colour[i] = brightness * ( 1.0f + ( light[i] / brightest - 1.0f ) * colourKept );
	RB_DrawSun( tr.mapLight.seenDirection, pictureSize, tr.sunShader, colour, farthest );
}

void VisibleSun::measure()
{
	if ( !glRefConfig.occlusionQuery || asked || askedFrame == tr.frameCount || !inThisView() )
		return;
	// draws nothing, only counts visible pixels
	vec4_t black = { 0, 0, 0, 0 };
	for ( const auto [query, depth] : { std::pair{ UNHIDDEN, farthest }, std::pair{ WHOLE, nearest } } ) {
		qglBeginQuery( glRefConfig.occlusionQueryTarget, queries[query] );
		RB_DrawSun( tr.mapLight.seenDirection, pictureSize * middleSize, tr.sunShader, black, depth );
		qglEndQuery( glRefConfig.occlusionQueryTarget );
	}
	asked = true;
	askedFrame = tr.frameCount;
}
