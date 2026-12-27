uniform sampler2D u_Skin;
uniform float u_SkinMean;		// 0 = no skin
uniform vec3 u_Light;
uniform vec3 u_Tone;
uniform vec3 u_Air;
uniform vec4 u_Material;		// x: light, y: fraction of it in shade, z: strength of lit edges, w: haze per metre
uniform vec4 u_Mud;				// rgb: colour of the road dirt, a: height it reaches on the vehicle, 0 = clean
uniform float u_Mode;
uniform float u_Water;			// parts of the vehicle below this height are under water and not drawn
uniform float u_Alpha;

varying vec3 var_Normal;
varying vec3 var_View;
varying vec3 var_Model;
varying vec3 var_Skin;

const float skinShows = 0.85, skinColour = 0.35;

float chance(vec3 p)
{
	p = fract(p * 0.3183099 + 0.1);
	p *= 17.0;
	return fract(p.x * p.y * p.z * (p.x + p.y + p.z));
}

float smoothNoise(vec3 x)
{
	vec3 i = floor(x), f = fract(x);
	f = f * f * (3.0 - 2.0 * f);
	return mix(mix(mix(chance(i), chance(i + vec3(1.0, 0.0, 0.0)), f.x), mix(chance(i + vec3(0.0, 1.0, 0.0)), chance(i + vec3(1.0, 1.0, 0.0)), f.x), f.y),
		mix(mix(chance(i + vec3(0.0, 0.0, 1.0)), chance(i + vec3(1.0, 0.0, 1.0)), f.x), mix(chance(i + vec3(0.0, 1.0, 1.0)), chance(i + vec3(1.0, 1.0, 1.0)), f.x), f.y), f.z);
}

float rough(vec3 p)
{
	return 0.55 * smoothNoise(p) + 0.30 * smoothNoise(p * 2.1 + 4.0) + 0.15 * smoothNoise(p * 4.3 + 9.0);
}

void main()
{
	float f = 1.0 - exp(-var_View.y * u_Material.w);

	if (u_Mode > 0.5 && u_Mode < 1.5)
	{
		gl_FragColor = vec4(0.0, 0.0, 0.0, u_Alpha * (1.0 - f));
		return;
	}
	if (var_Skin.z < u_Water)
		discard;

	vec3 n = normalize(var_Normal), eye = normalize(-var_View);
	if (dot(n, eye) < 0.0)
		n = -n;
	float d = max(dot(n, normalize(u_Light)), 0.0), rim = pow(1.0 - max(dot(n, eye), 0.0), 3.0) * (0.4 + 0.6 * max(n.z, 0.0));
	vec3 body = u_Tone * (0.03 + u_Material.x * (u_Material.y + (1.0 - u_Material.y) * d) + u_Material.z * rim);

	if (u_SkinMean > 0.0)
	{
		vec3 paint = texture2D(u_Skin, var_Skin.xy).rgb;
		paint = mix(vec3(dot(paint, vec3(0.30, 0.59, 0.11))), paint, skinColour);
		body *= mix(vec3(1.0), paint / u_SkinMean, skinShows);
	}

	if (u_Mud.a > 0.0)
	{
		float h = var_Skin.z / u_Mud.a, big = rough(var_Model * 2.0), fine = rough(var_Model * 7.0 + 7.0);
		float run = rough(vec3(var_Model.xy * 4.0, var_Model.z * 0.5) + 3.0);
		body *= 0.70 + 0.60 * run;
		float caked = smoothstep(0.05, 0.40, 0.80 - h + (big - 0.5) * 1.7), flung = smoothstep(0.57, 0.66, fine) * (1.0 - smoothstep(0.6, 2.0, h));
		vec3 dirt = u_Mud.rgb * mix(0.35, 1.55, smoothstep(0.30, 0.70, 0.55 * big + 0.45 * fine)) * (0.55 + 0.45 * d);
		body = mix(body, dirt, 0.94 * max(caked, 0.8 * flung));
	}

	float a = u_Mode > 1.5 ? u_Alpha * (1.0 - f) : 1.0;
	gl_FragColor = vec4(mix(body, u_Air, f) * a, a);
}
