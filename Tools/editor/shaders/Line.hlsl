// The hall's machine: lines of light in the floor (M_Line). Copyright 2026-2027 Cinqic. All rights reserved.
float3 C = S.Hue(Kind.x);
float Px = max(fwidth(UV.y), 1e-5);
float D = abs(UV.y - 0.5);
float Core = (1.0 - smoothstep(0.028, 0.028 + max(Px, 0.012), D)) * saturate(0.05 / Px);
float Soft = exp(-D * 13.0) * saturate(1.0 - D * 2.0);
// Pulses leave the heart every few seconds and run out along every line at a walking pace.
float Beat = frac(UV.x / 11.0 - Now * 0.16);
float Pulse = pow(Beat, 14.0) + 0.35 * pow(frac(Beat + 0.12), 30.0);
float Worn = 0.55 + 0.45 * S.Hash(float2(floor(UV.x * 1.7), 3.0));   // some lengths have dimmed
float Ends = saturate((Size.x - UV.x) * 2.0 + 0.4);
return C * (Core * (0.20 * Worn + 1.5 * Pulse) + Soft * (0.018 * Worn + 0.17 * Pulse)) * Ends;
