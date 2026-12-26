// Dressed stone, timber and iron (M_Surface). Copyright 2026-2027 Cinqic. All rights reserved.
//
// Every face of the Undercroft knows its own block (Tools/blender/undercroft_kit.py): where this pixel is in it
// and how big it is, in metres. Each block takes its own piece of a photographed surface, with worn, rounded
// edges, a joint of dark mortar round it, a tint of its own, cracks in some, and soot and damp over the whole.
// Shapes with no blocks (turned, carved) take the photograph from three sides at once.
//   UV, Size   place in the block, block's size      Mark  tone, seed      Kind  wear, style
//   LA, LB, LC the light: Pull.xyz, Glow.rgb (Light.hlsl is pasted in above)
// Styles: 0 dressed, 1 mortar and deep shadow, 2 carved, 3 metal.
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
} S;
float3 W = WP * 0.01;
float3 Nv = normalize(N0);
float Style = Kind.y, Tone = Mark.x, Seed = Mark.y, Wear = Kind.x;
bool bBlock = Size.x < 20.0 && Size.y < 20.0 && Style < 1.5;
float3 Dx = ddx(W), Dy = ddy(W);
float Px = max(max(length(Dx), length(Dy)), 1e-5);
float3 Photo, Arm, N = Nv;
if (bBlock)
{
	// The block's own directions, from how its coordinates run across the screen.
	float2 Ux = ddx(UV), Uy = ddy(UV);
	float3 P1 = cross(Dy, Nv), P2 = cross(Nv, Dx);
	float3 T = P1 * Ux.x + P2 * Uy.x, B = P1 * Ux.y + P2 * Uy.y;
	float K = rsqrt(max(max(dot(T, T), dot(B, B)), 1e-20));
	T *= K; B *= K;
	float2 At = (UV + float2(Seed * 7.31, frac(Seed * 53.7) * 5.17)) * Tiles;
	bool bTurn = Turned > 0.5 && Size.y > Size.x;   // grain runs along the longer side
	if (bTurn) { At = At.yx; Ux = Ux.yx; Uy = Uy.yx; }
	Photo = Texture2DSampleGrad(Diff, DiffSampler, At, Ux * Tiles, Uy * Tiles).rgb;
	Arm = Texture2DSampleGrad(ArmTex, ArmTexSampler, At, Ux * Tiles, Uy * Tiles).rgb;
	float2 D = Texture2DSampleGrad(Nor, NorSampler, At, Ux * Tiles, Uy * Tiles).rg * 2.0 - 1.0;
	if (bTurn) { D = D.yx; }
	D *= Relief;
	// Rounded edges: the face bends away over the last couple of centimetres.
	float Rough9 = S.Noise(W * 11.0) - 0.5;
	float2 E = min(UV, Size - UV);
	float2 Side = float2(UV.x < Size.x * 0.5 ? -1.0 : 1.0, UV.y < Size.y * 0.5 ? -1.0 : 1.0);
	float Round = Edge * (0.7 + 0.9 * S.Noise(W * 4.0 + 3.0));
	float2 Bend = saturate(1.0 - (E + Rough9 * 0.012) / max(Round, Px * 0.75));
	float Seen = saturate(2.0 * Edge / Px);
	D += Side * Bend * Bend * 1.1 * Seen;
	N = normalize(Nv + T * D.x + B * D.y);
	float Dist = min(E.x, E.y) + Rough9 * 0.010;
	float Joint = 1.0 - smoothstep(0.15, 1.0, Dist / max(Edge * 0.42, Px * 0.7));
	float Lip = saturate(1.0 - abs(Dist / (Edge * 0.9) - 1.0)) * Seen;
	Photo *= (1.0 + 0.22 * Lip * S.Noise(W * 6.0)) * lerp(1.0, 0.40, Joint * saturate(Edge * 1.4 / Px));
	// Cracks, in the most worn stones.
	if (Wear > 0.80 && min(Size.x, Size.y) > 0.3 && Turned < 0.5)
	{
		float Path = Size.x * (0.22 + 0.56 * frac(Seed * 7.3)) + (S.Noise(float3(UV.y * 6.0, Seed * 57.0, 0)) - 0.5) * 0.30 + (S.Noise(float3(UV.y * 21.0, Seed * 31.0, 4)) - 0.5) * 0.07 + (frac(Seed * 3.7) - 0.5) * UV.y * 0.6;
		float Thin = 0.006 * saturate(1.0 - UV.y / Size.y / (0.45 + 0.55 * frac(Seed * 9.1)));
		float Crack = (1.0 - smoothstep(Thin, Thin + max(Px, 0.004), abs(UV.x - Path))) * step(0.0004, Thin) * saturate(0.012 / Px);
		Photo *= 1.0 - 0.7 * Crack;
	}
}
else
{
	float3 Blend = pow(abs(Nv), 6.0);
	Blend /= Blend.x + Blend.y + Blend.z;
	float3 Q = W * Tiles + Seed * 3.7, Qx = Dx * Tiles, Qy = Dy * Tiles;
	Photo = 0; Arm = 0;
	float3 Add = 0;
	if (Blend.x > 0.04)
	{
		Photo += Blend.x * Texture2DSampleGrad(Diff, DiffSampler, Q.yz, Qx.yz, Qy.yz).rgb;
		Arm += Blend.x * Texture2DSampleGrad(ArmTex, ArmTexSampler, Q.yz, Qx.yz, Qy.yz).rgb;
		Add.yz += Blend.x * (Texture2DSampleGrad(Nor, NorSampler, Q.yz, Qx.yz, Qy.yz).rg * 2.0 - 1.0);
	}
	if (Blend.y > 0.04)
	{
		Photo += Blend.y * Texture2DSampleGrad(Diff, DiffSampler, Q.xz, Qx.xz, Qy.xz).rgb;
		Arm += Blend.y * Texture2DSampleGrad(ArmTex, ArmTexSampler, Q.xz, Qx.xz, Qy.xz).rgb;
		Add.xz += Blend.y * (Texture2DSampleGrad(Nor, NorSampler, Q.xz, Qx.xz, Qy.xz).rg * 2.0 - 1.0);
	}
	if (Blend.z > 0.04)
	{
		Photo += Blend.z * Texture2DSampleGrad(Diff, DiffSampler, Q.xy, Qx.xy, Qy.xy).rgb;
		Arm += Blend.z * Texture2DSampleGrad(ArmTex, ArmTexSampler, Q.xy, Qx.xy, Qy.xy).rgb;
		Add.xy += Blend.z * (Texture2DSampleGrad(Nor, NorSampler, Q.xy, Qx.xy, Qy.xy).rg * 2.0 - 1.0);
	}
	N = normalize(Nv + Add * Relief);
}
Photo = lerp(Photo, Middle.rgb * dot(Photo, float3(0.3, 0.6, 0.1)) / max(dot(Middle.rgb, float3(0.3, 0.6, 0.1)), 0.01) * 0.5 + Middle.rgb * 0.5, Calm);
float Grey = dot(Photo, float3(0.3, 0.6, 0.1));
float3 C = lerp(Grey.xxx, Photo, Colour) * Tint.rgb;
// Every block was cut from a slightly different bed.
C *= lerp(1.0, 0.90 + 0.20 * frac(Seed * 91.7), Vary) * lerp(float3(1, 1, 1), lerp(float3(1.025, 1.0, 0.965), float3(0.975, 0.995, 1.025), frac(Seed * 37.1)), Vary);
C *= lerp(0.34, 1.0, pow(saturate(Tone), 0.6));
if (Hues > 0.5)
{
	// Book leather: tan, oxblood brown, moss brown, slate.
	float H = frac(Seed * 17.3) * 4.0;
	C = Grey * (H < 1.4 ? float3(1.0, 0.58, 0.28) : H < 2.3 ? float3(0.55, 0.25, 0.17) : H < 3.1 ? float3(0.42, 0.40, 0.24) : float3(0.28, 0.36, 0.42)) * (0.6 + 0.8 * Tone);
	float Band = step(abs(frac(UV.y / Size.y * 5.0) - 0.5), 0.05) * step(Style, 0.5);
	C = lerp(C, float3(0.42, 0.27, 0.08), Band * 0.6 * step(0.35, Wear));
	if (Style > 1.5) { C = float3(0.42, 0.34, 0.22) * (0.8 + 0.2 * sin(W.x * 900.0 + W.y * 900.0)); }
}
// Soot and age over everything, damp at the foot of the walls, dry streaks down them.
float Upright = 1.0 - saturate(abs(Nv.z) * 1.6);
float Old = S.Noise(W * 0.9 + 5.0) * 0.6 + S.Noise(W * 2.7) * 0.4;
C *= lerp(1.0, 0.70 + 0.55 * Old, Grime);
float Damp = Upright * saturate(1.0 - W.z / (0.35 + 0.7 * S.Noise(float3(W.xy * 1.7, 2.0)))) * step(0.0, W.z);
C *= lerp(float3(1, 1, 1), float3(0.58, 0.60, 0.54), Damp * Grime * 0.8);
float Run = S.Noise(float3(W.x * 5.5, W.y * 5.5, W.z * 0.3)) * 0.7 + S.Noise(float3(W.x * 15.0, W.y * 15.0, W.z * 0.7)) * 0.3;
C *= 1.0 - 0.34 * Grime * Upright * smoothstep(0.56, 0.78, Run) * smoothstep(1.0, 3.0, W.z);
float Rough = saturate(Arm.g * Gloss);
float Shine = 1.0;
if (Style > 0.5 && Style < 1.5)
{
	C *= 0.36;   // the same stone, in its own shadow
	Rough = 1.0; Shine = 0.0; N = Nv;
}
C = saturate(C);
FGPLight L;
L.Work(C, N, Nv, normalize(View0), Rough, Shine * lerp(Arm.r, 1.0, 0.4), Metal, max(float3(LB.y, LC), 0.0), float3(LA, LB.x), Scale, Air.rgb, Now, WP);
Base = C * (1.0 - 0.75 * Metal);
NormalOut = N;
RoughOut = Rough;
// Smoke and distance soften the hall behind the fight. The Shadows are not hazed, so they stand out black.
return lerp(Haze.rgb, L.Out, exp(-length(WP - Cam) * Haze.a * 0.0001));
