#pragma once

#include "PandaUI/Core/Animation.hpp"
#include "PandaUI/Core/Base.hpp"
#include "PandaUI/Rendering/DrawList.hpp"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

namespace PandaUI {

class Context;
class UIRenderer;
class View;

// How a view comes or goes, the automatic way resolved (Transition::Kind).
enum class Way : uint8_t {
    None, // at once
    Fade,
    Flow, // opens or closes along its superview, the neighbours move with it
    Move,
    Reveal,
};

// What is drawn of a view while it is on its way to where it already is (the presentation layer
// of Core Animation). The view itself — its frame, its offset, its opacity, whether it is shown —
// is where the change put it at once; a view that is not animating has no presentation at all.
struct Presentation {
    // What the running animations still owe, summed: added to the frame of the view, to its frame
    // offset, to its opacity and to its clip when it is drawn.
    Rect frame;
    Point offset;
    float opacity = 0.f;
    Rect clip;

    // While it comes or goes the view is drawn inside a clip, a rectangle in the coordinates of its
    // superview: its own frame for a view that opens (`clipIsFrame`), `clipRest` otherwise — where
    // the clip ends up, nothing for a view that closes.
    bool clips = false;
    bool clipIsFrame = false;
    Rect clipRest;

    // What the view looked like when it left — hidden, collapsed or removed: drawn in its place
    // until the animations are over, `pictureShift` away from where it was taken and
    // `pictureOpacity` strong once they are.
    std::unique_ptr<DrawList> picture;
    Point pictureShift;
    float pictureOpacity = 1.f;
    Rect leftFrame;          // where the view was then, in its superview
    Way leaving = Way::None; // how it leaves: one that turns back goes on from where it is

    // The pictures of the subviews that were removed, each drawn before the subview that has its
    // index now.
    struct Orphan {
        std::shared_ptr<Presentation> presentation;
        size_t index = 0;
    };
    std::vector<Orphan> orphans;

    // A view that came or went in the flow of its superview waits for the layout that says where
    // its neighbours end up (Animator::placeMembers).
    enum class Pending : uint8_t {
        None,
        Enter,
        Exit,
    };
    Pending pending = Pending::None;
    Animation pendingAnimation;
    bool membersPending = false; // a subview or an orphan of this view waits so

    View *view = nullptr;   // null for what is left of a removed view
    int running = 0;        // animations that still move it
    bool cancelled = false; // its view left the window: what moved it is dropped

    // A picture with nothing left to move it is dropped.
    bool isOver() const {
        return cancelled || (running == 0 && pending == Pending::None);
    }
};

// The one owner of everything that moves in a context (the render server of Core Animation, in
// the process and on the thread of the UI). A change of a view is made at once; what is left to
// show of it — how far the frame was from where it is now, the opacity, the offset — is a run: a
// difference that an animation brings down to nothing. The runs of a property add up, so a
// change made while another still runs starts from what is on the screen, and views that moved
// together stay together.
class Animator final {
public:
    // How a view came to be shown, and how it stops being.
    enum class Change : uint8_t {
        Hidden,    // setHidden: the place in the layout is kept
        Collapsed, // setCollapsed
        Subview,   // added to or removed from its superview
        Overlay,   // a layer of the window that takes the pointer (Context::addOverlay)
        Passive,   // one that takes none (the tooltip)
    };

    explicit Animator(Context &context);
    ~Animator();

    // The animation of the animate() being run; null outside one.
    const Animation *current() const {
        return m_stack.empty() ? nullptr : &m_stack.back();
    }
    void push(const Animation &animation);
    void pop();

    // A layout gave a view that was shown before another frame. With an animation the view goes
    // there by it; with none (a layout outside animate()) what is drawn in the place of the view
    // just follows it.
    void frameChanged(View &view, Rect before, Rect after, const Animation *animation);
    // The same for the frame offset and the opacity, changed inside an animate(): `delta` is the
    // old value less the new one.
    void offsetChanged(View &view, Point delta, const Animation &animation);
    void opacityChanged(View &view, float delta, const Animation &animation);

    // The view is shown now and was not: it comes by its transition. `ambient` — the animation of
    // the animate() the change was made in, if any.
    void appeared(View &view, Change change, const Animation *ambient);
    // The view is shown and is about to stop being: called before the change, while it can still
    // be drawn. Its picture goes on being drawn in its place.
    void disappearing(View &view, Change change, const Animation *ambient);
    // The layout of `parent` has been applied: the subviews that came or went in its flow get
    // their way from the frames their neighbours had (`framesBefore` and `wereLaidOut` — of the
    // subviews, in their order) and have now.
    void placeMembers(View &parent, const std::vector<Rect> &framesBefore, const std::vector<bool> &wereLaidOut);
    // The view left the window: nothing moves it anymore.
    void cancel(Presentation &presentation);
    // The subview at `index` of the view was removed or put there, or all of them were removed:
    // the pictures of the ones removed before keep their places among the rest.
    static void subviewRemoved(Presentation &holder, size_t index);
    static void subviewInserted(Presentation &holder, size_t index);
    static void subviewsRemoved(Presentation &holder);

    // Draws what a hidden or removed view looked like (Presentation::picture), `parentOrigin`
    // being where the superview it was in is drawn now.
    static void drawPicture(UIRenderer &renderer, const Presentation &presentation, Point parentOrigin);
    // The pictures of the layers that were removed from the window.
    void drawLayerPictures(UIRenderer &renderer, Change layer) const;

    // Moves every animation on to `now` (the clock of the context): what each presentation shows
    // in the frame about to be drawn. true — something moved or has just stopped: the frame is to
    // be drawn anew.
    bool step(double now);
    // Something is drawn that is not where the views are yet, or is no longer there.
    bool isAnimating() const {
        return !m_runs.empty() || !m_holders.empty() || !m_overlayPictures.empty() || !m_passivePictures.empty();
    }

private:
    enum class Channel : uint8_t {
        Frame,
        Offset,
        Opacity,
        Clip,
    };
    struct Run {
        std::shared_ptr<Presentation> target;
        Channel channel = Channel::Frame;
        Rect delta;
        Animation animation;
        double start = -1.0; // the clock at the first frame that shows it; negative — not shown yet
        bool done = false;
    };

    std::shared_ptr<Presentation> presentationOf(View &view);
    void add(const std::shared_ptr<Presentation> &target, Channel channel, Rect delta, const Animation &animation);
    // `share` of a difference goes into what the presentation shows.
    static void apply(Presentation &presentation, Channel channel, const Rect &delta, float share);
    // Nothing moves the presentation anymore: a view that came is drawn as it is, the picture of
    // one that left is dropped.
    void settle(const std::shared_ptr<Presentation> &presentation);
    // The presentation of a view that holds nothing is given up.
    static void release(const std::shared_ptr<Presentation> &presentation);
    // Given up as it is, whatever still moved it: its view, if it has one, is drawn as it is.
    void drop(const std::shared_ptr<Presentation> &presentation);
    void pruneHolders();
    std::unique_ptr<DrawList> takePicture(View &view);
    // The place of the view is on the screen: its superviews are shown and have been laid out.
    bool canShow(const View &view) const;
    Way wayOf(const View &view, Change change, bool hasAmbient) const;
    // Where the view is in its superview, its frame offset counted in.
    static Rect placeOf(const View &view);
    // The view takes room in the layout of its superview; the superview lays what it holds out
    // in one line, along `vertical` or across.
    static bool isInFlow(const View &view);
    static bool flowsAlong(const View &parent, bool &vertical);

    Context &m_context;
    std::vector<Animation> m_stack; // the animate() calls being run, the innermost last
    std::vector<Run> m_runs;
    std::vector<std::weak_ptr<Presentation>> m_waiting; // the members that wait for a layout
    std::vector<std::weak_ptr<Presentation>> m_holders; // the presentations that hold orphans
    std::vector<std::shared_ptr<Presentation>> m_overlayPictures;
    std::vector<std::shared_ptr<Presentation>> m_passivePictures;
    std::unique_ptr<UIRenderer> m_pictureRenderer; // draws the pictures of the views that leave
    bool m_takingPicture = false;
    bool m_moved = false; // something changed since the last step
};

} // namespace PandaUI
