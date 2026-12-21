# Contributing

Bug reports and changes are welcome. For a problem with a real board, include its exact name, which USB sockets it has, and what `python dev.py monitor` shows after pressing reset.

For a change, work on a branch and open a pull request against `main`. Before you do:

1. `python dev.py build` and `python dev.py test` pass.
2. If a screen changed, run `python dev.py images` and commit the pictures.
3. Saved pages in `test/host/fixtures` have no real drivers' names in them.

The [developer guide](docs/development.md) covers setting up.
