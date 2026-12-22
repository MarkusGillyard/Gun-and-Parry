// The ink pools the Shadows rise from (M_InkPool): black, with slow brush-drawn ripples.
// Copyright 2026-2027 Cinqic. All rights reserved.
//   UV on the disc (0-1), Seed per pool, Now in seconds.
float2 P = UV * 2.0 - 1.0;
float R = length(P);
float A = atan2(P.y, P.x);
float Wobble = 0.030 * sin(A * 3.0 + Seed * 40.0 + Now * 0.5) + 0.018 * sin(A * 7.0 - Now * 0.8 + Seed * 9.0);
float Px = max(fwidth(R), 1e-4);
float Total = 0.0;
for (int i = 0; i < 3; i++)
{
	float T = frac(Now * 0.11 + Seed + i / 3.0);
	float Ring = abs(R + Wobble - T);
	float Half = 0.013 * (1.0 - T) + 0.002;
	// Broken strokes, like a dry brush going round.
	float Gap = step(0.35, frac(A * 1.27 + i * 0.4 + T * 0.6 + Seed * 3.0));
	Total = max(Total, (1.0 - smoothstep(max(Half, Px * 0.5) - Px * 0.6, max(Half, Px * 0.5) + Px * 0.6, Ring)) * Gap * saturate(Half / (Px * 0.5)) * smoothstep(0.02, 0.15, T) * smoothstep(1.0, 0.8, T));
}
return lerp(Ink.rgb * 0.5, Chalk.rgb * 0.5, saturate(Total) * step(R, 0.985));
