// How bright a signal glows (M_Swatch_Unlit, M_Effect, M_Eye). Copyright 2026-2027 Cinqic. All rights reserved.
// Chalk may glow past white. Crimson, azure and emerald may not: brighter than themselves they bleach on the way
// to the screen, crimson to pink and azure to cyan, and Grade.hlsl no longer knows them for what they are.
//   Hue the palette colour, Glow the brightness asked for
float Most = max(Hue.r, max(Hue.g, Hue.b)), Least = min(Hue.r, min(Hue.g, Hue.b));
return Hue.rgb * ((Most - Least) > 0.5 * Most && Most > 0.02 ? min(Glow, 1.0) : Glow);
