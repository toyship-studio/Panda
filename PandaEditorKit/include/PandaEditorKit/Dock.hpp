#pragma once

namespace Editor {

// The docks of the editor window: the center, and the tabbed docks at its left, at its right and
// under it. Every kind of window names the dock it opens in — a panel of the editor in the
// layout it is listed in, the tab of an asset by the kind of the asset (AssetKindUi::dock), a
// document of the registry by its type (DocumentType::dock); the worlds live in the center. That
// is where a window appears when it is asked for by what it is (a double click on a file, a
// command of a menu); the "+" of a dock opens a document in that dock, and a tab the user moved
// stays where it was put — the layout of the editor keeps the place of every open tab.
// The values are what the saved layout stores.
enum class Dock { Left, Right, Bottom, Center };

} // namespace Editor
