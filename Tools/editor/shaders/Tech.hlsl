// What still runs inside the hall (M_Panel, M_Line, M_Holo). Copyright 2026-2027 Cinqic. All rights reserved.
// Shapes and meaning of the coordinates: Tools/blender/undercroft_machine.py.
//   Kind.x  hue: 0 sea-green, 1 amber, 2 blossom      Mark  mode, seed
struct FTech
{
	float Hash(float2 P) { return frac(sin(dot(P, float2(127.1, 311.7))) * 43758.5453); }
	float3 Hue(float H) { return H < 0.5 ? float3(0.10, 0.80, 0.72) : H < 1.5 ? float3(1.0, 0.50, 0.13) : float3(0.95, 0.40, 0.66); }
	// One sign of a script nobody reads: a few strokes on a 3 x 4 grid. P is 0..1 in its cell, W a pixel's width.
	float Sign(float2 P, float Id, float W)
	{
		float2 Q = (P - 0.5) / 0.72 + 0.5;
		if (any(Q < 0.0) || any(Q > 1.0)) return 0.0;
		float On = 0.0, T = 0.085;
		float A = max(W, 0.02);
		for (int i = 0; i < 4; i++)
		{
			float H = Hash(float2(Id, i * 3.7)), Place = floor(Hash(float2(Id + 9.1, i)) * 4.0) / 3.0;
			float D = H < 0.42 ? abs(Q.x - Place) : H < 0.78 ? abs(Q.y - Place) : abs(length(Q - 0.5) - 0.32);
			float From = Hash(float2(Id, i + 20.0)) * 0.5;
			float Along = H < 0.42 ? Q.y : Q.x;
			On = max(On, (1.0 - smoothstep(T, T + A, D)) * step(From, Along) * step(Along, From + 0.62));
		}
		return On;
	}
} S;
