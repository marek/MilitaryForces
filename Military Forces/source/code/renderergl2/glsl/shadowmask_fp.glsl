uniform sampler2D u_ScreenDepthMap;

uniform sampler2DShadow u_ShadowMap;
#if defined(USE_SHADOW_CASCADE)
uniform sampler2DShadow u_ShadowMap2;
uniform sampler2DShadow u_ShadowMap3;
uniform sampler2DShadow u_ShadowMap4;
uniform sampler2DShadow u_ShadowMap5;
#endif

uniform mat4      u_ShadowMvp;
#if defined(USE_SHADOW_CASCADE)
uniform mat4      u_ShadowMvp2;
uniform mat4      u_ShadowMvp3;
uniform mat4      u_ShadowMvp4;
uniform mat4      u_ShadowMvp5;
#endif

uniform vec3   u_ViewOrigin;
uniform vec4   u_ViewInfo; // zfar / znear, zfar

varying vec2   var_DepthTex;
varying vec3   var_ViewDir;

// depth is GL_DEPTH_COMPONENT24
// so the maximum error is 1.0 / 2^24
#define DEPTH_MAX_ERROR 0.000000059604644775390625

// texels, avoids self-shadowing on two-sided surfaces
#define BIAS 1.5

// share of a cascade
#define BLEND 0.12

float shadowAt(const sampler2DShadow shadowmap, const vec2 st, const float dist)
{
	return shadow2D(shadowmap, vec3(st, dist));
}

// 5 texel tent in 9 bilinear samples
float tent(const sampler2DShadow shadowmap, const vec2 st, const float dist)
{
	vec2 at = st * r_shadowMapSize;
	vec2 base = floor(at + vec2(0.5));
	vec2 f = at + vec2(0.5) - base;
	base = (base - vec2(0.5)) / r_shadowMapSize;

	vec2 w0 = 4.0 - 3.0 * f;
	vec2 w2 = 1.0 + 3.0 * f;
	vec2 o0 = ((3.0 - 2.0 * f) / w0 - 2.0) / r_shadowMapSize;
	vec2 o1 = ((3.0 + f) / 7.0) / r_shadowMapSize;
	vec2 o2 = (f / w2 + 2.0) / r_shadowMapSize;

	float sum = w0.x * w0.y * shadowAt(shadowmap, base + o0, dist);
	sum += 7.0  * w0.y * shadowAt(shadowmap, base + vec2(o1.x, o0.y), dist);
	sum += w2.x * w0.y * shadowAt(shadowmap, base + vec2(o2.x, o0.y), dist);
	sum += w0.x * 7.0  * shadowAt(shadowmap, base + vec2(o0.x, o1.y), dist);
	sum += 49.0        * shadowAt(shadowmap, base + o1, dist);
	sum += w2.x * 7.0  * shadowAt(shadowmap, base + vec2(o2.x, o1.y), dist);
	sum += w0.x * w2.y * shadowAt(shadowmap, base + vec2(o0.x, o2.y), dist);
	sum += 7.0  * w2.y * shadowAt(shadowmap, base + vec2(o1.x, o2.y), dist);
	sum += w2.x * w2.y * shadowAt(shadowmap, base + o2, dist);
	return sum / 144.0;
}

// place: -1 to 1 in the cascade's box
float shadowIn(const sampler2DShadow shadowmap, const vec3 place)
{
	vec3 st = place * 0.5 + vec3(0.5);
	st.z -= BIAS / r_shadowMapSize;
#if defined(USE_SHADOW_FILTER2)
	const float aside = 1.25 / r_shadowMapSize;
	return 0.25 * (tent(shadowmap, st.xy + vec2(-aside, -aside), st.z) + tent(shadowmap, st.xy + vec2(aside, -aside), st.z)
		+ tent(shadowmap, st.xy + vec2(-aside, aside), st.z) + tent(shadowmap, st.xy + vec2(aside, aside), st.z));
#elif defined(USE_SHADOW_FILTER)
	return tent(shadowmap, st.xy, st.z);
#else
	return shadowAt(shadowmap, st.xy, st.z);
#endif
}

float insideOf(const vec3 place)
{
	vec3 edge = abs(place);
	return clamp((1.0 - max(edge.x, max(edge.y, edge.z))) / BLEND, 0.0, 1.0);
}

float getLinearDepth(sampler2D depthMap, vec2 tex, float zFarDivZNear)
{
	float sampleZDivW = texture2D(depthMap, tex).r - DEPTH_MAX_ERROR;
	return 1.0 / mix(zFarDivZNear, 1.0, sampleZDivW);
}

void main()
{
	float result = 1.0;

	float depth = getLinearDepth(u_ScreenDepthMap, var_DepthTex, u_ViewInfo.x);
	vec4 pos = vec4(u_ViewOrigin + var_ViewDir * (depth - 0.5 / u_ViewInfo.x), 1.0);

	if (depth < 0.999)
	{
#if defined(USE_SHADOW_CASCADE)
		vec3 place = (u_ShadowMvp * pos).xyz;
		float inside = insideOf(place);
		float left = 1.0 - inside;
		result = inside > 0.0 ? inside * shadowIn(u_ShadowMap, place) : 0.0;

		if (left > 0.0)
		{
			place = (u_ShadowMvp2 * pos).xyz;
			inside = insideOf(place) * left;
			left -= inside;
			if (inside > 0.0)
				result += inside * shadowIn(u_ShadowMap2, place);
		}
		if (left > 0.0)
		{
			place = (u_ShadowMvp3 * pos).xyz;
			inside = insideOf(place) * left;
			left -= inside;
			if (inside > 0.0)
				result += inside * shadowIn(u_ShadowMap3, place);
		}
		if (left > 0.0)
		{
			place = (u_ShadowMvp4 * pos).xyz;
			inside = insideOf(place) * left;
			left -= inside;
			if (inside > 0.0)
				result += inside * shadowIn(u_ShadowMap4, place);
		}
		if (left > 0.0)
		{
			place = (u_ShadowMvp5 * pos).xyz;
			inside = insideOf(place) * left;
			result += left - inside;
			if (inside > 0.0)
				result += inside * shadowIn(u_ShadowMap5, place);
		}
#else
		vec3 place = (u_ShadowMvp * pos).xyz;
		result = mix(1.0, shadowIn(u_ShadowMap, place), insideOf(place));
#endif
	}

	gl_FragColor = vec4(vec3(result), 1.0);
}
