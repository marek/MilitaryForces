#include "cg_local.h"
#include "cg_dustcolour.h"
#include "cg_groundcover.h"
#include <algorithm>
#include <array>
#include <iterator>
#include <optional>
#include <vector>

namespace
{
	constexpr int layers = 2;
	constexpr float paler = 0.3f;							// how much white is mixed into the ground colour, 0 to 1
	constexpr float leastLight = 0.5f, lightOfGround = 0.6f;	// dust brightness = leastLight + lightOfGround * ground brightness

	const Vec3 plain[] = {
		/* UNSAID   */ Vec3( 0.50f, 0.48f, 0.45f ),
		/* SAND     */ Vec3( 0.93f, 0.84f, 0.70f ),
		/* EARTH    */ Vec3( 0.70f, 0.61f, 0.50f ),
		/* SNOW     */ Vec3( 0.94f, 0.95f, 0.96f ),
		/* GRASS    */ Vec3( 0.59f, 0.58f, 0.41f ),
		/* CONCRETE */ Vec3( 0.60f, 0.58f, 0.55f ),
		/* ROCK     */ Vec3( 0.57f, 0.55f, 0.51f ),
		/* METAL    */ Vec3( 0.50f, 0.48f, 0.45f ),
	};
	static_assert( std::size( plain ) == static_cast<size_t>( GroundKind::COUNT ) );

	std::vector<std::array<std::optional<Vec3>, layers>> dustOf;	// colours per ground shader and layer

	std::optional<Vec3> dustOfPicture( const char* shader, int layer )
	{
		vec3_t ground;
		if( !refExport.ShaderColour( shader, layer, ground ) )
			return {};
		const float lightest = std::max( { ground[0], ground[1], ground[2] } );
		if( lightest <= 0.0f )
			return {};
		const float light = std::min( leastLight + lightOfGround * lightest, 1.0f );
		Vec3 dust;
		for( int i = 0; i < 3; ++i )
			dust[i] = light * ( paler + ( 1.0f - paler ) * ground[i] / lightest );
		return dust;
	}
}

void DustColours::load()
{
	dustOf.clear();
	for( const std::string& shader : GroundCoverMap::shaders() )
	{
		auto& dust = dustOf.emplace_back();
		for( int layer = 0; layer < layers && !shader.empty(); ++layer )
			dust[layer] = dustOfPicture( shader.c_str(), layer );
	}
}

Vec3 DustColours::of( GroundKind kind, int shader, int layer )
{
	if( kind != GroundKind::GRASS && shader >= 0 && shader < static_cast<int>( dustOf.size() ) && dustOf[shader][layer] )
		return *dustOf[shader][layer];
	const size_t known = static_cast<size_t>( kind );
	return plain[known < std::size( plain ) ? known : 0];
}
