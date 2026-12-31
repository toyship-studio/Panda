#pragma once

#include "PandaUI/Core/Accessibility.hpp"
#include "PandaUI/Core/Animation.hpp"
#include "PandaUI/Core/Base.hpp"
#include "PandaUI/Core/Cursor.hpp"
#include "PandaUI/Core/DragAndDrop.hpp"
#include "PandaUI/Core/KeyboardEvent.hpp"
#include "PandaUI/Layout/Layout.hpp"
#include "PandaUI/Layout/LayoutStrategy.hpp"
#include "PandaUI/Core/PointerEvent.hpp"
#include "PandaUI/Rendering/Layer.hpp"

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
    // A view placed by hand (the init(frame:) of a UIView): setFrame(frame). A frame of zero is
    // none — the layout of the superview places the view.
    explicit View(Rect frame);
    virtual ~View();
    /* ------------------------------ Life cycle ------------------------------ */
    virtual void update(double deltaTime) {}
    // The layout gave the view and its subviews their frames (the layoutSubviews of UIKit): a view
    // that places something by hand does it here. What it places is there in the frame that is
    // drawn next, laid out in the size it was given.
    virtual void layoutSubviews() {}

    /* ------------------------------ Hierarchy ------------------------------ */
    // The last of the subviews, drawn over the others. A view that is in another one leaves it.
    // The view itself and the views it is in cannot be put into it: std::invalid_argument.
    void addSubview(std::shared_ptr<View> view);
    // The view at this place among the subviews (the end, when there are fewer). A subview of
    // this view goes to the place and stays what it is — in the window, with its state and with
    // what moves it: a list is put in another order by this, and inside animate() its rows go
    // to their new places.
    void insertSubview(std::shared_ptr<View> view, size_t index);
    // The view right above a subview of this one — drawn over it, after it in the layout — or
    // right below it (the insertSubview(_:aboveSubview:) and (_:belowSubview:) of UIKit). With a
    // sibling that is no subview of this view the view is added on top.
    void insertSubviewAbove(std::shared_ptr<View> view, const View &sibling);
    void insertSubviewBelow(std::shared_ptr<View> view, const View &sibling);
    // A subview of this view goes over all the others — the last of them — or under them all.
    // What is no subview of this view is left where it is.
    void bringSubviewToFront(const View &view);
    void sendSubviewToBack(const View &view);
    void removeSubview(std::shared_ptr<View> view);
    void removeSubview(View *view);
    void removeAllSubviews();
    void removeFromSuperview();
    View *getSuperview() const {
        return m_superview;
    }
    // The view is `view` or lies in it, however deep.
    bool isDescendantOf(const View &view) const;
    // A number the code that builds a screen tells its views apart by (the tag of a UIView); 0
    // unless set. viewWithTag looks through the view and everything in it, the view first, and
    // gives the first with the tag; none — null.
    void setTag(int tag) {
        m_tag = tag;
    }
    int getTag() const {
        return m_tag;
    }
    std::shared_ptr<View> viewWithTag(int tag);
    Context *getContext() const {
        return m_context;
    }

    /* ------------------------------ Layout ------------------------------ */
    // What the view asks of the layout: how it lies in its container, and how its own subviews
    // lie in it.
    Layout &layout() {
        return m_layout;
    }
    const Layout &layout() const {
        return m_layout;
    }
    // How the subviews are placed (Layout/LayoutStrategy.hpp): by flexbox unless set, where they
    // are put by hand, by conditions between them, or by a layout of one's own. The view above
    // gives this one its frame; the layout chosen here gives theirs to what is in it. Changed, it
    // places the same subviews anew — they stay the views they are, with their state. A layout
    // equal to the one in force changes nothing and asks for no pass.
    void setChildLayout(const ChildLayout &layout);
    ChildLayout getChildLayout() const;
    // What names the view to a layout: in a condition (LayoutItem), in what a layout answers. No
    // two views have the same, and none gets the one of a view that is gone.
    LayoutID layoutID() const;
    // The view with this ID, the view itself or one in it; none — null.
    std::shared_ptr<View> viewWithLayoutID(LayoutID id);
    // Why the layout of the subviews could not do what it was asked — place them, or say the room
    // they need: conditions that cannot hold together, or leave a choice, a view named that is not
    // there. Until it places them they stay where they were put last. Ok — it placed them.
    LayoutDiagnostic getLayoutDiagnostic() const;
    void setNeedsLayout();
    void setNeedsDisplay();
    bool needsLayout() const {
        return m_needsLayout;
    }
    // Lays out the window the view is in now — of a view in none, all that it is in —, when
    // something asked for a layout since the last one (the layoutIfNeeded of UIKit): the frames are
    // read right after a change, and inside animate() the views go to them by its animation.
    void layoutIfNeeded();
    // The size the view asks for by what it shows, its padding included — a picture its own, a
    // dial the one it is drawn for (the intrinsicContentSize of a UIView). It gets it where nothing
    // else says its size: none was set, nothing stretches it. NO_INTRINSIC_METRIC in a direction,
    // the answer of a view that shows nothing itself in both: as large as its subviews need. A view
    // with subviews may say a size too — they are laid out in the one it gets —, and its base class
    // answers with what they need: an override of a button starts from that.
    virtual Size intrinsicContentSize() const;
    // Said of a direction by intrinsicContentSize(): the view has no size of its own there (the
    // noIntrinsicMetric of a UIView).
    static constexpr float NO_INTRINSIC_METRIC = -1.f;
    // The size the view asks for in the room there is, 0 in a direction — without end: a text is
    // higher where it is narrower (the sizeThatFits(_:) of a UIView). It is this the layout asks
    // for; the intrinsicContentSize() unless a view says otherwise.
    virtual Size sizeThatFits(Size size) const;
    // What the view shows is another thing, and with it the size it asks for: it is asked again.
    void invalidateIntrinsicContentSize();
    // The view takes the size it asks for, where it is; what wraps keeps the width it has (the
    // sizeToFit of a UIView). For a view placed by hand: one the layout places asks for its size
    // itself.
    void sizeToFit();

    /* ------------------------------ Transform ------------------------------ */
    // How the view is drawn apart from where the layout put it — moved, scaled, turned — with
    // everything in it, with no layout pass, and with the views around it staying where they
    // are (the transform of a UIView, kept as the properties it is made of). Set inside
    // animate() (Core/Animation.hpp), each is drawn on its way. The view and what is in it know
    // nothing of it in their own coordinates (getBounds), and a press reaches a scaled or turned
    // view where it is seen.

    // Moved from the place the layout gave it: the knob of a switch, a card that follows a finger.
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
    // The offset, the scale and the rotation as one (the transform of a UIView): scaled and
    // turned about the anchor, then moved by the offset; the identity while the view has none of
    // them. Set, a transform is taken apart into the three — a skew is no part of a view and is
    // left out —, so inside animate() each goes on its way; of the rotations that give its
    // direction the one nearest to what the view has is taken, so a turn goes the short way round.
    void setTransform(const AffineTransform &transform);
    AffineTransform getTransform() const;

    /* ------------------------------ Coordinates ------------------------------ */
    // The view in its own coordinates (the bounds of a UIView): its size, at (0, 0). They are
    // counted from its top left corner, in points, and know nothing of where the view is nor of
    // what scales and turns it and the views above it. In them are the frames of its subviews,
    // what it draws and the points it is asked about (hitTest, pointInside). The coordinates of a
    // scroll view are those of its content: what is scrolled keeps its place, and the bounds
    // start at the content offset.
    //
    // The only other ones are those of the window, as it is seen: there an event is
    // (PointerEvent::locationInView brings it into the view) and there a popup opens.
    Rect getBounds() const {
        return Rect(m_boundsOrigin, m_frame.size);
    }
    // A point or a rectangle of this view in the coordinates of another view of the window — null:
    // of the window itself — and one of another view in the coordinates of this one (the
    // convert(_:to:) and convert(_:from:) of a UIView). Of a rectangle that is turned on the way —
    // the one around it.
    Point convertPointToView(Point point, const View *view) const;
    Point convertPointFromView(Point point, const View *view) const;
    Rect convertRectToView(Rect rect, const View *view) const;
    Rect convertRectFromView(Rect rect, const View *view) const;
    // Where the view is seen in the window: convertRectToView(getBounds(), nullptr).
    Rect getWorldFrame() const;

    /* ------------------------------ Transitions ------------------------------ */
    // How the view comes and goes (Transition): Transition::automatic() unless set.
    void setTransition(const Transition &transition);
    Transition getTransition() const {
        return m_transition ? *m_transition : Transition();
    }

    /* ------------------------------ Properties ------------------------------ */
    Layer &layer() {
        return m_layer;
    }
    const Layer &layer() const {
        return m_layer;
    }
    // Where the view is in its superview: where it was placed by hand, or by the last layout.
    Rect getFrame() const {
        return m_frame;
    }
    // Places the view by hand, as a UIView with no constraints is placed: out of the flow of its
    // superview (PositionType::Absolute), at this origin in it, of this size, on whole points. What
    // is in the view is laid out in that size before it is drawn (layoutIfNeeded() — now).
    void setFrame(Rect frame);
    // The middle of the frame, in the superview (the center of a UIView). Set, the view is
    // placed by hand with its middle there, whatever size the layout gives it — a mark over a
    // point of the scene, a label that follows a finger. setFrame takes a center that was set
    // back.
    void setCenter(Point center);
    Point getCenter() const {
        return Point(m_frame.origin.x + m_frame.size.width * 0.5f, m_frame.origin.y + m_frame.size.height * 0.5f);
    }
    // The color of the layer (the backgroundColor of a UIView). A theme token
    // (ThemeColor::surface) follows the theme by itself; a Color is a snapshot. What it is now —
    // getBackgroundColor().resolve().
    void setBackgroundColor(ThemeColor color) {
        m_layer.setBackgroundColor(color);
    }
    const ThemeColor &getBackgroundColor() const {
        return m_layer.backgroundColor();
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
    virtual void setEnabled(bool enabled);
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
    // The view takes the keys of its window — it is focused (the becomeFirstResponder of
    // UIKit): a text field starts to be typed in. false — it cannot (canBecomeFocused) or it is
    // in no window. resignFirstResponder gives the focus up: nobody has it then; false — the
    // view did not have it.
    bool becomeFirstResponder();
    bool resignFirstResponder();
    bool isFirstResponder() const {
        return m_isFocused;
    }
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
    void setAccessibilityIdentifier(std::string identifier) {
        m_accessibilityIdentifier = std::move(identifier);
    }
    const std::string &getAccessibilityIdentifier() const {
        return m_accessibilityIdentifier;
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
        m_layer.setMasksToBounds(clipsToBounds);
    }
    bool clipsToBounds() const {
        return m_layer.masksToBounds();
    }
    // How much of the view is there, 0..1 — with everything in it: its text or picture and its
    // subviews fade with it (the alpha of a UIView; layer().opacity() is the same number). At 0
    // the view is not drawn and takes no input. Inside animate() it is drawn on its way there.
    void setAlpha(float alpha);
    float getAlpha() const {
        return m_layer.opacity();
    }
    const std::vector<std::shared_ptr<View>> &getSubviews() const {
        return m_subviews;
    }
    // Whether a point is in the view: inside its bounds, unless the view says otherwise — a round
    // button, a small one that takes a finger beside it. The point is in the view's own
    // coordinates.
    virtual bool pointInside(Point point) const;
    // The innermost view at a point of this one that takes the pointer, itself or one in it; null
    // — none. A view answers for the points it says are in it (pointInside), and asks its
    // subviews in their own coordinates, the one on top first.
    virtual View *hitTest(Point point);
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
    // with how far it went, as the view has it: along its own axes. A view that scrolls with a
    // finger takes it (true) — as a UIScrollView takes a pan that began on a button: it gets the
    // moves and the release of that finger from then on, and the views under the finger that had
    // the press get interactionCancelled (a button lets go without its action). A scroll view still
    // moving takes it at the down: the touch stops it and presses nothing.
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
    // (event.position: a menu is a layer of the window), and the press is over with that — no
    // view gets it as a pointerDown, and what had the press of the finger lets go. A view answers
    // only when it has a menu to show (a list with no menu callback does not). Asked of no view
    // that answers, the secondary button is a press like any other (a viewport turns its camera
    // with it).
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
    // of a drag, after the movement threshold). `location` is the point of the view it was grabbed
    // by. By default a view is not a source.
    virtual bool prepareDrag(DragPayload &payload, Point location) {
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

    // The view came into a window or left it (the didMoveToWindow of UIKit): getContext() is the
    // window it is in now — null when it is in none. Its subviews are told before it.
    virtual void didMoveToWindow() {}
    // The view was put into another view or taken out of one (the didMoveToSuperview of UIKit):
    // getSuperview() is the one it is in now — null when it is in none. Told after
    // didMoveToWindow.
    virtual void didMoveToSuperview() {}

    virtual void hoverChanged(bool hovered) {}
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
    // insets of the moment in didMoveToWindow.
    virtual void safeAreaInsetsDidChange() {}

protected:
    // What the view draws by itself, over its layer and under its subviews (the draw(_:) of a
    // UIView): what is given to the renderer here is in the view's own coordinates. `bounds` are
    // getBounds(), of the size the view is drawn at now — while its size is on its way, that of
    // the moment.
    virtual void draw(Rect bounds) {}

    std::vector<std::shared_ptr<View>> m_subviews;

private:
    void setContext(Context *context);
    void restyle(); // themeChanged(), stamped with the current theme generation
    void updateHierarchy(double deltaTime);
    void propagateSafeAreaInsetsDidChange();
    // The frames of the layout, for the view and all it holds (ViewInternal::layOut). Inside an
    // animate() — with its transaction — the views that were shown before go to their frames by
    // its animation.
    void calculateLayout(const std::shared_ptr<TransactionState> &transaction);
    // The view is at `frame` from now on, on whole points: the layout will say the same.
    void takeFrame(Rect frame);
    // The view went from this frame to the one it has: with a transaction by its animation.
    void frameChanged(Rect before, const std::shared_ptr<TransactionState> &transaction);
    // The view came into its window — or was shown in it — in the layout being made: it is placed
    // there, and nothing of it moves from a frame it had before.
    bool enteredNow() const;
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
    // From the coordinates of the view to those of its superview — of the window, for a layer of
    // it —, and all the way to those of `view`; null — of the window.
    AffineTransform transformToSuperview() const;
    AffineTransform transformToView(const View *view) const;
    // A point of the superview as the view has it. false — nothing is left of the view to have it:
    // it is scaled to nothing.
    bool takeFromSuperview(Point &point) const;
    // A distance of the window — how far a pointer went, a turn of a wheel — as the view has it:
    // along its own axes and in its own scale.
    Point distanceFromWindow(Point distance) const;
    // A change of what is drawn of the view may have to be shown on its way: it is in a window,
    // and an animate() is being run or something already moves it.
    bool showsChanges() const;
    // A color of the layer went from one to another: inside animate() it is drawn on its way.
    void layerColorChanged(bool border, Color before, Color after);
    // What of the view's own coordinates is at its top left corner (ScrollView).
    void setBoundsOrigin(Point origin);
    // Draws the view inside its superview, whose coordinates start at `parentOrigin` of the window:
    // where and how the running animations show it, or what it looked like while it leaves.
    void render(Point parentOrigin);
    // The view as it is, in `frame` of the window: its layer, what it draws, its subviews.
    void renderBody(Rect frame);
    Rect m_frame;
    Point m_offset;
    // The point of the view's own coordinates at its top left corner: the content offset of a
    // scroll view, which sets it; (0, 0) of any other view.
    Point m_boundsOrigin;
    Layout m_layout;
    Layer m_layer;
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
    uint32_t m_enteredIn = 0; // the layout of the window it got the first such frame in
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
    std::string m_accessibilityIdentifier;
    int m_tag = 0;
    uint64_t m_themeGeneration; // the theme this view was last styled under
    friend struct ViewInternal;
    friend class Layout;
    friend class LayoutContext;
    friend class FlexLayout;
    friend class Context;
    friend class Animator;
    friend class Layer;
    friend class ScrollView;
};

} // namespace PandaUI
