// The PandaUI gallery in a window of its own, on GLFW and OpenGL 3.3.
//
//     PandaUIGalleryGlfwOpenGL [--section <title>] [--screenshot <file.png>]
//
// --section opens the gallery on a section of its list ("Buttons"). --screenshot draws the
// gallery in a window nobody sees, writes the picture and leaves.
//
// Everything an application on PandaUI does is here: the Application of the backend (the windows,
// their events, the loop), the fonts, a root view. The gallery itself is a library
// (examples/gallery); what it asks of the application that shows it — textures, an image, one
// more window, the theme — is the Host filled in below.

#include <PandaUIGallery/Gallery.hpp>
#include <PandaUIGlfwOpenGL/Application.hpp>

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>

// The pictures are read from memory and written through a stream: stb needs no files of its own.
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#include <stb_image.h>
#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STBI_WRITE_NO_STDIO
#include <stb_image_write.h>

#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <vector>

namespace {

using namespace PandaUI;

const std::filesystem::path FONTS = PANDAUI_EXAMPLE_FONTS;
const std::filesystem::path GALLERY_RESOURCES = PANDAUI_EXAMPLE_GALLERY_RESOURCES;

std::vector<char> readFile(const std::filesystem::path &file) {
    std::ifstream stream(file, std::ios::binary);
    if (!stream) { return {}; }
    return std::vector<char>((std::istreambuf_iterator<char>(stream)), std::istreambuf_iterator<char>());
}

// A PNG as a texture of the renderer. An empty handle — no such file, or not a picture.
TextureHandle loadImage(GlfwOpenGL::Renderer &renderer, const std::filesystem::path &file) {
    const std::vector<char> bytes = readFile(file);
    if (bytes.empty()) { return {}; }
    int width = 0, height = 0, channels = 0;
    stbi_uc *pixels = stbi_load_from_memory(reinterpret_cast<const stbi_uc *>(bytes.data()), static_cast<int>(bytes.size()), &width,
                                            &height, &channels, 4);
    if (pixels == nullptr) { return {}; }
    TextureHandle texture;
    if (width > 0 && height > 0 && width <= UINT16_MAX && height <= UINT16_MAX) {
        texture = renderer.createTextureRGBA8(pixels, static_cast<uint16_t>(width), static_cast<uint16_t>(height));
    }
    stbi_image_free(pixels);
    return texture;
}

bool writePng(const std::filesystem::path &file, const GlfwOpenGL::Application::Picture &picture) {
    if (picture.rgba.empty()) { return false; }
    std::ofstream stream(file, std::ios::binary);
    if (!stream) { return false; }
    const auto write = [](void *context, void *data, int size) {
        static_cast<std::ofstream *>(context)->write(static_cast<const char *>(data), size);
    };
    const int written = stbi_write_png_to_func(write, &stream, picture.width, picture.height, 4, picture.rgba.data(), picture.width * 4);
    stream.flush();
    return written != 0 && stream.good();
}

// A bold serif of the system for the display font of the "Fantasy" skin: the first of the usual
// ones that is installed. None — the skin keeps the font of the UI.
std::filesystem::path findSerif() {
    std::vector<std::filesystem::path> candidates;
#if defined(_WIN32)
    candidates = {"C:\\Windows\\Fonts\\georgiab.ttf", "C:\\Windows\\Fonts\\palab.ttf", "C:\\Windows\\Fonts\\timesbd.ttf"};
#elif defined(__APPLE__)
    candidates = {
        "/System/Library/Fonts/Supplemental/Georgia Bold.ttf",
        "/System/Library/Fonts/Supplemental/Times New Roman Bold.ttf",
        "/Library/Fonts/Georgia Bold.ttf",
    };
#else
    candidates = {
        "/usr/share/fonts/truetype/dejavu/DejaVuSerif-Bold.ttf",
        "/usr/share/fonts/truetype/liberation/LiberationSerif-Bold.ttf",
        "/usr/share/fonts/dejavu-serif-fonts/DejaVuSerif-Bold.ttf",
        "/usr/share/fonts/liberation-serif/LiberationSerif-Bold.ttf",
        "/usr/share/fonts/TTF/DejaVuSerif-Bold.ttf",
    };
#endif
    std::error_code error;
    for (const std::filesystem::path &candidate : candidates) {
        if (std::filesystem::is_regular_file(candidate, error)) { return candidate; }
    }
    return {};
}

// What the Windows section opens: a window with a PandaUI::Context of its own. The focus, the
// hover and the popups of a window are its own; the fonts and the theme are the application's.
class SecondWindowView final : public View {
public:
    explicit SecondWindowView(Window window) {
        auto title = std::make_shared<Label>("A window of its own");
        title->setFont(Font(22.f, FontWeight::Bold));
        title->setTextRole(TextRole::Primary);
        addSubview(title);

        auto text = std::make_shared<Label>(
            "This window has a PandaUI::Context of its own: its focus, its hover and its popups are separate. "
            "The fonts and the theme are shared with the first window, and one renderer draws both."
        );
        text->setNumberOfLines(0);
        text->setTextRole(TextRole::Secondary);
        addSubview(text);

        auto field = std::make_shared<TextField>();
        field->setPlaceholder("Type here: the keyboard goes to the window in front");
        addSubview(field);

        auto close = std::make_shared<Button>("Close");
        close->setOnClick([window](Button &) mutable { window.close(); });
        close->layout().setAlignSelf(Align::Start);
        addSubview(close);

        layout().setFlexDirection(FlexDirection::Column);
        layout().setPadding(24.f);
        layout().setGap(14.f);
        setBackgroundColor(ThemeColor::windowBackground);
    }
};

} // namespace

int main(int argc, char **argv) {
    std::string section;
    std::filesystem::path screenshot;
    for (int i = 1; i < argc; ++i) {
        const std::string argument = argv[i];
        if (argument == "--section" && i + 1 < argc) {
            section = argv[++i];
        } else if (argument == "--screenshot" && i + 1 < argc) {
            screenshot = argv[++i];
        } else {
            std::fprintf(stderr, "usage: %s [--section <title>] [--screenshot <file.png>]\n", argv[0]);
            return 2;
        }
    }

    GlfwOpenGL::Application application;
    GlfwOpenGL::Application::Options options;
    options.title = "PandaUI Gallery";
    options.visible = screenshot.empty();
    if (!application.init(options)) { return 1; }

    // The faces of the UI: Sans in the three weights the elements ask for, Mono for numbers and
    // code. A weight that is not loaded falls back to Regular of its family.
    bool fonts = application.loadFont(FONTS / "Inter" / "InterDisplay-Regular.ttf");
    fonts = application.loadFont(FONTS / "Inter" / "InterDisplay-Medium.ttf", FontWeight::Medium) && fonts;
    fonts = application.loadFont(FONTS / "Inter" / "InterDisplay-Bold.ttf", FontWeight::Bold) && fonts;
    fonts = application.loadFont(FONTS / "JetBrainsMono" / "JetBrainsMono-Regular.ttf", FontWeight::Regular, FontFamily::Mono) && fonts;
    if (!fonts) {
        std::fprintf(stderr, "The fonts of the example were not read from %s\n", FONTS.string().c_str());
        return 1;
    }

    Gallery::Host host;
    host.createTexture = [&application](const unsigned char *pixels, uint16_t width, uint16_t height) {
        return application.renderer().createTextureRGBA8(pixels, width, height);
    };
    host.destroyTexture = [&application](TextureHandle texture) { application.renderer().destroyTexture(texture); };
    host.logo = loadImage(application.renderer(), GALLERY_RESOURCES / "ship_logo.png");
    if (const std::filesystem::path serif = findSerif(); !serif.empty()) {
        const FontFamily fantasy = fontFamily("Fantasy");
        if (application.loadFont(serif, FontWeight::Regular, fantasy)) { host.displayFont = fantasy; }
    }
    host.openWindow = [] {
        WindowCreateInfo info;
        info.title = "PandaUI Window";
        info.x = 140.f;
        info.y = 140.f;
        info.width = 520.f;
        info.height = 320.f;
        Window window = Window::create(info);
        if (window.isValid()) { window.setRootView(std::make_shared<SecondWindowView>(window)); }
    };
    host.applyTheme = [](const Theme &theme) { setTheme(theme); };
    host.section = section;

    Window::main().setRootView(Gallery::makeGallery(host));

    int result = 0;
    if (screenshot.empty()) {
        result = application.run();
    } else {
        // A second of the UI in steps of its own, so what animates at the start has come to rest.
        for (int i = 0; i < 60; ++i) {
            glfwPollEvents();
            application.frame(1.0 / 60.0);
        }
        if (!writePng(screenshot, application.capture())) {
            std::fprintf(stderr, "The picture was not written to %s\n", screenshot.string().c_str());
            result = 1;
        }
    }
    // The views go while the renderer is there: they give their textures back to it.
    application.shutdown();
    return result;
}
