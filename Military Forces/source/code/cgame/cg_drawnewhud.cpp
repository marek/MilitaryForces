/*
 * $Id: cg_drawnewhud.c,v 1.6 2005-11-21 17:28:20 thebjoern Exp $
*/

#include "cg_local.h"
#include "ui_utils_cg.h"

// a vehicle left standing that anyone may take: it shows on radar as neither friend nor foe
static bool emptyVehicle( const entityState_t& state )
{
	return state.eType == ET_MISC_VEHICLE && (state.seatMask & SEATMASK_ENTERABLE) && !(state.seatMask & SEATMASK_PILOT);
}

// SAMs and guns have no player number
static bool onTeam( const entityState_t& state, int team )
{
	return ( state.eType == ET_MISC_VEHICLE ? state.generic1 : CGame::apparentTeam( state.clientNum, team ) ) == team;
}

extern UI_UtilsCG cgUtils;


// there are a couple of duplicate functions here
// this should be cleaned up and factorized when there is some time left..

int CGame::alphabet_spaces[33] =
{
	8,	// A=8
	7,	// B=7
	8,	// C=8
	8,	// D=8
	6,	// E=6
	7,	// F=7
	8,	// G=8
	8,	// H=8
	5,	// I=5
	6,	// J=6
	8,	// K=8
	7,	// L=7
	8,	// M=8
	8,	// N=8
	9,	// O=9
	7,	// P=7
	9,	// Q=9
	6,	// R=6
	7,	// S=7
	7,	// T=7
	8,	// U=8
	8,	// V=8
	9,	// W=9
	7,	// X=7
	7,	// Y=7
	7,	// Z=7
	8,	// ?=8
	8,	// !=8
	8,	// *=8
	8,	// :=8
	8,	// /=8
	8,	// \=8
	7	// ==7	
};

int CGame::number_spaces[16] =
{
	8,	// 0=8
	8,	// 1=8
	8,	// 2=8
	8,	// 3=8
	8,	// 4=8
	8,	// 5=8
	8,	// 6=8
	8,	// 7=8
	8,	// 8=8
	8,	// 9=8
	8,	// <=8
	8,	// >=8
	4,	// ,=4
	4,	// .=4
	11,	// %=11
	6	// -=6
};

/*
================
CGame::drawHUDPic

Coordinates are 640*480 virtual values
=================
*/
void CGame::drawHUDPic( float x, float y, float width, float height, qhandle_t hShader, vec4_t color ) {
	refExport.SetColor( color );
	CGame::adjustFrom640( &x, &y, &width, &height );
	refExport.DrawStretchPic( x, y, width, height, 0, 0, 1, 1, hShader );
	refExport.SetColor( nullptr );
}

/*
===============
CG_DrawChar

Coordinates and size in 640*480 virtual screen size
===============
*/
int CGame::getStartPos( int col ) {
	int i, ret = 0;

	for( i = 0; i < col; ++i ) {
		ret += alphabet_spaces[i];
	}
	return ret;
}

int CGame::getStartPosNum( int col ) {
	int i, ret = 0;

	for( i = 0; i < col; ++i ) {
		ret += number_spaces[i];
	}
	return ret;
}


int CGame::drawChar_MFQ3( int x, int y, int ch, bool right ) {
	int		col;
	float	fcol;
	float	size;
	float	ax, ay, aw, ah;
	bool num = false;

	if( ch == '?' ) {
		col = 26;
	} else if( ch == '!' ) {
		col = 27;
	} else if( ch == '*' ) {
		col = 28;
	} else if( ch == '_' ) {
		col = 29;
	} else if( ch == ':' ) {
		col = 30;
	} else if( ch == '/' ) {
		col = 31;
	} else if( ch == '\\' ) {
		col = 32;
	} else if( ch == '=' ) {
		col = 33;
	} else if( Q_isalpha(ch) ) { 
		col = ch-65;
	} else if( (ch >= '0' && ch <= '9') ) {
		col = ch-'0';
		num = true;
	} else if( ch == '<' ) {
		col = 10;
		num = true;
	} else if( ch == '>' ) {
		col = 11;	
		num = true;
	} else if( ch == ',' ) {
		col = 12;
		num = true;
	} else if( ch == '.' ) {
		col = 13;
		num = true;
	} else if( ch == '%' ) {
		col = 14;
		num = true;
	} else if( ch == '-' ) {
		col = 15;
		num = true;
	} else return HUDNUM_WIDTH;

	ch &= 255;

	if ( ch == ' ' ) {
		return HUDNUM_WIDTH;
	}

	if( num ) {
		aw = number_spaces[col];
		size = 0.0078125f;// size of one pixel on a 128 width bitmap
		fcol = CGame::getStartPosNum(col)*size;
	} else {
		aw = alphabet_spaces[col];
		size = 0.00390625f;// size of one pixel on a 256 width bitmap
		fcol = CGame::getStartPos(col)*size;
	}

	ah = HUDNUM_HEIGHT;
	ax = x;
	ay = y;

	if( right ) {
		ax -= aw;
	}

	CGame::adjustFrom640( &ax, &ay, &aw, &ah );

	if( num ) {
		refExport.DrawStretchPic( ax, ay, aw, ah,
							   fcol, 0, 
							   fcol + size * number_spaces[col], 1, 
							   cgs.media.HUDnumberline );

		return number_spaces[col];
	} else {
		refExport.DrawStretchPic( ax, ay, aw, ah,
							   fcol, 0, 
							   fcol + size * alphabet_spaces[col], 1, 
							   cgs.media.HUDalphabet );

		return alphabet_spaces[col];
	}
}

/*
==================
CGame::drawString_MFQ3

Draws a multi-colored string with a drop shadow, optionally forcing
to a fixed color.

Coordinates are at 640 by 480 virtual resolution
==================
*/
int CGame::drawString_MFQ3( int x, int y, const char *string, const float *setColor, int maxChars ) {
	const char	*s = nullptr;
	char		*lowerstring = nullptr;
	int			xx = x;
	int			cnt;
	int			charWidth, charHeight;

	if( !string )
		return 0;
	
	lowerstring = new char[strlen(string)+1];
	strcpy(lowerstring, string);

	charWidth = HUDNUM_WIDTH;
	charHeight = HUDNUM_HEIGHT;

	Q_strupr( lowerstring );

	if (maxChars <= 0)
		maxChars = 32767; // do them all!

	// draw the colored text
	s = lowerstring;
	cnt = 0;
	refExport.SetColor( setColor );
	while ( *s && cnt < maxChars) {
		charWidth = CGame::drawChar_MFQ3( xx, y, *s, false );
		xx += charWidth;
		cnt++;
		s++;
	}
	refExport.SetColor( nullptr );

	delete [] lowerstring;
	return (xx-x);
}


/*
==================
CGame::drawString_MFQ3 - right aligned (ie x = right end of string)

Draws a multi-colored string with a drop shadow, optionally forcing
to a fixed color.

Coordinates are at 640 by 480 virtual resolution
==================
*/
int CGame::drawString_MFQ3_R( int x, int y, const char *string, const float *setColor, int maxChars )
{
	const char	*s;
	int			xx;
	int			cnt;
	int			charWidth, charHeight;
	char		invstring[128];
	int			len = strlen(string)-1;
	int			i = 0;

	if( len >= 127 ) {
		CGame::printf( "String too long! Not printed!" );
		return 0;
	}
	while( len >= 0 ) {
		invstring[i] = string[len];
		len--;
		i++;
	}
	invstring[i] = 0;

	charWidth = HUDNUM_WIDTH;
	charHeight = HUDNUM_HEIGHT;

	Q_strupr( (char*)invstring );

	if (maxChars <= 0)
		maxChars = 32767; // do them all!

	// draw the colored text
	s = invstring;
	xx = x;
	cnt = 0;
	refExport.SetColor( setColor );
	while ( *s && cnt < maxChars) {
		charWidth = CGame::drawChar_MFQ3( xx, y, *s, true );
		xx -= charWidth;
		cnt++;
		s++;
	}
	refExport.SetColor( nullptr );
	return (xx-x);
}


/*
==============
CG_MFQ3HUD_Numbers
==============
*/
/*
static void CG_MFQ3HUD_Numbers (int x, int y, int width, int value, bool percent, vec4_t color, bool right ) {
	char	num[16], *ptr;
	int		l;
	int		frame;

	if ( width < 1 ) {
		return;
	}

	refExport.SetColor( color );
	
	// draw number string
	if ( width > 7 ) {
		width = 7;
	}

	switch ( width ) {
	case 1:
		value = value > 9 ? 9 : value;
		value = value < 0 ? 0 : value;
		break;
	case 2:
		value = value > 99 ? 99 : value;
		value = value < -9 ? -9 : value;
		break;
	case 3:
		value = value > 999 ? 999 : value;
		value = value < -99 ? -99 : value;
		break;
	case 4:
		value = value > 9999 ? 9999 : value;
		value = value < -999 ? -999 : value;
		break;
	case 5:
		value = value > 99999 ? 99999 : value;
		value = value < -9999 ? -9999 : value;
		break;
	case 6:
		value = value > 999999 ? 999999 : value;
		value = value < -99999 ? -99999 : value;
		break;
	}

	Com_sprintf (num, sizeof(num), "%i", value);
	l = strlen(num);
	if (l > width)
		l = width;
//	x += 2 + (HUDNUM_WIDTH-1)*(width - l);
	if( right ) {
		char num2[16];
		int	 l2 = l-1, i = 0;
		while( l2 >= 0 ) {
			num2[i] = num[l2];
			l2--;
			i++;
		}
		num2[i] = 0;
		Com_sprintf( num, sizeof(num), "%s", num2 );
		x -= (HUDNUM_WIDTH-1);
	}

	ptr = num;
	while (*ptr && l)
	{
		if (*ptr == '-')
			frame = STAT_MINUS;
		else
			frame = *ptr -'0';

		CGame::drawPic( x,y, HUDNUM_WIDTH, HUDNUM_HEIGHT, cgs.media.HUDnumbers[frame] );
		if( right ) x -= HUDNUM_WIDTH-1;
		else x += HUDNUM_WIDTH-1;
		ptr++;
		l--;
	}
	if( percent ) {
		CGame::drawPic( x,y, 2*HUDNUM_WIDTH, HUDNUM_HEIGHT, cgs.media.HUDnumbers[STAT_PERCENT] );
	}

	refExport.SetColor( NULL );

}
*/

/*
==============
CG_MFQ3HUD_DecNumbers

prints a number with a '.' in it; ie divides this number by 10^decimals

width = total width
==============
*/
/*
static void CG_MFQ3HUD_DecNumbers (int x, int y, int width, int decimals, int invalue, vec4_t color ) {
	int		div = 10;
	int		pre, post;
	int		prewid, 
			postwid = decimals;

	while( --decimals ) div *= 10;

	pre = invalue/div;
	post = invalue%div;

	prewid = width-decimals-1;

	CG_MFQ3HUD_Numbers( x, y, prewid, pre, false, HUDColors[cg.HUDColor], true );
//	x += (HUDNUM_WIDTH-1)*prewid;

	CGame::drawHUDPic( x-1,y+2, HUDNUM_WIDTH, HUDNUM_HEIGHT, cgs.media.HUDnumbers[STAT_POINT], HUDColors[cg.HUDColor] );
//	x += HUDNUM_WIDTH-1;

	CG_MFQ3HUD_Numbers( x+4, y, postwid, post, false, HUDColors[cg.HUDColor], false );
}

*/



// shown to us by a team mate's radar
static bool seenByTeam( const ClientEntity* target, int targetVehicle )
{
	const int self = cg.snap->ps.clientNum;
	const int own = cgs.clientinfo[self].vehicle;
	if( cgs.gametype < GT_TEAM || own < 0 || targetVehicle < 0 || target->currentState.eType != ET_VEHICLE )
		return false;
	const bool hearsAll = (availableVehicles[own].flags & VF_TEAMRADAR) != 0;
	for( int i = 0; i < cg.radarTargets; i++ )
	{
		const ClientEntity* mate = cg.radarEnts[i];
		if( mate == target || mate->currentState.eType != ET_VEHICLE || (mate->currentState.eFlags & EF_DEAD) )
			continue;
		const int num = mate->currentState.clientNum;
		const int vehicle = cgs.clientinfo[num].vehicle;
		if( num == self || vehicle < 0 || cgs.clientinfo[num].team != cgs.clientinfo[self].team ||
			!( hearsAll || (availableVehicles[vehicle].flags & VF_SPOTTER) ) )
			continue;
		const float dist = Distance( mate->currentState.pos.trBase, target->currentState.pos.trBase );
		const float range = availableVehicles[vehicle].radarRange;
		if( dist > range || VehicleData::stealthHidden( targetVehicle, target->currentState.revealTime, cg.snap->serverTime, dist, range ) )
			continue;
		trace_t tr;
		CGame::trace( &tr, mate->currentState.pos.trBase, nullptr, nullptr, target->currentState.pos.trBase, num, MASK_SOLID );
		if( tr.fraction == 1.0f )
			return true;
	}
	return false;
}

/*
================
CG_DrawRadarSymbols

================
*/
void CGame::drawRadarSymbols_AIR_new( int vehicle, float range, int x, int y ) {
	unsigned int i;
	ClientEntity	*self = &cg.predictedPlayerEntity;
	Vec3		pos, pos1, pos2;
	Vec3		dir;
	float		dist;
	float		scale;
	float		hdg = self->currentState.angles[1];
	float		angle;
	Vec3		angles;
	int			otherveh;
	Vec3		otherpos;
	int			icon;
	int			drawnTargets = 0;
	trace_t		res;
	float		fullRange = range;

	// current range
	if( cg.RADARRangeSetting ) {
		range /= (2 * cg.RADARRangeSetting);
	}

	// adjust for radar screen size
	scale = range/54;

	// ground vehicle adjustment for angle
	if( (availableVehicles[vehicle].cat & CAT_GROUND) ||
		(availableVehicles[vehicle].cat & CAT_BOAT) ) {
		hdg += self->currentState.angles2[ROLL];
		if( hdg > 360 ) hdg -= 360;
		else if( hdg < 0 ) hdg += 360;
	}

	// pos
	VectorCopy( self->currentState.pos.trBase, pos );

	// walk through list of targets
	for( i = 0; i < cg.radarTargets; i++ ) {
		bool friendBlip = false;
		// dont show self
		if( cg.radarEnts[i] == &cg.predictedPlayerEntity ) 
			continue;

		// dont show dead ones
		if( cg.radarEnts[i]->currentState.eFlags & EF_DEAD ) 
			continue;

		// get other vehicle
		if( cg.radarEnts[i]->currentState.eType == ET_MISC_VEHICLE ) {
			otherveh = cg.radarEnts[i]->currentState.modelindex;
		} else {
			otherveh = cgs.clientinfo[cg.radarEnts[i]->currentState.clientNum].vehicle;
		}
		VectorCopy( cg.radarEnts[i]->currentState.pos.trBase, otherpos );

		// get dir and dist
		pos1 = Vec3( otherpos[0], otherpos[1], 0 );
		pos2 = Vec3( pos[0], pos[1], 0 );
		dir = pos1 - pos2;
		dist = VectorNormalize(dir);
		// check out of range
		if( dist > range ) 
			continue;
		const bool shared = seenByTeam( cg.radarEnts[i], otherveh );
		if( !shared && cg.radarEnts[i]->currentState.eType == ET_VEHICLE &&
			VehicleData::stealthHidden( otherveh, cg.radarEnts[i]->currentState.revealTime, cg.snap->serverTime, dist, fullRange ) ) 
			continue;
		// scale dist to radar screen
		dist /= scale;

		// get screen dir
		vectoangles( dir, angles );
		angle = angles[1]-hdg;
		if( angle > 360 ) angle -= 360;
		else if( angle < 0 ) angle += 360;
		if( angle >= 90 && angle <= 270 ) {
			if( !shared && !(cg.radarEnts[i]->currentState.ONOFF & OO_RADAR) ) 
				continue;
		}
		angles[1] -= hdg - 90;
		if( angles[1] > 360 ) angles[1] -= 360;
		else if( angles[1] < 0 ) angles[1] += 360;
		angles[0] = angles[2] = 0;
		AngleVectors( angles, dir, nullptr, nullptr );
		dir = dir * ( dist );

		// check LOS and/or RADAR on
		if( !shared && !(cg.radarEnts[i]->currentState.ONOFF & OO_RADAR) ) {
			CGame::trace( &res, pos, nullptr, nullptr, otherpos, cg.snap->ps.clientNum, MASK_SOLID );
			if( res.fraction < 1.0f ) 
				continue;
		}
		// which icon (if at all, dont show lqms)
		if( (availableVehicles[otherveh].cat & CAT_PLANE) || 
			(availableVehicles[otherveh].cat & CAT_HELO) ) {
			float alt = otherpos[2] - pos[2];
			icon = RD_AIR_SAME_ENEMY;
			if( alt > 1000 ) 
				icon += 3;
			else if( alt < -1000 ) 
				icon += 6;
		} else {
			continue;
		}
		// nobody aboard, friend or foe
		if( emptyVehicle( cg.radarEnts[i]->currentState ) )
			icon += 2;
		else if( cgs.gametype >= GT_TEAM ) {
			if( onTeam( cg.radarEnts[i]->currentState, cgs.clientinfo[self->currentState.clientNum].team ) ) {
				icon++;
				friendBlip = cg.radarEnts[i]->currentState.eType == ET_VEHICLE;
			}
		}

		// draw
		CGame::drawPic( x + dir[0], y - dir[1], 8, 8, cgs.media.radarIcons[icon] );
		if( friendBlip && cg.numRadarFriends < MAX_RADAR_TARGETS )
			cg.radarFriends[cg.numRadarFriends++] = cg.radarEnts[i]->currentState.clientNum;
		// check if we should draw any more targets
		drawnTargets++;
		if( drawnTargets >= cg_radarTargets.integer ) break;
	}
}

void CGame::drawRadarSymbols_GROUND_new( int vehicle, float range, int x, int y ) 
{
	unsigned int i;
	ClientEntity	*self = &cg.predictedPlayerEntity;
	Vec3		pos, pos1, pos2;
	Vec3		dir;
	float		dist;
	float		scale;
	float		hdg = self->currentState.angles[1];
	float		angle;
	Vec3		angles;
	int			otherveh;
	Vec3		otherpos;
	int			icon;
	int			drawnTargets = 0;
	trace_t		res;
	bool	groundinstallation = false;
	float		fullRange = range;

	if( cg.RADARRangeSetting ) {
		range /= (2 * cg.RADARRangeSetting);
	}

	// adjust for radar screen size
	scale = range/54;

	// ground vehicle adjustment for angle
	if( (availableVehicles[vehicle].cat & CAT_GROUND) ||
		(availableVehicles[vehicle].cat & CAT_BOAT) ) {
		hdg += self->currentState.angles2[ROLL];
		if( hdg > 360 ) 
			hdg -= 360;
		else if( hdg < 0 ) 
			hdg += 360;
	}

	// pos
	VectorCopy( self->currentState.pos.trBase, pos );

	// walk through list of targets
	for( i = 0; i < cg.radarTargets; i++ ) {
		bool friendBlip = false;
		// dont show self
		if( cg.radarEnts[i] == &cg.predictedPlayerEntity ) 
			continue;

		// dont show dead ones
		if( cg.radarEnts[i]->currentState.eFlags & EF_DEAD ) 
			continue;

		// vehicles
		groundinstallation = false;
		bool shared = false;
		if( !cg.radarEnts[i]->destroyableStructure ) {
			// get other vehicle
			if( cg.radarEnts[i]->currentState.eType == ET_MISC_VEHICLE ) {
				if( cg.radarEnts[i]->currentState.modelindex == 255 )	// ground installation
				{
					otherveh = cg.radarEnts[i]->currentState.modelindex2;	
					groundinstallation = true;
				}
				else													// other misc veh
					otherveh = cg.radarEnts[i]->currentState.modelindex;
			} else {
				otherveh = cgs.clientinfo[cg.radarEnts[i]->currentState.clientNum].vehicle;
			}
			VectorCopy( cg.radarEnts[i]->currentState.pos.trBase, otherpos );

			// get dir and dist
			pos1 = Vec3( otherpos[0], otherpos[1], 0 );
			pos2 = Vec3( pos[0], pos[1], 0 );
			dir = pos1 - pos2;
			dist = VectorNormalize(dir);
			// check out of range
			if( dist > range ) 
				continue;
			shared = !groundinstallation && seenByTeam( cg.radarEnts[i], otherveh );
			if( !shared && cg.radarEnts[i]->currentState.eType == ET_VEHICLE &&
				VehicleData::stealthHidden( otherveh, cg.radarEnts[i]->currentState.revealTime, cg.snap->serverTime, dist, fullRange ) ) 
				continue;
			// scale dist to radar screen
			dist /= scale;

			// get screen dir
			vectoangles( dir, angles );
			angle = angles[1]-hdg;
			if( angle > 360 ) 
				angle -= 360;
			else if( angle < 0 ) 
				angle += 360;
			if( !shared && angle >= 45 && angle <= 315 ) 
			{
				if( !(cg.radarEnts[i]->currentState.ONOFF & OO_RADAR) ||	// radar off
					( cg.radarEnts[i]->destroyableStructure &&	// or radar on and destroyable building
					(cg.radarEnts[i]->currentState.ONOFF & OO_RADAR) ) ) 
					continue;
			}
			angles[1] -= hdg - 90;
			if( angles[1] > 360 ) 
				angles[1] -= 360;
			else if( angles[1] < 0 ) 
				angles[1] += 360;
			angles[0] = angles[2] = 0;
			AngleVectors( angles, dir, nullptr, nullptr );
			dir = dir * ( dist );

			// check LOS and/or RADAR on
			if( !shared && !(cg.radarEnts[i]->currentState.ONOFF & OO_RADAR) ) 
			{
				CGame::trace( &res, pos, nullptr, nullptr, otherpos, cg.snap->ps.clientNum, MASK_SOLID );
				if( res.fraction < 1.0f ) 
					continue;
			}
			// which icon (if at all, dont show lqms)
			if( groundinstallation )
			{
				icon = RD_GROUND_ENEMY;
			}
			else if( (availableVehicles[otherveh].cat & CAT_GROUND) ||
					 (availableVehicles[otherveh].cat & CAT_BOAT) ) 
			{
				icon = RD_GROUND_ENEMY;
			} 
			else 
			{
				continue;
			}
			// nobody aboard, friend or foe
			if( emptyVehicle( cg.radarEnts[i]->currentState ) )
				icon += 2;
			else if( cgs.gametype >= GT_TEAM ) 
			{
				if( onTeam( cg.radarEnts[i]->currentState, cgs.clientinfo[self->currentState.clientNum].team ) ) {
					icon++;
					friendBlip = cg.radarEnts[i]->currentState.eType == ET_VEHICLE;
				}
			}
		// buildings
		} 
		else 
		{
			VectorCopy( cgs.inlineModelMidpoints[cg.radarEnts[i]->currentState.modelindex], otherpos );
			// get dir and dist
			pos1 = Vec3( otherpos[0], otherpos[1], 0 );
			pos2 = Vec3( pos[0], pos[1], 0 );
			dir = pos1 - pos2;
			dist = VectorNormalize(dir);
			// check out of range
			if( dist > range ) 
				continue;
			// scale dist to radar screen
			dist /= scale;

			// get screen dir
			vectoangles( dir, angles );
			angle = angles[1]-hdg;
			if( angle > 360 ) angle -= 360;
			else if( angle < 0 ) angle += 360;
			if( ( (availableVehicles[vehicle].cat & CAT_GROUND) || 
				  (availableVehicles[vehicle].cat & CAT_BOAT) ) &&
				angle >= 90 && angle <= 270 ) 
				continue;
			else if( ( (availableVehicles[vehicle].cat & CAT_PLANE) ||
					   (availableVehicles[vehicle].cat & CAT_HELO) ) &&
				angle >= 45 && angle <= 315 ) 
				continue;
			angles[1] -= hdg - 90;
			if( angles[1] > 360 ) 
				angles[1] -= 360;
			else if( angles[1] < 0 ) 
				angles[1] += 360;
			angles[0] = angles[2] = 0;
			AngleVectors( angles, dir, nullptr, nullptr );
			dir = dir * ( dist );

			icon = RD_BUILDING_ENEMY;
			// friend or foe
			if( cgs.gametype >= GT_TEAM ) {
				if( !cg.radarEnts[i]->currentState.generic1 ) {
					icon += 2;
				}
				else if( cg.radarEnts[i]->currentState.generic1 ==
					cgs.clientinfo[self->currentState.clientNum].team ) {
					icon++;
				}
			}
			// check LOS
			CGame::trace( &res, pos, nullptr, nullptr, otherpos, cg.snap->ps.clientNum, MASK_SOLID );
//			if( res.fraction < 1.0f ) continue;
			if( res.entityNum != cg.radarEnts[i]->currentState.number ) 
				continue;
		}

		// draw
		CGame::drawPic( x + dir[0], y - dir[1], 8, 8, cgs.media.radarIcons[icon] );
		if( friendBlip && cg.numRadarFriends < MAX_RADAR_TARGETS )
			cg.radarFriends[cg.numRadarFriends++] = cg.radarEnts[i]->currentState.clientNum;
		// check if we should draw any more targets
		drawnTargets++;
		if( drawnTargets >= cg_radarTargets.integer ) 
			break;
	}
}


//static void CG_DrawGroundSupportRadar( int vehicle, float range, int x, int y ) {
//	unsigned int i;
//	ClientEntity	*self = &cg.predictedPlayerEntity;
//	vec3_t		pos, pos1, pos2;
//	vec3_t		dir;
//	float		dist;
//	float		scale;
//	float		hdg = self->currentState.angles[1];
//	float		angle;
//	vec3_t		angles;
//	int			otherveh;
//	vec3_t		otherpos;
//	int			icon;
//	int			drawnTargets = 0;
//	trace_t		res;
//	bool	groundinstallation = 0;
//
//	if( cg.RADARRangeSetting ) {
//		range /= (2 * cg.RADARRangeSetting);
//	}
//
//	// adjust for radar screen size
//	scale = range/54;
//
//	// ground vehicle adjustment for angle
//	if( (availableVehicles[vehicle].cat & CAT_GROUND) ||
//		(availableVehicles[vehicle].cat & CAT_BOAT) ) {
//		hdg += self->currentState.angles2[ROLL];
//		if( hdg > 360 ) hdg -= 360;
//		else if( hdg < 0 ) hdg += 360;
//	}
//
//	// pos
//	VectorCopy( self->currentState.pos.trBase, pos );
//
//	// walk through list of targets
//	for( i = 0; i < cg.radarTargets; i++ ) {
//		// dont show self
//		if( cg.radarEnts[i] == &cg.predictedPlayerEntity ) continue;
//
//		// dont show dead ones
//		if( cg.radarEnts[i]->currentState.eFlags & EF_DEAD ) continue;
//
//		// vehicles
//		groundinstallation = 0;
//		if( !cg.radarEnts[i]->destroyableStructure ) {
//			// get other vehicle
//			if( cg.radarEnts[i]->currentState.eType == ET_MISC_VEHICLE ) {
//				if( cg.radarEnts[i]->currentState.modelindex == 255 )	// ground installation
//				{
//					otherveh = cg.radarEnts[i]->currentState.modelindex2;	
//					groundinstallation = 1;
//				}
//				else													// other misc veh
//					otherveh = cg.radarEnts[i]->currentState.modelindex;
//			} else {
//				otherveh = cgs.clientinfo[cg.radarEnts[i]->currentState.clientNum].vehicle;
//			}
//			VectorCopy( cg.radarEnts[i]->currentState.pos.trBase, otherpos );
//
//			// get dir and dist
//			VectorSet( pos1, otherpos[0], otherpos[1], 0 );
//			VectorSet( pos2, pos[0], pos[1], 0 );
//			VectorSubtract( pos1, pos2, dir );
//			dist = VectorNormalize(dir);
//			// check out of range
//			if( dist > range ) continue;
//			// scale dist to radar screen
//			dist /= scale;
//
//			// get screen dir
//			vectoangles( dir, angles );
//			angle = angles[1]-hdg;
//			if( angle > 360 ) angle -= 360;
//			else if( angle < 0 ) angle += 360;
//			if( angle >= 45 && angle <= 315 ) 
//			{
//				if( !(cg.radarEnts[i]->currentState.ONOFF & OO_RADAR) ||	// radar off
//					( cg.radarEnts[i]->destroyableStructure &&	// or radar on and destroyable building
//					(cg.radarEnts[i]->currentState.ONOFF & OO_RADAR) ) ) continue;
//			}
//			angles[1] -= hdg - 90;
//			if( angles[1] > 360 ) angles[1] -= 360;
//			else if( angles[1] < 0 ) angles[1] += 360;
//			angles[0] = angles[2] = 0;
//			AngleVectors( angles, dir, 0, 0 );
//			VectorScale( dir, dist, dir );
//
//			// check LOS and/or RADAR on
//			if( !(cg.radarEnts[i]->currentState.ONOFF & OO_RADAR) ) 
//			{
//				CGame::trace( &res, pos, NULL, NULL, otherpos, cg.snap->ps.clientNum, MASK_SOLID );
//				if( res.fraction < 1.0f ) continue;
//			}
//			// which icon (if at all, dont show lqms)
//			if( groundinstallation )
//			{
//				icon = RD_GROUND_ENEMY;
//			}
//			else if( (availableVehicles[otherveh].cat & CAT_GROUND) ||
//					 (availableVehicles[otherveh].cat & CAT_BOAT) ) 
//			{
//				icon = RD_GROUND_ENEMY;
//			} 
//			else 
//			{
//				continue;
//			}
//			// friend or foe
//			if( cgs.gametype >= GT_TEAM ) 
//			{
//				if( cgs.clientinfo[cg.radarEnts[i]->currentState.clientNum].team ==
//					cgs.clientinfo[self->currentState.clientNum].team ) 
//					icon++;
//			}
//		// buildings
//		} 
//		else 
//		{
//			VectorCopy( cgs.inlineModelMidpoints[cg.radarEnts[i]->currentState.modelindex], otherpos );
//			// get dir and dist
//			VectorSet( pos1, otherpos[0], otherpos[1], 0 );
//			VectorSet( pos2, pos[0], pos[1], 0 );
//			VectorSubtract( pos1, pos2, dir );
//			dist = VectorNormalize(dir);
//			// check out of range
//			if( dist > range ) continue;
//			// scale dist to radar screen
//			dist /= scale;
//
//			// get screen dir
//			vectoangles( dir, angles );
//			angle = angles[1]-hdg;
//			if( angle > 360 ) angle -= 360;
//			else if( angle < 0 ) angle += 360;
//			if( ( (availableVehicles[vehicle].cat & CAT_GROUND) || 
//				  (availableVehicles[vehicle].cat & CAT_BOAT) ) &&
//				angle >= 90 && angle <= 270 ) continue;
//			else if( ( (availableVehicles[vehicle].cat & CAT_PLANE) ||
//					   (availableVehicles[vehicle].cat & CAT_HELO) ) &&
//				angle >= 45 && angle <= 315 ) continue;
//			angles[1] -= hdg - 90;
//			if( angles[1] > 360 ) angles[1] -= 360;
//			else if( angles[1] < 0 ) angles[1] += 360;
//			angles[0] = angles[2] = 0;
//			AngleVectors( angles, dir, 0, 0 );
//			VectorScale( dir, dist, dir );
//
//			icon = RD_BUILDING_ENEMY;
//			// friend or foe
//			if( cgs.gametype >= GT_TEAM ) {
//				if( !cg.radarEnts[i]->currentState.generic1 ) {
//					icon += 2;
//				}
//				else if( cg.radarEnts[i]->currentState.generic1 ==
//					cgs.clientinfo[self->currentState.clientNum].team ) {
//					icon++;
//				}
//			}
//			// check LOS
//			CGame::trace( &res, pos, NULL, NULL, otherpos, cg.snap->ps.clientNum, MASK_SOLID );
////			if( res.fraction < 1.0f ) continue;
//			if( res.entityNum != cg.radarEnts[i]->currentState.number ) continue;
//		}
//
//		// draw
//		CGame::drawPic( x + dir[0], y - dir[1], 8, 8, cgs.media.radarIcons[icon] );
//		// check if we should draw any more targets
//		drawnTargets++;
//		if( drawnTargets >= cg_radarTargets.integer ) break;
//	}
//}
//


/*
================
CGame::draw_Redundant

================
*/
void CGame::draw_Coords(int xcoord, int ycoord) {
		// draw coords
	char buffer[8];
	Com_sprintf(buffer, 7, "%d", xcoord);
	CGame::drawString_MFQ3_R( 290, 32, buffer, HUDColors[cg.HUDColor], 0 );
	Com_sprintf(buffer, 7, "%d", ycoord);
	CGame::drawString_MFQ3( 350, 32, buffer, HUDColors[cg.HUDColor], 0 );
}

/*
================
CGame::draw_Redundant

================
*/
void CGame::draw_Redundant(int vehicle, int health, int throttle, int ammo[16], int selweap) {
	char		buffer[12];
		
	// if vehicle is invalid break
	if( vehicle < 0 )
		return;

		// draw health
	if( hud_health.integer ) {
		CGame::setScreenPlacement( PLACE_RIGHT );
		CGame::drawHUDPic( 516, 318, 32, 8, cgs.media.HUDhealthtext, HUDColors[cg.HUDColor] ); 
		Com_sprintf(buffer, 5, "%d%%", health);
		CGame::drawString_MFQ3( 560, 318, buffer, HUDColors[cg.HUDColor], 0 );
	}

		// draw throttle
	if( hud_throttle.integer ) {
		CGame::setScreenPlacement( PLACE_RIGHT );
		CGame::drawHUDPic( 516, 330, 32, 8, cgs.media.HUDthrottletext, HUDColors[cg.HUDColor] ); 

		if( availableVehicles[vehicle].engines > 1 ) {
			Com_sprintf(buffer, 10, "%d%%/%d%%", throttle*10, throttle*10);
			CGame::drawString_MFQ3( 560, 330, buffer, HUDColors[cg.HUDColor], 0 );
		} else {
			if( (availableVehicles[vehicle].cat & CAT_GROUND) &&
				throttle > MF_THROTTLE_MILITARY ) {
				Com_sprintf(buffer, 5, "%d%%", (10-throttle)*10);
				CGame::drawString_MFQ3( 560, 330, buffer, HUDColors[cg.HUDColor], 0 );
			} else {
				Com_sprintf(buffer, 5, "%d%%", throttle*10);
				CGame::drawString_MFQ3( 560, 330, buffer, HUDColors[cg.HUDColor], 0 );
			}
		}
	}

		// draw ammo
	if( hud_weapons.integer ) {
		char	ammostring[33];
		const char*	actualstring;
			// mg
		if( ammo[8] ) {
			if( (availableVehicles[vehicle].cat & CAT_GROUND) || 
				(availableVehicles[vehicle].cat & CAT_BOAT) ) {
				actualstring = availableWeapons[availableVehicles[vehicle].weapons[0]].shortName2;
			} else {
				actualstring = availableWeapons[availableVehicles[vehicle].weapons[0]].shortName;
			}
			Com_sprintf( ammostring, 32, "%s: %d", actualstring, ammo[0] );
			CGame::setScreenPlacement( PLACE_LEFT );
			CGame::drawString_MFQ3( 4, 318, ammostring, HUDColors[cg.HUDColor], 0);
		}

			// selected weapon
		if( ammo[selweap+8] && selweap != 0 ) {
			if( (availableVehicles[vehicle].cat & CAT_GROUND) || 
				(availableVehicles[vehicle].cat & CAT_BOAT) ) {
				actualstring = availableWeapons[availableVehicles[vehicle].weapons[selweap]].shortName2;
			} else {
				actualstring = availableWeapons[availableVehicles[vehicle].weapons[selweap]].shortName;
			}
			Com_sprintf( ammostring, 32, "%s: %d", actualstring, ammo[selweap] );
			CGame::setScreenPlacement( PLACE_LEFT );
			CGame::drawString_MFQ3( 4, 330, ammostring, HUDColors[cg.HUDColor], 0);
		}
	}

	CGame::setScreenPlacement( PLACE_CENTER );
}


/*
================
CGame::draw_Center

================
*/
void CGame::draw_Center(int vehicle, int health, int throttle) {
	float		x, y, width, height;
	int			healthpic = (health/10)-1;
	int			throttlepic = throttle - 1;
	
	x = 192;		
	y = 448;
	width = 256;
	height = 32;

		// background
	CGame::drawPic( x, y, width, height, cgs.media.HUDsolid ); 

		// health
	if( healthpic >= 0 ) {
		x = 192;
		y = 448;
		width = 128;
		height = 32;
		CGame::drawPic( x, y, width, height, cgs.media.HUDhealth[healthpic] ); 
	}

		// throttle
	if( throttlepic >= 0 ) {
		if( availableVehicles[vehicle].engines > 1 ) {
			if( availableVehicles[vehicle].maxthrottle > MF_THROTTLE_MILITARY ) {
				CGame::drawPic( 320, 448, 128, 16, cgs.media.HUDthrottle_2_1_ab[throttlepic] ); 
				CGame::drawPic( 320, 464, 128, 16, cgs.media.HUDthrottle_2_2_ab[throttlepic] ); 
			} else {
				CGame::drawPic( 320, 448, 128, 16, cgs.media.HUDthrottle_2_1[throttlepic] ); 
				CGame::drawPic( 320, 464, 128, 16, cgs.media.HUDthrottle_2_2[throttlepic] ); 
			}
		} else {
			if( availableVehicles[vehicle].maxthrottle > MF_THROTTLE_MILITARY ) {
				CGame::drawPic( 320, 448, 128, height, cgs.media.HUDthrottle_1_ab[throttlepic] ); 
			} else {
				if( ( (availableVehicles[vehicle].cat & CAT_GROUND) ||
					(availableVehicles[vehicle].cat & CAT_BOAT) ||
					(availableVehicles[vehicle].cat & CAT_HELO) ) &&
					throttlepic >= MF_THROTTLE_MILITARY ) {
					CGame::drawPic( 320, 448, 128, 32, cgs.media.HUDthrottle_rev[throttlepic-10] ); 
				} else {
					CGame::drawPic( 320, 448, 128, 32, cgs.media.HUDthrottle_1[throttlepic] ); 
				}
			}
		}
	}
}

/*
================
CGame::hUD_Camera

================
*/
void CGame::hUD_Camera(int mfdnum, int vehicle) {

	// this is probably very dirty and ugly
	// but so far I haven't found another way to do it...
	// any ideas anyone?
	ClientEntity *cent = &cg.predictedPlayerEntity;
	playerState_t *ps = &cg.predictedPlayerState;
	Vec3	v;
	float	x, y, w, h, vx, vy, vh;
	float	fov;
	int		cammode;
	char	buffer[12];

	// prepare refdef
	cg.HUDCamera = cg.refdef;
	cg.HUDCamera.hazeDensity = 0;
	
	// set left draw position
	if( mfdnum == MFD_1 )
	{
		x = 5;
	}
	else
	{
		x = 517;
	}

	// general
	y = 366;
	w = 118;
	h = 108;
	vx = x;
	vy = y;
	vh = h;
	CGame::adjustFrom640( &x, &y, &w, &h );
	cg.HUDCamera.x = x;
	cg.HUDCamera.y = y;
	cg.HUDCamera.width = w;
	cg.HUDCamera.height = h;
	fov = 90/4;	// fov = 22.5

	// apply any zoom
	if( cg.zoomed )
	{
		fov /= static_cast<float>(cg.zoomAmount);
	}

	// set final FOV
	cg.HUDCamera.fov_x = fov;
	cg.HUDCamera.fov_y = fov;
	cammode = cg.CameraMode;

	if( (availableVehicles[vehicle].cat & CAT_GROUND) ||
		(availableVehicles[vehicle].cat & CAT_BOAT) ||
		(availableVehicles[vehicle].cat & CAT_HELO)) cammode = CAMERA_TARGET;

	if( cammode == CAMERA_DOWN ) {
		Vec3 a;
		AngleVectors( cent->currentState.angles, nullptr, nullptr, v );
		a = Vec3( 90, cent->currentState.angles[1], 0 );
		AnglesToAxis( a, cg.HUDCamera.viewaxis );
			// position
		v = v * ( availableVehicles[vehicle].mins[2] );
		VectorAdd( cent->lerpOrigin, v, cg.HUDCamera.vieworg );
	} else if( cammode == CAMERA_BACK ) {
		if( (availableVehicles[vehicle].cat & CAT_GROUND) ||
			(availableVehicles[vehicle].cat & CAT_BOAT) ||
			(availableVehicles[vehicle].cat & CAT_HELO)) {
			Vec3 right, up, temp;
			AngleVectors( cent->currentState.angles, v, right, up );
			RotatePointAroundVector( temp, up, v, cent->currentState.angles2[ROLL] );
			CrossProduct( up, temp, right );
			RotatePointAroundVector( v, right, temp, cent->currentState.angles2[PITCH] );
			VectorInverse( v );
			vectoangles( v, temp );
			AnglesToAxis( temp, cg.HUDCamera.viewaxis );
		} else {
			Vec3 a, b;
			AngleVectors( cent->currentState.angles, v, nullptr, nullptr );
			b = v;
			VectorInverse( b );
			vectoangles( b, a );
			a[2] = -cent->currentState.angles[2];
			AnglesToAxis( a, cg.HUDCamera.viewaxis );
		}
			// position
		v = v * ( availableVehicles[vehicle].mins[0] );
		VectorAdd( cent->lerpOrigin, v, cg.HUDCamera.vieworg );
	} else if( cammode == CAMERA_BOMB ) {
		int speed = ps->speed/10;
		Vec3 horz, vert, tempH, tempV, end;
		float hD, vD, alpha;
		int t;
		trace_t tr;
		AngleVectors( cent->currentState.angles, v, nullptr, nullptr );
		horz = Vec3( v[0], v[1], 0 );
		VectorNormalize( horz );
		vert = Vec3( 0, 0, 1 );
		alpha = DEG2RAD(cent->currentState.angles[0]);
		// bombs never travel longer than 10 seconds (they autoexplode after that time)
		// so we can use that for our calculations
		for( t = 1; t <= 10; ++t ) {
			hD = speed*t*cos(alpha);
			vD = speed*t*sin(alpha) - DEFAULT_GRAVITY*t*t/2;
			tempH = horz * ( hD );
			tempV = vert * ( vD );
			v = tempH + tempV;
			VectorAdd( cent->currentState.pos.trBase, v, end );
			VectorNormalize( v );
			CGame::trace( &tr, cent->currentState.pos.trBase, nullptr, nullptr, end, cent->currentState.number, MASK_ALL );
			if( tr.fraction < 1 ) break;
		}
		vectoangles( v, end );
		AnglesToAxis( end, cg.HUDCamera.viewaxis );
			// position
		v = v * ( -availableVehicles[vehicle].mins[0] );
		VectorAdd( cent->lerpOrigin, v, cg.HUDCamera.vieworg );
	} else if( cammode == CAMERA_TARGET ) {
		// angles
		if( ps->stats[STAT_LOCKINFO] & LI_TRACKING ) {
			Vec3 a;
			ClientEntity* target = &cg_entities[cent->currentState.tracktarget];
			bool building = false;

			if( target->currentState.eType == ET_EXPLOSIVE ) building = true;
			if( building ) {
				VectorSubtract( cgs.inlineModelMidpoints[target->currentState.modelindex], cent->lerpOrigin, v );
			} else {
				v = target->lerpOrigin - cent->lerpOrigin;
			}
			VectorNormalize( v );
			vectoangles( v, a );
			AnglesToAxis( a, cg.HUDCamera.viewaxis );
		} else {
			if( (availableVehicles[vehicle].cat & CAT_GROUND) ||
				(availableVehicles[vehicle].cat & CAT_BOAT) ||
				(availableVehicles[vehicle].cat & CAT_HELO)) {
				Vec3 right, up, temp;
				AngleVectors( cent->currentState.angles, v, right, up );
				RotatePointAroundVector( temp, up, v, cent->currentState.angles2[ROLL] );
				CrossProduct( up, temp, right );
				RotatePointAroundVector( v, right, temp, cent->currentState.angles2[PITCH] );
				vectoangles( v, temp );
				AnglesToAxis( temp, cg.HUDCamera.viewaxis );
			} else {
				AnglesToAxis( cent->currentState.angles, cg.HUDCamera.viewaxis );
				AngleVectors( cent->currentState.angles, v, nullptr, nullptr );
			}
		}
			// position
		v = v * ( availableVehicles[vehicle].maxs[0] );
		VectorAdd( cent->lerpOrigin, v, cg.HUDCamera.vieworg );
		cg.HUDCamera.vieworg[2] += 4;
	} 

	// set a client global so that other code can render differently for this mini-render
	cg.drawingMFD = true;

	// ummm shall I really do this ???
	CGame::addPacketEntities();
	const refdef_t mainView = cg.refdef;
	cg.refdef = cg.HUDCamera;		// effects turn towards the view in cg.refdef
	CGame::addEffects();
	cg.refdef = mainView;

	// render
	refExport.RenderScene( &cg.HUDCamera );

	// draw zoom amount
	Com_sprintf(buffer, 11, "ZOOM: X%d", cg.zoomAmount);
	CGame::drawString_MFQ3( vx+2, vy+vh-12, buffer, HUDColors[cg.MFDColor], 0);

	// reset to normal rendering
	cg.drawingMFD = false;
}

/*
================
CG_Draw_MFD

================
*/
void ClientEntity::draw_MFD( int mfdnum, int vehicle, int targetrange, int targetheading, int altitude, playerState_t *ps, int stallcolor ) {
	float		x, y, width, height;
	int			mode = cg.Mode_MFD[mfdnum];
	int			onoff = this->currentState.ONOFF;
	int			selweap = this->currentState.weaponNum;
	char		buffer[16];

		// draw mfd screen
	if( mfdnum == MFD_1 ) {
		x = 0;
	} else {
		x = 512;		
	}
	y = 352;
	width = height = 128;
	CGame::drawPic( x, y, width, height, cgs.media.HUDmfd );

		// draw contents of mfd only if it is not off
	if( !mode ) return;

		// RWR mode
	if( mode == MFD_RWR ) {
		char mode[4];
		int radarmode = onoff & OO_RADAR;
		int flares;

		// current range
		int range = 0;
		
		// flares (for MFD)
		if( ps->ammo[WP_FLARE+8] > 0 ) {
			flares = ps->ammo[WP_FLARE];
		} else {
			flares = -1;
		}

		if( radarmode & OO_RADAR_AIR ) range = availableVehicles[vehicle].radarRange;
		else if( radarmode & OO_RADAR_GROUND ) range = availableVehicles[vehicle].radarRange2;

		if( cg.RADARRangeSetting && range ) {
			range /= (2 * cg.RADARRangeSetting);
		}

		// draw background
		refExport.SetColor( HUDColors[cg.MFDColor] );
		CGame::drawPic( x, y, width, height, cgs.media.HUDrwr );
		refExport.SetColor( nullptr );
		// draw contents
		if( radarmode & OO_RADAR_AIR ) {
			CGame::drawRadarSymbols_AIR_new(vehicle, range, x+60, y+60);
			Com_sprintf(buffer, 15, "%d", range);
			CGame::drawString_MFQ3_R( x+122, y+14, buffer, HUDColors[cg.MFDColor], 0);
			strcpy( mode, "AIR" );
		} else if( radarmode & OO_RADAR_GROUND ) {
			CGame::drawRadarSymbols_GROUND_new(vehicle, range, x+60, y+60);
			Com_sprintf(buffer, 15, "%d", range);
			CGame::drawString_MFQ3_R( x+122, y+14, buffer, HUDColors[cg.MFDColor], 0);
			strcpy( mode, "GND" );
		} else if( availableVehicles[vehicle].radarRange || 
				   availableVehicles[vehicle].radarRange2 ) {
			strcpy( mode, "OFF" );
		}
		CGame::drawString_MFQ3( x+4, y+14, mode, HUDColors[cg.MFDColor], 0);
		// draw flares
		if( flares >= 0 ) {
			Com_sprintf(buffer, 6, "%d", flares);
			CGame::drawString_MFQ3_R( x+122, y+114, buffer, HUDColors[cg.MFDColor], 0);
		}
	} else if( mode == MFD_STATUS ) {
		int		fuel;
		// fuel (for MFD)
		fuel = ps->stats[STAT_FUEL];
		if( (availableVehicles[vehicle].cat & CAT_PLANE) ||
			(availableVehicles[vehicle].cat & CAT_HELO) ||
			(availableVehicles[vehicle].cat & CAT_BOAT) ) {
			fuel *= 100;
		}
		CGame::drawString_MFQ3( x+4, y+14, "STATUS:", HUDColors[cg.MFDColor], 0);
		CGame::drawString_MFQ3( x+4, y+20, "------", HUDColors[cg.MFDColor], 0);
		CGame::drawString_MFQ3( x+4, y+30, "GEAR:", HUDColors[cg.MFDColor], 0);
		CGame::drawString_MFQ3_R( x+122, y+30, (onoff & OO_GEAR ? "DOWN" : "UP"), HUDColors[cg.MFDColor], 0);
		CGame::drawString_MFQ3( x+4, y+40, "BRAKES:", HUDColors[cg.MFDColor], 0);
		CGame::drawString_MFQ3_R( x+122, y+40, (onoff & OO_SPEEDBRAKE ? "ON" : "OFF"), HUDColors[cg.MFDColor], 0);
		CGame::drawString_MFQ3( x+4, y+50, "WPNBAYS:", HUDColors[cg.MFDColor], 0);
		CGame::drawString_MFQ3_R( x+122, y+50, (onoff & OO_WEAPONBAY ? "OPEN" : "CLSD"), HUDColors[cg.MFDColor], 0);
		CGame::drawString_MFQ3( x+4, y+60, "AUTOPILOT:", HUDColors[cg.MFDColor], 0);
		CGame::drawString_MFQ3_R( x+122, y+60, "O/S", HUDColors[cg.MFDColor], 0);
		CGame::drawString_MFQ3( x+4, y+80, "FUEL:", HUDColors[cg.MFDColor], 0);
		Com_sprintf(buffer, 6, "%d", fuel);
		CGame::drawString_MFQ3_R( x+122, y+80, buffer, HUDColors[cg.MFDColor], 0);
		if( availableVehicles[vehicle].flags & VF_STEALTH ) {
			int left = ( ps->timers[TIMER_REVEAL] - cg.snap->serverTime + 999 ) / 1000;
			CGame::drawString_MFQ3( x+4, y+90, "STEALTH:", HUDColors[cg.MFDColor], 0);
			if( left > 0 ) {
				Com_sprintf(buffer, 6, "%dS", left);
				CGame::drawString_MFQ3_R( x+122, y+90, buffer, HUDColors[cg.MFDColor], 0);
			} else {
				CGame::drawString_MFQ3_R( x+122, y+90, "ON", HUDColors[cg.MFDColor], 0);
			}
		}
	} else if( mode == MFD_INVENTORY ) {
		char	invline[33];
		int		i;
		CGame::drawString_MFQ3( x+4, y+14, "INVENTORY:", HUDColors[cg.MFDColor], 0);
		CGame::drawString_MFQ3( x+4, y+20, "_________", HUDColors[cg.MFDColor], 0);

		y = 382;

		for( i = 0; i < 8; i++ ) {
			// if weapon available
			if( ps->ammo[i+8] ) {
				const char* actualstring;
				if( (availableVehicles[vehicle].cat & CAT_GROUND) ||
					(availableVehicles[vehicle].cat & CAT_BOAT) ) {
					actualstring = availableWeapons[availableVehicles[vehicle].weapons[i]].shortName2;
				} else {
					actualstring = availableWeapons[availableVehicles[vehicle].weapons[i]].shortName;
				}
				Com_sprintf( buffer, 5, "%d", ps->ammo[i] );
				CGame::drawString_MFQ3_R( x+36, y, buffer, HUDColors[cg.MFDColor], 0);
				Com_sprintf( invline, 32, "%c    %s", (i == selweap ? '*' : ' '), actualstring );
				CGame::drawString_MFQ3( x+4, y, invline, HUDColors[cg.MFDColor], 0);
				y += 10;
			}
			if( i == 0 || i == 6 ) y+=4; 
		}
	}
	else if( mode == MFD_CAMERA )
	{
		CGame::hUD_Camera(mfdnum, vehicle);
		if( targetrange >= 0 )
		{
			Com_sprintf(buffer, 15, "RANGE: %d", targetrange);
			CGame::drawString_MFQ3( x+6, y+16, buffer, HUDColors[cg.MFDColor], 0);
			CGame::drawHUDPic( x+48, y+48, 32, 32, cgs.media.HUDreticles[HR_TARGET_ENEMY], HUDColors[HUD_GREEN] );
		}
		else
		{
			CGame::drawHUDPic( x+48, y+48, 32, 32, cgs.media.HUDreticles[HR_GUIDED_WHITE], HUDColors[HUD_WHITE] );
		}
	}
	else if( mode == MFD_INFO )
	{
		int	value;
		CGame::drawString_MFQ3( x+4, y+14, "FLIGHTDATA:", HUDColors[cg.MFDColor], 0);
		CGame::drawString_MFQ3( x+4, y+20, "----------", HUDColors[cg.MFDColor], 0);
		CGame::drawString_MFQ3( x+4, y+30, "HEADING:", HUDColors[cg.MFDColor], 0);
		CGame::drawString_MFQ3( x+4, y+40, "TGT HDG:", HUDColors[cg.MFDColor], 0);
		CGame::drawString_MFQ3( x+4, y+54, "SPEED:", HUDColors[cg.MFDColor], 0);
		CGame::drawString_MFQ3( x+4, y+64, "ALTITUDE:", HUDColors[cg.MFDColor], 0);
		CGame::drawString_MFQ3( x+4, y+78, "POS X:", HUDColors[cg.MFDColor], 0);
		CGame::drawString_MFQ3( x+4, y+88, "POS Y:", HUDColors[cg.MFDColor], 0);
		CGame::drawString_MFQ3( x+4, y+102, "THROTTLE:", HUDColors[cg.MFDColor], 0);
		CGame::drawString_MFQ3( x+4, y+112, "HEALTH:", HUDColors[cg.MFDColor], 0);
		value = 360 - static_cast<int>(ps->vehicleAngles[1]);
		if( value <= 0 ) value += 360;
			Com_sprintf(buffer, 5, "%d", value);
			CGame::drawString_MFQ3_R( x+122, y+30, buffer, HUDColors[cg.MFDColor], 0);
		if( targetheading >= 0 ) {
			Com_sprintf(buffer, 5, "%d", targetheading);
			CGame::drawString_MFQ3_R( x+122, y+40, buffer, HUDColors[cg.MFDColor], 0);
		} else {
			CGame::drawString_MFQ3_R( x+122, y+40, "---", HUDColors[cg.MFDColor], 0);
		}
		value = ps->speed/10;
		Com_sprintf(buffer, 7, "%d", value);
		CGame::drawString_MFQ3_R( x+122, y+54, buffer, HUDColors[stallcolor], 0);
		Com_sprintf(buffer, 7, "%d", altitude);
		CGame::drawString_MFQ3_R( x+122, y+64, buffer, HUDColors[cg.MFDColor], 0);
		Com_sprintf(buffer, 7, "%d", static_cast<int>(ps->origin[0]));
		CGame::drawString_MFQ3_R( x+122, y+78, buffer, HUDColors[cg.MFDColor], 0);
		Com_sprintf(buffer, 7, "%d", static_cast<int>(ps->origin[1]));
		CGame::drawString_MFQ3_R( x+122, y+88, buffer, HUDColors[cg.MFDColor], 0);
		value = (100*ps->stats[STAT_HEALTH]/ps->stats[STAT_MAX_HEALTH]);
		if( value > 100 ) value = 100;	
		Com_sprintf(buffer, 7, "%d", ps->throttle*10);
		CGame::drawString_MFQ3_R( x+122, y+102, buffer, HUDColors[cg.MFDColor], 0);
		Com_sprintf(buffer, 7, "%d", value);
		CGame::drawString_MFQ3_R( x+122, y+112, buffer, HUDColors[cg.MFDColor], 0);
	}
}




/*
================
CGame::draw_AltTape

================
*/
void CGame::draw_AltTape( int value ) {
	int			scale = 500;
	int			value2, visible1, visible2, visible3, visible4, visible5;
	float		offset;
	float		x, y, width, height;
	float		scaledmaxoff = 0.125f/scale;
	bool	top, bottom;
	char		buffer[12];

		// find offset on alt tape
	value2 = value - scale * 2;
	value2 = value2%scale;
	if( value2 < 0 ) value2 += scale;
	offset = 0.125f - scaledmaxoff*value2;
		// draw alt tape
	x = 584;
	y = 46;
	width = 16;
	height = 256;
	refExport.SetColor( HUDColors[cg.HUDColor] );
	CGame::adjustFrom640( &x, &y, &width, &height );
	refExport.DrawStretchPic( x, y, width, height, 0, 0.125f+offset, 1, 0.625f+offset, cgs.media.HUDalt );
	refExport.SetColor( nullptr );
		// alt indicater
	x = 578;
	y = 171;
	width = height = 8;
	CGame::drawHUDPic( x, y, width, height, cgs.media.HUDind_v_r, HUDColors[cg.HUDColor] );
		// draw alt value box
	x = 585;
	y = 28;
	width = 52;
	height = 16;
	CGame::drawHUDPic( x, y, width, height, cgs.media.HUDvaluebox2, HUDColors[cg.HUDColor] );
		// draw alt
	Com_sprintf(buffer, 7, "%d", value);
	CGame::drawString_MFQ3_R( 626, 32, buffer, HUDColors[cg.HUDColor], 0);
	
		// find visible alt numbers
	visible3 = ((value+(scale/2))/scale);
	visible3 *= scale;
	visible2 = visible3 - scale;
	visible1 = visible2 - scale;
	visible4 = visible3 + scale;
	visible5 = visible4 + scale;
	value2 = value - visible3;
	if( value2 < 0 && value2 >= -scale/2 ) {
		top = false;
		bottom = true;
	} else if( value2 > 0 && value2 <= scale/2 ) {
		top = true;
		bottom = false;
	} else {
		top = bottom = false;
	}
		// draw visible alt numbers
	Com_sprintf(buffer, 11, "%.1f", static_cast<float>(visible3)/100 );
	CGame::drawString_MFQ3( 596, 171+(value2*64/scale), buffer, HUDColors[cg.HUDColor], 0);
	if( visible2 >= 0 ) {
		value2 = value - visible2;
		Com_sprintf(buffer, 11, "%.1f", static_cast<float>(visible2)/100 );
		CGame::drawString_MFQ3( 596, 171+(value2*64/scale), buffer, HUDColors[cg.HUDColor], 0);
		if( bottom && visible1 >= 0 ) {
			value2 = value - visible1;
			Com_sprintf(buffer, 11, "%.1f", static_cast<float>(visible1)/100 );
			CGame::drawString_MFQ3( 596, 171+(value2*64/scale), buffer, HUDColors[cg.HUDColor], 0);
		}
	}
	value2 = value - visible4;
	Com_sprintf(buffer, 11, "%.1f", static_cast<float>(visible4)/100 );
	CGame::drawString_MFQ3( 596, 171+(value2*64/scale), buffer, HUDColors[cg.HUDColor], 0);
	if( top ) {
		value2 = value - visible5;
		Com_sprintf(buffer, 11, "%.1f", static_cast<float>(visible5)/100 );
		CGame::drawString_MFQ3( 596, 171+(value2*64/scale), buffer, HUDColors[cg.HUDColor], 0);
	}
}

/*
================
CGame::draw_SpeedTape

================
*/
void CGame::draw_SpeedTape( int value, int stallspeed, int gearspeed, int scale ) {
	int			value2, visible1, visible2, visible3, visible4, visible5;
	float		offset;
	float		x, y, width, height;
	float		scaledmaxoff = 0.125f/scale;
	bool	top, bottom;
	char		buffer[12];

		// find offset on speed tape
	value2 = value - scale * 2;
	value2 = value2%scale;
	if( value2 < 0 ) value2 += scale;
	offset = 0.125f - scaledmaxoff*value2;
		// draw speed tape
	x = 41;
	y = 46;
	width = 16;
	height = 256;
	refExport.SetColor( HUDColors[cg.HUDColor] );
	CGame::adjustFrom640( &x, &y, &width, &height );
	refExport.DrawStretchPic( x, y, width, height, 0, 0.125f+offset, 1, 0.625f+offset, cgs.media.HUDspeed );
	refExport.SetColor( nullptr );
		// speed indicater
	x = 55;
	y = 171;
	width = height = 8;
	CGame::drawHUDPic( x, y, width, height, cgs.media.HUDind_v, HUDColors[cg.HUDColor] );
		// draw speed value box
	x = 3;
	y = 28;
	width = 52;
	height = 16;
	CGame::drawHUDPic( x, y, width, height, cgs.media.HUDvaluebox2, HUDColors[cg.HUDColor] );
		// draw speed
	Com_sprintf(buffer, 7, "%d", value);
	CGame::drawString_MFQ3_R( 45, 32, buffer, HUDColors[cg.HUDColor], 0);
		// find visible speed numbers
	visible3 = ((value+(scale/2))/scale);
	visible3 *= scale;
	visible2 = visible3 - scale;
	visible1 = visible2 - scale;
	visible4 = visible3 + scale;
	visible5 = visible4 + scale;
	value2 = value - visible3;
	if( value2 < 0 && value2 >= -scale/2 ) {
		top = false;
		bottom = true;
	} else if( value2 > 0 && value2 <= scale/2 ) {
		top = true;
		bottom = false;
	} else {
		top = bottom = false;
	}
		// draw visible speed numbers
	Com_sprintf(buffer, 7, "%d", visible3);
	CGame::drawString_MFQ3_R( 46, 171+(value2*64/scale), buffer, HUDColors[cg.HUDColor], 0);
	if( visible2 >= 0 ) {
		value2 = value - visible2;
		Com_sprintf(buffer, 7, "%d", visible2);
		CGame::drawString_MFQ3_R( 46, 171+(value2*64/scale), buffer, HUDColors[cg.HUDColor], 0);
		if( bottom && visible1 >= 0 ) {
			value2 = value - visible1;
			Com_sprintf(buffer, 7, "%d", visible1);
			CGame::drawString_MFQ3_R( 46, 171+(value2*64/scale), buffer, HUDColors[cg.HUDColor], 0);
		}
	}
	value2 = value - visible4;
	Com_sprintf(buffer, 7, "%d", visible4);
	CGame::drawString_MFQ3_R( 46, 171+(value2*64/scale), buffer, HUDColors[cg.HUDColor], 0);
	if( top ) {
		value2 = value - visible5;
		Com_sprintf(buffer, 7, "%d", visible5);
		CGame::drawString_MFQ3_R( 46, 171+(value2*64/scale), buffer, HUDColors[cg.HUDColor], 0);
	}
		// gearspeed
	if( gearspeed > 0 ) {
		value2 = value - gearspeed;
		if( value2 > -(scale*2) && value2 < (scale*2) ) {
			x = 55;
			y = 171+(value2*64/scale);
			width = height = 8;
			CGame::drawHUDPic( x, y, width, height, cgs.media.HUDcaret_v_g_l, HUDColors[cg.HUDColor] );
		}
	}
		// stallspeed
	if( stallspeed > 0 ) {
		value2 = value - stallspeed;
		if( value2 > -(scale*2) && value2 < (scale*2) ) {
			x = 55;
			y = 171+(value2*64/scale);
			width = height = 8;
			CGame::adjustFrom640( &x, &y, &width, &height );
			refExport.DrawStretchPic( x, y, width, height, 0, 0, 1, 1, cgs.media.HUDcaret_v_r_l );
		}
	}
}


/*
================
CGame::draw_HeadingTape

================
*/
void CGame::draw_HeadingTape( int value, int targetheading ) {

	float		x, y, width, height;
	float		offset;
	int			value2, visible1, visible2, visible3;
	bool	left, right;
	char		buffer[8];

		// find offset on heading tape
	value2 = value - 35;
	value2 = value2%10;
	if( value2 < 0 ) value2 += 10;
	offset = 0.125f - 0.0125f*value2;
		// draw heading tape
	x = 96;
	y = 10;
	width = 448;
	height = 16;
	refExport.SetColor( HUDColors[cg.HUDColor] );
	CGame::adjustFrom640( &x, &y, &width, &height );
	refExport.DrawStretchPic( x, y, width, height, 0.125f-offset, 0, 1-offset, 1, cgs.media.HUDheading );
	refExport.SetColor( nullptr );
		// draw heading value box
	x = 304;
	y = 28;
	width = 32;
	height = 16;
	CGame::drawHUDPic( x, y, width, height, cgs.media.HUDvaluebox, HUDColors[cg.HUDColor] );
		// draw heading
	Com_sprintf(buffer, 7, "%d", value);
	CGame::drawString_MFQ3_R( 332, 32, buffer, HUDColors[cg.HUDColor], 0);
		// find visible heading numbers
	visible2 = (((value+15)/10));
	if( (visible2%3) ) {
		visible2--;
		if( (visible2%3) ) {
			visible2--;
		}
	}
	visible2 *= 10;
	if( visible2 <= 0 ) visible2 += 360;
	visible1 = visible2 - 30;
	if( visible1 <= 0 ) visible1 += 360;
	visible3 = visible2 + 30;
	if( visible3 > 360 ) visible3 -= 360;
	value2 = value - visible2;
	if( value2 < -180 ) value2 += 360;
	if( value2 < -5 ) {
		left = true;
		right = false;
	} else if( value2 > 5 ) {
		left = false;
		right = true;
	} else {
		right = left = true;
	}
		// draw visible heading numbers
	Com_sprintf(buffer, 7, "%d", visible2);
	CGame::drawString_MFQ3_R( 330-(value2*64/10), 6, buffer, HUDColors[cg.HUDColor], 0);
	if( left ) {
		value2 = value - visible1;
		if( value2 < 0 ) value2 += 360;
		Com_sprintf(buffer, 7, "%d", visible1);
		CGame::drawString_MFQ3_R( 330-(value2*64/10), 6, buffer, HUDColors[cg.HUDColor], 0);
	}
	if( right ) {
		value2 = value - visible3;
		if( value2 > 0 ) value2 -= 360;
		Com_sprintf(buffer, 7, "%d", visible3);
		CGame::drawString_MFQ3_R( 330-(value2*64/10), 6, buffer, HUDColors[cg.HUDColor], 0);
	}

		// heading indicater
	x = 316;
	y = 24;
	width = height = 8;
	CGame::drawHUDPic( x, y, width, height, cgs.media.HUDind_h, HUDColors[cg.HUDColor] );

		// heading caret
	if( targetheading > 0 && targetheading <= 360 ) {
		value2 = value - targetheading;
		if( value2 < -180 ) value2 += 360;
		else if( value2 > 180 ) value2 -= 360;
		if( value2 < -35 ) value2 = -35;
		if( value2 > 35 ) value2 = 35;
		x = 316-(value2*64/10);
		y = 24;
		width = height = 8;
		CGame::drawHUDPic( x, y, width, height, cgs.media.HUDcaret_h, HUDColors[cg.HUDColor] );
	}
}

/*
================
CG_DrawStatusBar_MFQ3

================
*/
void CGame::drawStatusBar_MFQ3_new( ) {
	ClientEntity	*cent;
	playerState_t	*ps;
	int			value, value2;
	int			vehicle = cgs.clientinfo[cg.predictedPlayerState.clientNum].vehicle;
	int			targetheading, targetrange, altitude = 0, stallcolor;
	int			speed, stallspeed = availableVehicles[vehicle].stallspeed;


	if ( cg_drawStatus.integer == 0 ) {
		return;
	}

	// aiming/targetting reticles
	CGame::draw_Reticles();

	cent = &cg_entities[cg.snap->ps.clientNum];
	ps = &cg.snap->ps;
	speed = ps->speed/10;

	// calc target range and heading
	if( ps->stats[STAT_LOCKINFO] & LI_TRACKING ) {
		ClientEntity* target = &cg_entities[cent->currentState.tracktarget];
		Vec3 dir, angles;
		if( target->currentState.eType == ET_EXPLOSIVE ) {
			VectorSubtract( cgs.inlineModelMidpoints[target->currentState.modelindex], cent->lerpOrigin, dir );
		} else {
			dir = target->lerpOrigin - cent->lerpOrigin;
		}
		targetrange = VectorNormalize( dir );
		vectoangles( dir, angles );
		targetheading = 360 - angles[1];
		if( targetheading <= 0 ) targetheading += 360;
	} else {
		targetheading = -1;
		targetrange = -1;
	}

	// heading
	if( hud_heading.integer ) {
		value = 360 - static_cast<int>(ps->vehicleAngles[1]);
		if( value <= 0 ) value += 360;
		CGame::draw_HeadingTape( value, targetheading );
	}

	// Not for LQM's
	if(!(availableVehicles[vehicle].cat & CAT_LQM))
	{
		// speed
		if( hud_speed.integer ) {
			if( (availableVehicles[vehicle].cat & CAT_GROUND) || 
				(availableVehicles[vehicle].cat & CAT_BOAT) ) value = 10;
			else value = 50;
			CGame::setScreenPlacement( PLACE_LEFT );
			CGame::draw_SpeedTape( ps->speed/10, availableVehicles[vehicle].stallspeed,
					availableVehicles[vehicle].stallspeed * SPEED_GREEN_ARC, value );
			CGame::setScreenPlacement( PLACE_CENTER );
		}

		// altitude (not for ground-vehicles)
		if( (hud_altitude.integer || cg.Mode_MFD[MFD_1] == MFD_INFO || cg.Mode_MFD[MFD_2] == MFD_INFO) &&
			!(availableVehicles[vehicle].cat & CAT_GROUND) && !(availableVehicles[vehicle].cat & CAT_BOAT) )
		{
			trace_t	tr;
			Vec3	start, end;
			VectorCopy( ps->origin, start );
			start[2] += availableVehicles[vehicle].mins[2];
			end = start;
			end[2] -= 20000;
			CGame::trace( &tr, start, vec3_origin, vec3_origin, end, cg.snap->ps.clientNum, MASK_SOLID|MASK_WATER );
			altitude = static_cast<int>(tr.fraction * 20000);
			CGame::setScreenPlacement( PLACE_RIGHT );
			CGame::draw_AltTape(altitude);
			CGame::setScreenPlacement( PLACE_CENTER );
		}

		// stall related
		if( cent->currentState.ONOFF & OO_HOVER ) stallcolor = HUD_GREEN;
		else if( speed <= stallspeed || (cent->currentState.ONOFF & OO_STALLED) ) stallcolor = HUD_RED;
		else if( speed <= stallspeed * 1.25 ) stallcolor = HUD_YELLOW;
		else stallcolor = HUD_GREEN;

		// mfd 1
		if( hud_mfd.integer ) {
			CGame::setScreenPlacement( PLACE_LEFT );
			cent->draw_MFD( MFD_1, vehicle, targetrange, targetheading, altitude, ps, stallcolor );
			CGame::setScreenPlacement( PLACE_CENTER );
		}

		// mfd 2
		if( hud_mfd2.integer ) {
			CGame::setScreenPlacement( PLACE_RIGHT );
			cent->draw_MFD( MFD_2, vehicle, targetrange, targetheading, altitude, ps, stallcolor );
			CGame::setScreenPlacement( PLACE_CENTER );
		}

		// solid middle section
		if( ps->stats[STAT_MAX_HEALTH] ) {
			value = (100*ps->stats[STAT_HEALTH]/ps->stats[STAT_MAX_HEALTH]);
		} else value = 0;
		if( value > 100 ) value = 100;
		if( hud_center.integer ) {
			CGame::draw_Center(vehicle, value, ps->throttle);
		}

		// additional HUD info: health and throttle (redundant)
		CGame::draw_Redundant(vehicle, value, ps->throttle, ps->ammo, cent->currentState.weaponNum );

		// GPS
		if( cg.GPS ) {
			value = static_cast<int>(ps->origin[0]);
			value2 = static_cast<int>(ps->origin[1]);
			CGame::draw_Coords( value, value2 );
		}
		
		// stallwarning
		if( (ps->speed/10 <= availableVehicles[vehicle].stallspeed*1.5 || (cent->currentState.ONOFF & OO_STALLED)) &&
			!(cent->currentState.ONOFF & (OO_LANDED|OO_HOVER)) && ps->stats[STAT_HEALTH] > 0 && 
			// only an aeroplane stalls: a ground vehicle uses the same flag for going backwards, and is "not
			// landed" whenever its wheels leave the ground
			(availableVehicles[vehicle].cat & CAT_PLANE) ) {
			float stallscale = 1.0f;
			if( speed >= stallspeed && !(cent->currentState.ONOFF & OO_STALLED) ) stallscale = 2.0f - (static_cast<float>(speed)/static_cast<float>(stallspeed));
			cgUtils.drawStringNew( 320, 360, stallscale, HUDColors[stallcolor], "STALL!", 0, 0, 3, CENTRE_JUSTIFY );
		}

		// lock warning
		if( ps->stats[STAT_LOCKINFO] & LI_BEING_LAUNCHED ) {
			cgUtils.drawStringNew( 320, 60, 0.8f, HUDColors[HUD_RED], "LAUNCH!", 0, 0, 3, CENTRE_JUSTIFY );
		} else if( ps->stats[STAT_LOCKINFO] & LI_BEING_LOCKED ) {
			cgUtils.drawStringNew( 320, 60, 1.0f, HUDColors[HUD_YELLOW], "LOCK!", 0, 0, 3, CENTRE_JUSTIFY );
		}
	}

	// cleanup
	cg.radarTargets = 0;
}

