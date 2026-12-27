// BC7 mode 6, one block per target pixel: 7 bit RGBA endpoints, each with one extra low bit, and 16 steps

uniform sampler2D u_Picture;
uniform int u_Level;

out uvec4 out_Block;

const int PIXELS = 16;
const int AXIS_STEPS = 6;		// power iterations to find the main direction of the block's colours
const int FIT_STEPS = 3;		// how often the endpoints are fitted again to the chosen steps

const float WEIGHTS[16] = float[16](0.0, 4.0, 9.0, 13.0, 17.0, 21.0, 26.0, 30.0, 34.0, 38.0, 43.0, 47.0, 51.0, 55.0, 60.0, 64.0);

vec4 pixels[PIXELS];

struct Ends
{
	uvec4 a, b;		// 7 bits per channel
	uint lastA, lastB;
};

vec4 Value(uvec4 bits, uint last)
{
	return vec4(bits * 2u + last);
}

uvec4 Bits(vec4 value, uint last)
{
	return uvec4(clamp(floor((value - float(last)) * 0.5 + 0.5), 0.0, 127.0));
}

void Quantize(vec4 value, bool opaque, out uvec4 bits, out uint last)
{
	uvec4 even = Bits(value, 0u), odd = Bits(value, 1u);
	vec4 evenError = Value(even, 0u) - value, oddError = Value(odd, 1u) - value;

	// opaque needs alpha 255, which only an endpoint with the low bit set can reach
	bool useOdd = opaque || dot(oddError, oddError) < dot(evenError, evenError);
	bits = useOdd ? odd : even;
	last = useOdd ? 1u : 0u;
}

float ChooseSteps(Ends ends, out int steps[PIXELS])
{
	vec4 a = Value(ends.a, ends.lastA), b = Value(ends.b, ends.lastB);
	vec4 along = b - a;
	float lengthSquared = max(dot(along, along), 1e-6);
	float error = 0.0;

	for (int i = 0; i < PIXELS; i++)
	{
		int guess = int(clamp(dot(pixels[i] - a, along) / lengthSquared, 0.0, 1.0) * 15.0 + 0.5);
		float best = 1e30;

		for (int s = max(guess - 1, 0); s <= min(guess + 1, 15); s++)
		{
			vec4 miss = floor((a * (64.0 - WEIGHTS[s]) + b * WEIGHTS[s] + 32.0) / 64.0) - pixels[i];
			float e = dot(miss, miss);

			if (e < best)
			{
				best = e;
				steps[i] = s;
			}
		}
		error += best;
	}
	return error;
}

void main()
{
	ivec2 corner = ivec2(gl_FragCoord.xy) * 4;
	ivec2 last = textureSize(u_Picture, u_Level) - 1;
	vec4 mean = vec4(0.0), low = vec4(255.0), high = vec4(0.0);

	for (int i = 0; i < PIXELS; i++)
	{
		pixels[i] = floor(texelFetch(u_Picture, min(corner + ivec2(i & 3, i >> 2), last), u_Level) * 255.0 + 0.5);
		mean += pixels[i];
		low = min(low, pixels[i]);
		high = max(high, pixels[i]);
	}
	mean /= float(PIXELS);
	bool opaque = low.a == 255.0;

	mat4 spread = mat4(0.0);
	for (int i = 0; i < PIXELS; i++)
	{
		vec4 d = pixels[i] - mean;
		spread += outerProduct(d, d);
	}

	// start with the channel that varies most, a plain sum could cancel out for opposite channels
	vec4 axis = spread[0];
	for (int i = 1; i < 4; i++)
	{
		if (spread[i][i] > axis[i - 1] && spread[i][i] >= max(max(spread[0][0], spread[1][1]), max(spread[2][2], spread[3][3])))
			axis = spread[i];
	}
	for (int i = 0; i < AXIS_STEPS; i++)
	{
		vec4 next = spread * axis;
		float size = max(max(abs(next.x), abs(next.y)), max(abs(next.z), abs(next.w)));
		if (size > 0.0)
			axis = next / size;
	}
	float size = length(axis);
	axis = size > 0.0 ? axis / size : vec4(0.0);

	float from = 1e30, to = -1e30;
	for (int i = 0; i < PIXELS; i++)
	{
		float at = dot(pixels[i] - mean, axis);
		from = min(from, at);
		to = max(to, at);
	}

	vec4 a = clamp(mean + axis * from, 0.0, 255.0), b = clamp(mean + axis * to, 0.0, 255.0);
	Ends best;
	int bestSteps[PIXELS];
	float bestError = 1e30;

	for (int fit = 0; fit <= FIT_STEPS; fit++)
	{
		Ends ends;
		int steps[PIXELS];

		Quantize(a, opaque, ends.a, ends.lastA);
		Quantize(b, opaque, ends.b, ends.lastB);
		float error = ChooseSteps(ends, steps);

		if (error < bestError)
		{
			bestError = error;
			best = ends;
			bestSteps = steps;
		}
		if (error == 0.0 || fit == FIT_STEPS)
			break;

		float aa = 0.0, ab = 0.0, bb = 0.0;
		vec4 ap = vec4(0.0), bp = vec4(0.0);
		for (int i = 0; i < PIXELS; i++)
		{
			float w = WEIGHTS[steps[i]] / 64.0;
			aa += (1.0 - w) * (1.0 - w);
			ab += (1.0 - w) * w;
			bb += w * w;
			ap += (1.0 - w) * pixels[i];
			bp += w * pixels[i];
		}
		float det = aa * bb - ab * ab;
		if (abs(det) < 1e-6)
			break;
		a = clamp((ap * bb - bp * ab) / det, 0.0, 255.0);
		b = clamp((bp * aa - ap * ab) / det, 0.0, 255.0);
	}

	// must be below 8, the top bit is not saved
	if (bestSteps[0] >= 8)
	{
		Ends turned = Ends(best.b, best.a, best.lastB, best.lastA);
		best = turned;
		for (int i = 0; i < PIXELS; i++)
			bestSteps[i] = 15 - bestSteps[i];
	}

	uvec4 p = best.a, q = best.b;
	uvec4 block;

	// lowest bit first: mode, endpoints by channel, low bits, steps
	block.x = 0x40u | (p.r << 7) | (q.r << 14) | (p.g << 21) | (q.g << 28);
	block.y = (q.g >> 4) | (p.b << 3) | (q.b << 10) | (p.a << 17) | (q.a << 24) | (best.lastA << 31);
	block.z = best.lastB | (uint(bestSteps[0]) << 1);
	for (int i = 1; i < 8; i++)
		block.z |= uint(bestSteps[i]) << (i * 4);
	block.w = 0u;
	for (int i = 8; i < PIXELS; i++)
		block.w |= uint(bestSteps[i]) << ((i - 8) * 4);

	out_Block = block;
}
