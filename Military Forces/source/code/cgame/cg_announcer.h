#ifndef __CG_ANNOUNCER_H__
#define __CG_ANNOUNCER_H__

class Announcer
{
public:
	static void		load();
	// call every frame, the player may have changed teams
	static void		update();
};

#endif
