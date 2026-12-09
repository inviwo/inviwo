# Updated Brushing & Linking

![Brushing & Linking](images/brushing.jpg)
Brushing & Linking (B&L) was completely reworked. Now the B&L inports and outports have their own B&L managers. Brushing events were deprecated and replaced with brushing actions in the B&L manager. The manager supports brushing actions for *filtering*, *selecting*, and *highlighting*.

+ `BrushingAction::Filter` filters the given indices. The result is the union of all filter actions.
+ `BrushingAction::Select` replaces the current (global) selection
+ `BrushingAction::Highlight` allows to have an additional set of indices for highlighting things besides a regular selection, for example when hovering items with the mouse.

To trigger a brushing action call `brush(BrushAction::Select, target, indices)` on either manager or B&L port. The target defines the type of selection. Default targets exist for row selection (default) and column selection with the option to add custom ones if necessary.

In addition, B&L is now using `BitSet` (see `inviwo/core/datastructures/bitset.h`) to represent selections and filtering. Note that the data type of Brushing & Linking indices was changed to `uint32_t`.

The manager also provides functionality to query the latest updates: `isModified()`, `getModifiedActions()`, `isTargetModified()`, `isSelectionModified()`, `isHighlightModified()`, `isFilteringModified()`, and more. For example
```c++
void MyProcessor::process() {

    if (brushingPort_.isSelectionModified()) {
        const BitSet& selected = brushingPort_.getSelectedIndices();
        ...
    }
    if (brushingPort_.isHighlightModified()) {
        const BitSet& highlighted = brushingPort_.getHighlightedIndices();
        ...
    }
    // or check for individual modifications
    if (brushingPort_.getModifiedActions() & BrushingModification::Filtered) {
        ...
    }
}
```
