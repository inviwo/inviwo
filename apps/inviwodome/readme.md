# Testing Inviwo Dome locally

Build the `inviwo` controller and `inviwo-dome` application, then run:

```powershell
.\apps\inviwodome\scripts\start-dome.ps1 `
    -BinDir C:\Users\petst55.AD\Projects\builds\peter-msvc-dev\bin\Debug -Wait
```

The default configuration is [control_and_fisheye.json](scripts/control_and_fisheye.json):
one controller and one fisheye client. For another cluster:

```powershell
.\apps\inviwodome\scripts\start-dome.ps1 `
    -BinDir C:\build\bin\Debug -Config C:\configs\cluster.json -Clients 3 -Wait
```

The configuration must define one controller (node 0) and the requested number of
clients (nodes 1 onward). Omit `-Clients` to infer the count from the configuration.
Use loopback addresses (`localhost`, `127.0.0.1`, etc.) and distinct node ports for
local testing. The bundled `single_fisheye.json` and `two_nodes.json` use
site-specific addresses; adapt those before using them locally.

With `-Wait`, closing the controller or pressing Ctrl+C stops the remaining
processes. Without `-Wait`, the launcher returns the process objects and leaves
the cluster running. Startup failures stop only processes started by this launcher.
Use `-WhatIf` to check paths and the client count without starting applications.
Use `-LogDir C:\logs\dome` to capture separate stdout and stderr logs for each
process. Files in that directory are overwritten on each launch.

In the controller, edit the processor network or properties and verify that the
client rendering follows those changes. This launcher checks process startup, not
rendering correctness, synchronization, or dome calibration.
