# SGCT module network actions for cameras and backgrounds

The SGCT module now registers two `Network` type `ModuleAction`s, available from the `&Action`
menu in the Inviwo editor:

* `Use SGCT Camera for all Perspective Cameras` replaces the camera of every `CameraProperty`
  currently using a `PerspectiveCamera` with an `SGCTCamera`.
* `Use Uniform Color for all Backgrounds` sets the style of every `Background` processor (from
  the BaseGL module) in the network to `Uniform color`. The processor and its option are looked
  up by their stable identifiers to avoid a hard dependency on the BaseGL module.
