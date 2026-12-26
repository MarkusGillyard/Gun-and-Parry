// The dark under a Shadow's feet (M_FloorShade): one flat card per body, but what it darkens is the stone
// itself, wherever that lies behind the card. Copyright 2026-2027 Cinqic. All rights reserved.
//   FootL, FootR, Trunk   where each is, in the world: x, y, height over the floor
//   Floor                 the floor's height;  Size  how large the body is;  Strength  0 to 1
//   Depth, Mine           how far the picture and this card are from the eye
float3 Spot = Cam + (WP - Cam) * (Depth / max(Mine, 1.0));
// Only the floor it stands on: not the bottom of the Pit seen past its edge, nor a chest beside it.
float Same = 1.0 - smoothstep(6.0, 16.0, abs(Spot.z - Floor));
float Clear = 1.0;
float3 Part[3] = { FootL, FootR, Trunk };
for (int k = 0; k < 3; k++)
{
	float Up = max(Part[k].z, 0.0) / Size;
	// Tight and dark where a foot is down; wide and faint as it lifts.
	float Wide = (k == 2 ? 62.0 : 15.0 + Up * 0.7) * Size;
	float Dark = (k == 2 ? 0.46 : 0.78) / (1.0 + Up * (k == 2 ? 0.004 : 0.05));
	float2 D = (Spot.xy - Part[k].xy) / Wide;
	Clear *= 1.0 - Dark * exp(-dot(D, D) * 1.6);
}
return (1.0 - Clear) * Same * Strength;
