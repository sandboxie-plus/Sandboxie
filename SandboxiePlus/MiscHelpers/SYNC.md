# Where this code comes from

`MiscHelpers/` (CoreHelpers and GuiHelpers) and `qextwidgets/` are shared with
TaskExplorer and Wineboxie. The copies are synced by hand; nothing is fetched
from another repository.

| Source | Revision taken in | Date |
|---|---|---|
| TaskExplorer (SVN) | r721 | 2026-12-21 |
| Wineboxie (SVN) | r76 | 2026-12-21 |
| Sandboxie (SVN) | r1776 | 2026-12-21 |

To sync again: three-way merge with the revision above as the base, then update
the table.

Differences to TaskExplorer that are meant to stay:

- `HttpServer/`, `FlexError.h`, `PoolAllocator.h`, `CheckableComboBox`,
  `CheckList.h`, `CodeEdit`, `MultiErrorDialog` and `NeonEffect.h` exist only here.
- `IncrementalPlot` (needs qwt), `IconExtreactor` and `SVariant` are left out,
  nothing here uses them.
- `TreeItemModel`: a node may be given its model, which then checks indexes.
- `TreeViewEx`: `SetEmptyDoubleClick(true)` reports a double click beside the rows.
- `ProgressDialog`: the old names `OnProgressMessage` and `OnStatusMessage`.
- `DebugHelpers.cpp`: the crash handler passes debug output exceptions on.

A new source file goes into `CMakeLists.txt`, the `.vcxproj` and, for the
translations, `MiscHelpers.pri`. The CMake build stops if the first two differ.
