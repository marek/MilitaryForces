#include "ui_displaycontext.h"
#include "ui_local.h"



UI_DisplayContext::UI_DisplayContext() :
	yScale_(1), xScale_(1), bias_(0), realTime_(0), frameTime_(0), cursorX_(0), cursorY_(0),
	cursorPxX_(0), cursorPxY_(0), spaceScale_(1), spaceX_(0), spaceY_(0), spaceDesigned_(false), spaceFill_(false), spaceFillHeight_(false), alphaScale_(1), boldText_(false)
{
	memset( &assets_, 0, sizeof(assets_) );
	memset( &glConfig_, 0, sizeof(glConfig_) );
}


qhandle_t
UI_DisplayContext::registerShaderNoMip( const char* p )
{
	return refExport.RegisterShaderNoMip( p );
}

void
UI_DisplayContext::setColor( const float* v )
{
	Menus::setColor( v );
}

void
UI_DisplayContext::drawStretchPic( float x, float y, float w, float h, 
								   float s1, float t1, float s2, float t2, qhandle_t hShader )
{
	refExport.DrawStretchPic( x, y, w, h, s1, t1, s2, t2, hShader );
}

qhandle_t
UI_DisplayContext::registerModel( const char *p )
{
	return refExport.RegisterModel( p );
}

void
UI_DisplayContext::modelBounds( qhandle_t model, vec3_t min, vec3_t max )
{
	refExport.ModelBounds( model, min, max );
}

void
UI_DisplayContext::clearScene()
{
	refExport.ClearScene();
}

void
UI_DisplayContext::addRefEntityToScene( const refEntity_t *re )
{
	refExport.AddRefEntityToScene( re );
}

void
UI_DisplayContext::renderScene( const refdef_t *fd )
{
	refExport.RenderScene( fd );
}

void
UI_DisplayContext::registerFont( const char *pFontname, int pointSize, fontInfo_t *font )
{
	refExport.RegisterFont( pFontname, pointSize, font );
}	

void
UI_DisplayContext::getCVarString( const char *cvar, char *buffer, int bufsize )
{
	CvarSystem::variableStringBuffer( cvar, buffer, bufsize );
}

void
UI_DisplayContext::setCVar( const char *cvar, const char *value )
{
	CvarSystem::set( cvar, value );
}

void
UI_DisplayContext::startLocalSound( sfxHandle_t sfx, int channelNum )
{
	SoundSystem::startLocalSound( sfx, channelNum );
}

//void
//UI_DisplayContext::Error( int level, const char *error, ... )
//{
//	Common::error( level
//}

sfxHandle_t
UI_DisplayContext::registerSound( const char *name, bool compressed )
{
	return SoundSystem::registerSound( name, compressed );
}

void
UI_DisplayContext::startBackgroundTrack( const char *intro, const char *loop )
{
	SoundSystem::startBackgroundTrack( intro, loop );
}

void
UI_DisplayContext::stopBackgroundTrack()
{
	SoundSystem::stopBackgroundTrack();
}


















