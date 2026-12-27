/*
===========================================================================
Copyright (C) 1999-2005 Id Software, Inc.

This file is part of Quake III Arena source code.

Quake III Arena source code is free software; you can redistribute it
and/or modify it under the terms of the GNU General Public License as
published by the Free Software Foundation; either version 2 of the License,
or (at your option) any later version.

Quake III Arena source code is distributed in the hope that it will be
useful, but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with Quake III Arena source code; if not, write to the Free Software
Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA  02110-1301  USA
===========================================================================
*/

#include "../game/q_shared.h"
#include "../qcommon/qcommon.h"
#include "client.h"

/*
=================
CL_Netchan_TransmitNextFragment
=================
*/
static bool CL_Netchan_TransmitNextFragment(NetChannel *chan)
{
	if(chan->unsentFragments())
	{
		chan->transmitNextFragment();
		return true;
	}
	
	return false;
}

/*
===============
Client::netchan_Transmit
================
*/
void Client::netchan_Transmit( NetChannel *chan, Message* msg ) {
	msg->writeByte( clc_EOF );

	chan->transmit( msg->size(), msg->data() );
	
	// Transmit all fragments without delay
	while(CL_Netchan_TransmitNextFragment(chan))
	{
		Common::dPrintf("WARNING: #462 unsent fragments (not supposed to happen!)\n");
	}
}

/*
=================
Client::netchan_Process
=================
*/
bool Client::netchan_Process( NetChannel *chan, Message *msg ) {
	int ret;

	ret = chan->process( msg );
	if (!ret)
		return false;

	return true;
}
