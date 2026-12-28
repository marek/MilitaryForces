#pragma once

struct DrawInfo_GV_t;

// What a rocket throws out behind its launcher vehicle: flame, a wave of dust and debris, and a cloud of smoke.
// Visual only
class RocketBlast
{
public:
	static void		clear();
	static void		fired( int entity );
	static void		blow( int entity, int client, const DrawInfo_GV_t& drawn );
};
