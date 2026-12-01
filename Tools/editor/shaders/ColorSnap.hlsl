// Gun & Parry color pass: runs after tonemapping, last of the post-process materials.
// Copyright 2026-2027 Cinqic. All rights reserved.
//
// Inputs (wired by Tools/editor/build_m0_assets.py):
//   Scene    PostProcessInput0, already tonemapped and display-encoded (sRGB)
//   Ink, Chalk, Crimson, Azure, Emerald   linear colors from MPC_FiveColor
//   GreyLow, GreyHigh   luma at or below GreyLow is ink black, at or above GreyHigh chalk white
//   ChromaMin           chroma (max - min channel) at which a pixel counts as colored
//   On                  ColorPassOn (0 shows the raw tonemapper, for the M0 measurement)
//
// Every output pixel is one of the three hues exactly, or a grey on the line from ink black to
// chalk white (banded, hatched and grained, below). The filmic tonemapper shifts bright reds toward orange and blues toward cyan; this
// pass puts each colored pixel back on the nearest palette hue, so the five colors come out exact.
float3 C = saturate(Scene.rgb);
if (On < 0.5)
{
	return C;
}
float3 P[5] = { Ink.rgb, Chalk.rgb, Crimson.rgb, Azure.rgb, Emerald.rgb };
for (int i = 0; i < 5; i++)
{
	float3 L = saturate(P[i]);
	float3 Lo = L * 12.92;
	float3 Hi = 1.055 * pow(max(L, 1e-6), 1.0 / 2.4) - 0.055;
	P[i] = float3(L.r <= 0.0031308 ? Lo.r : Hi.r, L.g <= 0.0031308 ? Lo.g : Hi.g, L.b <= 0.0031308 ? Lo.b : Hi.b);
}
float Mx = max(C.r, max(C.g, C.b));
float Mn = min(C.r, min(C.g, C.b));
if (Mx - Mn >= ChromaMin)
{
	// Hue as an angle in the opponent plane (a = 2R - G - B, b = sqrt(3)(G - B)).
	float HueC = atan2(1.7320508 * (C.g - C.b), 2.0 * C.r - C.g - C.b);
	float Best = 1e9;
	float3 Out = P[2];
	for (int k = 2; k < 5; k++)
	{
		float HueP = atan2(1.7320508 * (P[k].g - P[k].b), 2.0 * P[k].r - P[k].g - P[k].b);
		float D = abs(HueC - HueP);
		D = min(D, 6.2831853 - D);
		if (D < Best)
		{
			Best = D;
			Out = P[k];
		}
	}
	return Out;
}
float Luma = dot(C, float3(0.2126, 0.7152, 0.0722));
float T = saturate((Luma - GreyLow) / max(GreyHigh - GreyLow, 1e-4));
if (T <= 0.0)
{
	return P[0]; // ink stays pure ink: the Shadows, the void, the outlines
}
// Section 14's look, in screen space (units of 1/1080 of the view height, so it holds at any size):
// light snaps into four hard value bands for a comic look; the shadow band is hatched with
// diagonal ink strokes; a faint static paper grain wobbles the band edges and the paper itself.
float2 Px = Parameters.SvPosition.xy;
float Unit = max(View.ViewSizeAndInvSize.y / 1080.0, 0.5);
float2 Cell = floor(Px / (1.5 * Unit));
float Grain = frac(sin(dot(Cell, float2(12.9898, 78.233))) * 43758.5453) - 0.5;
float Band = round(saturate(T + Grain * 0.012) * 3.0) / 3.0;
if (Band > 0.2 && Band < 0.5)
{
	// The shadow band: strokes 8 units apart, 1.6 wide, at 45 degrees, slightly uneven.
	float Along = (Px.x + Px.y) / Unit;
	float Stroke = frac(Along / 8.0 + 0.15 * sin(Px.y / Unit * 0.05));
	if (Stroke < 0.2)
	{
		Band = 0.06;
	}
}
float Value = Band >= 1.0 ? 1.0 - abs(Grain) * 0.03 : saturate(Band + Grain * 0.03);
return lerp(P[0], P[1], Value);
