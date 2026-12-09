# Factories are no longer singletons

__Singeltons__ The factories are not singletons any longer. They are now owned by InviwoApplication, one can ask InviwoApplication for them. There is a script `tools/refactoring/factoryfixes.py` to update code.
