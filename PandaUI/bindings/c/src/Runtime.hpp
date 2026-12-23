#pragma once

// What the functions of the adapter (CPandaUI.cpp, written by generate.py) are made of: the
// reference a C caller holds, the checks of what it passes, the error a failed call leaves.

#include "CPandaUI/CPandaUI.h"

#include <cstddef>
#include <functional>
#include <memory>
#include <string>
#include <type_traits>
#include <utility>

namespace CPandaUI {

// Why a call did not do its work. Thrown inside the adapter and caught at its edge (failed()):
// no exception leaves a function of the C ABI.
struct Failure {
    PUError code;
    std::string message;
};

// One owner of an object of the library: what a reference of the C ABI points at. Every class of
// a hierarchy has the box of its root, so a reference to a label is a reference to a view.
template<typename Root>
struct Box {
    std::shared_ptr<Root> object;
};

template<typename Root, typename Handle>
const Box<Root> &boxOf(const Handle *reference, const char *name) {
    if (reference == nullptr) { throw Failure{PU_ERROR_NULL_ARGUMENT, std::string("'") + name + "' is null"}; }
    return *reinterpret_cast<const Box<Root> *>(reference);
}

// The object of a reference as the class the function is declared for. A reference a caller
// cast from another class is an error of the call, not a crash.
template<typename Class, typename Root, typename Handle>
std::shared_ptr<Class> shared(const Handle *reference, const char *name, const char *className) {
    std::shared_ptr<Class> object = std::dynamic_pointer_cast<Class>(boxOf<Root>(reference, name).object);
    if (object == nullptr) {
        throw Failure{PU_ERROR_INVALID_ARGUMENT, std::string("'") + name + "' is not a reference to a " + className};
    }
    return object;
}

template<typename Class, typename Root, typename Handle>
Class &object(const Handle *reference, const char *name, const char *className) {
    Class *object = dynamic_cast<Class *>(boxOf<Root>(reference, name).object.get());
    if (object == nullptr) {
        throw Failure{PU_ERROR_INVALID_ARGUMENT, std::string("'") + name + "' is not a reference to a " + className};
    }
    return *object;
}

// The same for a reference that may be null: no object then.
template<typename Class, typename Root, typename Handle>
Class *objectIfAny(const Handle *reference, const char *name, const char *className) {
    return reference != nullptr ? &object<Class, Root>(reference, name, className) : nullptr;
}

// A reference the caller owns from now on.
template<typename Handle, typename Root, typename Class>
Handle *given(const std::shared_ptr<Class> &object) {
    if (object == nullptr) { throw Failure{PU_ERROR_FAILED, "the library gave no object where it promises one"}; }
    return reinterpret_cast<Handle *>(new Box<Root>{object});
}

// The same for an object the library names by its address: null when there is none.
template<typename Handle, typename Root, typename Class>
Handle *givenIfAny(Class *object) {
    static_assert(
        std::is_base_of_v<std::enable_shared_from_this<Root>, Root>,
        "an object the library hands out by its address has to know its owner (std::enable_shared_from_this)"
    );
    if (object == nullptr) { return nullptr; }
    std::shared_ptr<Root> owner = static_cast<Root *>(object)->weak_from_this().lock();
    return owner != nullptr ? reinterpret_cast<Handle *>(new Box<Root>{std::move(owner)}) : nullptr;
}

// A reference lent to a callback for the time of its call: the callback takes another to keep
// the object.
template<typename Root>
class Lent {
public:
    template<typename Class>
    explicit Lent(Class &object)
        : m_box{static_cast<Root &>(object).weak_from_this().lock()} {
        static_assert(
            std::is_base_of_v<std::enable_shared_from_this<Root>, Root>,
            "an object a callback is called with has to know its owner (std::enable_shared_from_this)"
        );
    }

    template<typename Handle>
    Handle *as() {
        return reinterpret_cast<Handle *>(&m_box);
    }

private:
    Box<Root> m_box;
};

// A value of the library behind a reference: a copy the caller owns.
template<typename Class, typename Handle>
const Class &value(const Handle *reference, const char *name) {
    if (reference == nullptr) { throw Failure{PU_ERROR_NULL_ARGUMENT, std::string("'") + name + "' is null"}; }
    return *reinterpret_cast<const Class *>(reference);
}

template<typename Class, typename Handle>
Class &mutableValue(Handle *reference, const char *name) {
    return const_cast<Class &>(value<Class>(reference, name));
}

template<typename Handle, typename Class>
Handle *copied(const Class &value) {
    return reinterpret_cast<Handle *>(new Class(value));
}

// The text a caller passes: its bytes and their count.
std::string text(const char *bytes, size_t length, const char *name);
// The text a call returns: the caller releases it (pandaui_string_release).
PUString string(const std::string &text);

// What a callback the library keeps was given with. `release` is called once: when the last
// copy of the function that calls the callback goes — replaced, removed, or with what held it.
struct Kept {
    void *context;
    void (*release)(void *context);

    Kept(void *context, void (*release)(void *context))
        : context(context)
        , release(release) {}
    Kept(const Kept &) = delete;
    Kept &operator=(const Kept &) = delete;
    ~Kept() {
        if (release != nullptr) { release(context); }
    }
};

// Called before anything of the call is checked: whatever stops the call, the callback is released.
std::shared_ptr<Kept> keep(void *context, void (*release)(void *context));

// Called in the catch of a function of the C ABI: what is being thrown becomes the error of the
// thread, unless an earlier one has not been taken yet.
void failed(const char *function) noexcept;

} // namespace CPandaUI
