uniform sampler2D u_TextureMap;
uniform sampler2D u_LevelsMap;

uniform vec4      u_Color;


uniform vec2      u_AutoExposureMinMax;
uniform vec3      u_ToneMinAvgMaxLinear;

varying vec2      var_TexCoords;
varying float     var_InvRange;

const vec3  LUMINANCE_VECTOR =   vec3(0.2125, 0.7154, 0.0721); //vec3(0.299, 0.587, 0.114);

// tones below this are unchanged
const float KNEE = 0.9;

void main()
{
	vec4 color = texture2D(u_TextureMap, var_TexCoords) * u_Color;

	vec3 minAvgMax = texture2D(u_LevelsMap, var_TexCoords).rgb;
	vec3 logMinAvgMaxLum = clamp(minAvgMax * 20.0 - 10.0, -u_AutoExposureMinMax.y, -u_AutoExposureMinMax.x);

	float invAvgLum = u_ToneMinAvgMaxLinear.y * exp2(-logMinAvgMaxLum.y);

	color.rgb = max(vec3(0.0), (color.rgb * invAvgLum - u_ToneMinAvgMaxLinear.xxx) * var_InvRange);

	vec3 over = max(vec3(0.0), color.rgb - KNEE);
	color.rgb = min(color.rgb, KNEE + (1.0 - KNEE) * (1.0 - exp(-over / (1.0 - KNEE))));

	// add a bit of dither to reduce banding
	color.rgb += vec3(1.0/510.0 * mod(gl_FragCoord.x + gl_FragCoord.y, 2.0) - 1.0/1020.0);

	gl_FragColor = color;
}
