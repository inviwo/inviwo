# Python Layer representation and Python processor examples

`LayerPy` is a Python representation of a `Layer` based directly on a numpy array similar to `VolumePy`. The array needs to be C-contiguous where the shape is either `(ydim, xdim)` or `(ydim, xdim, numchannels)` in case of more than one image channel. The Python representation of a layer is accessible with either `getLayerPyRepresentation()` or `getEditableLayerPyRepresentation()`.
The `LayerPy` represention comes with converters to `LayerRAM` and also includes converters from Python directly to GL and back without the necessity of a RAM representation.
A number of example Python processors have been added and can be found under `modules/python3/processors`:
- `PythonImageExample.py` uses the Pillow library for loading an image. Demonstrates handling of images with `inviwopy.data.Image` and `inviwopy.data.Layer`
- `PythonVolumeExample.py` creates a random volume with numpy, `inviwopy.data.Volume`, and `inviwopy.data.VolumePy`
- `PythonMeshExample.py` generates an n-gon in the form of a line loop and a triangle fan using `inviwopy.data.Mesh` and `inviwopy.data.BasicMesh`

See also the example workspaces of the `Python3` module (
[python3/pythonmeshes.inv](file:~modulePath~/data/workspaces/pythonmeshes.inv), [python3/pythonvolume.inv](file:~modulePath~/data/workspaces/pythonvolume.inv)).
