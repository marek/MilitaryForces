#ifndef TR_HAZE_H
#define TR_HAZE_H

// colour that a shader stage fades to in haze, depends on its blend mode
enum class HazeTint
{
	NONE,
	COLOUR,		// haze colour, for stages that cover the background
	BY_ALPHA,	// haze colour times alpha, for stages with premultiplied alpha
	BLACK,		// for stages that add light or darken the background by their colour
	WHITE,		// for stages that multiply the background
};

constexpr HazeTint hazeTintFor( unsigned long stateBits )
{
	const unsigned long src = stateBits & GLS_SRCBLEND_BITS, dst = stateBits & GLS_DSTBLEND_BITS;
	if( !src || ( src == GLS_SRCBLEND_ONE && dst == GLS_DSTBLEND_ZERO ) )
		return HazeTint::COLOUR;
	if( ( src == GLS_SRCBLEND_DST_COLOR && dst == GLS_DSTBLEND_ZERO ) || ( src == GLS_SRCBLEND_ZERO && dst == GLS_DSTBLEND_SRC_COLOR ) )
		return HazeTint::WHITE;
	if( src == GLS_SRCBLEND_DST_COLOR && dst == GLS_DSTBLEND_SRC_COLOR )
		return HazeTint::NONE;
	if( src == GLS_SRCBLEND_ONE && dst == GLS_DSTBLEND_ONE_MINUS_SRC_ALPHA )
		return HazeTint::BY_ALPHA;
	if( src == GLS_SRCBLEND_ONE || dst == GLS_DSTBLEND_ONE || dst == GLS_DSTBLEND_ONE_MINUS_SRC_COLOR )
		return HazeTint::BLACK;
	return HazeTint::COLOUR;
}

// false for the sky, the game draws its own haze there
constexpr bool hazeReaches( float sort )
{
	return sort >= SS_OPAQUE || sort <= SS_PORTAL;
}

#endif
