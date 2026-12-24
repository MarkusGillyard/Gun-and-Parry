// Hand-drawn stone (M_Stone). Copyright 2026-2027 Cinqic. All rights reserved.
//
// Every face of the Undercroft knows its own block (Tools/blender/undercroft_kit.py): where this
// pixel is in it and how big it is, in metres. From that this draws the block the way a comic would:
// a wobbling ink line round it, strokes of shade along its foot, a crack in some, chips at the
// corners, stains running down, and the whole wall sinking into ink as it goes up. Lines keep their
// width in the world but never go under about a pixel: past that they fade instead of flickering.
//   UV   position in the block      Size  block size          Mark  tone, seed      Kind  wear, style
//   WP   world position (cm)        FadeLow, FadeHigh         heights (cm) where the dark begins and wins
// Styles: 0 dressed, 1 ink, 2 carved, 3 metal. Returns the base color; the light does the rest.
struct FStone
{
	float Hash(float3 P)
	{
		P = frac(P * 0.3183099 + 0.1);
		P *= 17.0;
		return frac(P.x * P.y * P.z * (P.x + P.y + P.z));
	}
	float Noise(float3 X)
	{
		float3 I = floor(X), F = frac(X);
		F = F * F * (3.0 - 2.0 * F);
		return lerp(lerp(lerp(Hash(I), Hash(I + float3(1, 0, 0)), F.x), lerp(Hash(I + float3(0, 1, 0)), Hash(I + float3(1, 1, 0)), F.x), F.y),
		            lerp(lerp(Hash(I + float3(0, 0, 1)), Hash(I + float3(1, 0, 1)), F.x), lerp(Hash(I + float3(0, 1, 1)), Hash(I + float3(1, 1, 1)), F.x), F.y), F.z);
	}
	float Line(float D, float Half, float Px)
	{
		float Wide = max(Half, Px * 0.55);
		return (1.0 - smoothstep(Wide - Px * 0.6, Wide + Px * 0.6, D)) * saturate(Half / (Px * 0.55));
	}
} S;

float Style = Kind.y;
float Tone = Mark.x, Seed = Mark.y, Wear = Kind.x;
if (Style > 0.5 && Style < 1.5)
{
	return Ink.rgb;
}
float3 W = WP * 0.01;
float Px = max(max(length(ddx(W)), length(ddy(W))), 1e-5); // metres of stone per pixel
float Near = saturate(1.6 - Px / 0.007);                    // fine marks only where they can be drawn
float Rough = S.Noise(W * 9.0) - 0.5;
float Fine = S.Noise(W * 34.0) - 0.5;
float Dark = 0.0;
if (Style < 0.5)
{
	float2 E = min(UV, Size - UV);
	float D = min(E.x, E.y) + Rough * 0.016 + Fine * 0.006;
	Dark = S.Line(D, 0.007 + 0.007 * S.Noise(W * 2.3 + 7.0), Px);
	// A chipped corner on some stones.
	float Chip = 0.03 + 0.10 * frac(Seed * 13.7);
	Dark = max(Dark, step(0.62, frac(Seed * 5.1 + dot(step(Size * 0.5, UV), float2(0.37, 0.61)))) * (1.0 - smoothstep(Chip - Px, Chip + Px, E.x + E.y + Rough * 0.05)));
	// Shade: short slanted strokes along the foot and one side.
	float Foot = min(UV.y, (Size.x - UV.x) * 1.4);
	float Reach = (0.03 + 0.12 * S.Noise(W * 5.0 + 3.0)) * step(0.35, frac(Seed * 3.3));
	float Stroke = abs(frac((UV.x - UV.y * 0.8) / 0.042 + Rough * 0.9) - 0.5) * 0.042;
	Dark = max(Dark, S.Line(Stroke, 0.0045, Px) * step(Foot, Reach) * Near);
	// A crack in the worn ones, thinning as it climbs.
	if (Wear > 0.74 && min(Size.x, Size.y) > 0.3)
	{
		float Along = UV.y / Size.y;
		float From = Size.x * (0.22 + 0.56 * frac(Seed * 7.3));
		float Path = From + (S.Noise(float3(UV.y * 6.0, Seed * 57.0, 0)) - 0.5) * 0.30 + (S.Noise(float3(UV.y * 21.0, Seed * 31.0, 4)) - 0.5) * 0.07 + (frac(Seed * 3.7) - 0.5) * UV.y * 0.6;
		float Length = 0.45 + 0.55 * frac(Seed * 9.1);
		Dark = max(Dark, S.Line(abs(UV.x - Path), 0.010 * saturate(1.0 - Along / Length) + 0.001, Px) * step(Along, Length));
	}
}
else
{
	// Carved stone and iron: no blocks, only hairline cracks where the noise crosses its middle.
	float Vein = abs(S.Noise(W * 3.1 + 11.0) - 0.5) * 0.30;
	Dark = S.Line(Vein, 0.004, Px) * step(0.68, S.Noise(W * 1.7 + 5.0)) * (Style < 2.5 ? 1.0 : 0.0);
}
// Pits: a sprinkle of dots.
Dark = max(Dark, step(0.90, S.Noise(W * 46.0)) * step(0.55, S.Noise(W * 3.0 + 20.0)) * Near);
// Stains: ink that has run down the walls (not the floors) and dried.
float Upright = 1.0 - saturate(abs(N.z) * 1.6);
float Run = S.Noise(float3(W.x * 5.5, W.y * 5.5, W.z * 0.35)) * 0.75 + S.Noise(float3(W.x * 15.0, W.y * 15.0, W.z * 0.8)) * 0.25;
float Stain = smoothstep(0.66, 0.74, Run) * Upright * smoothstep(0.9, 3.0, W.z);
// The dark overhead: ragged at its edge, like a wash. Statues and ironwork stand out against it.
float Fade = 1.0 - smoothstep(FadeLow, FadeHigh, WP.z - (Style > 1.5 ? 200.0 : 0.0) + (S.Noise(W * 1.3) - 0.5) * 110.0 + (S.Noise(W * 4.7) - 0.5) * 40.0);
float Paint = Tone * Fade * (1.0 - 0.55 * Stain);
return lerp(Chalk.rgb * Paint, Ink.rgb * 0.5, saturate(Dark));
