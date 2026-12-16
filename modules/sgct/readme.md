Imports [SGCT](https://github.com/sgct/sgct) into Inviwo and provides an Inviwo Camera (SGCTCamera)
that can be handle SGCT renderdata.

Also provideds a network facility to sync Inviwo network changes between SGCT nodes.

The overlay port uses SGCT 4. Existing version 1 cluster configuration files are upgraded
in memory by SGCT; verify fisheye orientation and other calibration settings before use.
Controller and render nodes should be updated together. The upstream OpenVR integration
has been replaced by OpenXR.

To select the output for SGCT, right-click a canvas processor in the network editor and
choose **SGCT > Use as SGCT Canvas**. The choice is saved in the workspace and synchronized
to render nodes. If no canvas is selected, SGCT uses the first canvas.
