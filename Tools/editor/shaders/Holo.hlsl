// The hall's machine: signs of light in the air (M_Holo). Copyright 2026-2027 Cinqic. All rights reserved.
float3 C = S.Hue(Kind.x);
float R = length(UV), A = atan2(UV.y, UV.x) / 6.2831853;
float Px = max(fwidth(UV.x) + fwidth(UV.y), 1e-5) * 0.7;
float Seed = Mark.y, T = Now * 0.02;
float On = 0.0;
#define RING(At, Half) ((1.0 - smoothstep(Half, Half + Px, abs(R - (At)))) * saturate((Half) * 2.0 / Px))
if (Mark.x > 2.5)
{
	// A wide flat ring: two lines and a band of signs going round.
	On = RING(0.985, 0.004) + 0.6 * RING(0.80, 0.003);
	float N = 44.0;
	float2 G = float2((A + T * 0.5) * N, (R - 0.83) / 0.12);
	On += 0.8 * S.Sign(frac(G), floor(fmod(G.x + N * 40.0, N)) * 3.1 + Seed * 91.0, Px / 0.12) * step(0.0, G.y) * step(G.y, 1.0);
	On += 0.5 * RING(0.72, 0.010) * step(0.5, frac((A - T) * 24.0));
}
else if (Mark.x > 1.5)
{
	// A small sign set in the floor where lines part.
	On = RING(0.90, 0.030) + 0.9 * RING(0.62, 0.025) * step(0.25, frac(A * 3.0 + T * 2.0)) + (1.0 - smoothstep(0.16, 0.16 + Px, R));
	On *= 0.45 + 0.55 * pow(0.5 + 0.5 * sin(Now * 1.0 - 2.0), 4.0);
}
else
{
	// A halo: rings, ticks and rays, turning against each other.
	On = RING(0.965, 0.006) + 0.8 * RING(0.70, 0.005);
	On += 0.7 * RING(0.90, 0.030) * step(0.62, frac((A + T) * 60.0));
	float N = 26.0;
	float2 G = float2((A - T * 0.7) * N, (R - 0.725) / 0.13);
	On += 0.8 * S.Sign(frac(G), floor(fmod(G.x + N * 40.0, N)) * 2.3 + Seed * 57.0, Px / 0.13) * step(0.0, G.y) * step(G.y, 1.0);
	float Ray = abs(frac((A + T * 0.4) * 12.0) - 0.5) / 12.0 * 6.2831853 * R;
	On += 0.5 * (1.0 - smoothstep(0.004, 0.004 + Px, Ray)) * step(0.44, R) * step(R, 0.68);
	On += 0.5 * RING(0.42, 0.004) + 0.05 * smoothstep(1.0, 0.4, R);
}
float Scan = 0.82 + 0.18 * sin(WP.z * 3.1 + Now * 2.0);
float Drop = 1.0 - 0.5 * step(0.985, S.Hash(float2(floor(Now * 11.0), Seed)));   // now and then it falters
return C * On * 0.62 * Scan * Drop;
