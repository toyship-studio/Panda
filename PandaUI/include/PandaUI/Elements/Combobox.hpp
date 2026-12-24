#pragma once

#include "PandaUI/Core/Appearance.hpp"

#include "PandaUI/Elements/Control.hpp"

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace PandaUI {

class Label;
class Popup;
class ListView;
class TextField;

// Dropdown list: shows the selected item and a chevron, opens an overlay with the list of
// choices on click. Built on Popup + ListView (selection/hover/scroll are reused).
// A list longer than the dropdown shows (maxVisibleRows) is searched: the dropdown opens with a
// search field that has the keyboard — typing filters the rows (a choice that starts with the text
// first, then one that has it), the arrows walk them, Enter takes the highlighted one; Escape
// takes the text back, then closes.
// The look of a combobox: the recessed plate per state (as a text field), the chevron, the font and
// the geometry; the dropdown card is a popover (Elevation::Popover) with a list.
struct ComboboxAppearance {
    LayerStyle normal{ThemeColor::input, ThemeColor::borderMed};
    LayerStyle hovered{ThemeColor::input, ThemeColor::borderStrong};
    LayerStyle focused{ThemeColor::input, ThemeColor::focusRing};
    LayerStyle disabled{ThemeColor::inputDeep, ThemeColor::borderMed};
    ThemeColor chevron = ThemeColor::textDim;
    ThemeColor chevronDisabled = ThemeColor::textDisabled;
    Font font = Font(16.f);
    float height = 28.f; // = the height of the text fields
    float paddingLeft = Spacing::md;
    float paddingRight = 24.f; // room for the chevron on the right
    float chevronHalf = 4.f;
    float chevronDrop = 2.2f;
    float chevronThickness = 1.6f;
    CornerRadii cornerRadius = CornerRadii(Radius::sm);
    float borderWidth = 1.f;
    int maxVisibleRows = 8; // a longer list scrolls, and has a search field
    float cardPadding = 4.f;
};

class Combobox : public Control {
public:
    using SelectionChangedCallback = std::function<void(Combobox &)>;

    Combobox();
    ~Combobox() override;

    // The look of the comboboxes created from now on (Appearance.hpp).
    static ComboboxAppearance &defaultAppearance();
    void setAppearance(const ComboboxAppearance &appearance);
    const ComboboxAppearance &appearance() const {
        return m_appearance;
    }

    void setItems(std::vector<std::string> items);
    const std::vector<std::string> &items() const {
        return m_items;
    }
    void addItem(std::string item);
    void removeAllItems();
    int numberOfItems() const {
        return static_cast<int>(m_items.size());
    }

    void setSelectedIndex(int index); // -1 — clear the selection (the placeholder is shown)
    int selectedIndex() const {
        return m_selectedIndex;
    }
    std::string selectedText() const; // current item or placeholder

    void setPlaceholder(std::string text);
    const std::string &placeholder() const {
        return m_placeholder;
    }
    void setOnSelectionChanged(SelectionChangedCallback callback);

    bool keyDown(KeyEvent &event) override; // open: ↑/↓ highlight, Enter — select, Esc — close; closed: ↑/↓ change the selection, Enter — open
    void describeAccessibility(Accessibility &accessibility) const override {
        accessibility.role = "combobox";
        accessibility.value = selectedText();
        accessibility.atomic = true;
    }
    void performPrimaryAction() override;

protected:
    void controlStateChanged(ControlState previous, ControlState current) override;
    void themeChanged() override;
    void focusChanged(bool focused) override; // losing focus closes the dropdown; focus border
    void draw(Rect bounds) override;

private:
    class DropdownCard;

    void openDropdown();
    void filterDropdown(const std::string &query); // the rows of the open list: the items that match
    void moveDropdownHighlight(int delta); // ↑/↓ over the open list (highlight, no commit)
    void commitDropdown();                 // select the highlighted item and close
    void closeDropdown();                  // without a choice (Escape)
    int itemOfRow(int row) const;          // the item a row of the open list shows; -1 — none
    void stepSelection(int delta);         // ↑/↓ with the list closed — direct selection change
    void updateLabel();
    void applyAppearance();
    void applyStyle();

    ComboboxAppearance m_appearance;
    std::vector<std::string> m_items;
    int m_selectedIndex = -1;
    std::string m_placeholder;
    std::shared_ptr<Label> m_label;
    SelectionChangedCallback m_onSelectionChanged;
    Popup *m_dropdown = nullptr;       // the open dropdown (or null) — do not open it again
    ListView *m_dropdownList = nullptr; // the list inside the dropdown (for arrow-key navigation)
    TextField *m_dropdownSearch = nullptr; // the search of a long list (null — the list is short)
    Label *m_dropdownEmpty = nullptr;      // "Nothing found", in place of the rows
    std::vector<int> m_dropdownRows;       // row of the open list → index in m_items
};

} // namespace PandaUI
