// BC5, one block per target pixel: 8 bit endpoints, 8 steps

uniform sampler2D u_Picture;
uniform int u_Level;

out uvec4 out_Block;

const int PIXELS = 16;
const float STEPS = 7.0;
const int FIT_STEPS = 2;		// how often the endpoints are fitted again to the chosen steps

vec2 pixels[PIXELS];

// step 0 is the high end
vec2 ChooseSteps(vec2 high, vec2 low, out vec2 steps[PIXELS])
{
	vec2 span = max(high - low, vec2(1.0));
	vec2 error = vec2(0.0);

	for (int i = 0; i < PIXELS; i++)
	{
		steps[i] = floor(clamp((high - pixels[i]) / span, 0.0, 1.0) * STEPS + 0.5);
		vec2 miss = mix(high, low, steps[i] / STEPS) - pixels[i];
		error += miss * miss;
	}
	return error;
}

// in the BC5 format the codes 0 and 1 are the two endpoints
uvec2 Pack(float high, float low, float steps[PIXELS])
{
	uvec2 block = uvec2(uint(high) | (uint(low) << 8), 0u);

	if (high > low)
	{
		for (int i = 0; i < PIXELS; i++)
		{
			uint code = steps[i] == 0.0 ? 0u : steps[i] == STEPS ? 1u : uint(steps[i]) + 1u;
			int at = 16 + i * 3;

			if (at < 32)
				block.x |= code << at;
			if (at >= 32)
				block.y |= code << (at - 32);
			else if (at > 29)
				block.y |= code >> (32 - at);
		}
	}
	return block;
}

void main()
{
	ivec2 corner = ivec2(gl_FragCoord.xy) * 4;
	ivec2 last = textureSize(u_Picture, u_Level) - 1;
	vec2 high = vec2(0.0), low = vec2(255.0);

	for (int i = 0; i < PIXELS; i++)
	{
		pixels[i] = floor(texelFetch(u_Picture, min(corner + ivec2(i & 3, i >> 2), last), u_Level).rg * 255.0 + 0.5);
		high = max(high, pixels[i]);
		low = min(low, pixels[i]);
	}

	vec2 bestHigh = high, bestLow = low;
	vec2 bestSteps[PIXELS];
	vec2 bestError = ChooseSteps(high, low, bestSteps);
	vec2 steps[PIXELS] = bestSteps;

	for (int fit = 0; fit < FIT_STEPS; fit++)
	{
		vec2 hh = vec2(0.0), hl = vec2(0.0), ll = vec2(0.0), hp = vec2(0.0), lp = vec2(0.0);
		for (int i = 0; i < PIXELS; i++)
		{
			vec2 w = steps[i] / STEPS;
			hh += (1.0 - w) * (1.0 - w);
			hl += (1.0 - w) * w;
			ll += w * w;
			hp += (1.0 - w) * pixels[i];
			lp += w * pixels[i];
		}
		vec2 det = max(hh * ll - hl * hl, vec2(1e-6));
		high = floor(clamp((hp * ll - lp * hl) / det, 0.0, 255.0) + 0.5);
		low = floor(clamp((lp * hh - hp * hl) / det, 0.0, 255.0) + 0.5);

		vec2 error = ChooseSteps(high, low, steps);
		bvec2 better = bvec2(error.x < bestError.x && high.x > low.x, error.y < bestError.y && high.y > low.y);

		bestHigh = mix(bestHigh, high, better);
		bestLow = mix(bestLow, low, better);
		bestError = mix(bestError, error, better);
		for (int i = 0; i < PIXELS; i++)
			bestSteps[i] = mix(bestSteps[i], steps[i], better);
	}

	float red[PIXELS], green[PIXELS];
	for (int i = 0; i < PIXELS; i++)
	{
		red[i] = bestSteps[i].r;
		green[i] = bestSteps[i].g;
	}
	out_Block = uvec4(Pack(bestHigh.r, bestLow.r, red), Pack(bestHigh.g, bestLow.g, green));
}
