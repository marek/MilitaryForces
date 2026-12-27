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

#include "tr_local.h"

class VisibleSun
{
public:
	void	createQueries();
	void	deleteQueries();
	// call before anything is drawn over the sky
	void	draw();
	// call after the whole view is drawn
	void	measure();

private:
	enum Query { UNHIDDEN, WHOLE, NUM_QUERIES };

	bool	inThisView() const;
	void	readMeasure();
	void	fade();

	GLuint	queries[NUM_QUERIES] = {};
	bool	asked = false;			// queries have been started and their results are not read yet
	int		askedFrame = -1;
	float	unhidden = 1.0f;		// fraction of the sun's middle that is not hidden
	float	brightness = 1.0f;		// 0 to 1, follows unhidden smoothly
	int		fadeTime = 0;
};

extern VisibleSun visibleSun;
