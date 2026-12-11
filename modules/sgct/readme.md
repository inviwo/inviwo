Imports [SGCT](https://github.com/sgct/sgct) into Inviwo and provides an Inviwo Camera (SGCTCamera) 
that can be handle SGCT renderdata.

Also provideds a network facility to sync Inviwo network changes between SGCT nodes.

The overlay port uses SGCT 4. Existing version 1 cluster configuration files are upgraded
in memory by SGCT; verify fisheye orientation and other calibration settings before use.
Controller and render nodes should be updated together. The upstream OpenVR integration
has been replaced by OpenXR.
