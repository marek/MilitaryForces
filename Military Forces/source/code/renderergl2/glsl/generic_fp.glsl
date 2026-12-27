uniform sampler2D u_DiffuseMap;
uniform sampler2D u_DetailMap;
uniform sampler2D u_DetailWideMap;
uniform vec4      u_DetailRepeats; // repeats per tile: xy fine, zw wide, 0 = off
uniform sampler2D u_BroadMap;
uniform float     u_BroadPerUnit;  // repeats of the broad map per unit, 0 = not drawn
uniform vec3      u_GroundNear;    // mip level near the camera, start distance (0 = everywhere), 1 / fade length
uniform vec3      u_GroundEven;    // mip level with the wide patches, start distance, 1 / fade length (0 = broad map everywhere)
uniform vec4      u_DetailGain;    // white point of fine, wide and broad, w: how far a blend's edge follows them

uniform int       u_AlphaTest;

varying vec2      var_DiffuseTex;
varying vec2      var_BroadTex;
varying vec3      var_FromView;

varying vec4      var_Color;

vec3 AddDetail(vec3 color, vec2 tex, inout float alpha)
{
	vec3 light = vec3(1.0);

	if (u_DetailRepeats.x > 0.0)
		light *= u_DetailGain.x * texture2D(u_DetailMap,     tex * u_DetailRepeats.xy).rgb;
	if (u_DetailRepeats.z > 0.0)
		light *= u_DetailGain.y * texture2D(u_DetailWideMap, tex * u_DetailRepeats.zw).rgb;

#if __VERSION__ >= 130
	if (u_GroundNear.y > 0.0)
	{
		// square root weights keep contrast constant across the blend
		float near = clamp((u_GroundNear.y - length(var_FromView)) * u_GroundNear.z, 0.0, 1.0);
		vec3 soft = textureLod(u_DiffuseMap, tex, u_GroundNear.x).rgb;
		color = max(soft + (color - soft) * sqrt(1.0 - near) + soft * (light - 1.0) * sqrt(near), 0.0);
	}
	else
#endif
		color *= light;

	// light points like stones and tufts stay longest in a blend
	if (u_DetailGain.w > 0.0)
	{
		const vec3 LUMA = vec3(0.299, 0.587, 0.114);
		const float SMALLEST = 16.0;	// LOD bias down to 1x1, the mean
		float stands = dot(color, LUMA) / max(dot(texture2D(u_DiffuseMap, tex, SMALLEST).rgb, LUMA), 0.001) - 1.0;
		alpha = clamp(alpha + min(stands, 1.0) * u_DetailGain.w * alpha * (1.0 - alpha), 0.0, 1.0);
	}

	if (u_BroadPerUnit > 0.0)
	{
		vec3 broad = u_DetailGain.z * texture2D(u_BroadMap, var_BroadTex).rgb;

#if __VERSION__ >= 130
		if (u_GroundEven.z > 0.0)
		{
			// removes the tile's own light and dark patches, which would visibly repeat
			const float SMALLEST = 16.0;
			float far = smoothstep(0.0, 1.0, (length(var_FromView) - u_GroundEven.y) * u_GroundEven.z);
			vec3 even = textureLod(u_DiffuseMap, tex, SMALLEST).rgb / max(textureLod(u_DiffuseMap, tex, u_GroundEven.x).rgb, 0.004);
			broad = mix(vec3(1.0), broad * even, far);
		}
#endif
		color *= broad;
	}

	return color;
}

void main()
{
	vec4 color  = texture2D(u_DiffuseMap, var_DiffuseTex);
	float alpha = color.a * var_Color.a;
	color.rgb = AddDetail(color.rgb, var_DiffuseTex, alpha);

	if (u_AlphaTest == 1)
	{
		if (alpha == 0.0)
			discard;
	}
	else if (u_AlphaTest == 2)
	{
		if (alpha >= 0.5)
			discard;
	}
	else if (u_AlphaTest == 3)
	{
		if (alpha < 0.5)
			discard;
	}
	
	gl_FragColor.rgb = AddHaze(color.rgb * var_Color.rgb, alpha);
	gl_FragColor.a = alpha;
}
