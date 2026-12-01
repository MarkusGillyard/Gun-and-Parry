// Gun & Parry outline pass: runs after tonemapping, before the color pass.
// Copyright 2026-2027 Cinqic. All rights reserved.
//
// Ink lines where depth or normals change sharply. GP_USE_NORMALS is replaced with 1 or 0 by
// Tools/editor/build_m0_assets.py: forward shading has no normal buffer, so the forward variant
// (M_PP_OutlineDepth) uses depth alone.
//   Scene, Ink, On (OutlineOn), DepthThreshold (relative), NormalThreshold (1 - cos angle)
//   DepthDummy / NormalDummy only make the material bind those scene textures.
float3 C = Scene.rgb;
if (On < 0.5)
{
	return C;
}
float D0 = SceneTextureFetch(PPI_SceneDepth, float2(0, 0)).r;
float Dl = SceneTextureFetch(PPI_SceneDepth, float2(-1, 0)).r;
float Dr = SceneTextureFetch(PPI_SceneDepth, float2(1, 0)).r;
float Du = SceneTextureFetch(PPI_SceneDepth, float2(0, -1)).r;
float Dd = SceneTextureFetch(PPI_SceneDepth, float2(0, 1)).r;
float Near = min(D0, min(min(Dl, Dr), min(Du, Dd)));
float Lap = abs(Dl + Dr + Du + Dd - 4.0 * D0) / max(Near, 1.0);
float Edge = step(DepthThreshold, Lap);
#if GP_USE_NORMALS
float3 N0 = SceneTextureFetch(PPI_WorldNormal, float2(0, 0)).xyz;
float3 Nl = SceneTextureFetch(PPI_WorldNormal, float2(-1, 0)).xyz;
float3 Nr = SceneTextureFetch(PPI_WorldNormal, float2(1, 0)).xyz;
float3 Nu = SceneTextureFetch(PPI_WorldNormal, float2(0, -1)).xyz;
float3 Nd = SceneTextureFetch(PPI_WorldNormal, float2(0, 1)).xyz;
// Pixels with no surface (the void) have no normal: leave them to the depth test.
float Valid = step(0.25, dot(N0, N0)) * step(0.25, dot(Nl, Nl)) * step(0.25, dot(Nr, Nr)) * step(0.25, dot(Nu, Nu)) * step(0.25, dot(Nd, Nd));
float Bend = max(max(1.0 - dot(N0, Nl), 1.0 - dot(N0, Nr)), max(1.0 - dot(N0, Nu), 1.0 - dot(N0, Nd)));
Edge = max(Edge, Valid * step(NormalThreshold, Bend));
#endif
float3 L = saturate(Ink.rgb);
float3 InkSrgb = float3(L.r <= 0.0031308 ? L.r * 12.92 : 1.055 * pow(L.r, 1.0 / 2.4) - 0.055,
                        L.g <= 0.0031308 ? L.g * 12.92 : 1.055 * pow(L.g, 1.0 / 2.4) - 0.055,
                        L.b <= 0.0031308 ? L.b * 12.92 : 1.055 * pow(L.b, 1.0 / 2.4) - 0.055);
return lerp(C, InkSrgb, Edge);
