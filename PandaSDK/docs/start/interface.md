# An interface

A script puts labels and buttons on the screen. If you know UIKit, you know them.

<div class="langs">

```cpp
#include <Bamboo/Bamboo.hpp>
#include <Bamboo/Logger.hpp>
#include <Bamboo/Script.hpp>
#include <PandaUI/PandaUI.hpp>

class Menu : public Bamboo::Script {
    void start() override {
        auto play = std::make_shared<PandaUI::Button>("Play");
        play->setOnClick([](PandaUI::Button &) { LOG_INFO("Off we go"); });

        auto menu = PandaUI::StackView::vertical(12.f);
        menu->addArrangedSubview(std::make_shared<PandaUI::Label>("My game"));
        menu->addArrangedSubview(play);
        PandaUI::Window::main().setRootView(menu);
    }
};
REGISTER_SCRIPT(Menu)
```

```c
#include <PandaScript.h>

static void play(void *context, PUButton *button) {
    panda_log_info("Off we go");
}

static void menuStart(void *instance) {
    PUView *title = pandaui_as_view(pandaui_label_create_with_text(PANDA_TEXT("My game")));
    PUButton *button = pandaui_button_create_with_title(PANDA_TEXT("Play"));
    pandaui_button_set_on_click(button, (PUButtonCallback){.invoke = play});

    PUStackView *menu = pandaui_stack_view_vertical(12);
    pandaui_stack_view_add_arranged_subview(menu, title);
    pandaui_stack_view_add_arranged_subview(menu, pandaui_as_view(button));
    PUWindow *window = pandaui_window_main();
    pandaui_window_set_root_view(window, pandaui_as_view(menu));
    // The window holds the menu now: what this function made it lets go.
    pandaui_window_release(window);
    pandaui_view_release(title);
    pandaui_view_release(pandaui_as_view(button));
    pandaui_view_release(pandaui_as_view(menu));
}
```

```swift
import Bamboo
import PandaUI

final class Menu: Script {
    override func start() {
        let title = Label(text: "My game")
        let play = Button(title: "Play") { _ in Logger.info("Off we go") }
        Window.main.rootView = StackView(axis: .vertical, spacing: 12, arrangedSubviews: [title, play])
    }
}
```

```rust
use bamboo::*;
use pandaui::{Button, Label, StackView, Window};

#[derive(Default)]
pub struct Menu {
    entity: EntityHandle,
}

script!(Menu {});

impl Script for Menu {
    fn start(&mut self) {
        let play = Button::with_title("Play");
        play.set_on_click(|_| Logger::info("Off we go"));

        let menu = StackView::vertical(12.0);
        menu.add_arranged_subview(&Label::with_text("My game"));
        menu.add_arranged_subview(&play);
        Window::main().set_root_view(Some(&menu));
    }
}
```

```zig
const std = @import("std");
const panda = @import("panda");
const c = panda.c;
const Menu = @This();

entity: panda.Entity = 0,

fn play(_: ?*anyopaque, _: ?*c.PUButton) callconv(.c) void {
    std.log.info("Off we go", .{});
}

pub fn start(_: *Menu) void {
    const title = panda.as(c.PUView, panda.call(c.pandaui_label_create_with_text, .{"My game"}));
    defer c.pandaui_view_release(title);
    const button = panda.call(c.pandaui_button_create_with_title, .{"Play"});
    defer c.pandaui_view_release(panda.as(c.PUView, button));
    c.pandaui_button_set_on_click(button, .{ .invoke = play });

    const menu = c.pandaui_stack_view_vertical(12);
    defer c.pandaui_view_release(panda.as(c.PUView, menu));
    c.pandaui_stack_view_add_arranged_subview(menu, title);
    c.pandaui_stack_view_add_arranged_subview(menu, panda.as(c.PUView, button));
    const window = c.pandaui_window_main();
    defer c.pandaui_window_release(window);
    c.pandaui_window_set_root_view(window, panda.as(c.PUView, menu));
}
```

</div>

**Help → UI Gallery** in the editor shows every widget alive. The rest: [Interface](../reference/interface.md),
[colors and fonts](../reference/look.md), [a view of your own](../reference/own-view.md).
