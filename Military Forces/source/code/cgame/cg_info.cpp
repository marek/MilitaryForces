/*
 * $Id: cg_info.c,v 1.4 2005-11-21 17:28:20 thebjoern Exp $
*/

// Copyright (C) 1999-2000 Id Software, Inc.
//
// cg_info.c -- display information while data is being loading

#include "cg_local.h"
#include "../ui/ui.h"

//#define MAX_LOADING_PLAYER_ICONS	16
//#define MAX_LOADING_ITEM_ICONS		26

//static int			loadingItemIconCount;
//static qhandle_t	loadingItemIcons[MAX_LOADING_ITEM_ICONS];


/*
===================
CG_DrawLoadingIcons
===================
*//*
static void CG_DrawLoadingIcons( void ) {
	int		n;
	int		x, y;

	for( n = 0; n < loadingItemIconCount; n++ ) {
		y = 400-40;
		if( n >= 13 ) {
			y += 40;
		}
		x = 16 + n % 13 * 48;
		CGame::drawPic( x, y, 32, 32, loadingItemIcons[n] );
	}
}
*/

/*
======================
CGame::loadingString

======================
*/
void CGame::loadingRefresh( bool force ) {
	int hz = cgs.glconfig.displayFrequency > 0 ? cgs.glconfig.displayFrequency : 60;
	int now = System::milliseconds();

	if ( !force && now - cg.infoLoadRefreshTime < 1000 / hz ) {
		return;
	}
	cg.infoLoadRefreshTime = now;

	ClientHost::pumpEvents();

	Screen::updateScreen();
}

void CGame::loadingString( const char *s, const char *part ) {
	CGame::loadPictures();
	Q_strncpyz( cg.infoScreenText, s, sizeof( cg.infoScreenText ) );
	Q_strncpyz( cg.infoLoadPart, part, sizeof( cg.infoLoadPart ) );

	CGame::loadingRefresh( false );
}

void CGame::loadingStage( const char *s, float start, float end ) {
	CGame::loadPictures();
	Q_strncpyz( cg.infoScreenText, s, sizeof( cg.infoScreenText ) );
	cg.infoLoadStart = start;
	cg.infoLoadEnd = end;
	cg.infoLoadFraction = start;

	CGame::loadingRefresh( true );
}

void CGame::loadingStep( int done, int total ) {
	CGame::loadPictures();
	if ( total > 0 ) {
		cg.infoLoadFraction = cg.infoLoadStart + ( cg.infoLoadEnd - cg.infoLoadStart ) * done / total;
	}

	CGame::loadingRefresh( false );
}


// loads the pictures of the step on the screen, before the next step takes its place
void CGame::loadPictures() {
	bool converting;

	while ( refExport.LoadNextImage( &converting ) ) {
		Q_strncpyz( cg.infoLoadPart, converting ? ": converting textures" : ": textures", sizeof( cg.infoLoadPart ) );
		CGame::loadingRefresh( false );
	}
	cg.infoLoadPart[0] = 0;
}


/*
===================
CG_LoadingItem
===================
*//*
void CG_LoadingItem( int itemNum ) {
	gitem_t		*item;

	item = &bg_itemlist[itemNum];
	
	if ( item->icon && loadingItemIconCount < MAX_LOADING_ITEM_ICONS ) {
		loadingItemIcons[loadingItemIconCount++] = refExport.RegisterShaderNoMip( item->icon );
	}

	CGame::loadingString( item->pickup_name );
}
*/
void CGame::drawInformation( ) {
	const bool loading = cg.infoScreenText[0] != '\0';

	// va() gets used again below
	char stage[MAX_STRING_CHARS];
	Com_sprintf( stage, sizeof( stage ), loading ? "Loading %s%s" : "Joining the game", cg.infoScreenText, cg.infoLoadPart );

	UserInterface::getInstance().drawLoadingScreen( stage, loading ? cg.infoLoadFraction : 1.0f );
}
