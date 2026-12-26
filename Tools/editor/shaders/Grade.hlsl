// The last pass over the picture (M_PP_Grade): a gentle grade, with the game's own colours kept exact.
// Copyright 2026-2027 Cinqic. All rights reserved.
//
// The hall is painted in natural colour, always muted. Crimson, azure and emerald belong to what matters in a
// fight: eyes, warnings, the parry. Those are far more vivid than anything in the hall, so a pixel that is
// both vivid and close to one of the three hues is set to exactly that hue; everything else is graded.
//   Scene    PostProcessInput0, tonemapped and display-encoded
//   On       ColorPassOn (0 shows the raw tonemapper)
float3 C = saturate(Scene.rgb);
if (On < 0.5)
{
	return C;
}
float3 P[3] = { Crimson.rgb, Azure.rgb, Emerald.rgb };
float Mx = max(C.r, max(C.g, C.b)), Mn = min(C.r, min(C.g, C.b));
float Vivid = (Mx - Mn) / max(Mx, 1e-3);
if (Vivid > 0.55 && Mx > 0.30)
{
	float HueC = atan2(1.7320508 * (C.g - C.b), 2.0 * C.r - C.g - C.b);
	for (int k = 0; k < 3; k++)
	{
		float3 L = saturate(P[k]);
		float3 Hi = 1.055 * pow(max(L, 1e-6), 1.0 / 2.4) - 0.055;
		float3 E = float3(L.r <= 0.0031308 ? L.r * 12.92 : Hi.r, L.g <= 0.0031308 ? L.g * 12.92 : Hi.g, L.b <= 0.0031308 ? L.b * 12.92 : Hi.b);
		float D = abs(HueC - atan2(1.7320508 * (E.g - E.b), 2.0 * E.r - E.g - E.b));
		D = min(D, 6.2831853 - D);
		// Fire is orange (0.3 and more from crimson); the reds' window is the narrow one.
		float Window = k == 0 ? 0.24 : 0.42;
		float Need = k == 0 ? 0.76 : 0.62;
		if (D < Window && Vivid > Need)
		{
			return lerp(C, E, saturate((Vivid - Need) * 18.0) * saturate((Mx - 0.30) * 5.0));
		}
	}
}
float Luma = dot(C, float3(0.2126, 0.7152, 0.0722));
// Shadows lean blue, lights lean gold; a soft S for depth.
C = lerp(C, C * C * (3.0 - 2.0 * C), 0.22);
C *= lerp(float3(0.95, 0.99, 1.07), float3(1.03, 1.0, 0.95), smoothstep(0.04, 0.55, Luma));
float2 Q = Parameters.SvPosition.xy * View.ViewSizeAndInvSize.zw - 0.5;
C *= 1.0 - 0.42 * dot(Q, Q);
float Grain = frac(sin(dot(floor(Parameters.SvPosition.xy), float2(12.9898, 78.233))) * 43758.5453) - 0.5;
return saturate(C + Grain * 0.006);
