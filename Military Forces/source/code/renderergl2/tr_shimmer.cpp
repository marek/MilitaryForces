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

#include "tr_local.h"

// uses a free buffer when there is one
static bool CopyBehind( image_t *&colour, image_t *&depth )
{
	Framebuffer *from = glState.currentFBO;
	ivec4_t view;
	VectorSet4( view, backEnd.viewParms.viewportX, backEnd.viewParms.viewportY, backEnd.viewParms.viewportWidth, backEnd.viewParms.viewportHeight );

	colour = tr.renderImage;
	depth = tr.renderDepthImage;
	if ( from != tr.renderFbo )
		return false;

	if ( !from )
	{
		if ( !backEnd.behindCopied )
		{
			qglCopyTextureSubImage2DEXT( colour->texnum, GL_TEXTURE_2D, 0, view[0], view[1], view[0], view[1], view[2], view[3] );
			qglCopyTextureSubImage2DEXT( depth->texnum, GL_TEXTURE_2D, 0, view[0], view[1], view[0], view[1], view[2], view[3] );
		}
	}
	else
	{
		Framebuffer *to = tr.msaaResolveFbo ? tr.msaaResolveFbo : tr.behindFbo;
		if ( !to )
			return false;
		if ( to == tr.behindFbo )
		{
			colour = tr.behindImage;
			depth = tr.behindDepthImage;
		}
		if ( !backEnd.behindCopied )
		{
			from->fastBlit( view, to, view, GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT, GL_NEAREST );
			FBO_Bind( from );
			qglScissor( view[0], view[1], view[2], view[3] );
		}
	}
	backEnd.behindCopied = true;
	return true;
}

// drawn before smoke and flames, they must not wobble
void RB_StageIteratorHeatShimmer( )
{
	image_t *colour, *depth;

	if ( !tess.numVertexes || !tess.numIndexes || backEnd.depthFill || ( backEnd.viewParms.flags & VPF_SHADOWMAP ) || backEnd.viewParms.isPortal )
		return;
	if ( !glRefConfig.framebufferObject || !CopyBehind( colour, depth ) )
		return;

	RB_UpdateTessVao( ATTR_POSITION | ATTR_TEXCOORD | ATTR_COLOR );
	GL_Cull( CT_TWO_SIDED );
	GL_State( GLS_SRCBLEND_SRC_ALPHA | GLS_DSTBLEND_ONE_MINUS_SRC_ALPHA );

	const float acrossOne = 1.0f / glConfig.vidWidth, upOne = 1.0f / glConfig.vidHeight;
	vec4_t viewInfo, view;
	VectorSet4( viewInfo, backEnd.viewParms.zFar / r_znear->asFloat(), backEnd.viewParms.zFar, acrossOne, upOne );
	VectorSet4( view, backEnd.viewParms.viewportX * acrossOne, backEnd.viewParms.viewportY * upOne,
		( backEnd.viewParms.viewportX + backEnd.viewParms.viewportWidth ) * acrossOne, ( backEnd.viewParms.viewportY + backEnd.viewParms.viewportHeight ) * upOne );

	ShaderProgram &sp = tr.heatShimmerShader;
	sp.bindProgram();
	GL_BindToTMU( colour, TB_COLORMAP );
	GL_BindToTMU( depth, TB_LIGHTMAP );
	sp.setUniformMat4( UNIFORM_MODELVIEWPROJECTIONMATRIX, glState.modelviewProjection );
	sp.setUniformVec4( UNIFORM_VIEWINFO, viewInfo );
	sp.setUniformVec4( UNIFORM_COLOR, view );
	sp.setUniformFloat( UNIFORM_TIME, fmod( backEnd.refdef.floatTime, 512.0 ) );	// wrapped for float precision

	R_DrawElements( tess.numIndexes, tess.firstIndex );
}
