# Making a change

1. Start a branch: `git switch -c my-change`
2. Make the change, and look at it with `python dev.py simulate`.
3. Run `python dev.py test` and `python dev.py build`. If the settings page changed, also run [its own test](testing.md#settings-page-test).
4. If a screen changed, run `python dev.py images`.
5. Commit, push the branch and open a pull request against `main`. The [automated tests](testing.md) run on it.

## Screens need pictures

Every screen and state has a picture in [What each screen shows](../manual/screens.md). When you add or change one:

1. Add it to `tools/preview/main.cpp`, and to `docs/manual/screens.md` if it's new.
2. Run `python dev.py images`.
3. Commit the pictures with the change. The build fails if they are out of date.

`settings-*.png` and `mock-controls.png` are browser screenshots, so retake those by hand, with the **Save** bar at the end of the page and not across the middle.

## Saved pages

`test/host/fixtures` has real RC-Results pages with the drivers' names replaced. Replace the names in any you add.

## This manual

The pages are Markdown files in `docs`. To see them as a website while you edit:

```
python dev.py manual
```

Add a new page to `nav` in `mkdocs.yml`. The website is updated when a change reaches `main`.
