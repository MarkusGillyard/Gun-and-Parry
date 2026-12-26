// Old leaded glass with the night behind it (M_Glass). Copyright 2026-2027 Cinqic. All rights reserved.
//   UV in metres; Size (0, 0) means the rose window, whose UV runs from its middle.
// Pale and muted on purpose: a vivid blue here could be taken for an eye.
bool bRose = Size.x < 0.01;
float2 P = bRose ? (UV - 0.5) : UV;
float2 Q = float2(P.x + P.y * 0.62, P.x - P.y * 0.62) / 0.15;
if (bRose)
{
	float A = atan2(P.y, P.x) / 6.2831853 * 24.0;
	float R0 = length(P);
	Q = float2(A, R0 / 0.17 + 0.5 * fmod(abs(floor(A)), 2.0));
}
float2 Cell = floor(Q), F = abs(frac(Q) - 0.5);
float H = frac(sin(dot(Cell + Mark.y * 7.0, float2(127.1, 311.7))) * 43758.5453);
float H2 = frac(H * 91.7);
float2 W = fwidth(Q);
float Lead = 1.0 - smoothstep(0.40, 0.40 + max(max(W.x, W.y), 0.04), max(F.x, F.y));
float3 C = lerp(float3(0.24, 0.36, 0.52), float3(0.42, 0.56, 0.68), H);
C = lerp(C, float3(0.62, 0.52, 0.34), step(0.88, H2));
C = lerp(C, float3(0.30, 0.44, 0.42), step(0.72, H2) * step(H2, 0.82));
float Glowing = bRose ? lerp(1.5, 0.7, saturate(length(P))) : lerp(0.8, 1.45, saturate(UV.y / 1.4));
return C * Glowing * (0.75 + 0.5 * H2) * lerp(0.05, 1.0, Lead);
