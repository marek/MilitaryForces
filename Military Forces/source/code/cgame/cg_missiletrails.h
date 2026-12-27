#pragma once

// Smoke trail of a missile: a ribbon through the points it passed, each point ages on its own
class MissileTrails
{
public:
	static void registerMedia();
	static void clear();
	static void follow( ClientEntity* missile, const weaponInfo_t* weapon );
	static void finish( int entity, const Vec3& place );
	static void addToScene();
};
