#include "UI/Panels/GameViewportView.hpp"

#include <PandaEditorKit/Widgets/Typography.hpp>

namespace Editor {

using namespace PandaUI;

GameViewportView::GameViewportView() {
    setFocusable(true); // a click → the focus → the keys of the game
    setBackgroundColor(ThemeColor::windowBackground);
    layout().setFlexGrow(1.f);
    layout().setFlexDirection(FlexDirection::Column);
    layout().setJustifyContent(Justify::Center);
    layout().setAlignItems(Align::Center);

    // The frame fills the tab 1:1 (the surface is rendered at the panel size), does not intercept clicks.
    m_image = std::make_shared<ImageView>();
    m_image->setUserInteractionEnabled(false);
    m_image->setContentMode(ImageContentMode::Stretch);
    m_image->layout().setPositionType(PositionType::Absolute);
    m_image->layout().setPosition(Edge::Left, Length::points(0.f));
    m_image->layout().setPosition(Edge::Top, Length::points(0.f));
    m_image->layout().setPosition(Edge::Right, Length::points(0.f));
    m_image->layout().setPosition(Edge::Bottom, Length::points(0.f));
    addSubview(m_image);

    m_message = std::make_shared<Label>("Game");
    m_message->setFont(Typo::Caption);
    m_message->setTextRole(TextRole::Dim);
    m_message->setUserInteractionEnabled(false);
    addSubview(m_message);

    m_note = std::make_shared<Label>("");
    m_note->setFont(Typo::Caption);
    m_note->setTextRole(TextRole::Secondary);
    m_note->setBackgroundColor(ThemeColor::windowBackground.withAlpha(0.85f));
    m_note->layout().setPadding(Edge::Horizontal, 8.f);
    m_note->layout().setPadding(Edge::Vertical, 4.f);
    m_note->layout().setPositionType(PositionType::Absolute);
    m_note->layout().setPosition(Edge::Top, Length::points(10.f));
    m_note->setUserInteractionEnabled(false);
    addSubview(m_note);
    setMessage({});
}

void GameViewportView::setTexture(TextureHandle texture, bool flipVertical) {
    m_image->setTexture(texture);
    m_image->setFlipVertical(flipVertical);
    m_image->setHidden(!texture.isValid());
}

void GameViewportView::setMessage(const std::string &text, bool overFrame) {
    const auto show = [&text](Label &label, bool shown) {
        if (shown) { label.setText(text); }
        label.setHidden(!shown);
        label.layout().setDisplay(shown ? Display::Flex : Display::None);
    };
    show(*m_message, !text.empty() && !overFrame);
    show(*m_note, !text.empty() && overFrame);
}

bool GameViewportView::pointerDown(PointerEvent &) {
    if (Context *context = getContext()) { context->setFocusedView(this); }
    return false; // not consumed: the click belongs to the game (Panda::Input)
}

} // namespace Editor
