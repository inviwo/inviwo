# Guard and include cleanup

We have removed all uses of the `<inviwo/core/common/inviwo.h>` from the core.
Rather include the needed headers directly. We have also changed all include guards
to use `#pragma once` instead of the ifdef dance. There is a helper script in
`tools/refactoring/update-inc-guard.py` that can be used on other repos.
