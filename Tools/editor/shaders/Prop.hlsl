// Scanned models and woven cloth (M_Prop): one photograph per model, on the model's own coordinates.
// Copyright 2026-2027 Cinqic. All rights reserved.
//   Dye   what strong reds in the photograph are turned to (crimson belongs to the Shadows), alpha: how far
//   Weave how many times the relief repeats over the coordinates (cloth), 1 for a model
float3 W = WP * 0.01;
float3 Nv = normalize(N0);
float3 V = normalize(View0);
float3 Dx = ddx(W), Dy = ddy(W);
float2 Ux = ddx(UV), Uy = ddy(UV);
float3 P1 = cross(Dy, Nv), P2 = cross(Nv, Dx);
float3 T = P1 * Ux.x + P2 * Uy.x, B = P1 * Ux.y + P2 * Uy.y;
float K = rsqrt(max(max(dot(T, T), dot(B, B)), 1e-20));
float3 Photo = Texture2DSample(Diff, DiffSampler, UV).rgb;
float2 At = UV * Weave;
float3 Arm = Texture2DSample(ArmTex, ArmTexSampler, At).rgb;
float2 D = (Texture2DSample(Nor, NorSampler, At).rg * 2.0 - 1.0) * Relief;
float3 N = normalize(Nv + (T * D.x + B * D.y) * K);
float Grey = dot(Photo, float3(0.3, 0.6, 0.1));
float Red = saturate((Photo.r - max(Photo.g, Photo.b) * 1.9) * 9.0) * Dye.a;
float3 C = lerp(Photo, Dye.rgb * (Grey * 2.4 + 0.05), Red);
Grey = dot(C, float3(0.3, 0.6, 0.1));
C = saturate(lerp(Grey.xxx, C, Colour) * Tint.rgb);
float Metal = Arm.b * MetalOn;
float Rough = saturate(Arm.g * Gloss);
FGPLight L;
L.Work(C, N, Nv, V, Rough, 1.0, Metal, max(float3(LB.y, LC), 0.0) * lerp(1.0, Arm.r, 0.7), float3(LA, LB.x), Scale, Air.rgb, Now, WP);
Base = C * (1.0 - 0.75 * Metal);
NormalOut = N;
RoughOut = Rough;
// Smoke and distance soften the hall behind the fight. The Shadows are not hazed, so they stand out black.
return lerp(Haze.rgb, L.Out, exp(-length(WP - Cam) * Haze.a * 0.0001));
