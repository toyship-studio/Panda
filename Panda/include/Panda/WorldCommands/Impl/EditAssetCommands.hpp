#pragma once

#include "Panda/Assets/MaterialAsset.hpp"
#include "Panda/Assets/PostprocessingAsset.hpp"
#include "Panda/WorldCommands/WorldCommand.hpp"

#include <chrono>
#include <string>
#include <vector>

namespace Panda {

// Undo of form edits of asset documents. Continuous gestures (typing a number character by
// character, a drag in the color picker) emit a tick on every change — the series is fused
// into ONE command by merging (canMerge/merge) within the merge window (withinMergeWindow);
// undo/redo seal the top (seal), so that a continuation of the gesture after a rollback becomes
// a new history step.

// Edit of a single material field: its value, or whether the value is the material's own (Revert
// gives the field back to the parent). A series of ticks of one field = one command; a revert is a
// step of its own.
class EditMaterialFieldCommand : public WorldCommand {
public:
    EditMaterialFieldCommand(AssetId materialId, MaterialField before, MaterialField after, bool gesture = true)
        : m_materialId(materialId)
        , m_before(std::move(before))
        , m_after(std::move(after))
        , m_gesture(gesture)
        , m_lastEdit(std::chrono::steady_clock::now()) {}

    bool execute() override {
        return apply(m_after);
    }
    bool undo() override {
        return apply(m_before);
    }
    bool canMerge(WorldCommand &command) override {
        auto *other = dynamic_cast<EditMaterialFieldCommand *>(&command);
        return other && !m_sealed && m_gesture && other->m_gesture && other->m_materialId == m_materialId &&
               other->m_after.name == m_after.name && withinMergeWindow(m_lastEdit);
    }
    void merge(WorldCommand &command) override {
        m_after = static_cast<EditMaterialFieldCommand &>(command).m_after;
        m_lastEdit = std::chrono::steady_clock::now();
    }
    void seal() override {
        m_sealed = true;
    }

private:
    bool apply(const MaterialField &field) {
        AssetRef<MaterialAsset> material{m_materialId};
        MaterialAsset *asset = material.get();
        if (asset == nullptr || !asset->getInputs().hasField(field.name)) { return false; }
        asset->restoreField(field);
        asset->setChanged(true);
        return true;
    }

    AssetId m_materialId;
    MaterialField m_before;
    MaterialField m_after;
    bool m_gesture;
    std::chrono::steady_clock::time_point m_lastEdit;
    bool m_sealed = false;
};

// Another parent of a material (MaterialAsset::setParent): undo gives back the parent and the
// fields as they were — which of them were the material's own too.
class SetMaterialParentCommand : public WorldCommand {
public:
    SetMaterialParentCommand(AssetId materialId, AssetId parent)
        : m_materialId(materialId)
        , m_parent(parent) {}

    bool execute() override {
        AssetRef<MaterialAsset> material{m_materialId};
        MaterialAsset *asset = material.get();
        if (asset == nullptr) { return false; }
        m_parentBefore = asset->getParentId();
        m_fieldsBefore = asset->getInputs();
        if (!asset->setParent(AssetRef<MaterialAsset>(m_parent))) { return false; }
        asset->setChanged(true);
        return true;
    }
    bool undo() override {
        AssetRef<MaterialAsset> material{m_materialId};
        MaterialAsset *asset = material.get();
        if (asset == nullptr) { return false; }
        // Back to the parent before, then every field as it was.
        if (!asset->setParent(AssetRef<MaterialAsset>(m_parentBefore))) { return false; }
        for (const MaterialField &field : m_fieldsBefore.inputs) { asset->restoreField(field); }
        asset->setChanged(true);
        return true;
    }

private:
    AssetId m_materialId;
    AssetId m_parent;
    AssetId m_parentBefore = 0;
    MaterialData m_fieldsBefore;
};

// Edit of the postprocessing pass list (before/after as a whole). The edits are discrete
// (toggle/combobox/asset/add/remove) — they are not merged: every click = its own history step.
class EditPostprocessingCommand : public WorldCommand {
public:
    EditPostprocessingCommand(
        AssetId assetId, std::vector<PostprocessingPass> before, std::vector<PostprocessingPass> after
    )
        : m_assetId(assetId)
        , m_before(std::move(before))
        , m_after(std::move(after)) {}

    bool execute() override {
        return apply(m_after);
    }
    bool undo() override {
        return apply(m_before);
    }

private:
    bool apply(const std::vector<PostprocessingPass> &passes) {
        AssetRef<PostprocessingAsset> asset{m_assetId};
        PostprocessingAsset *postprocessing = asset.get();
        if (postprocessing == nullptr) { return false; }
        postprocessing->getPasses() = passes;
        postprocessing->setChanged(true);
        return true;
    }

    AssetId m_assetId;
    std::vector<PostprocessingPass> m_before;
    std::vector<PostprocessingPass> m_after;
};

} // namespace Panda
