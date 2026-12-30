#include "CBamboo/Scripts.h"

#include "CBambooProtocols.hpp"
#include "CBambooRuntime.hpp"

#include <Bamboo/Bamboo.hpp>

#include <deque>
#include <string>
#include <vector>

namespace {

// What the registry keeps of a class by address: its name, the names of its fields and its
// table. They live as long as the library of the scripts does.
struct RegisteredClass {
    std::string name;
    std::deque<std::string> texts;
    BBScriptClass table = {};
};

std::deque<RegisteredClass> &registeredClasses() {
    static std::deque<RegisteredClass> classes;
    return classes;
}

} // namespace

extern "C" {

void bamboo_script_class_register(const BBScriptClass *script_class) {
    CBamboo::entered("bamboo_script_class_register");
    try {
        if (script_class == nullptr || script_class->name == nullptr || script_class->create == nullptr) {
            throw CBamboo::Failure{BB_ERROR_NULL_ARGUMENT, "a class has a name and a function that makes its instance"};
        }
        if (script_class->field_count != 0 && (script_class->fields == nullptr || script_class->assign == nullptr)) {
            throw CBamboo::Failure{
                BB_ERROR_NULL_ARGUMENT, "a class with fields has the fields and a function that writes them"
            };
        }
        RegisteredClass &kept = registeredClasses().emplace_back();
        kept.name = script_class->name;
        kept.table = *script_class;
        kept.table.name = kept.name.c_str();
        kept.table.fields = nullptr; // the registry has them

        Bamboo::ScriptClass clazz;
        clazz.name = kept.name.c_str();
        clazz.order = script_class->order;
        for (size_t index = 0; index < script_class->field_count; index++) {
            const BBScriptField &field = script_class->fields[index];
            if (field.name == nullptr) { throw CBamboo::Failure{BB_ERROR_NULL_ARGUMENT, "a field has a name"}; }
            if (field.type < BB_SCRIPT_FIELD_INTEGER || field.type > BB_SCRIPT_FIELD_ASSET) {
                throw CBamboo::Failure{
                    BB_ERROR_INVALID_ARGUMENT, std::string("the field '") + field.name + "' is of no type of a field"
                };
            }
            const char *name = kept.texts.emplace_back(field.name).c_str();
            const char *kind = field.kind != nullptr ? kept.texts.emplace_back(field.kind).c_str() : nullptr;
            // The class writes its fields itself (assignField): a field has no offset here.
            clazz.fields.emplace_back(
                Bamboo::makeStableFieldHandle(clazz.name, name),
                Bamboo::ScriptFieldInfo(static_cast<Bamboo::ScriptFieldType>(field.type), field.list, name, 0, nullptr, kind)
            );
        }
        const BBScriptClass *table = &kept.table;
        clazz.instantiateFunc = [table](Bamboo::EntityHandle entity) -> Bamboo::Shared<Bamboo::Script> {
            void *self = table->create(table->context, entity.id);
            if (self == nullptr) { return nullptr; }
            return CBamboo::scriptFromMethods(table->methods, self, table->destroy);
        };
        clazz.assignField = [table](Bamboo::Script &script, uint32_t field, const void *values, uint32_t count) {
            void *self = CBamboo::scriptSelf(script);
            if (self != nullptr && table->assign != nullptr) { table->assign(self, field, values, count); }
        };
        Bamboo::getScriptRegistry()->registerScriptClass(std::move(clazz));
    } catch (...) { CBamboo::failed("bamboo_script_class_register"); }
}

void *bamboo_script_at(BBEntityHandle entity, size_t index) {
    CBamboo::entered("bamboo_script_at");
    for (const auto &[id, entry] :
         Bamboo::getScriptRegistry()->getEntityScripts(Bamboo::EntityHandle(entity)).instances) {
        // A script made from no table has no `self`: it is of no class a language registered.
        void *self = CBamboo::scriptSelf(*entry.script);
        if (self == nullptr) { continue; }
        if (index == 0) { return self; }
        index--;
    }
    return nullptr;
}

size_t bamboo_script_class_size(void) {
    CBamboo::entered("bamboo_script_class_size");
    return sizeof(BBScriptClass);
}
}
