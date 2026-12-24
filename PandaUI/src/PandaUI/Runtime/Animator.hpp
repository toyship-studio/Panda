#pragma once

#include "PandaUI/Core/Animation.hpp"
#include "PandaUI/Core/Base.hpp"
#include "PandaUI/Rendering/DrawList.hpp"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

namespace PandaUI {

class Context;
class UIRenderer;
class View;

// What an animate() call is, while it lasts and while anything it started is on its way (the
// CATransaction of Core Animation). Everything that waits for it holds it — the call itself, the
// animations it started, a view that makes its changes later (Transaction); when the last of them
// lets go, the completion is handed over to be called at the end of an update.
struct TransactionState {
    Animation animation;
    bool disabled = false; // nothing made in it is shown on its way: withoutAnimation()
    std::function<void()> completion;

    ~TransactionState();
};
using TransactionRef = std::shared_ptr<TransactionState>;

// What the animations still owe a value of a view's own (Core/Animated.hpp), in its numbers.
struct AnimatedState {
    float owed[4] = {};
    int running = 0;       // animations that still move it
    View *owner = nullptr; // null once the value is gone
};

// What is drawn of a view while it is on its way to where it already is (the presentation layer
// of Core Animation). The view itself — its frame, its offset, its scale, its opacity, whether it
// is shown — is where the change put it at once; a view that is not animating has no presentation
// at all.
struct Presentation {
    // What the running animations still owe, summed: added to what the view has when it is drawn
    // — its frame, its offset, the point its bounds start at, its opacity, its scale, its
    // rotation, the colors of its layer (alpha multiplied in) — and to its clip.
    Rect frame;
    Point offset;
    Point bounds;
    float opacity = 0.f;
    Rect clip;
    Size scale;
    float rotation = 0.f;
    float background[4] = {};
    float border[4] = {};

    // While it comes or goes the view is drawn inside a clip, a rectangle in the coordinates of its
    // superview: its own frame for a view that opens (`clipIsFrame`), `clipRest` otherwise — where
    // the clip ends up, nothing for a view that closes.
    bool clips = false;
    bool clipIsFrame = false;
    Rect clipRest;

    // What the view looked like when it left — hidden, collapsed or removed: drawn in its place
    // until the animations are over. Where it ends up when nothing moves it anymore: `pictureShift`
    // away from where it was taken, `pictureOpacity` strong, scaled and turned as the view was
    // then and as its transition leaves it, about `pictureAnchor` (in shares of its size).
    // `pictureMoved` is how far the place of the view has gone since: the picture goes with it.
    std::unique_ptr<DrawList> picture;
    Point pictureShift;
    Point pictureMoved;
    float pictureOpacity = 1.f;
    Size pictureScale = Size(1.f, 1.f);
    float pictureRotation = 0.f;
    Point pictureAnchor = Point(0.5f, 0.5f);
    Rect leftFrame; // where the view was then, in its superview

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
    TransactionRef pendingTransaction;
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
    // What of a view a run moves.
    enum class Channel : uint8_t {
        Frame,
        Offset,
        Bounds, // where the content of a scroll view is
        Opacity,
        Clip,
        Scale,
        Rotation,
        Background,
        Border,
        Value, // a value of the view's own (AnimatedState)
    };

    explicit Animator(Context &context);
    ~Animator();

    /* ------------------------------ Transactions ------------------------------ */

    // Of the animate() or the withoutAnimation() being run, the innermost; null outside one.
    static const TransactionRef &current();
    // The same when what is made in it is shown on its way; null — changes are made at once.
    static const TransactionRef &currentAnimated();
    // Makes the changes inside the transaction, as animate() does: the layout of every window is
    // brought up to date before them and made anew after them, by its animation.
    static void run(const TransactionRef &transaction, const std::function<void()> &changes);
    // Calls the completions of the transactions that are over. At a safe point: an update.
    static void callCompletions();
    static bool hasCompletions();
    // While a window is destroyed: a transaction that waited only for what the window held — its
    // runs, a view to be placed, an overlay on its way out, a task that kept a Transaction — is
    // over with no completion. It would find nothing of the window it was written for.
    struct Teardown {
        Teardown();
        ~Teardown();
        Teardown(const Teardown &) = delete;
        Teardown &operator=(const Teardown &) = delete;
    };

    /* ------------------------------ Changes ------------------------------ */

    // A layout gave a view that was shown before another frame. Inside a transaction that
    // animates the view goes there by it; otherwise what is drawn in the place of the view just
    // follows it.
    void frameChanged(View &view, Rect before, Rect after, const TransactionRef &transaction);
    // A property of a view was changed: `delta` is the old value less the new one. Inside an
    // animate() the view is drawn on its way; a change of a property that repeats takes over
    // from where that is drawn.
    void changed(View &view, Channel channel, Rect delta);
    // The same for a value of the view's own: `delta` in its numbers.
    static void valueChanged(View &owner, std::shared_ptr<AnimatedState> &state, const float *delta, int count);

    // The view is shown now and was not: it comes by its transition. `ambient` — the transaction
    // the change was made in, if any.
    void appeared(View &view, Change change, const TransactionRef &ambient);
    // The view is shown and is about to stop being: called before the change, while it can still
    // be drawn. Its picture goes on being drawn in its place.
    void disappearing(View &view, Change change, const TransactionRef &ambient);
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

    /* ------------------------------ Drawing ------------------------------ */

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
    struct Run {
        std::shared_ptr<Presentation> target; // of the view it moves
        std::shared_ptr<AnimatedState> value; // with Channel::Value: the value of the view's own
        Channel channel = Channel::Frame;
        Rect delta;
        Animation animation;
        TransactionRef transaction; // its completion waits for the run; none — nobody waits
        double start = -1.0;        // the clock at the first frame that shows it; negative — not shown yet
        bool done = false;
    };
    // How a view comes or goes, its transition resolved for the moment.
    struct Way {
        bool atOnce = true;
        bool inFlow = false; // opens or closes along its superview, the neighbours move with it
        int parts = 0;       // of Transition, when not in the flow
        const Animation *animation = nullptr;
        TransactionRef transaction; // the one that waits for it
    };

    std::shared_ptr<Presentation> presentationOf(View &view);
    void addRun(
        const std::shared_ptr<Presentation> &target,
        Channel channel,
        Rect delta,
        const Animation &animation,
        const TransactionRef &transaction
    );
    // `share` of a difference goes into what the presentation shows.
    static void apply(Presentation &presentation, Channel channel, const Rect &delta, float share);
    // The runs that take a view that turns back before it was gone from where its picture is —
    // how see-through, how large, how turned — to what it is.
    void comeFromPicture(
        View &view,
        const std::shared_ptr<Presentation> &presentation,
        const Animation &animation,
        const TransactionRef &transaction
    );
    // What the runs of the channel that repeat still show — of the presentation, or of the value
    // when one is given —, taken away from them: they are over, and what takes over goes on from
    // there.
    Rect takeOver(const Presentation *target, const AnimatedState *value, Channel channel);
    float shareLeft(const Run &run) const;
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
    // A change of the view made now is shown on its way: by `transaction`, in a view that is
    // seen where it is.
    bool shows(const View &view, const TransactionRef &transaction) const;
    Way wayOf(const View &view, Change change, const TransactionRef &ambient, bool coming) const;
    // Where the view is in its superview, its offset counted in.
    static Rect placeOf(const View &view);
    // The view takes room in the layout of its superview; the superview lays what it holds out
    // in one line, along `vertical` or across.
    static bool isInFlow(const View &view);
    static bool flowsAlong(const View &parent, bool &vertical);

    Context &m_context;
    std::vector<Run> m_runs;
    std::vector<std::weak_ptr<Presentation>> m_waiting; // the members that wait for a layout
    std::vector<std::weak_ptr<Presentation>> m_holders; // the presentations that hold orphans
    std::vector<std::shared_ptr<Presentation>> m_overlayPictures;
    std::vector<std::shared_ptr<Presentation>> m_passivePictures;
    std::unique_ptr<UIRenderer> m_pictureRenderer; // draws the pictures of the views that leave
    double m_now = 0.0;                            // the clock of the last step
    bool m_takingPicture = false;
    bool m_moved = false; // something changed since the last step
};

} // namespace PandaUI
