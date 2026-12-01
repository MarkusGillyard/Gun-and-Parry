# Opening stills

Put the six drawn stills here as `still_1.png` to `still_6.png`, one for each line of the opening.
They should be 16:9 (for example 1920 x 1080), drawn in Krita, and use only the five colors.

| File | Line it goes with |
|---|---|
| `still_1.png` | A faceless man once stood upon the edge of a rooftop, a lone cigarette held between his lips. |
| `still_2.png` | With his gaze fixed upon the heavens, he drew one final breath of smoke before lowering his head. |
| `still_3.png` | He cast aside his cigarette, closed his eyes, and surrendered himself to gravity. |
| `still_4.png` | Yet death was not his end. |
| `still_5.png` | When he awoke, he was but a Shadow, surrounded by others of his kind. … |
| `still_6.png` | To fight. |

Then run:

```bash
python3 -I Tools/proof/check_art.py
Tools/ue.sh editor_py Tools/editor/import_art.py
```

The first command checks the colors. The second brings the stills into the game. Any still that
isn't here yet keeps its placeholder. The game draws the line's text over the still, near the bottom,
and drifts the still slowly closer while the line shows.
