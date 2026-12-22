# SGCT brushing and linking synchronization

Interactive brushing and linking state (selection, highlighting, and filtering) is now
synchronized from the SGCT server to its render nodes, in addition to the existing processor
network topology and property synchronization. Brushing operations are replicated as compact,
binary-encoded `BitSet` payloads so that selections made on the master node are reflected on all
clients.

`BitSet` gained `toBytes()`/`fromBytes()` for a compact, bounds-checked binary representation,
used by the new synchronization commands instead of the existing XML/base64 `serialize()`.

`BrushingAndLinkingManager` gained `onBrushingSync()`, which notifies listeners exactly once per
externally triggered `brush()`/`clearIndices()` call, as opposed to the internal propagation to
parent/child managers. This is used internally by the SGCT module and is also available for other
use cases that need to observe brushing and linking operations without duplicates.
