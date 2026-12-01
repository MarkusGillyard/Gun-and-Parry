// Picks one of the five colors from MPC_FiveColor by index (0 Ink, 1 Chalk, 2 Crimson, 3 Azure, 4 Emerald).
// Copyright 2026-2027 Cinqic. All rights reserved.
int i = (int)round(Index);
if (i == 0) return Ink.rgb;
if (i == 1) return Chalk.rgb;
if (i == 2) return Crimson.rgb;
if (i == 3) return Azure.rgb;
return Emerald.rgb;
