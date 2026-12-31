#include "Check.hpp"
#include "Ticket.hpp"

#include "PandaUI/Core/Animation.hpp"
#include "PandaUI/Core/View.hpp"
#include "PandaUI/Elements/Button.hpp"
#include "PandaUI/Elements/Label.hpp"
#include "PandaUI/Elements/ScrollView.hpp"
#include "PandaUI/Elements/TextField.hpp"
#include "PandaUI/Rendering/DrawList.hpp"
#include "PandaUI/Rendering/Font.hpp"
#include "PandaUI/Runtime/AccessibilityTree.hpp"
#include "PandaUI/Runtime/Context.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <memory>
#include <string>
#include <utility>
#include <vector>

// The layouts of PandaUI on a tree of views (View::setChildLayout): Flex, manual, by conditions
// and one of one's own, each chosen for a container apart. Nothing here has a window behind it:
// a tree is laid out by itself, or in a context that no renderer and no window serve.

using namespace PandaUI;

namespace {

using Mode = LayoutProposal::Mode;

const Color RED(1.f, 0.f, 0.f, 1.f), GREEN(0.f, 1.f, 0.f, 1.f), BLUE(0.f, 0.f, 1.f, 1.f);

// A font that needs no file: every character 8 wide, a line 20 high.
std::shared_ptr<FontAtlas> fixedFont() {
    FontAtlas::CpuAtlas cpu;
    cpu.rgbaPixels.assign(4, 255);
    cpu.width = cpu.height = 1;
    cpu.pixelSize = 16.f;
    cpu.ascent = 15.f;
    cpu.descent = -5.f;
    cpu.lineHeight = 20.f;
    cpu.valid = true;
    for (uint32_t character = 32; character < 127; ++character) { cpu.glyphs[character].advanceX = 8.f; }
    return FontAtlas::createFromCpuAtlas(
        std::move(cpu), [](void *, const FontAtlas::AtlasData &) { return TextureHandle{1, Size(1.f, 1.f)}; }, nullptr
    );
}

// A view that counts how often it came into a window or left one.
template<typename Base>
struct Counted : Base {
    using Base::Base;
    int moves = 0;

    void didMoveToWindow() override {
        Base::didMoveToWindow();
        ++moves;
    }
};

std::shared_ptr<View> box(float width, float height) {
    auto view = std::make_shared<View>();
    view->layout().setSize(Size(width, height));
    return view;
}

// What a context draws in a color: the rectangle around it, with what its clips leave of it.
struct Drawn {
    bool any = false;
    Rect rect;
};

Drawn drawnIn(const Context &context, const Color &color) {
    const DrawList &list = context.getDrawList();
    Drawn drawn;
    float left = 0.f, top = 0.f, right = 0.f, bottom = 0.f;
    for (const DrawCommand &command : list.commands) {
        for (uint32_t index = 0; index < command.indexCount; ++index) {
            const DrawVertex &vertex = list.vertices[list.indices[command.indexOffset + index]];
            if (std::abs(vertex.color.r - color.r) > 0.01f || std::abs(vertex.color.g - color.g) > 0.01f ||
                std::abs(vertex.color.b - color.b) > 0.01f) {
                continue;
            }
            float x = vertex.position.x, y = vertex.position.y;
            if (command.hasClip) {
                x = std::clamp(x, command.clipRect.minX(), command.clipRect.maxX());
                y = std::clamp(y, command.clipRect.minY(), command.clipRect.maxY());
            }
            left = drawn.any ? std::min(left, x) : x;
            right = drawn.any ? std::max(right, x) : x;
            top = drawn.any ? std::min(top, y) : y;
            bottom = drawn.any ? std::max(bottom, y) : y;
            drawn.any = true;
        }
    }
    drawn.rect = Rect(left, top, right - left, bottom - top);
    return drawn;
}

// A shape is drawn with an edge that fades: near enough is within a point and a half.
bool isDrawnAt(const Context &context, const Color &color, const Rect &expected) {
    const Drawn drawn = drawnIn(context, color);
    const auto near = [](float value, float other) { return std::abs(value - other) < 1.5f; };
    const bool there =
        drawn.any && near(drawn.rect.origin.x, expected.origin.x) && near(drawn.rect.origin.y, expected.origin.y) &&
        near(drawn.rect.size.width, expected.size.width) && near(drawn.rect.size.height, expected.size.height);
    if (!there) {
        std::printf(
            "    drawn at (%g, %g, %g, %g), expected (%g, %g, %g, %g)\n",
            drawn.rect.origin.x,
            drawn.rect.origin.y,
            drawn.rect.size.width,
            drawn.rect.size.height,
            expected.origin.x,
            expected.origin.y,
            expected.size.width,
            expected.size.height
        );
    }
    return there;
}

const AccessibilityElement *elementNamed(const std::vector<AccessibilityElement> &tree, const char *name) {
    const AccessibilityMatch match = findAccessibilityElements(tree, name);
    return match.elements.size() == 1 ? match.elements.front() : nullptr;
}

/* ------------------------------ The card of the task ------------------------------ */

// A card of 320 by 80, given that size by the Flex layout of the page it lies in. In it a text
// field on the left and a row of two buttons on the right, both 80 high, 16 points apart. The
// row is a horizontal Flex without a gap, whatever the layout of the card.
struct Card {
    std::shared_ptr<View> page = std::make_shared<View>();
    std::shared_ptr<Counted<View>> card = std::make_shared<Counted<View>>();
    std::shared_ptr<Counted<TextField>> field = std::make_shared<Counted<TextField>>("Row 7, seat 12");
    std::shared_ptr<Counted<View>> row = std::make_shared<Counted<View>>();
    // Two titles of two lengths: the buttons are of one share whatever they hold.
    std::shared_ptr<Counted<Button>> first = std::make_shared<Counted<Button>>("Book");
    std::shared_ptr<Counted<Button>> second = std::make_shared<Counted<Button>>("Hold the seat");

    Card() {
        page->layout().setSize(Size(320.f, 80.f));
        card->layout().setFlexGrow(1.f);
        // What the card says for its Flex layout: a row, the two blocks of no basis and one growth.
        card->layout().setFlexDirection(FlexDirection::Row);
        card->layout().setGap(16.f);
        for (View *block : {static_cast<View *>(field.get()), static_cast<View *>(row.get())}) {
            block->layout().setFlexBasis(0.f);
            block->layout().setFlexGrow(1.f);
        }
        row->layout().setFlexDirection(FlexDirection::Row);
        for (const auto &button : {first, second}) {
            button->layout().setFlexBasis(0.f);
            button->layout().setFlexGrow(1.f);
            row->addSubview(button);
        }
        card->addSubview(field);
        card->addSubview(row);
        page->addSubview(card);

        // A color each, to be found in what is drawn; the names a UI test finds them by.
        TextFieldAppearance input;
        input.normal = input.hovered = input.focused = input.disabled = LayerStyle(RED);
        input.cornerRadius = CornerRadii(0.f);
        input.borderWidth = 0.f;
        field->setAppearance(input);
        const auto paint = [](Button &button, const Color &color) {
            ButtonAppearance look;
            look.normal.layer = look.hovered.layer = look.highlighted.layer = look.focused.layer = look.disabled.layer =
                LayerStyle(color);
            look.cornerRadius = CornerRadii(0.f);
            look.borderWidth = 0.f;
            button.setAppearance(look);
        };
        paint(*first, GREEN);
        paint(*second, BLUE);
        field->setAccessibilityIdentifier("field");
        first->setAccessibilityIdentifier("book");
        second->setAccessibilityIdentifier("hold");
    }

    // The conditions of the card: the field 96 wide on the left, the row takes the rest.
    ChildLayout byConditions() const {
        const LayoutItem box(card->layoutID()), input(field->layoutID()), actions(row->layoutID());
        return ChildLayout::constraints({
            input.left() == box.left(),
            input.top() == box.top(),
            input.bottom() == box.bottom(),
            input.width() == 96.f,
            actions.left() == input.right() + 16.f,
            actions.right() == box.right(),
            actions.top() == box.top(),
            actions.bottom() == box.bottom(),
        });
    }
    // By hand: the field and the row where the task puts them.
    ChildLayout byHand() const {
        return ChildLayout::manual({
            {field->layoutID(), Rect(0.f, 0.f, 128.f, 80.f)},
            {row->layoutID(), Rect(144.f, 0.f, 176.f, 80.f)},
        });
    }

    void check(float fieldX, float fieldWidth, float rowX, float rowWidth, float button) const {
        CHECK_RECT(card->getFrame(), 0.f, 0.f, 320.f, 80.f);
        CHECK_RECT(field->getFrame(), fieldX, 0.f, fieldWidth, 80.f);
        CHECK_RECT(row->getFrame(), rowX, 0.f, rowWidth, 80.f);
        CHECK_RECT(first->getFrame(), 0.f, 0.f, button, 80.f);
        CHECK_RECT(second->getFrame(), button, 0.f, button, 80.f);
    }
    void print(const char *layout) const {
        std::printf(
            "    %-12s field %g, %g   row %g, %g   button %g\n",
            layout,
            field->getFrame().origin.x,
            field->getFrame().size.width,
            row->getFrame().origin.x,
            row->getFrame().size.width,
            first->getFrame().size.width
        );
    }
};

void theCardWithoutAWindow() {
    // The font the titles are measured with is the only thing of this context that is used.
    Context fonts;
    fonts.setFontAtlas(fixedFont());
    Card the;
    the.page->layoutIfNeeded();
    the.check(0.f, 152.f, 168.f, 152.f, 76.f);
    the.print("Flex");

    the.card->setChildLayout(the.byConditions());
    the.page->layoutIfNeeded();
    the.check(0.f, 96.f, 112.f, 208.f, 104.f);
    the.print("Constraints");
    CHECK(the.card->getLayoutDiagnostic().isOk());

    // Back, with nothing of the subviews set anew.
    the.card->setChildLayout(ChildLayout::flex());
    the.page->layoutIfNeeded();
    the.check(0.f, 152.f, 168.f, 152.f, 76.f);
    the.print("Flex");

    // By hand, the frames given to the layout: what is in the row is still placed by its Flex.
    the.card->setChildLayout(the.byHand());
    the.page->layoutIfNeeded();
    the.check(0.f, 128.f, 144.f, 176.f, 88.f);
    the.print("Manual");
    CHECK(the.card->getChildLayout().kind() == ChildLayout::Kind::Manual);
    CHECK(the.card->getChildLayout().frames().size() == 2);
    CHECK(the.row->getChildLayout().kind() == ChildLayout::Kind::Flex);
    // Nothing the subviews say for the Flex layout was touched: back in it they lie as they did.
    the.card->setChildLayout(ChildLayout::flex());
    the.page->layoutIfNeeded();
    the.check(0.f, 152.f, 168.f, 152.f, 76.f);
    the.print("Flex");

    // A frame for a view another layout places — a button of the row — is refused, and with it
    // every frame of the answer.
    std::vector<LayoutFrame> frames = the.byHand().frames();
    frames.push_back({the.first->layoutID(), Rect(0.f, 0.f, 10.f, 10.f)});
    the.card->setChildLayout(ChildLayout::manual(frames));
    the.page->layoutIfNeeded();
    CHECK(the.card->getLayoutDiagnostic().status == LayoutStatus::OwnerConflict);
    the.check(0.f, 152.f, 168.f, 152.f, 76.f);

    // With no frames given the subviews stay where they are, and View::setFrame puts them. It
    // keeps its meaning: a view given a frame is one placed by hand, in the Flex layout too.
    the.card->setChildLayout(ChildLayout::manual());
    the.page->layoutIfNeeded();
    CHECK(the.card->getLayoutDiagnostic().isOk());
    the.check(0.f, 152.f, 168.f, 152.f, 76.f);
    the.field->setFrame(Rect(0.f, 0.f, 128.f, 80.f));
    the.row->setFrame(Rect(144.f, 0.f, 176.f, 80.f));
    the.page->layoutIfNeeded();
    the.check(0.f, 128.f, 144.f, 176.f, 88.f);
    the.card->setChildLayout(ChildLayout::flex());
    the.page->layoutIfNeeded();
    the.check(0.f, 128.f, 144.f, 176.f, 88.f);
    CHECK(the.field->layout().getPositionType() == PositionType::Absolute);
}

/* ------------------------------ A text that wraps ------------------------------ */

void aTextThatWraps() {
    // The font the text is measured with is the only thing of this context that is used: the
    // views are in no window.
    Context fonts;
    fonts.setFontAtlas(fixedFont());
    const char *words = "the quick brown fox jumps over the lazy dog"; // 43 characters: 344 points in a line
    const auto text = [words] {
        auto label = std::make_shared<Label>(words);
        label->setNumberOfLines(0);
        return label;
    };

    // By itself, in two widths and whatever height it takes: two lines, then three.
    auto alone = text();
    CHECK_NUMBER(alone->sizeThatFits(Size()).width, 344.f);
    CHECK_NUMBER(alone->sizeThatFits(Size()).height, 20.f);
    CHECK_NUMBER(alone->sizeThatFits(Size(250.f, 0.f)).height, 40.f);
    CHECK_NUMBER(alone->sizeThatFits(Size(130.f, 0.f)).height, 60.f);

    // In a Flex container and in one laid out by conditions, both with 10 points around the text.
    auto flexBox = std::make_shared<View>();
    flexBox->layout().setPadding(10.f);
    auto inFlex = text();
    flexBox->addSubview(inFlex);

    auto ruledBox = std::make_shared<View>();
    auto inRuled = text();
    ruledBox->addSubview(inRuled);
    const LayoutItem around(ruledBox->layoutID()), body(inRuled->layoutID());
    ruledBox->setChildLayout(
        ChildLayout::constraints({
            body.left() == around.left() + 10.f,
            body.right() == around.right() - 10.f,
            body.top() == around.top() + 10.f,
            body.bottom() == around.bottom() - 10.f,
        })
    );

    auto page = std::make_shared<View>();
    page->layout().setWidth(290.f);
    page->addSubview(flexBox);
    page->addSubview(ruledBox);
    page->layoutIfNeeded();
    const auto frames = [&] {
        return std::vector<Rect>{
            page->getFrame(), flexBox->getFrame(), inFlex->getFrame(), ruledBox->getFrame(), inRuled->getFrame()
        };
    };
    // 270 points for a text: two lines.
    CHECK_RECT(flexBox->getFrame(), 0.f, 0.f, 290.f, 60.f);
    CHECK_RECT(inFlex->getFrame(), 10.f, 10.f, 270.f, 40.f);
    CHECK_RECT(ruledBox->getFrame(), 0.f, 60.f, 290.f, 60.f);
    CHECK_RECT(inRuled->getFrame(), 10.f, 10.f, 270.f, 40.f);
    CHECK(ruledBox->getLayoutDiagnostic().isOk());

    // Asked about two other widths the containers are higher by the lines the text wraps to, and
    // nothing is placed anew by the asking.
    const std::vector<Rect> placed = frames();
    for (const std::shared_ptr<View> &container : {flexBox, ruledBox}) {
        const Size wide = container->sizeThatFits(Size(270.f, 0.f)), narrow = container->sizeThatFits(Size(150.f, 0.f));
        CHECK_NUMBER(wide.width, 270.f);
        CHECK_NUMBER(wide.height, 60.f); // 250 for the text: two lines
        CHECK_NUMBER(narrow.width, 150.f);
        CHECK_NUMBER(narrow.height, 80.f); // 130 for the text: three lines
        std::printf(
            "    asked about 270: %g by %g, about 150: %g by %g\n", wide.width, wide.height, narrow.width, narrow.height
        );
    }
    CHECK(!page->needsLayout());
    const std::vector<Rect> after = frames();
    for (size_t index = 0; index < placed.size(); ++index) { CHECK(Smoke::isRect(after[index], placed[index])); }

    // The page gets narrower: the texts wrap to three lines and everything under them moves.
    page->layout().setWidth(170.f);
    page->layoutIfNeeded();
    CHECK_RECT(inFlex->getFrame(), 10.f, 10.f, 150.f, 60.f);
    CHECK_RECT(ruledBox->getFrame(), 0.f, 80.f, 170.f, 80.f);
    CHECK_RECT(inRuled->getFrame(), 10.f, 10.f, 150.f, 60.f);
}

/* ------------------------------ Asking and placing ------------------------------ */

// A panel placed by conditions; in it a column, and in the column a row of two buttons of one
// share whose titles are of two lengths.
struct Panel {
    std::shared_ptr<View> page = std::make_shared<View>();
    std::shared_ptr<View> panel = std::make_shared<View>();
    std::shared_ptr<View> column = std::make_shared<View>();
    std::shared_ptr<View> row = std::make_shared<View>();
    std::shared_ptr<Button> first = std::make_shared<Button>("Book");
    std::shared_ptr<Button> second = std::make_shared<Button>("Hold the seat");

    Panel() {
        page->layout().setSize(Size(320.f, 80.f));
        panel->layout().setFlexGrow(1.f);
        row->layout().setFlexDirection(FlexDirection::Row);
        for (const auto &button : {first, second}) {
            button->layout().setFlexBasis(0.f);
            button->layout().setFlexGrow(1.f);
            row->addSubview(button);
        }
        column->addSubview(row);
        panel->addSubview(column);
        page->addSubview(panel);
        const LayoutItem around(panel->layoutID()), inside(column->layoutID());
        panel->setChildLayout(
            ChildLayout::constraints({
                inside.left() == around.left() + 10.f,
                inside.right() == around.right() - 10.f,
                inside.top() == around.top() + 10.f,
                inside.bottom() == around.bottom() - 10.f,
            })
        );
    }

    std::vector<Rect> frames() const {
        return {panel->getFrame(), column->getFrame(), row->getFrame(), first->getFrame(), second->getFrame()};
    }
};

// The frames come from what is set and from nothing that came before. A size that was only asked
// about leaves nothing behind it: the frames after it are the ones of views nobody asked. And a
// view laid out by another layout for a while lies afterwards as it did. (Yoga keeps the basis
// it finds for an item until the item changes: found in a room without end it is the width of a
// title, and it would stay with the item under another node.)
void nothingThatCameBeforeCounts() {
    Context fonts;
    fonts.setFontAtlas(fixedFont());
    Panel asked, plain;
    const auto ask = [&asked] {
        for (const std::shared_ptr<View> &view : {asked.row, asked.column, asked.panel, asked.page}) {
            view->sizeThatFits(Size());
            view->sizeThatFits(Size(90.f, 0.f));
            view->sizeThatFits(Size(500.f, 500.f));
        }
    };
    // Asked before anything is placed, and after every width the page gets.
    ask();
    for (const float width : {320.f, 400.f, 260.f, 320.f}) {
        for (const Panel *each : {&asked, &plain}) {
            each->page->layout().setWidth(width);
            each->page->layoutIfNeeded();
        }
        // The buttons share the row, 20 points narrower than the page, in halves.
        CHECK_RECT(asked.row->getFrame(), 0.f, 0.f, width - 20.f, asked.row->getFrame().size.height);
        CHECK_NUMBER(asked.first->getFrame().size.width, (width - 20.f) * 0.5f);
        CHECK_NUMBER(asked.second->getFrame().size.width, (width - 20.f) * 0.5f);
        const std::vector<Rect> one = asked.frames(), other = plain.frames();
        for (size_t index = 0; index < one.size(); ++index) { CHECK(Smoke::isRect(one[index], other[index])); }
        ask();
        const std::vector<Rect> after = asked.frames();
        for (size_t index = 0; index < one.size(); ++index) { CHECK(Smoke::isRect(after[index], one[index])); }
        CHECK(!asked.page->needsLayout());
    }
    std::printf(
        "    two buttons of one share, titles of 4 and 13 letters: %g and %g\n",
        asked.first->getFrame().size.width,
        asked.second->getFrame().size.width
    );

    // The row of this card takes the room its buttons need and grows from there: in one
    // calculation with the card, as Yoga does it, the buttons are not of one width. Placed by
    // conditions or by hand the row is laid out by itself, in halves. Back in Flex the card is as
    // it was at first, each time.
    Card grown;
    grown.row->layout().setFlexBasis(Length::autoValue());
    grown.page->layoutIfNeeded();
    const auto frames = [&grown] {
        return std::vector<Rect>{
            grown.field->getFrame(), grown.row->getFrame(), grown.first->getFrame(), grown.second->getFrame()
        };
    };
    const std::vector<Rect> atFirst = frames();
    std::printf(
        "    a row that grows from what its buttons need: %g and %g", atFirst[2].size.width, atFirst[3].size.width
    );
    for (const ChildLayout &other : {grown.byConditions(), grown.byHand()}) {
        grown.card->setChildLayout(other);
        grown.page->layoutIfNeeded();
        const float half = grown.row->getFrame().size.width * 0.5f;
        CHECK_RECT(grown.first->getFrame(), 0.f, 0.f, half, 80.f);
        CHECK_RECT(grown.second->getFrame(), half, 0.f, half, 80.f);
        std::printf(", by itself %g and %g", grown.first->getFrame().size.width, grown.second->getFrame().size.width);
        grown.card->setChildLayout(ChildLayout::flex());
        grown.page->layoutIfNeeded();
        const std::vector<Rect> again = frames();
        for (size_t index = 0; index < atFirst.size(); ++index) { CHECK(Smoke::isRect(again[index], atFirst[index])); }
    }
    std::printf("\n");

    // A page as wide as its card takes: with no room to share Yoga gives each button its title.
    // Placed by conditions the row is laid out by itself, in halves here too — what Yoga found
    // for a button under one node does not go with it to another.
    Card loose;
    loose.page->layout().setWidth(Length::autoValue());
    loose.page->layoutIfNeeded();
    std::printf(
        "    a page as wide as its card takes: %g and %g",
        loose.first->getFrame().size.width,
        loose.second->getFrame().size.width
    );
    loose.card->setChildLayout(loose.byConditions());
    loose.page->layoutIfNeeded();
    CHECK(loose.card->getLayoutDiagnostic().isOk());
    const float half = loose.row->getFrame().size.width * 0.5f;
    CHECK(half > 0.f);
    CHECK_RECT(loose.first->getFrame(), 0.f, 0.f, half, 80.f);
    CHECK_RECT(loose.second->getFrame(), half, 0.f, half, 80.f);
    std::printf(", by itself %g and %g\n", loose.first->getFrame().size.width, loose.second->getFrame().size.width);
}

// A view may take a frame by itself (setFrame, sizeToFit): it has it at once, and until the next
// pass. There the layout of the view above gives it a frame again, whether anything changed for
// that layout or not.
void aFrameAViewTakesByItself() {
    Context fonts;
    fonts.setFontAtlas(fixedFont());
    // In the flow of a column a text is as wide as the column.
    auto page = box(200.f, 100.f);
    auto column = std::make_shared<View>();
    auto words = std::make_shared<Label>("seat");
    column->addSubview(words);
    page->addSubview(column);
    page->layoutIfNeeded();
    CHECK_RECT(words->getFrame(), 0.f, 0.f, 200.f, 20.f);
    words->sizeToFit();
    CHECK_RECT(words->getFrame(), 0.f, 0.f, 32.f, 20.f);
    page->setNeedsLayout();
    page->layoutIfNeeded();
    CHECK_RECT(words->getFrame(), 0.f, 0.f, 200.f, 20.f);

    // A field that conditions place, asked twice for one frame: the second time nothing is new
    // to its layout, and it places the field all the same.
    Card the;
    the.card->setChildLayout(the.byConditions());
    the.page->layoutIfNeeded();
    for (int time = 0; time < 2; ++time) {
        the.field->setFrame(Rect(5.f, 5.f, 10.f, 10.f));
        CHECK_RECT(the.field->getFrame(), 5.f, 5.f, 10.f, 10.f);
        the.page->setNeedsLayout();
        the.page->layoutIfNeeded();
        CHECK_RECT(the.field->getFrame(), 0.f, 0.f, 96.f, 80.f);
    }
}

/* ------------------------------ In a window ------------------------------ */

void changingTheLayoutInAWindow() {
    Context window;
    window.setFontAtlas(fixedFont());
    // The card in a page that scrolls: 100 points over it, 400 under it.
    Card the;
    auto scroll = std::make_shared<ScrollView>();
    scroll->addSubview(box(320.f, 100.f));
    scroll->addSubview(the.page);
    scroll->addSubview(box(320.f, 400.f));
    window.setRootView(scroll);
    window.updateViewportSize(Size(320.f, 200.f));
    window.update(0.0);

    scroll->setContentOffset(Point(0.f, 60.f));
    window.setFocusedView(the.field.get());
    the.field->selectAll();
    window.update(0.0);
    the.check(0.f, 152.f, 168.f, 152.f, 76.f);

    // The views are the ones they were, with what they hold: the text and what is selected of it,
    // the focus, how far the page is scrolled. None of them left the window to come back.
    const auto isKept = [&] {
        const auto &blocks = the.card->getSubviews(), &buttons = the.row->getSubviews();
        CHECK(blocks.size() == 2 && blocks[0] == the.field && blocks[1] == the.row);
        CHECK(buttons.size() == 2 && buttons[0] == the.first && buttons[1] == the.second);
        CHECK(the.field->getText() == "Row 7, seat 12");
        CHECK(the.field->getSelectionStart() == 0 && the.field->getSelectionEnd() == 14);
        CHECK(window.getFocusedView() == the.field.get());
        CHECK_NUMBER(scroll->getContentOffset().y, 60.f);
        CHECK_NUMBER(scroll->getContentSize().height, 580.f);
        CHECK(the.card->moves == 1 && the.field->moves == 1 && the.row->moves == 1);
        CHECK(the.first->moves == 1 && the.second->moves == 1);
    };
    isKept();

    the.card->setChildLayout(the.byConditions());
    window.layoutIfNeeded();
    the.check(0.f, 96.f, 112.f, 208.f, 104.f);
    isKept();
    the.card->setChildLayout(ChildLayout::flex());
    window.layoutIfNeeded();
    the.check(0.f, 152.f, 168.f, 152.f, 76.f);
    isKept();

    // The same by an animation. The views are where they go at once; what is drawn is on its
    // way there, and arrives.
    const Animation second = Animation::linear(1.f);
    const float top = 100.f - 60.f; // of the card in the window
    animate(second, [&] { the.card->setChildLayout(the.byConditions()); });
    the.check(0.f, 96.f, 112.f, 208.f, 104.f);
    CHECK(window.isAnimating());
    window.update(0.0); // the frame the change starts from
    CHECK(isDrawnAt(window, RED, Rect(0.f, top, 152.f, 80.f)));
    CHECK(isDrawnAt(window, GREEN, Rect(168.f, top, 76.f, 80.f)));
    window.update(0.5);
    CHECK(isDrawnAt(window, RED, Rect(0.f, top, 124.f, 80.f)));
    CHECK(isDrawnAt(window, GREEN, Rect(140.f, top, 90.f, 80.f)));
    CHECK(isDrawnAt(window, BLUE, Rect(230.f, top, 90.f, 80.f)));
    isKept();
    window.update(0.6);
    window.update(0.0);
    CHECK(!window.isAnimating());
    CHECK(isDrawnAt(window, RED, Rect(0.f, top, 96.f, 80.f)));
    CHECK(isDrawnAt(window, GREEN, Rect(112.f, top, 104.f, 80.f)));
    isKept();

    animate(second, [&] { the.card->setChildLayout(ChildLayout::flex()); });
    the.check(0.f, 152.f, 168.f, 152.f, 76.f);
    window.update(0.0);
    window.update(0.5);
    CHECK(isDrawnAt(window, RED, Rect(0.f, top, 124.f, 80.f)));
    CHECK(isDrawnAt(window, GREEN, Rect(140.f, top, 90.f, 80.f)));
    window.update(0.6);
    window.update(0.0);
    CHECK(isDrawnAt(window, GREEN, Rect(168.f, top, 76.f, 80.f)));
    isKept();

    animate(second, [&] { the.card->setChildLayout(the.byHand()); });
    the.check(0.f, 128.f, 144.f, 176.f, 88.f);
    window.update(0.0);
    window.update(0.5);
    CHECK(isDrawnAt(window, RED, Rect(0.f, top, 140.f, 80.f)));
    CHECK(isDrawnAt(window, GREEN, Rect(156.f, top, 82.f, 80.f)));
    window.update(0.6);
    window.update(0.0);
    CHECK(!window.isAnimating());
    CHECK(isDrawnAt(window, RED, Rect(0.f, top, 128.f, 80.f)));
    CHECK(isDrawnAt(window, GREEN, Rect(144.f, top, 88.f, 80.f)));
    CHECK(isDrawnAt(window, BLUE, Rect(232.f, top, 88.f, 80.f)));
    isKept();
}

void aPressAtOnePoint() {
    Context window;
    window.setFontAtlas(fixedFont());
    Card the;
    window.setRootView(the.page);
    window.updateViewportSize(Size(320.f, 80.f));
    int clicks = 0;
    the.first->setOnClick([&clicks](Button &) { ++clicks; });

    const Point point(130.f, 40.f);
    // Which part of the card a press at the point reaches.
    const auto reached = [&]() -> std::string {
        for (const View *view = window.viewAt(point); view != nullptr; view = view->getSuperview()) {
            if (view == the.field.get()) { return "field"; }
            if (view == the.first.get()) { return "book"; }
            if (view == the.second.get()) { return "hold"; }
            if (view == the.card.get()) { return "card"; }
        }
        return "nothing";
    };
    // The same of the elements a UI test reads: the innermost one with the point in sight.
    const auto elementAt = [&](const std::vector<AccessibilityElement> &tree) {
        std::string name = "card";
        const auto look = [&](const auto &self, const std::vector<AccessibilityElement> &elements) -> void {
            for (const AccessibilityElement &element : elements) {
                if (element.visible.contains(point) && !element.id.empty()) { name = element.id; }
                self(self, element.children);
            }
        };
        look(look, tree);
        return name;
    };
    const auto press = [&] {
        PointerEvent mouse;
        mouse.type = PointerType::Mouse;
        mouse.button = PointerButton::Left;
        mouse.position = point;
        window.forgetLastClick();
        window.handlePointerDown(mouse);
        window.handlePointerUp(mouse);
    };
    // The frames, what is drawn and what a UI test reads say the same, and the press lands there.
    const auto see = [&](const char *part, float fieldX, float fieldWidth, float rowX, float rowWidth, float button) {
        window.update(0.0);
        the.check(fieldX, fieldWidth, rowX, rowWidth, button);
        const Rect field(fieldX, 0.f, fieldWidth, 80.f);
        const Rect first(rowX, 0.f, button, 80.f), second(rowX + button, 0.f, button, 80.f);
        CHECK(isDrawnAt(window, RED, field));
        CHECK(isDrawnAt(window, GREEN, first));
        CHECK(isDrawnAt(window, BLUE, second));
        const std::vector<AccessibilityElement> tree = accessibilityTree(window);
        const AccessibilityElement *input = elementNamed(tree, "field");
        const AccessibilityElement *book = elementNamed(tree, "book"), *hold = elementNamed(tree, "hold");
        CHECK(input != nullptr && book != nullptr && hold != nullptr);
        if (input != nullptr && book != nullptr && hold != nullptr) {
            CHECK(Smoke::isRect(input->frame, field));
            CHECK(Smoke::isRect(book->frame, first));
            CHECK(Smoke::isRect(hold->frame, second));
        }
        CHECK(reached() == part);
        CHECK(elementAt(tree) == part);
        std::printf("    a press at (130, 40) reaches the %s\n", reached().c_str());
    };

    see("field", 0.f, 152.f, 168.f, 152.f, 76.f);
    press();
    CHECK(window.getFocusedView() == the.field.get() && clicks == 0);

    the.card->setChildLayout(the.byConditions());
    see("book", 0.f, 96.f, 112.f, 208.f, 104.f);
    press();
    CHECK(clicks == 1);

    the.card->setChildLayout(ChildLayout::flex());
    see("field", 0.f, 152.f, 168.f, 152.f, 76.f);
    window.setFocusedView(nullptr);
    press();
    CHECK(window.getFocusedView() == the.field.get() && clicks == 1);

    // By hand the point is in the gap between the two: 128 to 144.
    the.card->setChildLayout(the.byHand());
    see("card", 0.f, 128.f, 144.f, 176.f, 88.f);
    press();
    CHECK(clicks == 1);
}

/* ------------------------------ The ticket on a tree ------------------------------ */

// The views of the example of the task. The area is laid out by the conditions; the ticket is a
// part of that group — its own layout is manual —, so what is in it is placed by them as well.
struct TicketTree {
    std::shared_ptr<View> area = std::make_shared<View>(), ticket = std::make_shared<View>();
    std::shared_ptr<View> poster = std::make_shared<View>(), seat = std::make_shared<View>();
    std::shared_ptr<View> book = std::make_shared<View>(), status = std::make_shared<View>();
    std::shared_ptr<View> size = std::make_shared<View>(), priority = std::make_shared<View>();
    Ticket::Items the;

    TicketTree() {
        area->layout().setSize(Size(390.f, Ticket::AREA_HEIGHT));
        ticket->setChildLayout(ChildLayout::manual());
        for (const auto &view : {poster, seat, book}) { ticket->addSubview(view); }
        for (const auto &view : {ticket, status, size, priority}) { area->addSubview(view); }
        the = {
            area->layoutID(),
            ticket->layoutID(),
            poster->layoutID(),
            seat->layoutID(),
            book->layoutID(),
            status->layoutID(),
            size->layoutID(),
            priority->layoutID()
        };
    }

    void layOut(float A, std::vector<LayoutConstraint> rules, LayoutSolverLimits limits = LayoutSolverLimits()) {
        area->layout().setWidth(A);
        area->setChildLayout(ChildLayout::constraints(std::move(rules), limits));
        area->layoutIfNeeded();
    }
    void layOut(const Ticket::Row &row) {
        layOut(row.A, Ticket::rules(the, row.D, row.P));
    }
    std::vector<const View *> views() const {
        return {ticket.get(), poster.get(), seat.get(), book.get(), status.get(), size.get(), priority.get()};
    }
    std::vector<Rect> frames() const {
        std::vector<Rect> frames;
        for (const View *view : views()) { frames.push_back(view->getFrame()); }
        return frames;
    }
    // The ticket in the area, what is in it in the ticket, the rows under it in the area.
    void check(const Ticket::Row &row) const {
        CHECK(area->getLayoutDiagnostic().isOk());
        CHECK_RECT(ticket->getFrame(), row.ticket);
        CHECK_RECT(poster->getFrame(), row.poster);
        CHECK_RECT(seat->getFrame(), row.seat);
        CHECK_RECT(book->getFrame(), row.book);
        CHECK_RECT(status->getFrame(), row.under(0));
        CHECK_RECT(size->getFrame(), row.under(1));
        CHECK_RECT(priority->getFrame(), row.under(2));
    }
    // What failed left everything where the row before had put it, and says why; the first row
    // is then laid out on the same views.
    void checkFailed(LayoutStatus status, const std::vector<Rect> &before) {
        const LayoutDiagnostic diagnostic = area->getLayoutDiagnostic();
        CHECK(diagnostic.status == status);
        std::printf("    %s\n", diagnostic.message.c_str());
        const std::vector<Rect> after = frames();
        for (size_t index = 0; index < before.size(); ++index) { CHECK(Smoke::isRect(after[index], before[index])); }
        layOut(Ticket::ROWS[0]);
        check(Ticket::ROWS[0]);
    }
};

void theTicketOnATree() {
    TicketTree tree;
    for (const Ticket::Row &row : Ticket::ROWS) {
        tree.layOut(row);
        tree.check(row);
        // The same as the solver gives when it is called directly, in the coordinates of the area.
        const LayoutSolution direct = solveConstraints(
            {{tree.the.area.id, Rect(0.f, 0.f, row.A, Ticket::AREA_HEIGHT)}},
            tree.the.wanted(),
            Ticket::rules(tree.the, row.D, row.P)
        );
        CHECK(direct.diagnostic.isOk() && direct.rects.size() == 7);
        const std::vector<const View *> views = tree.views();
        for (size_t index = 0; index < direct.rects.size(); ++index) {
            CHECK(
                Smoke::isRect(
                    views[index]->convertRectToView(views[index]->getBounds(), tree.area.get()), direct.rects[index]
                )
            );
        }
        const Rect ticket = tree.ticket->getFrame(), poster = tree.poster->getFrame(), book = tree.book->getFrame();
        std::printf(
            "    A %g  D %g  P %g   ticket %g, %g, %g, %g   poster %g, %g, %g, %g   book %g, %g, %g, %g\n",
            row.A,
            row.D,
            row.P,
            ticket.origin.x,
            ticket.origin.y,
            ticket.size.width,
            ticket.size.height,
            poster.origin.x,
            poster.origin.y,
            poster.size.width,
            poster.size.height,
            book.origin.x,
            book.origin.y,
            book.size.width,
            book.size.height
        );
    }
}

void whatFailsKeepsTheGeometry() {
    TicketTree tree;
    const Ticket::Row &other = Ticket::ROWS[3]; // each failure comes after this row
    const std::vector<LayoutConstraint> good = Ticket::rules(tree.the, other.D, other.P);
    const auto with = [&good](const LayoutConstraint &one) {
        std::vector<LayoutConstraint> rules = good;
        rules.push_back(one);
        return rules;
    };
    const auto start = [&] {
        tree.layOut(other);
        tree.check(other);
        return tree.frames();
    };

    // An area of 290: the ticket may be 242 wide and what is in it needs 246.
    std::vector<Rect> before = start();
    tree.layOut(290.f, good);
    CHECK_NUMBER(tree.area->getFrame().size.width, 290.f); // the area itself is the size it was given
    tree.checkFailed(LayoutStatus::Conflict, before);

    // No preference about the width of the poster: 80 to 176 would all do.
    before = start();
    tree.layOut(other.A, Ticket::rules(tree.the, other.D, other.P, false));
    tree.checkFailed(LayoutStatus::Ambiguous, before);

    // An ID nobody has; the ID of a view that is not in the area; one of a view that is gone.
    before = start();
    tree.layOut(other.A, with(tree.the.book.left() == LayoutItem(1'000'000'000).right()));
    CHECK(tree.area->getLayoutDiagnostic().constraint == 32);
    tree.checkFailed(LayoutStatus::InvalidInput, before);
    before = start();
    auto outside = std::make_shared<View>();
    tree.layOut(other.A, with(tree.the.book.left() == LayoutItem(outside->layoutID()).right()));
    tree.checkFailed(LayoutStatus::InvalidInput, before);
    before = start();
    auto gone = std::make_shared<View>();
    tree.area->addSubview(gone);
    const LayoutID former = gone->layoutID();
    tree.area->removeSubview(gone);
    gone.reset();
    tree.area->addSubview(std::make_shared<View>()); // no view gets the ID of one that was
    tree.layOut(other.A, with(tree.the.book.left() == LayoutItem(former).right()));
    tree.checkFailed(LayoutStatus::InvalidInput, before);

    // What is not a number.
    before = start();
    tree.layOut(other.A, with(tree.the.book.height() == std::numeric_limits<float>::quiet_NaN()));
    tree.checkFailed(LayoutStatus::InvalidInput, before);
    before = start();
    tree.layOut(
        other.A, with(tree.the.book.height() == std::numeric_limits<float>::infinity() * tree.the.seat.height())
    );
    tree.checkFailed(LayoutStatus::InvalidInput, before);

    // More work than the layout was allowed, then more memory.
    before = start();
    LayoutSolverLimits limits;
    limits.work = 100;
    tree.layOut(other.A, good, limits);
    tree.checkFailed(LayoutStatus::LimitExceeded, before);
    before = start();
    limits = LayoutSolverLimits();
    limits.memory = 1000;
    tree.layOut(other.A, good, limits);
    tree.checkFailed(LayoutStatus::LimitExceeded, before);

    // Two layouts for one frame: the ticket takes a layout of its own, which places the poster
    // where it is, while the conditions of the area still name the poster.
    before = start();
    const LayoutItem inner(tree.ticket->layoutID()), poster(tree.poster->layoutID());
    tree.ticket->setChildLayout(
        ChildLayout::constraints({
            poster.left() == inner.left() + other.poster.origin.x,
            poster.top() == inner.top() + other.poster.origin.y,
            poster.width() == other.poster.size.width,
            poster.height() == other.poster.size.height,
        })
    );
    tree.area->layoutIfNeeded();
    CHECK(tree.area->getLayoutDiagnostic().item == tree.the.poster.id);
    CHECK(tree.ticket->getLayoutDiagnostic().isOk());
    {
        const LayoutDiagnostic diagnostic = tree.area->getLayoutDiagnostic();
        CHECK(diagnostic.status == LayoutStatus::OwnerConflict);
        std::printf("    %s\n", diagnostic.message.c_str());
        const std::vector<Rect> after = tree.frames();
        for (size_t index = 0; index < before.size(); ++index) { CHECK(Smoke::isRect(after[index], before[index])); }
    }
    // The ticket is a part of the group again: the first row on the same views.
    tree.ticket->setChildLayout(ChildLayout::manual());
    tree.layOut(Ticket::ROWS[0]);
    tree.check(Ticket::ROWS[0]);

    // The same with the Flex layout as the other one: the frames the area gives stay.
    before = start();
    tree.ticket->setChildLayout(ChildLayout::flex());
    tree.area->layoutIfNeeded();
    CHECK(tree.area->getLayoutDiagnostic().status == LayoutStatus::OwnerConflict);
    CHECK(Smoke::isRect(tree.ticket->getFrame(), before[0]) && Smoke::isRect(tree.status->getFrame(), before[4]));
    tree.ticket->setChildLayout(ChildLayout::manual());
    tree.layOut(Ticket::ROWS[0]);
    tree.check(Ticket::ROWS[0]);
}

/* ------------------------------ A layout of one's own ------------------------------ */

// Two columns of one width; a row of them is as high as the higher of its two items.
class TwoColumns final : public LayoutStrategy {
public:
    explicit TwoColumns(float gap)
        : m_gap(gap) {}

    Size measure(const LayoutProposal &proposal, LayoutContext &context) override {
        float width = proposal.width;
        if (proposal.widthMode == Mode::Unspecified) {
            // As wide as two of the widest item.
            const LayoutID container = context.container();
            float widest = 0.f;
            for (size_t index = 0; index < context.childCount(container); ++index) {
                widest = std::max(widest, context.measure(context.childAt(container, index), LayoutProposal()).width);
            }
            width = widest * 2.f + m_gap;
        }
        return place(width, context, nullptr);
    }
    LayoutResult arrange(const Rect &bounds, LayoutContext &context) override {
        LayoutResult result;
        place(bounds.size.width, context, &result.frames);
        return result;
    }
    bool isEqual(const LayoutStrategy &other) const override {
        const auto *same = dynamic_cast<const TwoColumns *>(&other);
        return same != nullptr && same->m_gap == m_gap;
    }

private:
    Size place(float width, LayoutContext &context, std::vector<LayoutFrame> *frames) const {
        const LayoutID container = context.container();
        const size_t count = context.childCount(container);
        const float column = std::max(0.f, (width - m_gap) * 0.5f);
        float top = 0.f;
        for (size_t index = 0; index < count; index += 2) {
            const size_t end = std::min(count, index + 2);
            float height = 0.f;
            for (size_t each = index; each < end; ++each) {
                const Size asked = context.measure(
                    context.childAt(container, each), LayoutProposal().withWidth(Mode::Exactly, column)
                );
                height = std::max(height, asked.height);
            }
            for (size_t each = index; frames != nullptr && each < end; ++each) {
                const float left = each == index ? 0.f : column + m_gap;
                frames->push_back({context.childAt(container, each), Rect(left, top, column, height)});
            }
            top += height + m_gap;
        }
        return Size(width, count == 0 ? 0.f : top - m_gap);
    }

    float m_gap;
};

// A layout that answers as it is told to: squares of 50 in a line, and one thing wrong.
class Faulty final : public LayoutStrategy {
public:
    enum class Fault {
        None,
        SaysSo,        // the answer is a diagnostic
        NotANumber,    // one frame of the answer has no width
        Stranger,      // a frame for an ID that is no item of the container
        CannotMeasure, // said through the context while it is asked for the size
    };
    Fault fault = Fault::None;
    LayoutID stranger = 0;
    float left = 0.f;

    Size measure(const LayoutProposal &, LayoutContext &context) override {
        if (fault == Fault::CannotMeasure) { context.fail({LayoutStatus::Conflict, "cannot say the size", 0, -1}); }
        return Size(50.f * static_cast<float>(context.childCount(context.container())), 50.f);
    }
    LayoutResult arrange(const Rect &, LayoutContext &context) override {
        LayoutResult result;
        const LayoutID container = context.container();
        for (size_t index = 0; index < context.childCount(container); ++index) {
            const float x = left + 50.f * static_cast<float>(index);
            result.frames.push_back({context.childAt(container, index), Rect(x, 0.f, 50.f, 50.f)});
        }
        switch (fault) {
            case Fault::SaysSo: result.diagnostic = {LayoutStatus::Conflict, "cannot place them", 0, -1}; break;
            case Fault::NotANumber:
                result.frames.back().frame.size.width = std::numeric_limits<float>::quiet_NaN();
                break;
            case Fault::Stranger: result.frames.push_back({stranger, Rect(0.f, 0.f, 10.f, 10.f)}); break;
            default: break;
        }
        return result;
    }
};

void aLayoutOfOnesOwn() {
    Context fonts;
    fonts.setFontAtlas(fixedFont());
    const auto text = [](const char *words) {
        auto label = std::make_shared<Label>(words);
        label->setNumberOfLines(0);
        return label;
    };
    // Two columns in 330 points with 10 between them: 160 each. A text that wraps to three
    // lines next to a short one, then a Flex row of two boxes next to another text.
    auto grid = std::make_shared<View>();
    grid->layout().setWidth(330.f);
    grid->setChildLayout(ChildLayout::custom(std::make_shared<TwoColumns>(10.f)));
    auto longText = text("the quick brown fox jumps over the lazy dog"), shortText = text("short");
    auto flexRow = std::make_shared<View>();
    flexRow->layout().setFlexDirection(FlexDirection::Row);
    auto one = box(30.f, 50.f), two = box(30.f, 50.f);
    flexRow->addSubview(one);
    flexRow->addSubview(two);
    auto lastText = text("one line");
    for (const std::shared_ptr<View> &view : {
             std::shared_ptr<View>(longText), std::shared_ptr<View>(shortText), flexRow, std::shared_ptr<View>(lastText)
         }) {
        grid->addSubview(view);
    }
    grid->layoutIfNeeded();
    CHECK(grid->getChildLayout().kind() == ChildLayout::Kind::Custom);
    CHECK_RECT(grid->getFrame(), 0.f, 0.f, 330.f, 120.f); // as high as its layout says the rows are
    CHECK_RECT(longText->getFrame(), 0.f, 0.f, 160.f, 60.f);
    CHECK_RECT(shortText->getFrame(), 170.f, 0.f, 160.f, 60.f);
    CHECK_RECT(flexRow->getFrame(), 0.f, 70.f, 160.f, 50.f);
    CHECK_RECT(lastText->getFrame(), 170.f, 70.f, 160.f, 50.f);
    // What is in the Flex row is placed by the Flex layout, in the size the grid gave the row.
    CHECK_RECT(one->getFrame(), 0.f, 0.f, 30.f, 50.f);
    CHECK_RECT(two->getFrame(), 30.f, 0.f, 30.f, 50.f);
    // Asked about another room it answers and places nothing.
    CHECK_NUMBER(grid->sizeThatFits(Size(190.f, 0.f)).height, 5.f * 20.f + 10.f + 50.f); // 90 a column: five lines
    CHECK_RECT(longText->getFrame(), 0.f, 0.f, 160.f, 60.f);
    // An equal layout is the one in force; another one lays the views out anew.
    grid->setChildLayout(ChildLayout::custom(std::make_shared<TwoColumns>(10.f)));
    CHECK(!grid->needsLayout());
    grid->setChildLayout(ChildLayout::custom(std::make_shared<TwoColumns>(30.f)));
    CHECK(grid->needsLayout());
    grid->layoutIfNeeded();
    CHECK_RECT(shortText->getFrame(), 180.f, 0.f, 150.f, 60.f);

    // An answer that cannot be taken is taken in no part: every view stays where it was.
    auto line = std::make_shared<View>();
    line->layout().setSize(Size(300.f, 100.f));
    auto layout = std::make_shared<Faulty>();
    line->setChildLayout(ChildLayout::custom(layout));
    auto a = std::make_shared<View>(), b = std::make_shared<View>(), nested = std::make_shared<View>();
    auto deep = std::make_shared<View>();
    nested->addSubview(deep);
    for (const auto &view : {a, b, nested}) { line->addSubview(view); }
    const auto layOut = [&](Faulty::Fault fault, float left) {
        layout->fault = fault;
        layout->left = left;
        line->setNeedsLayout(); // the layout is the same object: that it answers otherwise is the caller's to say
        line->layoutIfNeeded();
    };
    const auto isAt = [&](float left) {
        return Smoke::isRect(a->getFrame(), Rect(left, 0.f, 50.f, 50.f)) &&
               Smoke::isRect(b->getFrame(), Rect(left + 50.f, 0.f, 50.f, 50.f)) &&
               Smoke::isRect(nested->getFrame(), Rect(left + 100.f, 0.f, 50.f, 50.f));
    };
    layOut(Faulty::Fault::None, 0.f);
    CHECK(isAt(0.f) && line->getLayoutDiagnostic().isOk());
    layOut(Faulty::Fault::SaysSo, 7.f);
    CHECK(isAt(0.f) && line->getLayoutDiagnostic().status == LayoutStatus::Conflict);
    layOut(Faulty::Fault::NotANumber, 7.f);
    CHECK(isAt(0.f) && line->getLayoutDiagnostic().status == LayoutStatus::InvalidInput);
    auto outside = std::make_shared<View>();
    layout->stranger = outside->layoutID();
    layOut(Faulty::Fault::Stranger, 7.f);
    CHECK(isAt(0.f) && line->getLayoutDiagnostic().status == LayoutStatus::InvalidInput);
    layout->stranger = line->layoutID(); // its own container
    layOut(Faulty::Fault::Stranger, 7.f);
    CHECK(isAt(0.f) && line->getLayoutDiagnostic().status == LayoutStatus::InvalidInput);
    layout->stranger = deep->layoutID(); // a view the Flex layout of `nested` places
    layOut(Faulty::Fault::Stranger, 7.f);
    CHECK(isAt(0.f) && line->getLayoutDiagnostic().status == LayoutStatus::OwnerConflict);
    // Through a subview whose own layout is manual the same view is the layout's to place.
    nested->setChildLayout(ChildLayout::manual());
    layOut(Faulty::Fault::Stranger, 7.f);
    CHECK(isAt(7.f) && line->getLayoutDiagnostic().isOk());
    CHECK_RECT(deep->getFrame(), 0.f, 0.f, 10.f, 10.f);
    layOut(Faulty::Fault::None, 14.f);
    CHECK(isAt(14.f) && line->getLayoutDiagnostic().isOk());

    // A layout that cannot say its size says so through the context: the container is taken to
    // need the size it has, and the reason is kept until its subviews are placed.
    line->layout().setWidth(Length::autoValue());
    line->layout().setHeight(Length::autoValue());
    auto column = std::make_shared<View>();
    column->layout().setAlignItems(Align::Start);
    column->layout().setSize(Size(400.f, 400.f));
    column->addSubview(line);
    column->layoutIfNeeded();
    CHECK_RECT(line->getFrame(), 0.f, 0.f, 150.f, 50.f); // three squares, as its layout says
    layout->fault = Faulty::Fault::CannotMeasure;
    CHECK_NUMBER(line->sizeThatFits(Size()).width, 150.f);
    CHECK(line->getLayoutDiagnostic().status == LayoutStatus::Conflict);
    CHECK(isAt(14.f));
}

/* ------------------------------ What asks for a pass ------------------------------ */

void whatAsksForAPass() {
    Context window;
    window.setFontAtlas(fixedFont());
    Card the;
    auto root = std::make_shared<View>();
    root->layout().setAlignItems(Align::Start);
    root->addSubview(the.page);
    // A box around a text, as large as its conditions make it.
    auto note = std::make_shared<View>();
    auto words = std::make_shared<Label>("seat");
    note->addSubview(words);
    const LayoutItem around(note->layoutID()), body(words->layoutID());
    const std::vector<LayoutConstraint> rules = {
        body.left() == around.left() + 10.f,
        body.right() == around.right() - 10.f,
        body.top() == around.top() + 10.f,
        body.bottom() == around.bottom() - 10.f,
    };
    note->setChildLayout(ChildLayout::constraints(rules));
    root->addSubview(note);
    window.setRootView(root);
    window.updateViewportSize(Size(400.f, 300.f));
    window.update(0.0);
    CHECK_RECT(note->getFrame(), 0.f, 80.f, 52.f, 40.f); // four characters of 8 and 20 around

    // The configuration there already is asks for nothing.
    const uint64_t passes = window.layoutPassCount();
    the.card->setChildLayout(ChildLayout::flex());
    the.row->setChildLayout(ChildLayout::flex());
    note->setChildLayout(ChildLayout::constraints(rules));
    the.card->layout().setGap(16.f);
    the.field->layout().setFlexGrow(1.f);
    the.card->layout().setFlexDirection(FlexDirection::Row);
    CHECK(!root->needsLayout());
    window.layoutIfNeeded();
    CHECK(window.layoutPassCount() == passes);

    // Another layout, other conditions, another property, other content: each asks for one.
    the.card->setChildLayout(the.byConditions());
    CHECK(the.card->needsLayout() && root->needsLayout());
    window.layoutIfNeeded();
    CHECK(window.layoutPassCount() == passes + 1 && !root->needsLayout());
    the.card->setChildLayout(the.byConditions());
    CHECK(!root->needsLayout());

    std::vector<LayoutConstraint> wider = rules;
    wider[1] = body.right() == around.right() - 30.f;
    note->setChildLayout(ChildLayout::constraints(wider));
    CHECK(note->needsLayout());
    window.layoutIfNeeded();
    CHECK_RECT(note->getFrame(), 0.f, 80.f, 72.f, 40.f);
    LayoutSolverLimits limits;
    limits.work = 1'000'000;
    note->setChildLayout(ChildLayout::constraints(wider, limits)); // other limits are another layout
    CHECK(note->needsLayout());
    window.layoutIfNeeded();

    // The text gets longer: the box, measured through its conditions, is wider in the page.
    words->setText("seat 12");
    CHECK(root->needsLayout());
    window.layoutIfNeeded();
    CHECK_RECT(note->getFrame(), 0.f, 80.f, 96.f, 40.f);
    CHECK_RECT(words->getFrame(), 10.f, 10.f, 56.f, 20.f);

    // A view that asks for a layout every time it is laid out: the passes have an end, with a
    // window and without one.
    struct Restless : View {
        int laidOut = 0;
        void layoutSubviews() override {
            ++laidOut;
            setNeedsLayout();
        }
    };
    auto restless = std::make_shared<Restless>();
    root->addSubview(restless);
    const uint64_t before = window.layoutPassCount();
    window.layoutIfNeeded();
    CHECK(window.layoutPassCount() - before == 16 && restless->laidOut == 16);
    root->removeSubview(restless);
    window.layoutIfNeeded();

    auto alone = std::make_shared<View>();
    auto restlessToo = std::make_shared<Restless>();
    alone->addSubview(restlessToo);
    alone->layoutIfNeeded();
    CHECK(restlessToo->laidOut == 16);
}

/* ------------------------------ A scroll view ------------------------------ */

void aScrollViewAndItsContent() {
    Context window;
    auto list = std::make_shared<ScrollView>();
    auto first = box(200.f, 100.f), second = box(200.f, 100.f), third = box(200.f, 100.f);
    for (const auto &view : {first, second, third}) { list->addSubview(view); }
    window.setRootView(list);
    window.updateViewportSize(Size(200.f, 120.f));
    window.update(0.0);
    // Flex: three rows of 100 in a view of 120.
    CHECK_NUMBER(list->getContentSize().height, 300.f);
    // In a view longer than they are the content is as long as the view, and a row that grows
    // takes what is left of it.
    window.updateViewportSize(Size(200.f, 400.f));
    third->layout().setFlexGrow(1.f);
    window.update(0.0);
    CHECK_NUMBER(list->getContentSize().height, 400.f);
    CHECK_RECT(third->getFrame(), 0.f, 200.f, 200.f, 200.f);
    third->layout().setFlexGrow(0.f);
    window.updateViewportSize(Size(200.f, 120.f));
    window.update(0.0);
    CHECK_NUMBER(list->getContentSize().height, 300.f);
    CHECK_RECT(third->getFrame(), 0.f, 200.f, 200.f, 100.f);
    list->setContentOffset(Point(0.f, 150.f));
    window.update(0.0);
    CHECK_NUMBER(list->getContentOffset().y, 150.f);

    // By conditions: the content is as long as they make it. Rows of 60 leave 180, and the
    // offset comes back to what that allows.
    const LayoutItem content(list->layoutID()), a(first->layoutID()), b(second->layoutID()), c(third->layoutID());
    const auto rows = [&](float height, LayoutRelation end = LayoutRelation::Equal) {
        std::vector<LayoutConstraint> rules;
        const LayoutItem *above = nullptr;
        for (const LayoutItem *row : {&a, &b, &c}) {
            rules.push_back(row->left() == content.left());
            rules.push_back(row->right() == content.right());
            rules.push_back(row->height() == height);
            rules.push_back(above == nullptr ? row->top() == content.top() : row->top() == above->bottom());
            above = row;
        }
        rules.push_back(LayoutExpression(content.bottom()).after(c.bottom(), end));
        return ChildLayout::constraints(rules);
    };
    list->setChildLayout(rows(60.f));
    window.update(0.0);
    CHECK(list->getLayoutDiagnostic().isOk());
    CHECK_NUMBER(list->getContentSize().height, 180.f);
    CHECK_RECT(third->getFrame(), 0.f, 120.f, 200.f, 60.f);
    CHECK_NUMBER(list->getContentOffset().y, 60.f);
    // Longer again: an offset that is allowed stays.
    list->setChildLayout(rows(90.f));
    window.update(0.0);
    CHECK_NUMBER(list->getContentSize().height, 270.f);
    CHECK_NUMBER(list->getContentOffset().y, 60.f);
    // Rows that end before the view does. The content is never shorter than the view, so the
    // last row cannot end where the content ends: the conditions cannot hold, and everything
    // stays as it was. With "no later than" in the place of "where" they can.
    list->setChildLayout(rows(30.f));
    window.update(0.0);
    CHECK(list->getLayoutDiagnostic().status == LayoutStatus::Conflict);
    CHECK_NUMBER(list->getContentSize().height, 270.f);
    CHECK_RECT(third->getFrame(), 0.f, 180.f, 200.f, 90.f);
    list->setChildLayout(rows(30.f, LayoutRelation::LessThanOrEqual));
    window.update(0.0);
    CHECK(list->getLayoutDiagnostic().isOk());
    CHECK_NUMBER(list->getContentSize().height, 120.f);
    CHECK_RECT(third->getFrame(), 0.f, 60.f, 200.f, 30.f);
    CHECK_NUMBER(list->getContentOffset().y, 0.f);

    // By hand: the content reaches as far as the views are put.
    list->setChildLayout(
        ChildLayout::manual({
            {first->layoutID(), Rect(0.f, 0.f, 200.f, 100.f)},
            {second->layoutID(), Rect(0.f, 150.f, 200.f, 100.f)},
            {third->layoutID(), Rect(20.f, 400.f, 160.f, 50.f)},
        })
    );
    window.update(0.0);
    CHECK_NUMBER(list->getContentSize().height, 450.f);
    CHECK_RECT(third->getFrame(), 20.f, 400.f, 160.f, 50.f);
    list->setContentOffset(Point(0.f, 330.f));
    window.update(0.0);
    CHECK_NUMBER(list->getContentOffset().y, 330.f);

    // A layout of one's own: two columns.
    list->setChildLayout(ChildLayout::custom(std::make_shared<TwoColumns>(0.f)));
    window.update(0.0);
    CHECK(list->getLayoutDiagnostic().isOk());
    CHECK_NUMBER(list->getContentSize().width, 200.f);
}

/* ------------------------------ What comes and goes ------------------------------ */

// Squares of 40 one under another, as a layout of one's own; it says whether they lie along a line.
class Pile final : public LayoutStrategy {
public:
    explicit Pile(LayoutFlow flow)
        : m_flow(flow) {}

    Size measure(const LayoutProposal &, LayoutContext &context) override {
        return place(context, nullptr);
    }
    LayoutResult arrange(const Rect &, LayoutContext &context) override {
        LayoutResult result;
        place(context, &result.frames);
        return result;
    }
    LayoutFlow flow(const LayoutContainerProperties &) const override {
        return m_flow;
    }

private:
    static Size place(LayoutContext &context, std::vector<LayoutFrame> *frames) {
        const LayoutID container = context.container();
        float top = 0.f;
        for (size_t index = 0; index < context.childCount(container); ++index) {
            const LayoutID item = context.childAt(container, index);
            if (context.properties(item).item.display == Display::None) { continue; }
            if (frames != nullptr) { frames->push_back({item, Rect(0.f, top, 100.f, 40.f)}); }
            top += 40.f;
        }
        return Size(100.f, top);
    }

    LayoutFlow m_flow;
};

void whatComesAndGoes() {
    // The animations get the frames before and after from any layout, and whether the views lie
    // along a line from the layout itself: where they do, a view that goes closes along it; where
    // they do not, it fades where it is.
    for (const LayoutFlow flow : {LayoutFlow::Vertical, LayoutFlow::None}) {
        Context window;
        auto root = std::make_shared<View>();
        root->setChildLayout(ChildLayout::custom(std::make_shared<Pile>(flow)));
        const auto square = [&root](const Color &color) {
            auto view = std::make_shared<View>();
            view->setBackgroundColor(color);
            root->addSubview(view);
            return view;
        };
        auto first = square(RED), middle = square(GREEN), last = square(BLUE);
        window.setRootView(root);
        window.updateViewportSize(Size(200.f, 200.f));
        window.update(0.0);
        CHECK_RECT(last->getFrame(), 0.f, 80.f, 100.f, 40.f);

        animate(Animation::linear(1.f), [&] { middle->setCollapsed(true); });
        CHECK_RECT(last->getFrame(), 0.f, 40.f, 100.f, 40.f); // where it goes, at once
        window.update(0.0);
        window.update(0.5);
        // The last one is drawn halfway between the frame it had and the one it has.
        CHECK(isDrawnAt(window, BLUE, Rect(0.f, 60.f, 100.f, 40.f)));
        const Drawn leaving = drawnIn(window, GREEN);
        CHECK(leaving.any);
        if (flow == LayoutFlow::Vertical) {
            CHECK(std::abs(leaving.rect.size.height - 20.f) < 1.5f); // closing along the line
        } else {
            CHECK(std::abs(leaving.rect.size.height - 40.f) < 1.5f); // fading where it is
        }
        std::printf("    halfway the view that goes is drawn %g high\n", leaving.rect.size.height);
        window.update(0.6);
        window.update(0.0);
        CHECK(!window.isAnimating() && !drawnIn(window, GREEN).any);
        CHECK(isDrawnAt(window, BLUE, Rect(0.f, 40.f, 100.f, 40.f)));
        (void)first;
    }
}

} // namespace

int main() {
    return Smoke::run(
        "PandaUI layout smoke",
        {
            {"the card without a window: Flex, conditions, Flex, by hand", theCardWithoutAWindow},
            {"a text that wraps", aTextThatWraps},
            {"nothing that came before counts: a size asked about, another layout for a while",
             nothingThatCameBeforeCounts},
            {"a frame a view takes by itself, until the next pass", aFrameAViewTakesByItself},
            {"changing the layout in a window, at once and by an animation", changingTheLayoutInAWindow},
            {"a press at one point", aPressAtOnePoint},
            {"the ticket on a tree", theTicketOnATree},
            {"what fails keeps the geometry", whatFailsKeepsTheGeometry},
            {"a layout of one's own", aLayoutOfOnesOwn},
            {"what asks for a pass", whatAsksForAPass},
            {"a scroll view and its content", aScrollViewAndItsContent},
            {"what comes and goes", whatComesAndGoes},
        }
    );
}
