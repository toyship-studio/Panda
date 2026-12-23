#pragma once

#include "PandaUI/Core/Accessibility.hpp"
#include "PandaUI/Core/Animation.hpp"
#include "PandaUI/Core/Base.hpp"
#include "PandaUI/Core/Cursor.hpp"
#include "PandaUI/Core/DragAndDrop.hpp"
#include "PandaUI/Core/KeyboardEvent.hpp"
#include "PandaUI/Layout/Layout.hpp"
#include "PandaUI/Core/PointerEvent.hpp"
#include "PandaUI/Rendering/Surface.hpp"

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace PandaUI {

class Animator;
class Context;
struct Presentation;
struct ViewInternal;

class View : public std::enable_shared_from_this<View> {
public:
    View();
    View(Rect frame);
    virtual ~View();
    /* ------------------------------ Life cycle ------------------------------ */
    virtual void update(double deltaTime) {}
    virtual void viewDidCalculateLayout() {}

    /* ------------------------------ Hierarchy ------------------------------ */
    // IMPORTANT: a view with an intrinsic content size (measure-leaf — Label/TextField) must NOT have
    // children (Yoga limitation; caught by an assert in addSubview). Accessories/icons go into a
    // wrapper container.
    void addSubview(std::shared_ptr<View> view);
    // The view at this place among the subviews (the end, when there are fewer). A subview of
    // this view goes to the place and stays what it is — in the window, with its state and with
    // what moves it: a list is put in another order by this, and inside animate() its rows go
    // to their new places.
    void insertSubview(std::shared_ptr<View> view, size_t index);
    void removeSubview(std::shared_ptr<View> view);
    void removeSubview(View *view);
    void removeAllSubviews();
    void removeFromSuperview();
    View *getSuperview() const {
        return m_superview;
    }
    Context *getContext() const {
        return m_context;
    }

    /* ------------------------------ Layout ------------------------------ */
    Layout &layout() {
        return m_layout;
    }
    const Layout &layout() const {
        return m_layout;
    }
    // Shortcuts for a view placed by hand: its size, its origin in the superview, out of the flow,
    // the insets from the edges of the superview. Everything else is layout().
    void layoutSetSize(Size size);
    void layoutSetOrigin(Point point);
    void layoutSetAbsolute();
    void layoutSetInsetsFromParent(EdgeInsets insets);
    void setNeedsLayout();
    void setNeedsDisplay();
    bool needsLayout() const {
        return m_needsLayout;
    }
    virtual Size intrinsicContentSize(Size availableSize = {}) const {
        return {};
    }

    /* ------------------------------ Transform ------------------------------ */
    // How the view is drawn apart from where the layout put it — moved, scaled, turned — with
    // everything in it, with no layout pass, and with the views around it staying where they
    // are (the transform of a UIView, kept as the properties it is made of). Set inside
    // animate() (Core/Animation.hpp), each is drawn on its way.
    //
    // The coordinates the view works in know nothing of its scale and its rotation, nor of
    // those of the views above it: getWorldFrame(), the frame draw() is given and the position
    // of an event the view is handed are what they would be with none — so a view measures and
    // draws as it always does, and a press reaches a scaled or turned view where it is seen.
    // Only what leaves these coordinates is led out of them (convertToWindow): the place a popup
    // opens at, the rectangle a test clicks.

    // Moved from the place the layout gave it: the content of a scroll view, the knob of a
    // toggle, a card that follows a finger.
    void setOffset(Point offset);
    Point getOffset() const {
        return m_offset;
    }
    // Larger or smaller about its anchor; 1 — as laid out. A scale of 0 leaves nothing of the
    // view: it is not drawn and takes no input.
    void setScale(float scale);
    void setScale(float x, float y);
    Size getScale() const; // the width — along x, the height — along y
    // Turned about its anchor, in degrees clockwise.
    void setRotation(float degrees);
    float getRotation() const;
    // The point the view is scaled and turned about, in shares of its size: (0, 0) — its top
    // left corner, (1, 1) — the bottom right one; its center, (0.5, 0.5), unless set (the
    // anchorPoint of a CALayer). Takes effect at once, inside animate() as well.
    void setTransformAnchor(Point anchor);
    Point getTransformAnchor() const;
    // The scale and the rotation as one transform of the coordinates the view works in; the
    // identity while it has neither.
    AffineTransform getTransform() const;
    // A point of the coordinates the view works in as it is in the window — through the scale
    // and the rotation of the view and of every view above it —, the rectangle around what a
    // rectangle becomes there, and a point of the window in the coordinates of the view.
    Point convertToWindow(Point point) const;
    Rect convertToWindow(Rect rect) const;
    Point convertFromWindow(Point point) const;

    /* ------------------------------ Transitions ------------------------------ */
    // How the view comes and goes (Transition): Transition::automatic() unless set.
    void setTransition(const Transition &transition);

    /* ------------------------------ Properties ------------------------------ */
    Surface &surface() {
        return m_surface;
    }
    const Surface &surface() const {
        return m_surface;
    }
    Rect getFrame() const {
        return m_frame;
    }
    // Where the view is in the coordinates it works in: its frame and its offset, with those of
    // every view above it. A scale or a rotation is no part of it (convertToWindow).
    Rect getWorldFrame() const;
    // A theme token (ThemeColor::surface) follows the theme by itself; a Color is a snapshot.
    void setBackgroundColor(ThemeColor color) {
        m_surface.setBackgroundColor(color);
    }
    Color getBackgroundColor() const {
        return m_surface.backgroundColor();
    }
    // Not drawn and not hit, the place in the layout is kept.
    void setHidden(bool hidden);
    bool isHidden() const {
        return m_isHidden;
    }
    // Not drawn, not hit and out of the layout: the view takes no place until it is brought back
    // (a row of a form that does not apply now, a banner with nothing to say). The two are set
    // apart and neither undoes the other: a view shows when it is neither hidden nor collapsed.
    void setCollapsed(bool collapsed);
    bool isCollapsed() const {
        return m_isCollapsed;
    }
    // What the two come to: the view is neither hidden nor collapsed. The views above it are not
    // asked — a view shown inside a hidden one says true.
    bool isShown() const {
        return !m_isHidden && !m_isCollapsed;
    }
    // A disabled view takes no input — no press, no key, no scroll, no drop — and nothing in it
    // does, nor takes the focus. It is still what the pointer is over: its tooltip shows, and a
    // press on it reaches no view behind it; the events it does not take go on to the views
    // above it (a click on a disabled button of a row is a click on the row).
    void setEnabled(bool enabled);
    bool isEnabled() const {
        return m_isEnabled;
    }
    void setFocusable(bool focusable);
    bool isFocusable() const {
        return m_isFocusable;
    }
    bool isFocused() const {
        return m_isFocused;
    }
    virtual bool canBecomeFocused() const;
    // false: the view and everything in it are no targets of the pointer, which goes to what is
    // behind them — a label or an icon inside a control, a decoration.
    void setUserInteractionEnabled(bool enabled);
    bool isUserInteractionEnabled() const {
        return m_isUserInteractionEnabled;
    }
    // true: the view itself is no target of the pointer, its subviews are — a layer that only
    // places controls over something else (a strip that centers a banner over a viewport). The
    // pointer between the controls goes to what is behind the layer.
    void setPassesPointerThrough(bool passes);
    bool passesPointerThrough() const {
        return m_passesPointerThrough;
    }
    bool isHovered() const {
        return m_isHovered;
    }
    void setCursor(Cursor cursor) {
        m_cursor = cursor;
    }
    Cursor getCursor() const {
        return m_cursor;
    }
    // Hover tooltip. An empty string means no tooltip. The context shows it as an overlay bubble
    // after a delay and hides it when the cursor leaves.
    void setTooltip(std::string tooltip) {
        m_tooltip = std::move(tooltip);
    }
    const std::string &getTooltip() const {
        return m_tooltip;
    }
    /* ------------------------------ Accessibility ------------------------------ */
    // The name a UI test finds the view by, given by the code that builds the screen (the
    // accessibilityIdentifier of UIKit). Shown nowhere; empty by default.
    void setAccessibilityId(std::string id) {
        m_accessibilityId = std::move(id);
    }
    const std::string &getAccessibilityId() const {
        return m_accessibilityId;
    }
    // What the view is and what it shows now (Core/Accessibility.hpp). A control fills its role,
    // its label and its value; a plain container leaves the description as it is.
    virtual void describeAccessibility(Accessibility &accessibility) const {}
    // A view that makes its rows on demand (a tree, a collection: only the rows in sight exist)
    // scrolls to the row that goes by `name`: the row exists after the next update. false — it
    // has no such row.
    virtual bool revealAccessibilityElement(const std::string &name) {
        return false;
    }
    void setClipsToBounds(bool clipsToBounds) {
        m_surface.setClipsToBounds(clipsToBounds);
    }
    bool clipsToBounds() const {
        return m_surface.clipsToBounds();
    }
    // How much of the view is there, 0..1 — with everything in it: its text or picture and its
    // subviews fade with it. At 0 the view is not drawn and takes no input. Inside animate() it
    // is drawn on its way there.
    void setOpacity(float opacity);
    float getOpacity() const {
        return m_surface.opacity();
    }
    const std::vector<std::shared_ptr<View>> &getSubviews() const {
        return m_subviews;
    }
    // Whether a point of the coordinates the view works in is in the view.
    virtual bool pointInside(Point position) const;
    // The innermost view at the point that takes the pointer, this one or one in it; null — none
    // here. The point is in the coordinates of the superview (of the window, for a layer of it):
    // a view that is scaled or turned takes it back to its own before it asks itself and its
    // subviews.
    virtual View *hitTest(Point position);
    virtual bool pointerDown(PointerEvent &event) {
        return false;
    }
    virtual bool pointerUp(PointerEvent &event) {
        return false;
    }
    virtual bool pointerMove(PointerEvent &event) {
        return false;
    }
    virtual bool scroll(ScrollEvent &event) {
        return false;
    }
    // A finger that came down on this view or on what it holds is offered to it, nearest view
    // first (Context): at the down with `moved` zero, and once the finger moved past a few points
    // with how far it went. A view that scrolls with a finger takes it (true) — as a UIScrollView
    // takes a pan that began on a button: it gets the moves and the release of that finger from then
    // on, and the views under the finger that had the press get interactionCancelled (a button lets
    // go without its action). A scroll view still moving takes it at the down: the touch stops it and
    // presses nothing.
    virtual bool takesTouch(const PointerEvent &event, Point moved) {
        return false;
    }
    // A view that works with the moving finger it was pressed with — a slider, text being selected
    // — keeps it: no scroll view around it is offered the finger, and it is no long press.
    virtual bool keepsTouch() const {
        return false;
    }
    // A finger that stood still on this view or on what it holds (Context::LONG_PRESS, within the
    // slop) is offered to it, nearest view first. A view that does something with a held finger
    // takes it (true): it gets the moves and the release of the finger from then on — text
    // selects the word under it and goes on selecting — and what had the press lets go
    // (interactionCancelled). A finger no view takes asks for a menu (contextMenu); one that gets
    // none stays the press it was, and its release is still a click.
    virtual bool longPress(PointerEvent &event) {
        return false;
    }
    // The menu of what is here was asked for: the secondary button of a mouse went down, or a
    // finger stood still and no view took it (longPress). The views are asked from the one under
    // the pointer up; the first that answers (true) shows its menu where the pointer is
    // (convertToWindow(event.position)), and the press is over with that — no view gets it as a
    // pointerDown, and what had the press of the finger lets go. A view answers only when it has
    // a menu to show (a list with no menu callback does not). Asked of no view that answers, the
    // secondary button is a press like any other (a viewport turns its camera with it).
    virtual bool contextMenu(PointerEvent &event) {
        return false;
    }
    virtual bool keyDown(KeyEvent &event) {
        return false;
    }
    virtual bool keyUp(KeyEvent &event) {
        return false;
    }

    /* ------------------------------ Drag and drop ------------------------------ */
    // Source: return true and fill the payload to start dragging this view (called at the start
    // of a drag, after the movement threshold). localPosition is the grab point, counted from the
    // top left corner of the view. By default a view is not a source.
    virtual bool prepareDrag(DragPayload &payload, Point localPosition) {
        return false;
    }
    // Target: whether a drop is accepted here (checked on every move while looking for a target).
    virtual bool canAcceptDrop(const DragInfo &drag) {
        return false;
    }
    // Target highlight/indicator: cursor enter, movement inside, exit.
    virtual void dragEntered(const DragInfo &drag) {}
    virtual void dragUpdated(const DragInfo &drag) {}
    virtual void dragExited() {}
    // Perform the drop. Return true if accepted.
    virtual bool performDrop(const DragInfo &drag) {
        return false;
    }

    // Called when attached to a Context (added to a shown hierarchy or as an overlay).
    virtual void contextAttached() {}

    virtual void hoverChanged(bool hovered) {}
    virtual void enabledChanged(bool enabled) {}
    virtual void focusChanged(bool focused) {}
    virtual void interactionCancelled() {}
    // Called when the theme changes. Stored colors need nothing: a ThemeColor token resolves at
    // draw time. Override for state DERIVED from the theme (a texture, a cached palette, a view
    // rebuilt from its model).
    virtual void themeChanged() {}
    // Calls themeChanged() for this view and its whole subtree.
    void propagateThemeChanged();
    // The edges of the window the device covers have changed (Context::getSafeAreaInsets; the
    // safeAreaInsetsDidChange of UIKit): a view that keeps its content off them places it anew
    // (SafeAreaView). Every view of the window hears of it. A view that joins a window reads the
    // insets of the moment in contextAttached.
    virtual void safeAreaInsetsChanged() {}

protected:
    // What the view draws by itself, over its surface and under its subviews. `frame` is the view
    // as it is drawn now — its origin with every offset of the views above it (a scroll view
    // moves its content so), and its size: what is drawn goes straight to the renderer in these
    // coordinates. A scale and a rotation, of the view or of one above it, are applied by the
    // renderer to whatever is drawn.
    virtual void draw(Rect frame) {}
    // Makes the view a measure-leaf (the Yoga measure function measures the content by
    // intrinsicContentSize). WARNING: such a view can NO LONGER have children — addSubview trips an
    // assert (see addSubview).
    void setUsesIntrinsicContentSize(bool usesIntrinsicContentSize);
    void invalidateIntrinsicContentSize();

    std::vector<std::shared_ptr<View>> m_subviews;

private:
    void setContext(Context *context);
    void restyle(); // themeChanged(), stamped with the current theme generation
    void updateHierarchy(double deltaTime);
    void propagateSafeAreaInsetsChanged();
    // The frames of the layout, for the view and all it holds. Inside an animate() — with its
    // transaction — the views that were shown before go to their frames by its animation.
    void calculateLayout(const std::shared_ptr<TransactionState> &transaction);
    void applyCalculatedLayout(const std::shared_ptr<TransactionState> &transaction, bool shown);
    void configureYogaNode();
    void setFocused(bool focused);
    void detachSubview(View *view, bool animated);
    // The scale and the rotation of a view that has them.
    struct Transform {
        Size scale = Size(1.f, 1.f);
        float rotation = 0.f;
        Point anchor = Point(0.5f, 0.5f);
    };
    Transform &transform();
    bool isTransformed() const {
        return m_transform != nullptr &&
               (m_transform->scale.width != 1.f || m_transform->scale.height != 1.f || m_transform->rotation != 0.f);
    }
    // getTransform() of the view and of every view above it, as one.
    AffineTransform transformToWindow() const;
    // A change of what is drawn of the view may have to be shown on its way: it is in a window,
    // and an animate() is being run or something already moves it.
    bool showsChanges() const;
    // A color of the surface went from one to another (Surface): inside animate() it is drawn
    // on its way.
    void surfaceColorChanged(bool border, Color before, Color after);
    // Draws the view inside its superview, which is drawn at `parentOrigin`: where and how the
    // running animations show it, or what it looked like while it leaves.
    void render(Point parentOrigin);
    // The view as it is, in `frame` of the window: its surface, what it draws, its subviews.
    void renderBody(Rect frame);
    Rect m_frame;
    Point m_offset;
    Layout m_layout;
    Surface m_surface;
    std::unique_ptr<ViewInternal> m_internal;
    // What is drawn of the view while it is on its way (Runtime/Animator.hpp); none when it is not.
    std::shared_ptr<Presentation> m_presentation;
    std::unique_ptr<Transition> m_transition; // none — automatic
    std::unique_ptr<Transform> m_transform;   // none — neither scaled nor turned, about its center
    View *m_superview;
    Context *m_context;
    bool m_needsLayout;
    // The view has a frame from a layout it was shown in. One that was away — out of the window,
    // collapsed, or inside what was — comes as a whole: nothing in it moves from an old frame.
    bool m_laidOut;
    bool m_enteredNow; // and it got that frame in the last layout
    bool m_isHidden;
    bool m_isCollapsed;
    bool m_isEnabled;
    bool m_isFocusable;
    bool m_isFocused;
    bool m_isUserInteractionEnabled;
    bool m_passesPointerThrough;
    bool m_isHovered;
    Cursor m_cursor;
    std::string m_tooltip;
    std::string m_accessibilityId;
    uint64_t m_themeGeneration; // the theme this view was last styled under
    friend class Layout;
    friend class Context;
    friend class Animator;
    friend class Surface;
};

} // namespace PandaUI
