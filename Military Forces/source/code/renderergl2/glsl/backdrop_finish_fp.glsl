uniform sampler2D u_Picture;
uniform sampler2D u_Grain;
uniform vec4 u_GrainPlace;		// texture coordinates of the grain, xy: at the lower left corner, zw: step per pixel
uniform float u_GrainAlpha;
uniform sampler2D u_Around;		// blurred copy of the picture, gives the brightness around a pixel
uniform vec3 u_Words;			// dimmed area behind text, x, y: its fade starts / ends (0 to 1 across), z: max brightness


varying vec2 var_Place;

void main()
{
	vec3 colour = texture2D(u_Picture, var_Place).rgb;
	if (var_Place.x < u_Words.y)
	{
		// dimmed yellow turns green, shift to brown
		const vec3 weights = vec3(0.299, 0.587, 0.114), brown = vec3(1.25, 0.96, 0.55);
		float over = dot(texture2D(u_Around, var_Place).rgb, weights) / u_Words.z;
		float kept = pow(1.0 + over * over * over * over, -0.25);
		vec3 calmed = mix(dot(colour, weights) * brown, colour, kept) * kept;
		colour = mix(calmed, colour, smoothstep(u_Words.x, u_Words.y, var_Place.x));
	}
	if (u_GrainAlpha > 0.0)
	{
		vec3 grain = texture2D(u_Grain, u_GrainPlace.xy + gl_FragCoord.xy * u_GrainPlace.zw).rgb;
		vec3 dark = 2.0 * colour * grain, light = 1.0 - 2.0 * (1.0 - colour) * (1.0 - grain);
		colour = mix(colour, mix(dark, light, step(0.5, colour)), u_GrainAlpha);
	}
	gl_FragColor = vec4(colour, 1.0);
}
