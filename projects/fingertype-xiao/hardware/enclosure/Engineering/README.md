# Rebuilding R6.3

Use Python 3.12 from this directory. Work in a copy to preserve the released meshes.

```sh
python -m venv .venv
. .venv/bin/activate
python -m pip install -r requirements.txt
python sensor.py
python export.py
python simulation.py
python harness.py
python options.py
```

- Edit `dims.py` for the enclosure and `sensor.py` for the sensor envelope. Both use millimetres. The model includes measured and estimated features.
- `sensor.py` writes the fit assembly and standalone sensor STEP files, model-space meshes, printable standard keeper and dummy reader into `results/`. Run `export.py` to orient and export the four standard parts to `../Print/`.
- `simulation.py` samples insertion, USB plug and switch motion with the hooks pre-deflected. The old keeper is included as a comparison. `harness.py` checks the nominal wire paths against the component envelopes. These are geometry checks only. Confirm clip strength, wire slack and fit on the actual print.
- `options.py` reconstructs the tight keeper and shim set in `results/` from the retrofit mesh dimensions. The standard simulation uses the standard keeper. The original retrofit meshes and shim slicer project are in [Options](../Options).
- Optional `python show.py` uses VTK to export a visual GLB assembly and two render views in this directory. Use STEP for dimensions. The packaged fit coupons are in [Fit-test](../Fit-test).
