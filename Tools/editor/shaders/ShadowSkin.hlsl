// The Shadows' skin and the player's own hands (M_ShadowSkin): ink that has set over sinew and never quite
// dried. Copyright 2026-2027 Cinqic. All rights reserved.
//
// The body stays black, and faceless, with a pale edge. What it shows of itself is only what the hall throws
// at it: torches on one side, the moon or the machine on the other, from the light measured in the air
// (Tools/blender/undercroft_light.py, light_air). Nothing here is as vivid as an eye or a shot.
//   Air      that light: six ways, five heights each, one above the other
//   Rest     this spot on the body before it was posed, in centimetres, so the grain moves with the skin
//   Scale    the hall's own dial (MPC_Hall)
//   Charge   how much azure burns inside (the player's arms: a parry, Rage); 0 on every Shadow
struct FSkin
{
	float Hash(float3 P)
	{
		P = frac(P * 0.3183099 + 0.1);
		P *= 17.0;
		return frac(P.x * P.y * P.z * (P.x + P.y + P.z));
	}
	// Smooth noise and how it changes: xyz the slope, w the value (0 to 1).
	float4 Noise(float3 X)
	{
		float3 I = floor(X), F = frac(X);
		float3 U = F * F * (3.0 - 2.0 * F), D = 6.0 * F * (1.0 - F);
		float A = Hash(I), B = Hash(I + float3(1, 0, 0)), C = Hash(I + float3(0, 1, 0)), E = Hash(I + float3(1, 1, 0));
		float G = Hash(I + float3(0, 0, 1)), H = Hash(I + float3(1, 0, 1)), J = Hash(I + float3(0, 1, 1)), K = Hash(I + float3(1, 1, 1));
		float K1 = B - A, K2 = C - A, K3 = G - A, K4 = A - B - C + E, K5 = A - C - G + J, K6 = A - B - G + H, K7 = -A + B + C - E + G - H - J + K;
		return float4(D * float3(K1 + K4 * U.y + K6 * U.z + K7 * U.y * U.z, K2 + K5 * U.z + K4 * U.x + K7 * U.z * U.x, K3 + K6 * U.x + K5 * U.y + K7 * U.x * U.y),
		              A + K1 * U.x + K2 * U.y + K3 * U.z + K4 * U.x * U.y + K5 * U.y * U.z + K6 * U.z * U.x + K7 * U.x * U.y * U.z);
	}
	float3 Six[6];
	float3 From(float3 D)
	{
		float3 W = D * D;
		return W.x * Six[D.x > 0.0 ? 0 : 1] + W.y * Six[D.y > 0.0 ? 2 : 3] + W.z * Six[D.z > 0.0 ? 4 : 5];
	}
} S;
float3 N = normalize(N0), V = normalize(View0);

// ---- The light here ----
float Level = WP.z < 20.0 ? (WP.z + 110.0) / 130.0 : WP.z < 110.0 ? 1.0 + (WP.z - 20.0) / 90.0 : WP.z < 200.0 ? 2.0 + (WP.z - 110.0) / 90.0 : 3.0 + (WP.z - 200.0) / 130.0;
Level = clamp(Level, 0.0, 4.0) + 0.5;
float2 At = saturate(WP.xy / 4000.0 + 0.5);
float3 Mean = 0;
for (int k = 0; k < 6; k++)
{
	S.Six[k] = Texture3DSampleLevel(AirTex, AirTexSampler, float3(At, (k * 5.0 + Level) / 30.0), 0).rgb * Scale;
	S.Six[k] /= 1.0 + 0.38 * dot(S.Six[k], float3(0.2126, 0.7152, 0.0722));
	Mean += S.Six[k] / 6.0;
}
float3 Grey = float3(0.2126, 0.7152, 0.0722);
// Firelight breathes on them as it does on the stones (Light.hlsl).
float Fire = saturate((Mean.r - Mean.b) / max(Mean.r, 1e-4));
float Flick = 1.0 + Fire * 0.05 * (sin(Now * 7.3 + WP.x * 0.004) * sin(Now * 3.1 + WP.y * 0.005) + 0.6 * sin(Now * 12.7 + WP.x * 0.003 + WP.y * 0.002));

// ---- The grain of the skin ----
float3 Rx = ddx(Rest), Ry = ddy(Rest), Wx = ddx(WP), Wy = ddy(WP);
float Px = max(max(length(Wx), length(Wy)), 1e-4);          // centimetres to a pixel
float Near = saturate(1.4 - Px * 1.6), Far = saturate(1.4 - Px * 0.5);
float3 Stretch = float3(0.42, 0.42, 0.055);
float4 Bend = S.Noise(Rest * float3(0.09, 0.09, 0.05) + 7.0);
float4 Sinew = S.Noise(Rest * Stretch + Bend.w * 2.2);
float Fold = Sinew.w * 2.0 - 1.0;
float Ridge = 1.0 - abs(Fold);                               // long cords, with a crease where two meet
float3 Slope = -sign(Fold) * 2.0 * Sinew.xyz * Stretch * smoothstep(0.0, 0.12, abs(Fold)) * Far;
float3 Thin = float3(2.1, 2.1, 0.32);
float4 Fibre = S.Noise(Rest * Thin + float3(0.0, 0.0, Now * 0.10));
Slope += Fibre.xyz * Thin * 0.16 * Near;
// The ink still runs: slow streams, always downward, seen only where light slides over them.
float3 Drip = float3(0.62, 0.62, 0.045);
float4 Run = S.Noise(Rest * Drip + float3(3.1, 8.7, Now * 0.16));
float Wet = smoothstep(0.42, 0.72, Run.w);
Slope += Run.xyz * Drip * 0.5 * Wet * Far;
// Streaks run down the body. Where the skin faces up or down they would be cut across into scales, so they fade.
float3 Flat = cross(Rx, Ry);
Slope *= lerp(1.0, 0.25, smoothstep(0.12, 0.65, Flat.z * Flat.z / max(dot(Flat, Flat), 1e-12)));
// The slope is on the unposed body; turned into this pixel's own directions, it follows the pose.
float3 P1 = cross(Wy, N), P2 = cross(N, Wx);
float Area = dot(Wx, P1);
float3 Lift = (P1 * dot(Slope, Rx) + P2 * dot(Slope, Ry)) * sign(Area) / max(abs(Area), 1e-6);
Lift *= min(1.0, 1.2 / max(length(Lift), 1e-4));
float3 M = normalize(N - Lift * Relief);

// ---- What it sends back ----
float Face = saturate(dot(N, V)), Skim = 1.0 - saturate(dot(M, V));
float3 Out = Ink.rgb;
// The black itself: barely lighter where light falls full on it, darker in the creases.
Out += (S.From(M) + Air.rgb) * float3(0.92, 0.96, 1.08) * Body * (0.45 + 0.55 * Ridge) * Flick;
// The gloss: one broad sheen from all around, and a tighter one from where most light comes from.
float3 R = reflect(-V, M);
float Fresnel = 0.022 + 0.70 * pow(Skim, 5.0);
Out += S.From(R) * Fresnel * Gloss * lerp(0.45, 1.0, Wet) * (0.35 + 0.65 * Ridge) * Flick;
float3 Pull = float3(dot(S.Six[0] - S.Six[1], Grey), dot(S.Six[2] - S.Six[3], Grey), dot(S.Six[4] - S.Six[5], Grey));
float Strong = length(Pull);
float3 L = Pull / max(Strong, 1e-4), H = normalize(L + V);
float Tight = lerp(22.0, 70.0, Wet);
Out += S.From(L) * pow(saturate(dot(M, H)), Tight) * (Tight + 8.0) / 25.0 * saturate(dot(M, L) * 3.0) * (0.035 + 0.4 * pow(1.0 - saturate(dot(V, H)), 5.0)) * Gloss * saturate(Strong * 3.0) * Flick;
// The edge: the pale line of the drawings, thinner, and in the light of the place. It never goes out, so a
// Shadow is never lost against dark stone.
float Edge = smoothstep(0.40, 0.70, pow(1.0 - Face, 3.0));
float3 Around = S.From(normalize(N - V * 0.35));
float3 Hue = Around / max(dot(Around, Grey), 1e-3);
Out = lerp(Out, Chalk.rgb * lerp(float3(1, 1, 1), Hue, 0.6) * clamp(dot(Around, Grey) * 0.9, RimLeast, RimMost), Edge);
// A parry, or Rage: azure burns inside. It breaks through in thin veins, along the creases and the edge, and
// glows darkly round them; the rest stays black, so the hand keeps its shape. (Grade.hlsl turns whatever is
// bright azure into exactly the game's azure, so the glow is kept below that and only the veins reach it.)
if (Charge > 0.0)
{
	float3 Often = float3(0.62, 0.62, 0.16);
	float4 Slow = S.Noise(Rest * Often + Bend.w * 1.7 + float3(5.3, 1.7, -Now * 0.35));
	// How far to the nearest vein, in centimetres, so every vein is as wide along its whole length.
	float Main = abs(Sinew.w - 0.5) / max(length(Sinew.xyz * Stretch), 0.10), Fine = abs(Slow.w - 0.5) / max(length(Slow.xyz * Often), 0.16);
	float More = saturate(Charge - 1.0);                     // a shot, a parry: the veins open for a moment
	float Pulse = 0.75 + 0.25 * sin(Now * 8.0 - Rest.z * 0.16);
	float Wide = 0.075 + 0.16 * More, Slim = 0.045 * Pulse + 0.12 * More;
	float Vein = max(1.0 - smoothstep(Wide, Wide + max(Px, 0.05), Main), 1.0 - smoothstep(Slim, Slim + max(Px, 0.04), Fine));
	float Glow = 0.060 * exp(-min(Main, Fine) * 2.6) + 0.012 + 0.04 * More;
	float Line = smoothstep(0.30, 0.46, pow(1.0 - Face, 2.2));
	Out = lerp(Out * 0.6 + Azure.rgb * Glow * saturate(Charge), Azure.rgb, saturate(Charge) * max(Vein, Line));
}
return Out;
