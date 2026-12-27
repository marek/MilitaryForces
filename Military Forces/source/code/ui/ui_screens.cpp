#include "ui_local.h"
#include "ui_backdrop.h"

int Text_Width( const char *text, float scale, int limit );
void Text_Paint( float x, float y, float scale, const vec4_t color, const char *text, float adjust, int limit, int style );
unsigned int MF_UI_GetTeam();
unsigned long MF_UI_GetGameset( bool asEnum );

namespace
{
	// must match ui/style.h
	const vec4_t PANEL = { 0.051f, 0.067f, 0.082f, 0.92f };
	const vec4_t RAISED = { 0.153f, 0.173f, 0.192f, 1 };
	const vec4_t TEXT = { 0.933f, 0.945f, 0.953f, 1 };
	const vec4_t MUTED = { 0.70f, 0.74f, 0.78f, 1 };
	const vec4_t ACCENT = { 0.949f, 0.639f, 0.227f, 1 };
	const vec4_t SHADE = { 0.031f, 0.043f, 0.055f, 0.50f };

	constexpr float DESIGN_W = 853;
	constexpr float DESIGN_H = 480;
	constexpr float PICTURE_ASPECT = 16.0f / 9.0f;		// width / height of the map pictures
	constexpr float ICON_ASPECT = 4.0f / 3.0f;		// width / height of the vehicle pictures

	constexpr float SCALE_SMALL = 0.25f;			// text height 12 units
	constexpr float SCALE_KICKER = 0.2917f;		// text height 14 units
	constexpr float SCALE_HEAD = 0.5f;				// text height 24 units
	constexpr float SCALE_TITLE = 0.9167f;		// text height 44 units

	constexpr float LOADING_LEFT = 37;
	constexpr float LOADING_RIGHT = DESIGN_W - 37;
	constexpr float LOADING_BAR_Y = 440;
	constexpr float LOADING_BAR_H = 5;
	constexpr float LOADING_SHADE_H = 0.42f;		// height of the dark area behind the text, as a fraction of the display
	constexpr int SHADE_BANDS = 160;

	menuDef_t *designSpace()
	{
		static menuDef_t space = {};
		space.designW = DESIGN_W;
		space.designH = DESIGN_H;
		space.anchorH = ANCHOR_CENTER;
		space.anchorV = ANCHOR_CENTER;
		return &space;
	}

	void drawCover( float x, float y, float w, float h, qhandle_t picture, float aspect )
	{
		float s = 0, t = 0;
		if( w <= 0 || h <= 0 )
			return;
		if( w / h > aspect )
			t = 0.5f * ( 1 - aspect * h / w );
		else
			s = 0.5f * ( 1 - w / ( h * aspect ) );
		refExport.DrawStretchPic( x, y, w, h, s, t, 1 - s, 1 - t, picture );
	}

	void drawCoverUnits( rectDef_t r, qhandle_t picture, float aspect )
	{
		Menus::adjustFrom640( &r.x, &r.y, &r.w, &r.h );
		Menus::setColor( nullptr );
		drawCover( r.x, r.y, r.w, r.h, picture, aspect );
	}

	void fillPixels( float x, float y, float w, float h, const vec4_t color )
	{
		Menus::setColor( color );
		refExport.DrawStretchPic( x, y, w, h, 0, 0, 0, 0, uiInfo.uiUtils.dc_->whiteShader_ );
		Menus::setColor( nullptr );
	}

	qhandle_t mapPicture( const char *map )
	{
		if( !map || !map[0] )
			return 0;
		qhandle_t picture = refExport.RegisterShaderNoMip( va( "loadingshots/%s", map ) );
		return picture ? picture : refExport.RegisterShaderNoMip( va( "levelshots/%s", map ) );
	}

	const char *sceneMap()
	{
		static int chosen = -1;
		if( uiInfo.mapCount == 0 )
			Menus::loadArenas();
		if( uiInfo.mapCount == 0 )
			return "";
		if( chosen < 0 )
			chosen = System::milliseconds() ^ static_cast<int>( time( nullptr ) );
		return uiInfo.mapList[( chosen & 0x7fffffff ) % uiInfo.mapCount].mapLoadName;
	}

	const char *gamesetTitle( const char *set )
	{
		if( Q_stricmp( set, "ww2" ) == 0 )
			return "WORLD WAR II";
		if( Q_stricmp( set, "ww1" ) == 0 )
			return "WORLD WAR I";
		return "MODERN";
	}
}

const char *Menus::mapTitle( const char *map )
{
	if( uiInfo.mapCount == 0 )
		Menus::loadArenas();
	for( int i = 0; i < uiInfo.mapCount; i++ )
	{
		if( Q_stricmp( uiInfo.mapList[i].mapLoadName, map ) == 0 )
			return uiInfo.mapList[i].mapName;
	}
	return map;
}

// Used for loading and for connecting to a server: shows the map's picture, and at the bottom the text
// and the progress bar.
void Menus::drawProgressScreen( const char *map, const char *kicker, const char *title, const char *detail,
							    const char *stage, float fraction )
{
	UI_Utils &utils = uiInfo.uiUtils;
	const float vidW = utils.dc_->glConfig_.vidWidth;
	const float vidH = utils.dc_->glConfig_.vidHeight;

	utils.enterMenuSpace( designSpace() );
	Menus::setColor( nullptr );

	const qhandle_t picture = mapPicture( map );
	if( picture )
		drawCover( 0, 0, vidW, vidH, picture, PICTURE_ASPECT );
	else
		fillPixels( 0, 0, vidW, vidH, RAISED );

	const float shadeTop = vidH * ( 1 - LOADING_SHADE_H );
	float bandTop = floorf( shadeTop );
	for( int i = 0; i < SHADE_BANDS; i++ )
	{
		const float bandBottom = floorf( shadeTop + ( vidH - shadeTop ) * ( i + 1 ) / SHADE_BANDS );
		const float along = static_cast<float>( i + 1 ) / SHADE_BANDS * 1.4f;
		const float depth = along < 1 ? along * along * ( 3 - 2 * along ) : 1;
		vec4_t color;
		memcpy( color, PANEL, sizeof(vec4_t) );
		color[3] *= depth;
		fillPixels( 0, bandTop, vidW, bandBottom - bandTop, color );
		bandTop = bandBottom;
	}

	utils.dc_->boldText_ = true;
	Text_Paint( LOADING_LEFT, 356, SCALE_KICKER, ACCENT, kicker, 0, 0, 0 );
	char upper[MAX_QPATH];
	Q_strncpyz( upper, title, sizeof( upper ) );
	Q_strupr( upper );
	Text_Paint( LOADING_LEFT, 398, SCALE_TITLE, TEXT, upper, 0, 0, 0 );
	if( fraction >= 0 )
	{
		const char *percent = va( "%i%%", static_cast<int>( fraction * 100 + 0.5f ) );
		Text_Paint( LOADING_RIGHT - Text_Width( percent, SCALE_HEAD, 0 ), 402, SCALE_HEAD, TEXT, percent, 0, 0, 0 );
	}
	utils.dc_->boldText_ = false;

	Text_Paint( LOADING_LEFT, 424, SCALE_SMALL, MUTED, detail, 0, 0, 0 );
	Text_Paint( LOADING_RIGHT - Text_Width( stage, SCALE_SMALL, 0 ), 424, SCALE_SMALL, MUTED, stage, 0, 0, 0 );

	Menus::fillRect( LOADING_LEFT, LOADING_BAR_Y, LOADING_RIGHT - LOADING_LEFT, LOADING_BAR_H, RAISED );
	if( fraction > 0 )
		Menus::fillRect( LOADING_LEFT, LOADING_BAR_Y, ( LOADING_RIGHT - LOADING_LEFT ) * ( fraction > 1 ? 1 : fraction ),
			LOADING_BAR_H, ACCENT );

	utils.enterMenuSpace( nullptr );
}

void Menus::drawLoadingScreen( const char *stage, float fraction )
{
	char info[MAX_INFO_STRING];
	char system[MAX_INFO_STRING];
	char map[MAX_QPATH];
	char kicker[128];
	char detail[512];

	info[0] = system[0] = '\0';
	GetConfigString( CS_SERVERINFO, info, sizeof( info ) );
	GetConfigString( CS_SYSTEMINFO, system, sizeof( system ) );

	Q_strncpyz( map, Info::valueForKey( info, "mapname" ), sizeof( map ) );
	const int gameType = atoi( Info::valueForKey( info, "g_gametype" ) );
	Com_sprintf( kicker, sizeof( kicker ), "%s  /  ", gameTypeName( gameType ) );
	Q_strupr( kicker );
	Q_strcat( kicker, sizeof( kicker ), gamesetTitle( Info::valueForKey( info, "mf_gameset" ) ) );

	Q_strncpyz( detail, Info::valueForKey( info, "sv_hostname" ), sizeof( detail ) );
	Q_CleanStr( detail );
	const auto add = [&]( const char *text ) {
		if( detail[0] )
			Q_strcat( detail, sizeof( detail ), ", " );
		Q_strcat( detail, sizeof( detail ), text );
	};
	const auto limit = [&]( const char *key, const char *name ) {
		const int value = atoi( Info::valueForKey( info, key ) );
		if( value > 0 )
			add( va( "%s %i", name, value ) );
	};

	const int slots = atoi( Info::valueForKey( info, "sv_maxclients" ) );
	if( slots > 0 )
		add( va( "%i players", slots ) );
	limit( "timelimit", "time limit" );
	if( gameType == GT_CTF )
		limit( "capturelimit", "capture limit" );
	else
		limit( "fraglimit", "frag limit" );
	if( atoi( Info::valueForKey( system, "sv_cheats" ) ) )
		add( "cheats on" );

	drawProgressScreen( map, kicker, Menus::mapTitle( map ), detail, stage, fraction );
}

namespace
{
	constexpr int CARD_WEAPONS = 3;			// weapons listed on a vehicle card, more do not fit on the line
	constexpr int MATCH_INFO_MSEC = 250;

	// the server sends votes as commands
	const char *voteQuestion( const char *command )
	{
		char what[MAX_TOKEN_CHARS], value[MAX_TOKEN_CHARS];
		const char *rest = command;
		Q_strncpyz( what, COM_ParseExt( &rest, false ), sizeof( what ) );
		Q_strncpyz( value, COM_ParseExt( &rest, false ), sizeof( value ) );
		if( char *end = strchr( value, ';' ) )
			*end = '\0';

		if( !Q_stricmp( what, "map_restart" ) )
			return "Restart map?";
		if( !Q_stricmp( what, "vstr" ) )
			return "Go to the next map?";
		if( !Q_stricmp( what, "map" ) )
			return va( "Change the map to %s?", Menus::mapTitle( value ) );
		if( !Q_stricmp( what, "g_doWarmup" ) )
			return "Have a warm-up?";
		if( !Q_stricmp( what, "kick" ) )
			return va( "Kick %s?", value );
		if( !Q_stricmp( what, "timelimit" ) )
			return va( "Set the time limit to %s minutes?", value );
		if( !Q_stricmp( what, "fraglimit" ) )
			return va( "Set the frag limit to %s?", value );
		if( !Q_stricmp( what, "g_gametype" ) )
			return va( "Change the mode to %s%s?", value, rest ? rest : "" );
		if( !Q_stricmp( what, "mf_gameset" ) )
			return va( "Change the vehicles to %s?", !Q_stricmp( value, "ww2" ) ? "WW2" : !Q_stricmp( value, "ww1" ) ? "WW1" : "modern" );
		return command;
	}
}

void Menus::updateMatchInfo()
{
	char info[MAX_INFO_STRING];
	char vote[MAX_INFO_VALUE];
	char title[256];

	uiClientState_t state;
	GetClientState( &state );
	CvarSystem::set( "ui_inMatch", state.connState == CA_ACTIVE ? "1" : "0" );
	if( state.connState != CA_ACTIVE )
		return;

	info[0] = vote[0] = '\0';
	GetConfigString( CS_SERVERINFO, info, sizeof( info ) );
	const int gameType = atoi( Info::valueForKey( info, "g_gametype" ) );
	Com_sprintf( title, sizeof( title ), "%s, ", gameTypeName( gameType ) );
	Q_strcat( title, sizeof( title ), Menus::mapTitle( Info::valueForKey( info, "mapname" ) ) );
	CvarSystem::set( "ui_matchTitle", title );
	CvarSystem::set( "ui_matchType", va( "%i", gameType ) );
	CvarSystem::set( "ui_matchTeams", gameType >= GT_TEAM ? "1" : "0" );
	CvarSystem::set( "ui_matchLocal", CvarSystem::variableIntegerValue( "sv_running" ) ? "1" : "0" );

	GetConfigString( CS_VOTE_TIME, vote, sizeof( vote ) );
	const bool voting = atoi( vote ) > 0;
	GetConfigString( CS_VOTE_STRING, vote, sizeof( vote ) );
	CvarSystem::set( "ui_voting", voting ? "1" : "0" );
	CvarSystem::set( "ui_voteText", voting ? voteQuestion( vote ) : "No vote is being held." );

	int players[ClientBase::TEAM_NUM_TEAMS] = {};
	const int slots = std::min( atoi( Info::valueForKey( info, "sv_maxclients" ) ), MAX_CLIENTS );
	for( int i = 0; i < slots; i++ )
	{
		char player[MAX_INFO_STRING];
		player[0] = '\0';
		GetConfigString( CS_PLAYERS + i, player, sizeof( player ) );
		const int team = atoi( Info::valueForKey( player, "t" ) );
		if( player[0] && team >= 0 && team < ClientBase::TEAM_NUM_TEAMS )
			players[team]++;
	}
	const auto counted = []( int number ) { return va( number == 1 ? "%i player" : "%i players", number ); };
	CvarSystem::set( "ui_redCount", counted( players[ClientBase::TEAM_RED] ) );
	CvarSystem::set( "ui_blueCount", counted( players[ClientBase::TEAM_BLUE] ) );

	const int own = VehicleMenu::own();
	CvarSystem::set( "ui_riding", own >= 0 ? "1" : "0" );
	if( own < 0 )
		return;

	const playerState_t &ps = GetPlayerState();
	const completeVehicleData_t &data = availableVehicles[own];
	const bool onSurface = ( data.cat & ( CAT_GROUND | CAT_BOAT ) ) != 0;
	char arms[MAX_CVAR_VALUE_STRING] = "";
	int listed = 0;
	for( int i = 0; i < MAX_WEAPONS_PER_VEHICLE && listed < CARD_WEAPONS; i++ )
	{
		// second half is the max ammo
		if( ps.ammo[i + MAX_WEAPONS_PER_VEHICLE] <= 0 )
			continue;
		const completeWeaponData_t &weapon = availableWeapons[data.weapons[i]];
		Q_strcat( arms, sizeof( arms ), va( i == 0 ? "%s%s %i" : "%s%s x%i", listed ? ", " : "",
			onSurface ? weapon.shortName2 : weapon.shortName, ps.ammo[i] ) );
		listed++;
	}
	CvarSystem::set( "ui_ownName", data.tinyName );
	CvarSystem::set( "ui_ownKind", VehicleMenu::kind( own ) );
	CvarSystem::set( "ui_ownArms", arms );
	CvarSystem::set( "ui_ownHealth", va( "Health %i%%",
		std::clamp( 100 * ps.stats[STAT_HEALTH] / std::max( 1, ps.stats[STAT_MAX_HEALTH] ), 0, 100 ) ) );
}

void Menus::refreshMatchInfo( int realtime )
{
	static int next = 0;
	if( !( Key_GetCatcher() & KEYCATCH_UI ) || ( realtime < next && next - realtime <= MATCH_INFO_MSEC ) )
		return;
	next = realtime + MATCH_INFO_MSEC;
	updateMatchInfo();
}

bool Menus::matchPanelAlone = false;

void Menus::openMatchMenu( const char *menu, bool alone )
{
	CvarSystem::set( "cl_paused", "1" );
	Key_SetCatcher( ( KEYCATCH_UI ) | ( Key_GetCatcher( ) & KEYCATCH_CONSOLE ) );
	uiInfo.uiUtils.menu_CloseAll();
	matchPanelAlone = alone;
	uiInfo.uiUtils.menu_ActivateByName( menu );
}

void Menus::closeMatchPanel()
{
	if( matchPanelAlone )
	{
		leaveMenus();
		return;
	}
	uiInfo.uiUtils.menu_CloseAll();
	uiInfo.uiUtils.menu_ActivateByName( "ingame" );
}

void Menus::leaveMenus()
{
	Key_SetCatcher( ( Key_GetCatcher() & ~KEYCATCH_UI ) | ( Key_GetCatcher( ) & KEYCATCH_CONSOLE ) );
	Keys::clearStates();
	CvarSystem::set( "cl_paused", "0" );
	uiInfo.uiUtils.menu_CloseAll();
}

void Menus::rememberGame( const char *command, const char *map, const char *title, const char *detail )
{
	CvarSystem::set( "ui_lastPlayed", "1" );
	CvarSystem::set( "ui_lastCommand", command );
	CvarSystem::set( "ui_lastMap", map );
	CvarSystem::set( "ui_lastTitle", title );
	CvarSystem::set( "ui_lastDetail", detail );
}

const char *Menus::gameTypeName( int type )
{
	switch( type )
	{
	case GT_FFA:				return "Free for all";
	case GT_TOURNAMENT:			return "Tournament";
	case GT_SINGLE_PLAYER:		return "Single player";
	case GT_MISSION_EDITOR:		return "Mission editor";
	case GT_TEAM:				return "Team deathmatch";
	case GT_CTF:				return "Capture the flag";
	default:					return "Game";
	}
}

void Menus::drawBackdrop( float shade )
{
	constexpr double NO_WORDS = 0;		// no extra shade behind text, because the whole picture is darkened here
	constexpr float SCENE_SHADE = 0.5f;	// weakens the shade, because the background scenes are already dark
	const float vidW = uiInfo.uiUtils.dc_->glConfig_.vidWidth;
	const float vidH = uiInfo.uiUtils.dc_->glConfig_.vidHeight;
	uiClientState_t state;
	GetClientState( &state );

	// without a running game there is nothing behind the menu, so do not fade it
	const float fade = uiInfo.uiUtils.dc_->alphaScale_;
	if( state.connState != CA_ACTIVE )
		uiInfo.uiUtils.dc_->alphaScale_ = 1;
	if( state.connState != CA_ACTIVE && Backdrop::draw( NO_WORDS ) )
		shade *= SCENE_SHADE;
	else if( state.connState != CA_ACTIVE )
	{
		const qhandle_t picture = mapPicture( sceneMap() );
		Menus::setColor( nullptr );
		if( picture )
			drawCover( 0, 0, vidW, vidH, picture, PICTURE_ASPECT );
		else
			fillPixels( 0, 0, vidW, vidH, RAISED );
	}

	vec4_t color;
	memcpy( color, SHADE, sizeof(vec4_t) );
	color[3] = shade;
	if( shade > 0 )
		fillPixels( 0, 0, vidW, vidH, color );
	uiInfo.uiUtils.dc_->alphaScale_ = fade;
}

void Menus::drawMapPicture( const rectDef_t &r, const char *map )
{
	const qhandle_t picture = mapPicture( map );
	if( picture )
		drawCoverUnits( r, picture, PICTURE_ASPECT );
}

namespace
{
	// vehicles that the menu shows, one entry each, and the loadouts of the selected one
	int shownVehicles[MAX_VEHICLE_TYPES];
	int shownCount = 0;
	int loadouts[MAX_VEHICLE_TYPES];
	int loadoutCount = 0;

	constexpr int CATEGORY_TABS = 5;		// planes, ground vehicles, helicopters, LQMs, boats

	bool installationsWanted()
	{
		return CvarSystem::variableIntegerValue( "g_gametype" ) == GT_MISSION_EDITOR &&
			Q_stricmp( Menus::cvar_VariableString( "ui_vehicleFilter" ), "installations" ) == 0;
	}

	struct Offer
	{
		int gameset;
		int team;
		unsigned int levelCategories;
		bool nukes;
	};

	Offer currentOffer()
	{
		char info[MAX_INFO_STRING];
		info[0] = '\0';
		GetConfigString( CS_SERVERINFO, info, sizeof( info ) );
		VehicleData::testVehicles_ = atoi( Info::valueForKey( info, "g_testVehicles" ) ) != 0;

		Offer offer;
		offer.gameset = MF_UI_GetGameset( false );
		offer.team = MF_UI_GetTeam();
		offer.levelCategories = atoi( Info::valueForKey( info, "mf_lvcat" ) );
		offer.nukes = atoi( Info::valueForKey( info, "mf_allowNukes" ) ) != 0;
		return offer;
	}

	bool offered( const Offer &offer, int vehicle )
	{
		return ( availableVehicles[vehicle].cat & offer.levelCategories ) &&
			VehicleData::getIndexOfVehicle( vehicle - 1, offer.gameset, offer.team, availableVehicles[vehicle].cat,
				availableVehicles[vehicle].cls, -1, 0, offer.nukes ) == vehicle;
	}

	bool sameVehicle( int a, int b )
	{
		return Q_stricmp( availableVehicles[a].tinyName, availableVehicles[b].tinyName ) == 0;
	}

	int bitIndex( unsigned int bits, int count )
	{
		for( int i = 0; i < count; i++ )
		{
			if( bits & ( 1u << i ) )
				return i;
		}
		return 0;
	}

	const char *vehicleKind( int vehicle )
	{
		static const char *const ONE_OF[] = { "Plane", "Ground vehicle", "Helicopter", "Infantry", "Boat" };
		const int category = bitIndex( availableVehicles[vehicle].cat, CATEGORY_TABS );
		const char *kind = class_items[category][bitIndex( availableVehicles[vehicle].cls, MF_MAX_CLASSES )];
		return kind ? va( "%s, %s", ONE_OF[category], kind ) : ONE_OF[category];
	}
}

void VehicleMenu::buildLoadouts( int vehicle )
{
	const Offer offer = currentOffer();
	loadoutCount = 0;
	for( int i = 0; i < bg_numberOfVehicles; i++ )
	{
		if( sameVehicle( i, vehicle ) && offered( offer, i ) )
			loadouts[loadoutCount++] = i;
	}
}

void VehicleMenu::choose( int vehicle )
{
	if( vehicle < 0 )
	{
		CvarSystem::set( "ui_vehicle", "-1" );
		CvarSystem::set( "ui_vehicleTxt", "Nothing available" );
		CvarSystem::set( "ui_vehicleClassTxt", "" );
		CvarSystem::set( "ui_vehicleLoadoutTxt", "" );
		return;
	}

	CvarSystem::set( "ui_vehicle", va( "%i", vehicle ) );
	if( installationsWanted() )
	{
		CvarSystem::set( "ui_vehicleCat", va( "%i", UI_CAT_GI ) );
		CvarSystem::set( "ui_vehicleTxt", availableGroundInstallations[vehicle].descriptiveName );
		CvarSystem::set( "ui_vehicleClassTxt", "Ground installation" );
		CvarSystem::set( "ui_vehicleLoadoutTxt", "" );
		loadoutCount = 0;
		return;
	}

	const completeVehicleData_t &data = availableVehicles[vehicle];
	const int category = bitIndex( data.cat, CATEGORY_TABS );
	CvarSystem::set( "ui_vehicleCat", va( "%i", category ) );
	CvarSystem::set( "ui_vehicleTxt", data.tinyName );
	CvarSystem::set( "ui_vehicleClassTxt", vehicleKind( vehicle ) );
	CvarSystem::set( "ui_vehicleLoadoutTxt", data.descriptiveName );
	CvarSystem::set( "ui_vehicleGo", data.cat & ( CAT_PLANE | CAT_HELO ) ? "TAKE OFF" : "MOVE OUT" );
}

// vehicle table index of the player's own vehicle, -1 = none
int VehicleMenu::own()
{
	const playerState_t &ps = GetPlayerState();
	const int vehicle = CvarSystem::variableIntegerValue( "cg_vehicle" );
	if( ps.persistant[PERS_TEAM] == ClientBase::TEAM_SPECTATOR || ( ps.pm_flags & PMF_VEHICLESELECT ) ||
		vehicle < 0 || vehicle >= bg_numberOfVehicles )
		return -1;
	return vehicle;
}

const char *VehicleMenu::kind( int vehicle )
{
	return vehicleKind( vehicle );
}

void VehicleMenu::pickOwn()
{
	const int vehicle = own();
	if( vehicle >= 0 && !installationsWanted() )
	{
		const char *filter = Menus::cvar_VariableString( "ui_vehicleFilter" );
		if( atoi( filter ) != bitIndex( availableVehicles[vehicle].cat, CATEGORY_TABS ) )
			CvarSystem::set( "ui_vehicleFilter", "all" );
		CvarSystem::set( "ui_vehicle", va( "%i", vehicle ) );
	}
	refresh();
}

void VehicleMenu::drawOwnPicture( const rectDef_t &r )
{
	const qhandle_t shown = picture( own() );
	if( shown )
		drawCoverUnits( r, shown, ICON_ASPECT );
}

void VehicleMenu::refresh()
{
	const Offer offer = currentOffer();
	const int before = CvarSystem::variableIntegerValue( "ui_vehicle" );
	const char *filter = Menus::cvar_VariableString( "ui_vehicleFilter" );
	unsigned int offeredCategories = 0;

	shownCount = 0;
	if( installationsWanted() )
	{
		for( int i = 0; i < bg_numberOfGroundInstallations && shownCount < MAX_VEHICLE_TYPES; i++ )
			shownVehicles[shownCount++] = i;
	}
	else
	{
		for( int i = 0; i < bg_numberOfVehicles; i++ )
		{
			if( offered( offer, i ) )
				offeredCategories |= availableVehicles[i].cat;
		}

		for( int i = 0; i < CATEGORY_TABS; i++ )
			CvarSystem::set( va( "ui_vehicleHas%i", i ), offeredCategories & ( 1u << i ) ? "1" : "0" );
		unsigned int wanted = CAT_ANY;
		if( filter[0] >= '0' && filter[0] < '0' + CATEGORY_TABS && ( offeredCategories & ( 1u << ( filter[0] - '0' ) ) ) )
			wanted = 1u << ( filter[0] - '0' );
		else
			CvarSystem::set( "ui_vehicleFilter", "all" );

		for( int i = 0; i < bg_numberOfVehicles; i++ )
		{
			if( !( availableVehicles[i].cat & wanted ) || !offered( offer, i ) )
				continue;
			bool listed = false;
			for( int j = 0; j < shownCount && !listed; j++ )
				listed = sameVehicle( shownVehicles[j], i );
			if( !listed )
				shownVehicles[shownCount++] = i;
		}
	}

	int place = 0;
	bool kept = false;
	for( int i = 0; i < shownCount && !kept; i++ )
	{
		if( installationsWanted() ? shownVehicles[i] == before
			: ( before >= 0 && before < bg_numberOfVehicles && sameVehicle( shownVehicles[i], before ) ) )
		{
			place = i;
			kept = true;
		}
	}

	if( shownCount == 0 )
	{
		loadoutCount = 0;
		choose( -1 );
		return;
	}
	uiInfo.uiUtils.menu_SetFeederSelection( nullptr, FEEDER_VEHICLES, place, "ingame_select_vehicle" );

	if( kept && !installationsWanted() && offered( offer, before ) )
	{
		for( int i = 0; i < loadoutCount; i++ )
		{
			if( loadouts[i] == before )
				uiInfo.uiUtils.menu_SetFeederSelection( nullptr, FEEDER_LOADOUTS, i, "ingame_select_vehicle" );
		}
	}
}

int VehicleMenu::count( int feeder )
{
	return feeder == FEEDER_VEHICLES ? shownCount : loadoutCount;
}

const char *VehicleMenu::itemText( int feeder, int index )
{
	if( index < 0 || index >= count( feeder ) )
		return "";
	if( feeder == FEEDER_LOADOUTS )
		return availableVehicles[loadouts[index]].descriptiveName;
	return installationsWanted() ? availableGroundInstallations[shownVehicles[index]].descriptiveName
		: availableVehicles[shownVehicles[index]].tinyName;
}

qhandle_t VehicleMenu::picture( int vehicle )
{
	if( installationsWanted() )
	{
		if( vehicle < 0 || vehicle >= bg_numberOfGroundInstallations )
			return 0;
		const char *model = availableGroundInstallations[vehicle].modelName;
		return refExport.RegisterShaderNoMip( va( "models/vehicles/npc/%s/%s_icon", model, model ) );
	}
	if( vehicle < 0 || vehicle >= bg_numberOfVehicles )
		return 0;
	return refExport.RegisterShaderNoMip( VehicleData::createModelPathname( vehicle, "models/vehicles/%s/%s/%s_icon" ) );
}

qhandle_t VehicleMenu::itemImage( int index )
{
	return index >= 0 && index < shownCount ? picture( shownVehicles[index] ) : 0;
}

void VehicleMenu::select( int feeder, int index )
{
	if( index < 0 || index >= count( feeder ) )
		return;
	if( feeder == FEEDER_LOADOUTS )
	{
		choose( loadouts[index] );
		return;
	}

	const int vehicle = shownVehicles[index];
	choose( vehicle );
	if( !installationsWanted() )
	{
		buildLoadouts( vehicle );
		uiInfo.uiUtils.menu_SetFeederSelection( nullptr, FEEDER_LOADOUTS, 0, "ingame_select_vehicle" );
	}
}

void VehicleMenu::drawPicture( const rectDef_t &r )
{
	const qhandle_t shown = picture( CvarSystem::variableIntegerValue( "ui_vehicle" ) );
	if( shown )
		drawCoverUnits( r, shown, ICON_ASPECT );
}

float VehicleMenu::rating( VehicleRating what )
{
	const auto measure = [what]( const completeVehicleData_t &data ) -> float {
		switch( what )
		{
		case VehicleRating::SPEED:	return data.maxspeed;
		case VehicleRating::ARMOUR:	return data.maxhealth;
		default:
			{
				// without nukes, or one of them would outweigh all other weapons
				float carried = 0;
				for( int i = 0; i < MAX_WEAPONS_PER_VEHICLE; i++ )
				{
					const completeWeaponData_t &weapon = availableWeapons[data.weapons[i]];
					if( weapon.type != WT_NUKEBOMB && weapon.type != WT_NUKEMISSILE )
						carried += static_cast<float>( weapon.damage ) * data.ammo[i];
				}
				return sqrtf( carried );
			}
		}
	};

	const int vehicle = CvarSystem::variableIntegerValue( "ui_vehicle" );
	if( installationsWanted() || vehicle < 0 || vehicle >= bg_numberOfVehicles )
		return 0;

	const completeVehicleData_t &chosen = availableVehicles[vehicle];
	float best = 0;
	for( int i = 0; i < bg_numberOfVehicles; i++ )
	{
		const completeVehicleData_t &other = availableVehicles[i];
		if( ( other.cat & chosen.cat ) && ( other.gameset & chosen.gameset ) && VehicleData::selectable( i ) )
			best = std::max( best, measure( other ) );
	}
	return best > 0 ? std::min( 1.0f, measure( chosen ) / best ) : 0;
}

void VehicleMenu::drawRating( const itemDef_t *item, VehicleRating what )
{
	constexpr float BAR_H = 5;
	rectDef_t r = item->window.rect;
	const float width = item->controlWidth > 0 ? item->controlWidth : r.w;
	r.x += r.w - width;
	r.y += ( r.h - BAR_H ) * 0.5f;
	Menus::fillRect( r.x, r.y, width, BAR_H, RAISED );
	Menus::fillRect( r.x, r.y, width * rating( what ), BAR_H, ACCENT );
}
