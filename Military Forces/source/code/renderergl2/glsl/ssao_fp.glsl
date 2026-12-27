uniform sampler2D u_ScreenDepthMap;

uniform vec4   u_ViewInfo; // zfar / znear, zfar, 1 / screen size at depth 1

varying vec2   var_ScreenTex;

#define NUM_SAMPLES 9

// world units, 4.35 to the metre
#define RADIUS 8.0
#define REACH 3.0            // in radii
#define FADE_NEAR 500.0
#define FADE_FAR 1300.0      // the shade would darken fog in front of distant things

// sines, shallow terrain folds must not be shaded
#define RISE_NONE 0.65
#define RISE_FULL 0.95

float random( const vec2 p )
{
	return fract(sin(dot(p, vec2(12.9898, 78.233))) * 43758.5453);
}

// world units
vec3 viewPos( const vec2 tex )
{
	float sampleZDivW = texture2D(u_ScreenDepthMap, tex).r;
	float z = u_ViewInfo.y / mix(u_ViewInfo.x, 1.0, sampleZDivW);
	return vec3((tex - 0.5) / u_ViewInfo.zw * z, z);
}

// the side with the smaller depth change is the same surface
vec3 along( const vec3 pos, const vec2 tex, const vec2 texel )
{
	vec3 ahead = viewPos(tex + texel) - pos;
	vec3 behind = pos - viewPos(tex - texel);
	return abs(ahead.z) < abs(behind.z) ? ahead : behind;
}

float ambientOcclusion( const vec2 tex )
{
	vec2 poissonDisc[NUM_SAMPLES];

	poissonDisc[0] = vec2(-0.7055767, 0.196515);
	poissonDisc[1] = vec2(0.3524343, -0.7791386);
	poissonDisc[2] = vec2(0.2391056, 0.9189604);
	poissonDisc[3] = vec2(-0.07580382, -0.09224417);
	poissonDisc[4] = vec2(0.5784913, -0.002528916);
	poissonDisc[5] = vec2(0.192888, 0.4064181);
	poissonDisc[6] = vec2(-0.6335801, -0.5247476);
	poissonDisc[7] = vec2(-0.5579782, 0.7491854);
	poissonDisc[8] = vec2(0.7320465, 0.6317794);

	vec3 pos = viewPos(tex);
	if (pos.z > FADE_FAR)
		return 1.0;

	vec2 texel = vec2(dFdx(tex.x), dFdy(tex.y));
	vec3 normal = normalize(cross(along(pos, tex, vec2(texel.x, 0.0)), along(pos, tex, vec2(0.0, texel.y))));
	if (dot(normal, pos) > 0.0)
		normal = -normal;

	float turn = random(tex) * 6.2831853;
	mat2 rotation = mat2(cos(turn), sin(turn), -sin(turn), cos(turn));
	vec2 radius = RADIUS * u_ViewInfo.zw / pos.z;

	float shade = 0.0;
	for (int i = 0; i < NUM_SAMPLES; i++)
	{
		vec3 to = viewPos(tex + rotation * poissonDisc[i] * radius) - pos;
		float away = max(length(to), 0.001);
		shade += smoothstep(RISE_NONE, RISE_FULL, dot(to, normal) / away) * (1.0 - smoothstep(RADIUS, RADIUS * REACH, away));
	}

	return 1.0 - shade / float(NUM_SAMPLES) * (1.0 - smoothstep(FADE_NEAR, FADE_FAR, pos.z));
}

void main()
{
	gl_FragColor = vec4(vec3(ambientOcclusion(var_ScreenTex)), 1.0);
}
