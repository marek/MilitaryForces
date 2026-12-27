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
// tr_image_compress.cpp -- BC7 and BC5 compression in fragment shaders

#include "tr_local.h"
#include "tr_dsa.h"

// faster and better quality than the driver

extern const char *fallbackShader_blockcompress_vp;
extern const char *fallbackShader_blockcompress_fp;
extern const char *fallbackShader_blockcompress_normal_fp;

enum blockShader_t
{
	BLOCKS_COLOUR,
	BLOCKS_NORMAL,
	NUM_BLOCK_SHADERS
};

static struct
{
	GLuint	programs[NUM_BLOCK_SHADERS];
	GLint	levelUniforms[NUM_BLOCK_SHADERS];
	GLuint	fbo;
	GLuint	vao;
	GLuint	picture, target;		// kept while pictures of the same size follow
	int		width, height;
	bool	mipmap;
	bool	ready;
	bool	tried;
} compressor;


static GLuint R_CompileCompressorStage( GLenum type, const char *source )
{
	const char *parts[] = { "#version 150\n", source };
	const GLuint shader = qglCreateShader( type );
	GLint compiled = 0;

	qglShaderSource( shader, ARRAY_LEN( parts ), parts, nullptr );
	qglCompileShader( shader );
	qglGetShaderiv( shader, GL_COMPILE_STATUS, &compiled );
	if ( !compiled )
	{
		char log[1024] = "";

		qglGetShaderInfoLog( shader, sizeof( log ), nullptr, log );
		ri.Printf( PRINT_WARNING, "WARNING: the shader that compresses pictures does not compile: %s\n", log );
	}
	return shader;
}


static bool R_LinkCompressor( blockShader_t which, const char *fragmentSource )
{
	const GLuint vertex = R_CompileCompressorStage( GL_VERTEX_SHADER, fallbackShader_blockcompress_vp );
	const GLuint fragment = R_CompileCompressorStage( GL_FRAGMENT_SHADER, fragmentSource );
	const GLuint program = qglCreateProgram();
	GLint linked = 0;

	qglAttachShader( program, vertex );
	qglAttachShader( program, fragment );
	qglLinkProgram( program );
	qglGetProgramiv( program, GL_LINK_STATUS, &linked );
	qglDeleteShader( vertex );
	qglDeleteShader( fragment );
	if ( !linked )
	{
		qglDeleteProgram( program );
		return false;
	}

	compressor.programs[which] = program;
	compressor.levelUniforms[which] = qglGetUniformLocation( program, "u_Level" );
	qglProgramUniform1iEXT( program, qglGetUniformLocation( program, "u_Picture" ), TB_COLORMAP );
	return true;
}


static bool R_StartCompressor()
{
	if ( compressor.tried )
		return compressor.ready;
	compressor.tried = true;

	if ( !QGL_VERSION_ATLEAST( 3, 2 ) || !glRefConfig.framebufferObject || !glRefConfig.vertexArrayObject )
		return false;

	if ( !R_LinkCompressor( BLOCKS_COLOUR, fallbackShader_blockcompress_fp ) || !R_LinkCompressor( BLOCKS_NORMAL, fallbackShader_blockcompress_normal_fp ) )
		return false;

	qglGenFramebuffers( 1, &compressor.fbo );
	qglGenVertexArrays( 1, &compressor.vao );
	compressor.ready = true;
	return true;
}


void R_FreeCompressorPictures()
{
	if ( compressor.target )
		qglDeleteTextures( 1, &compressor.target );
	if ( compressor.picture )
		qglDeleteTextures( 1, &compressor.picture );
	compressor.target = compressor.picture = 0;
	GL_BindNullTextures();
}


static void R_MakeCompressorPictures( int width, int height, bool mipmap )
{
	if ( compressor.picture && compressor.width == width && compressor.height == height && compressor.mipmap == mipmap )
		return;
	R_FreeCompressorPictures();
	compressor.width = width;
	compressor.height = height;
	compressor.mipmap = mipmap;

	qglGenTextures( 1, &compressor.picture );
	qglTextureImage2DEXT( compressor.picture, GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr );
	qglTextureParameteriEXT( compressor.picture, GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, mipmap ? GL_NEAREST_MIPMAP_NEAREST : GL_NEAREST );
	qglTextureParameteriEXT( compressor.picture, GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST );

	// one RGBA32UI pixel = one block
	qglGenTextures( 1, &compressor.target );
	qglTextureImage2DEXT( compressor.target, GL_TEXTURE_2D, 0, GL_RGBA32UI, ( width + 3 ) / 4, ( height + 3 ) / 4, 0, GL_RGBA_INTEGER, GL_UNSIGNED_INT, nullptr );
	qglTextureParameteriEXT( compressor.target, GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST );
	qglTextureParameteriEXT( compressor.target, GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST );
}


void R_ShutdownCompressor()
{
	R_FreeCompressorPictures();
	GL_BindNullProgram();
	for ( const GLuint program : compressor.programs )
	{
		if ( program )
			qglDeleteProgram( program );
	}
	if ( compressor.ready )
	{
		qglDeleteFramebuffers( 1, &compressor.fbo );
		qglDeleteVertexArrays( 1, &compressor.vao );
	}
	compressor = {};
}


// largest level first, caller frees, nullptr = not supported
byte *R_CompressPicture( const byte *pic, int width, int height, bool mipmap, GLenum format, int *numLevels )
{
	const blockShader_t which = format == GL_COMPRESSED_RG_RGTC2 ? BLOCKS_NORMAL : BLOCKS_COLOUR;

	if ( !R_StartCompressor() )
		return nullptr;

	int length = 0;
	*numLevels = 0;
	do
	{
		length += R_MipSize( std::max( width >> *numLevels, 1 ), std::max( height >> *numLevels, 1 ), format );
		( *numLevels )++;
	} while ( mipmap && ( std::max( width, height ) >> *numLevels ) > 0 );

	R_MakeCompressorPictures( width, height, mipmap );
	qglTextureSubImage2DEXT( compressor.picture, GL_TEXTURE_2D, 0, 0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, pic );
	if ( mipmap )
		qglGenerateTextureMipmapEXT( compressor.picture, GL_TEXTURE_2D );

	GL_BindFramebuffer( GL_FRAMEBUFFER, compressor.fbo );
	qglFramebufferTexture2D( GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, compressor.target, 0 );

	byte *blocks = nullptr;

	if ( qglCheckFramebufferStatus( GL_FRAMEBUFFER ) == GL_FRAMEBUFFER_COMPLETE )
	{
		blocks = static_cast<byte *>( ri.Malloc( length ) );
		byte *at = blocks;

		GL_State( GLS_DEPTHTEST_DISABLE );
		GL_Cull( CT_TWO_SIDED );
		GL_UseProgram( compressor.programs[which] );
		R_BindNullVao();
		qglBindVertexArray( compressor.vao );
		GL_BindMultiTexture( GL_TEXTURE0 + TB_COLORMAP, GL_TEXTURE_2D, compressor.picture );

		for ( int level = 0; level < *numLevels; level++ )
		{
			const int levelWidth = std::max( width >> level, 1 ), levelHeight = std::max( height >> level, 1 );
			const int across = ( levelWidth + 3 ) / 4, down = ( levelHeight + 3 ) / 4;

			qglViewport( 0, 0, across, down );
			qglScissor( 0, 0, across, down );
			qglProgramUniform1iEXT( compressor.programs[which], compressor.levelUniforms[which], level );
			qglDrawArrays( GL_TRIANGLES, 0, 3 );
			qglReadPixels( 0, 0, across, down, GL_RGBA_INTEGER, GL_UNSIGNED_INT, at );
			at += R_MipSize( levelWidth, levelHeight, format );
		}

		qglBindVertexArray( 0 );
		// the next 2D drawing must set its viewport again
		backEnd.projection2D = false;
	}

	GL_BindFramebuffer( GL_FRAMEBUFFER, glState.currentFBO ? glState.currentFBO->frameBuffer : 0 );
	GL_BindNullTextures();

	return blocks;
}
