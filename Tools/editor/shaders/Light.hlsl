// The light the stones carry (Tools/blender/undercroft_light.py), shared by Surface.hlsl and Prop.hlsl.
// Copyright 2026-2027 Cinqic. All rights reserved.
//   Glow   the colour of the light arriving at this spot, facing straight out
//   Pull   which way it comes from, along the surface: how much brighter a face turned that way is
struct FGPLight
{
	float3 Out;   // what the surface sends to the eye
	void Work(float3 Albedo, float3 N, float3 Nv, float3 V, float Rough, float Shine, float Metal, float3 Glow, float3 Pull, float Scale, float3 Air, float Now, float3 WP)
	{
		float Luma = max(dot(Glow, float3(0.2126, 0.7152, 0.0722)), 1e-4);
		// Light that only skims a wall must not turn its grain into black and white.
		Pull *= min(1.0, 1.1 * Luma / max(length(Pull), 1e-5));
		// Firelight breathes: a slow, small flicker, different in every part of the hall.
		float Fire = saturate((Glow.r - Glow.b) / max(Glow.r, 1e-4));
		float Flick = 1.0 + Fire * 0.05 * (sin(Now * 7.3 + WP.x * 0.004) * sin(Now * 3.1 + WP.y * 0.005) + 0.6 * sin(Now * 12.7 + WP.x * 0.003 + WP.y * 0.002));
		// Right beside a flame the light is far more than a screen can show: it levels off, keeping its colour.
		float3 Lit = Glow * Scale * Flick / (1.0 + 0.38 * Luma * Scale);
		float Turn = clamp(1.0 + dot(Pull, N - Nv) / Luma, 0.3, 2.2);
		// The same light seen as a reflection: it comes from around this way.
		float3 From = normalize(Nv * Luma * 0.75 + Pull);
		float3 H = normalize(From + V);
		float Power = exp2(10.0 * (1.0 - Rough) + 1.0);
		float Spec = pow(saturate(dot(N, H)), Power) * (Power + 8.0) / 25.0;
		float Fresnel = 0.04 + 0.5 * pow(1.0 - saturate(dot(N, V)), 5.0) * (1.0 - Rough);
		float3 F = lerp(Fresnel.xxx, Albedo, Metal);
		Out = Albedo * (1.0 - 0.75 * Metal) * (Lit * Turn + Air * (0.7 + 0.3 * N.z)) + F * Lit * min(Spec, 9.0) * Shine * saturate(dot(N, From) * 4.0);
	}
};
