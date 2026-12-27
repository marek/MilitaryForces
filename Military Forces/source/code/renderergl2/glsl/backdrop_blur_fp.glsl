uniform sampler2D u_Picture;
uniform vec2 u_Step;			// distance between two samples, in texture coordinates
uniform float u_Blur;			// width of the blur, in samples

varying vec2 var_Place;

const int most = 12;

void main()
{
	vec4 sum = vec4(0.0);
	float weights = 0.0;

	for (int i = -most; i <= most; i++)
	{
		float away = float(i);
		if (abs(away) > ceil(3.0 * u_Blur))
			continue;
		float weight = exp(-0.5 * away * away / (u_Blur * u_Blur));
		sum += weight * texture2D(u_Picture, var_Place + away * u_Step);
		weights += weight;
	}
	gl_FragColor = sum / weights;
}
