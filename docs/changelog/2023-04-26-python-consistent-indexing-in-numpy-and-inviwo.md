# Python: consistent indexing in Numpy and Inviwo

Inviwo's Python bindings responsible for converting to and from Numpy arrays have been revised. The conversion now maintains a consistent indexing and memory order between Python lists/Numpy arrays and C++.

This change potentially breaks existing Python processors handling either image layers and/or volumes. To fix these, ensure that the shape of Numpy arrays is in the form of `(z, y, x)` or `(z, y, x, c)` for volumes and `(y, x)`/`(y, x, c)` for layers, respectively. Reordering of axes should no longer be necessary.

*Note:* Numpy arrays must be C-contiguous in order to be used by Inviwo. If they are not, the conversion from Numpy to Inviwo will fail and throw an exception (`Buffer`, `LayerPy`, `VolumePy`, etc.). Bear in mind that in Python the right-most index is the fastest.
```python
l = [ [ 0, 1, 2 ], [ 3, 4, 5 ] ]
print(l[0][2]) # [2] refers to the fastest running index

n = numpy.array(l)
print(n.flatten()) # -> [ 0, 1, 2, 3, 4, 5 ]
print(n[0, 2])     # -> 2
```
