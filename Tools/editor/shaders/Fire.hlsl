// Open fire (M_Fire): tongues of flame on a square that turns to the eye. Returns the light, with how solid it is in a.
// Copyright 2026-2027 Cinqic. All rights reserved.
struct FFire
{
	float Hash(float2 P) { return frac(sin(dot(P, float2(127.1, 311.7))) * 43758.5453); }
	float Noise(float2 X)
	{
		float2 I = floor(X), F = frac(X);
		F = F * F * (3.0 - 2.0 * F);
		return lerp(lerp(Hash(I), Hash(I + float2(1, 0)), F.x), lerp(Hash(I + float2(0, 1)), Hash(I + float2(1, 1)), F.x), F.y);
	}
	float Fbm(float2 P) { return Noise(P) * 0.55 + Noise(P * 2.1 + 7.0) * 0.28 + Noise(P * 4.3 + 3.0) * 0.17; }
} S;
float Seed = Mark.y * 50.0;
float H = UV.y;
float2 P = float2((UV.x - 0.5) * 2.0, H);
float Rate = Now * 1.5 + Seed;
P.x += (S.Fbm(float2(P.x * 1.4 + Seed, H * 1.8 - Rate * 1.1)) - 0.5) * 1.1 * H;
float Body = 1.0 - abs(P.x) / (0.62 * pow(max(1.0 - H, 0.0), 0.55) * saturate(H * 9.0 + 0.55) + 0.02);
float Lick = S.Fbm(float2(P.x * 2.6 + Seed, H * 2.2 - Rate * 1.7));
float Heat = saturate(Body * 0.9 + (Lick - 0.52) * 1.7 * (0.35 + H));
Heat *= smoothstep(1.0, 0.72, H);
float3 C = lerp(float3(0.85, 0.10, 0.01), float3(1.0, 0.36, 0.045), saturate(Heat * 2.0));
C = lerp(C, float3(1.0, 0.78, 0.36), saturate(Heat * 2.2 - 0.9));
return float4(C * (0.6 + 3.6 * Heat), saturate(Heat * 2.4));
