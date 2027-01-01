# Start with Lumice

Extract the entire archive into a writable folder and keep its files together.

For the GUI, open `LumiceGUI` (Linux), `LumiceGUI.exe` (Windows), or
`LumiceGUI.app` (macOS), then load `examples/quickstart.json` and start rendering.
The Linux ARM64 package provides the CLI only.

For a quick CLI smoke test, open a terminal in the extracted folder:

```sh
./Lumice -f examples/quickstart.json --rays 50K -o output
```

On Windows PowerShell use `.\Lumice.exe` in place of `./Lumice`.
Look for `output/img_01.jpg`. The 50K preview is noisy; omit `--rays` for the
config's budget, or use `--rays 5M` for more samples. `render` is optional:
`./Lumice render -f examples/quickstart.json --rays 50K -o output` is equivalent.

Try `examples/22-halo.json` for a ring, `examples/sun-dogs.json` for plate-crystal
sun dogs, and `examples/street_lamp_halo.json` for a nearby lamp.
`examples/44-parhelia.json` isolates two successive 3-5 refractions in horizontal
plates: its two spots near 44 degrees come from multiple scattering. Each layer's
filter retains the 60-degree prism refraction and removes competing reflected
paths. To compare one layer, remove the second scattering entry and set the
remaining entry's `prob` to 0; this produces sun dogs near 22 degrees instead.
`config_example.json` demonstrates more crystal and lens settings;
`bench_config*.json` are benchmark inputs.

See the [online user manual](https://github.com/LoveDaisy/Lumice/blob/main/doc/user-manual/00-overview.md)
for installation help, GUI controls, recipes and raypath analysis.
