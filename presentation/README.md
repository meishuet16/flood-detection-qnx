# Presentation deck

`flood-slides.html` is the 19-slide deck for the 6–8 min presentation and demo video. It is a single HTML file, and its images are in `assets/`. Open it in Chrome or Edge by double-clicking. An internet connection is needed only for the IBM Plex fonts; without it, a system font is used.

| Key | Action |
|---|---|
| → / Space / PageDown, or click the right half | next slide |
| ← / PageUp, or click the left half | previous slide |
| Home / End | first / last slide |
| F | full screen (use this when recording) |

- `flood-slides.html?slide=13` opens at slide 13.
- `?capture` turns the animations off (useful for screenshots).

## Slides by speaker (suggested)

| Slides | Topic | Speaker |
|---|---|---|
| 1–4 | title, problem, why real time, architecture | P1 |
| 5–7, 12–13, 15 | normal demo, CP-A trial, timing table, CP-A results, System Profiler | P2 |
| 9–10, 16 | SIL and faults, broker response time | P3 |
| 8, 11, 14, 17–18 | resolution, timing analysis, CP-B results, RTOS comparison, closing | P4 |
| 19 | appendix: full architecture diagram | — |

## Where the content comes from

- **Numbers:** `demo/results/FORMAL_RESULTS.md` and `sensor_node/tests/P2_TIMING_ANALYSIS.md`.
- **CP-A trial chart (slide 7):** drawn as a schematic from `common/flood_cfg.h`.
- **Profiler rows (slide 15):** cropped from `demo/results/profiler/pi_only_boost_1.015s.png`.
- **Flood photo:** Kampung Padang Pusing, Pendang, Kedah (Sep 2024), by Wiki Farazi, CC0.
