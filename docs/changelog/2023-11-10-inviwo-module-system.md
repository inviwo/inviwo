# Inviwo module system

A new target `inviwo-module-system` that sits in between the applications (Inviwo, glfwminimim, etc) and the Inviwo modules has been added. The new target takes care of linking/loading modules, and each application can just link to this target instead. Refer to`apps/inviwo_glfwminimum/CMakeLists.txt` and `apps/inviwo_glfwminimum/glfwminimum.cpp` for an example.
