# Automated tests

GitHub runs these on every pull request and every change to `main`.

| Check | What it covers | Run it yourself |
|---|---|---|
| **Code** | Reading RC-Results pages and RCTC data, settings, choosing the screen, and the mock race day | `python dev.py test` |
| **Screens and mock race day** | The pictures in the manual match the code, and the device's code can follow a whole race from both sources | `python dev.py images` |
| **Settings page** | Using the settings page in a real browser | See below |
| **Firmware** | It compiles on Linux and on Windows, through `dev.py` | `python dev.py build` |
| **Manual** | The website builds, with no broken links between pages | `python dev.py manual` |

Each run on GitHub keeps the compiled firmware, the pictures and the built manual under **Artifacts**.

None of them uses a real board, the live RC-Results site or a running copy of RCTC.

## Settings page test

```
python -m pip install -r test/page/requirements.txt
python -m playwright install chromium
python test/page/test_settings_page.py
```
