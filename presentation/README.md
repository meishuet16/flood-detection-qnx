# Presentation deck

`flood-slides.html` is the 23-slide deck for the 6–8 min presentation and demo video. Open it in Chrome or Edge by double-clicking. Images are in `assets/` and the demo screen recordings are in `demo-videos/` (WebM). An internet connection is needed only for the IBM Plex fonts.

**Live:** https://meishuet16.github.io/flood-detection-qnx/ · **Who says what:** [`SPEAKER_SCRIPT.md`](SPEAKER_SCRIPT.md) · **Demo setup and cut points:** [`DEMO_SCRIPT.md`](DEMO_SCRIPT.md).

| Key | Action |
|---|---|
| → / Space / PageDown, or click the right half | next slide |
| ← / PageUp, or click the left half | previous slide |
| Home / End | first / last slide |
| F | full screen (use this when recording) |
| **On a demo slide:** P | play / pause |
| R | restart clip |
| 1 / 2 / 3 | switch clip (tabs at top right) |
| 1× / 2× / 4× buttons, or click the progress bar | change speed, seek |

- `flood-slides.html?slide=9` opens at slide 9.
- `?capture` turns animations off and shows each demo clip's final state.

## Recorded demos (slides 6, 9, 11, 13)

The demo clips are real screen recordings of one Windows Terminal window, split into the 3-terminal layout:

| Pane | Shows | Source |
|---|---|---|
| Left | Dashboard | `host/dashboard.py` |
| Top right | Internal Logs | `demo/follow_logs.sh`, following the newest run's `sensor_node.stdout.log` |
| Bottom right | Experiment Runner | `demo.sh` typed and run on the QNX VM |

- Recorded on 2026-12-11 with `demo/screen_record.py`: 10 fps, 1920 px wide, VP8 WebM.
- 9 clips, about 117 MB in total.

To re-record (don't touch the PC for about 7 min):

```powershell
powershell -ExecutionPolicy Bypass -File demo\prep_demo.ps1 -NoWindows
```
```powershell
python demo/screen_record.py
```

- To re-record only some clips, pass their ids, e.g. `python demo/screen_record.py fault_stall`.
- For a live demo instead: `demo\open_layout.ps1`, or `prep_demo.ps1` without `-NoWindows`, opens the same 3-pane window, and the Runner pane is an ssh shell.

## Where the content comes from

- **Numbers:** `demo/results/FORMAL_RESULTS.md` and `sensor_node/tests/P2_TIMING_ANALYSIS.md`.
- **CP-A trial chart (slide 8):** a schematic based on `common/flood_cfg.h`.
- **Profiler rows (slide 19):** cropped from `demo/results/profiler/pi_only_boost_1.015s.png`.
- **Flood photo:** Kampung Padang Pusing, Pendang, Kedah (Sep 2024), by Wiki Farazi, CC0.
