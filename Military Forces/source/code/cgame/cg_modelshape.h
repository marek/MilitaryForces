#ifndef __CG_MODELSHAPE_H__
#define __CG_MODELSHAPE_H__

#include "../game/q_shared.h"
#include <optional>

// Finds places on a vehicle by measuring its model, so that effects need no typed-in positions
class ModelShape
{
public:
	// the hull at a given height: x of its rear end and front end, and half its width, in units
	struct Waterline
	{
		float	back = 0, front = 0, half = 0;
	};
	static std::optional<Waterline> waterline( const char* model, float height );

	// rear corners of the two wing tips, each in the coordinates of its own wing model
	struct WingTips
	{
		Vec3	left, right;
	};
	// pass the same model twice if the wings are fixed
	static std::optional<WingTips> wingTips( const char* leftModel, const char* rightModel );
};

#endif
