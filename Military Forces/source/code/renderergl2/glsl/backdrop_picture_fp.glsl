uniform sampler2D u_Picture;	// premultiplied alpha
uniform vec4 u_Colour;
uniform float u_Shape;			// 1 = only its alpha, in u_Colour

varying vec2 var_Place;

void main()
{
	vec4 picture = texture2D(u_Picture, var_Place);
	gl_FragColor = mix(picture, vec4(u_Colour.rgb, 1.0) * picture.a, u_Shape) * u_Colour.a;
}
