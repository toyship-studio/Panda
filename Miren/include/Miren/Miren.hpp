#pragma once

#include "Base.hpp"
#include "MirenStates.hpp"
#include "VertexBufferLayoutData.hpp"

#include <Fern/GraphicsContext/GraphicsContext.hpp>
#include <cstdint>
#include <string_view>
#include <vector>

namespace Miren {

void initialize(Fern::GraphicsContext *ctx);
void terminate();
// MARK: - Command buffer
FrameBufferHandle createFrameBuffer(FrameBufferSpecification specification);
// Readback runs after this frame's draws. Keep data alive until getFrameNumber()
// reaches the returned value; the first frame() only publishes the queued read.
uint32_t readFrameBuffer(FrameBufferHandle handle, int attachIndex, int x, int y, int width, int height, void *data);
void deleteFrameBuffer(FrameBufferHandle handle);
// The memory a creation is given (shaders, pixels, vertices, indices) changes hands with the
// call: Miren releases it when it has used it, and at once when it refuses — no handle of the
// kind is left to give, and the invalid one comes back.
ProgramHandle createProgram(ProgramCreate create);
void deleteProgram(ProgramHandle handle);
TextureHandle createTexture(TextureCreate create);
void updateTexture(TextureHandle handle, Foundation::Memory mem);
// Updates a rectangle of the texture (mip 0, like updateTexture): mem is the tightly packed
// width×height texels of the region. For large textures with local edits (brushes)
// this is orders of magnitude cheaper than a full upload.
void updateTextureRegion(
    TextureHandle handle,
    uint16_t x,
    uint16_t y,
    uint16_t width,
    uint16_t height,
    Foundation::Memory mem
);
// Updates a box of a 3D texture (mip 0): mem is the tightly packed width×height×depth texels of
// the region, z slices in a row. Only for textures created with m_depth > 0 (a volume:
// the crown occlusion clipmap in chunks, LUT, froxels).
void updateTextureRegion3D(
    TextureHandle handle,
    uint16_t x,
    uint16_t y,
    uint16_t z,
    uint16_t width,
    uint16_t height,
    uint16_t depth,
    Foundation::Memory mem
);
void resizeTexture(TextureHandle handle, uint32_t width, uint32_t height);
// Regenerates the mip chain from mip 0 (a render target after drawing: bake atlases).
// The texture must be created with m_numMips > 0 — the levels are allocated at creation.
// Executed AFTER the current frame is drawn (post queue): draw calls already recorded
// into the frame land in mip 0 before the generation.
void generateTextureMipmaps(TextureHandle handle);
void deleteTexture(TextureHandle handle);
IndexBufferHandle createIndexBuffer(Foundation::Memory indices, BufferElementType elementType, size_t count);
IndexBufferHandle createDynamicIndexBuffer(Foundation::Memory indices, BufferElementType elementType, size_t count);
void updateDynamicIndexBuffer(IndexBufferHandle, Foundation::Memory indices, size_t count);
void deleteIndexBuffer(IndexBufferHandle handle);
// Only next frame vertex buffer
void allocTransientVertexBuffer(TransientVertexBuffer *buffer, uint32_t size);
// Bytes the transient vertex buffer of the frame can still give: the one who asks for a lot (a
// stream of instances as long as what is in sight) asks for no more than this.
uint32_t availTransientVertexBuffer();
// Only next frame index buffer. Transient indices are always uint32_t.
void allocTransientIndexBuffer(TransientIndexBuffer *buffer, uint32_t count);
// Indices the transient index buffer of the frame can still give, by the same rule.
uint32_t availTransientIndexBuffer();
VertexLayoutHandle createVertexLayout(VertexBufferLayoutData data);
VertexBufferHandle createVertexBuffer(Foundation::Memory vertices, uint32_t size, VertexLayoutHandle layoutHandle);
VertexBufferHandle
createDynamicVertexBuffer(Foundation::Memory, uint32_t size, VertexLayoutHandle layoutHandle = MIREN_INVALID_HANDLE);
void updateDynamicVertexBuffer(VertexBufferHandle handle, Foundation::Memory data, uint32_t size);
void deleteVertexBuffer(VertexBufferHandle handle);
void deleteVertexLayout(VertexLayoutHandle handle);
// Same completion/lifetime contract as readFrameBuffer; reads mip 0 in native row order.
uint32_t readTexture(TextureHandle handle, void *data);
// Transfers destination ownership to the command; release() runs on the render
// thread after readback. A custom release callback can retain a shared result.
uint32_t readTexture(TextureHandle handle, Foundation::Memory destination);
// MARK: - Encoder setup
// A view of the frame being built: a pass with its target, viewport and clear. Views are made
// every frame and are executed in the order they were made; the id is good for the draws and the
// view inputs of this frame only (until frame()). A view is executed when it has draws or erases
// something: a pass that was declared clears its target also when nothing was drawn into it.
ViewId addView(const ViewDescription &description);
// The viewport a view of this frame was made with; the zero rectangle — it named none and covers
// its target. For the one who draws into a view somebody else made and has to count in the pixels
// of its target (the scissor of a draw).
Rect getViewport(ViewId id);
void setState(uint32_t state);
// The part of the target the draw may touch: in pixels of the target with the origin at the
// bottom left, as the viewport of a view is given — and not counted from that viewport. The zero
// rectangle is no scissor at all: a draw nothing of which is in sight is not submitted.
void setScissorRect(Rect rect);
// Depth bias of the draw call (shadow pass against acne): constant — in units of the
// minimum step of the depth buffer, slope — the multiplier of the triangle slope.
void setDepthBias(float constant, float slope);
// Draw call inputs (uniform blocks and textures) accumulate by name, without binding to a program:
// the slots are resolved at render time by the layout of the program passed to submit.
void addInputUniformBuffer(std::string_view name, const void *value, size_t size);
void addInputTexture(std::string_view name, TextureHandle handle);
// View inputs: what every draw of the view reads (camera, lights) is given once per frame instead
// of once per draw. They live for the current frame; each draw of the view gets them before its
// own inputs, so a draw input of the same name wins for that draw.
void addViewInputUniformBuffer(ViewId id, std::string_view name, const void *value, size_t size);
void addViewInputTexture(ViewId id, std::string_view name, TextureHandle handle);
void setVertexBuffer(VertexBufferHandle handle, intptr_t offset = 0);
void setIndexBuffer(IndexBufferHandle handle, intptr_t offset, size_t count);
void setVertexLayout(VertexLayoutHandle handle);
// Instancing: a buffer with instance data (step = the layout's stride, count > 0). In the vertex
// shader the instance attributes are declared in VSInput right AFTER the vertex ones — the
// locations continue the numbering. Without this call the draw call draws a single instance the
// regular way.
void setInstanceBuffer(VertexBufferHandle handle, VertexLayoutHandle layoutHandle, intptr_t offset, uint32_t count);
// Instancing without instance data: `count` copies of the draw, told apart in the vertex shader by
// SV_InstanceID (0 … count − 1); what a copy is, the shader reads from the uniform blocks of the
// draw. 0 draws nothing.
void setInstanceCount(uint32_t count);
/// Cancel all encoder settings
void discard();
/// Submit draw call. The program is an argument of the submit (bgfx semantics): the draw state does
/// not carry a shader, the "inputs of one program while another is active" desync is inexpressible.
void submit(ViewId id, ProgramHandle program);
// MARK: - Main functions
/// Process all requests to gpu (from rendering thread)
bool renderFrame();
/// Frame processing finished (from app thread). Wait for renderer to finish rendering frame.
/// Returns frame number
uint32_t frame();
// GPU metrics for status indicators (process VRAM, GPU frame time); zeros before initialization.
GpuStats getGpuStats();
// Whether a texture of this format can be created on this device. The block-compressed formats
// (BC7) are a capability of desktop GPUs; without it a cooked texture is decoded to RGBA8 before
// it is created (Panda::TextureCodec).
bool isTextureFormatSupported(TextureFormat format);
/// Current frame number. Need
uint32_t getFrameNumber();

} // namespace Miren
