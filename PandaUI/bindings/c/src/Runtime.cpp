#include "Runtime.hpp"

#include "CPandaUI/Host.hpp"

#include <cstring>
#include <exception>
#include <new>

namespace CPandaUI {

namespace {

    // The first error of the thread that has not been taken yet.
    struct ThreadError {
        PUError code = PU_ERROR_NONE;
        std::string message;
    };

    ThreadError &threadError() {
        thread_local ThreadError error;
        return error;
    }

} // namespace

std::string text(const char *bytes, size_t length, const char *name) {
    if (bytes == nullptr && length != 0) {
        throw Failure{PU_ERROR_NULL_ARGUMENT, std::string("'") + name + "' is null and has a length"};
    }
    return bytes != nullptr ? std::string(bytes, length) : std::string();
}

PUString string(const std::string &text) {
    char *bytes = new char[text.size() + 1];
    std::memcpy(bytes, text.data(), text.size());
    bytes[text.size()] = '\0';
    return PUString{bytes, text.size()};
}

std::shared_ptr<Kept> keep(void *context, void (*release)(void *context)) {
    try {
        return std::make_shared<Kept>(context, release);
    } catch (...) {
        if (release != nullptr) { release(context); }
        throw;
    }
}

void failed(const char *function) noexcept {
    PUError code = PU_ERROR_FAILED;
    std::string message;
    try {
        try {
            throw;
        } catch (const Failure &failure) {
            code = failure.code;
            message = failure.message;
        } catch (const std::exception &exception) { message = exception.what(); } catch (...) {
            message = "an exception that is no std::exception";
        }
        ThreadError &error = threadError();
        if (error.code == PU_ERROR_NONE) {
            error.code = code;
            error.message = std::string(function) + ": " + message;
        }
    } catch (...) {
        // No memory for the message: the code alone.
        ThreadError &error = threadError();
        if (error.code == PU_ERROR_NONE) { error.code = code; }
    }
}

std::shared_ptr<PandaUI::View> view(const PUView *reference) {
    return reference != nullptr ? reinterpret_cast<const Box<PandaUI::View> *>(reference)->object : nullptr;
}

PUView *reference(const std::shared_ptr<PandaUI::View> &view) {
    return view != nullptr ? reinterpret_cast<PUView *>(new Box<PandaUI::View>{view}) : nullptr;
}

} // namespace CPandaUI

extern "C" {

PUError pandaui_error_take(PUString *message) {
    CPandaUI::ThreadError &error = CPandaUI::threadError();
    PUError code = error.code;
    if (message != nullptr) {
        *message = PUString{nullptr, 0};
        if (code != PU_ERROR_NONE) {
            try {
                *message = CPandaUI::string(error.message);
            } catch (...) {
                // The code is the answer then.
            }
        }
    }
    error.code = PU_ERROR_NONE;
    error.message.clear();
    return code;
}

void pandaui_string_release(PUString string) {
    delete[] string.bytes;
}
}
