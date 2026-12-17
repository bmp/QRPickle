# Image sources

Every file in `assets/img/` (and its converted `data/img/*.bin`) must be listed here with its source and licence. `scripts/check_licenses.py` fails the build otherwise and warns while an entry is still UNCONFIRMED.

| File(s) | What | Source | Licence |
|---|---|---|---|
| logo_splash_left_50x50.png | Bangalore Amateur Radio Club (VU2ARC) logo (splash screen); also compiled in as `src/ui/img/logo_splash_left_50x50.c` | [barc.in](https://www.barc.in/) | © Bangalore Amateur Radio Club; used with the club's permission (confirmed to the owner, 2026-10-10). Not covered by QRPickle's MIT licence. Credited in About. The permission is the owner's only: **forks and resellers must leave the logo out** (build with `-DQRP_NO_CLUB_LOGO`; users can still upload their own left logo). |
| logo_splash_right_30x60.png | International amateur radio symbol (splash screen); also compiled in as `src/ui/img/logo_splash_right_30x60.c`, alpha only and drawn in the theme's accent colour (`scripts/img_to_c.py`) | [Wikimedia Commons](https://commons.wikimedia.org/wiki/File:International_amateur_radio_symbol.svg), by Denelson83 (2007), scaled to 30x60 | Public domain (released by the author) |

Web console files outside `assets/img/`:
- `data/www/favicon.svg`: the International amateur radio symbol from [Wikimedia Commons](https://commons.wikimedia.org/wiki/File:International_amateur_radio_symbol.svg) by Denelson83 (public domain); editor metadata removed and a square viewBox added, the repeated styles merged into group attributes; the drawing renders pixel for pixel the same.

