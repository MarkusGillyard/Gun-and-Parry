// The hall's machine: dark glass with drifting signs (M_Panel). Copyright 2026-2027 Cinqic. All rights reserved.
float3 C = S.Hue(Kind.x);
float Seed = Mark.y;
// Thick dark glass: it holds a little of the room.
float3 Back = C * 0.010 + float3(0.004, 0.006, 0.008);
float Edge = min(min(UV.x, Size.x - UV.x), min(UV.y, Size.y - UV.y));
float Px = max(fwidth(UV.x) + fwidth(UV.y), 1e-5);
if (Mark.x > 1.5)
{
	// The sealed door: two leaves, a seam that breathes, light round the edges.
	float X = abs(UV.x - Size.x * 0.5);
	float Breath = 0.72 + 0.28 * sin(Now * 0.55);
	float Seam = exp(-X * 26.0) + 0.6 * exp(-Edge * 22.0);
	float Bars = smoothstep(0.012 + Px, 0.012, abs(frac(UV.y / 0.285) - 0.5) * 0.285) * step(0.05, X);
	float Ring = smoothstep(0.010 + Px, 0.010, abs(length(float2(X, UV.y - 0.86)) - 0.30)) + smoothstep(0.006 + Px, 0.006, abs(length(float2(X, UV.y - 0.86)) - 0.36));
	return Back * 1.5 + C * (Seam * 1.7 * Breath + Bars * 0.10 + Ring * 0.55 * Breath);
}
float Cell = Size.x < 0.10 ? 0.014 : 0.050;
float Columns = max(1.0, floor(Size.x / Cell));
float2 G = float2(UV.x / Size.x * Columns, UV.y / Cell);
float Col = floor(G.x);
float Lane = S.Hash(float2(Col, Seed * 71.0));
// Each column climbs at its own slow pace, and long stretches of it are dark.
G.y -= Now * (0.10 + 0.42 * Lane);
float Row = floor(G.y);
float Id = S.Hash(float2(Row + Seed * 131.0, Col * 7.0 + 3.0));
float Swap = floor(Now * 0.35 + Id * 9.0) * step(0.86, Id);
float W = Px / Cell;
float Far = saturate(W * 2.2 - 0.5);
float Mark1 = lerp(S.Sign(frac(G), Id * 311.0 + Swap, W), 0.24, Far);
float Run = frac(Row / 23.0 + Lane * 5.0);
float Lit = smoothstep(0.35, 0.95, Run) * (Row / 23.0 + Lane * 5.0 - Run > -1e9 ? step(0.30, S.Hash(float2(floor(Row / 23.0 + Lane * 5.0), Col + Seed * 17.0))) : 0.0);
float Head = step(0.955, Run);
float Fade = smoothstep(0.0, 0.03 + Size.x * 0.05, Edge) * smoothstep(0.0, 0.35, min(UV.y, Size.y - UV.y) / Size.y * 2.0);
float Scan = 0.88 + 0.12 * sin(UV.y * 900.0) * (1.0 - Far);
float3 Out = Back + C * Mark1 * (0.10 + 0.75 * Lit + 1.1 * Head) * Fade * Scan;
// A slow band of light passes up the glass.
float Band = exp(-pow((frac(UV.y / Size.y * 0.6 - Now * 0.05 + Seed) - 0.5) * 14.0, 2.0));
return Out + C * Band * 0.035 * Fade;
