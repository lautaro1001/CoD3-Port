#pragma once
// CoD3 Port - Render Graph / Frame Graph
// =======================================
// Sistema de render graph para gestión automática de recursos,
// barriers, aliasing de memoria y ejecución paralela.

#include "Renderer.h"
#include <unordered_map>
#include <vector>
#include <string>
#include <functional>
#include <memory>
#include <variant>

namespace cod3::render {

// -----------------------------------------------------------------------------
// RESOURCE DESCRIPTIONS
// -----------------------------------------------------------------------------
struct BufferDesc {
    u64 size = 0;
    ResourceUsage usage = ResourceUsage::Immutable;
    u32 stride = 0;
    String debugName;
};

struct TextureDesc {
    Format format = Format::RGBA8_UNorm;
    u32 width = 1, height = 1, depth = 1;
    u32 mipLevels = 1;
    u32 arraySize = 1;
    u32 sampleCount = 1;
    ResourceUsage usage = ResourceUsage::ShaderResource;
    ResourceState initialState = ResourceState::ShaderResource;
    bool isCube = false;
    String debugName;
};

// -----------------------------------------------------------------------------
// RESOURCE HANDLES (Render Graph internal)
// -----------------------------------------------------------------------------
struct BufferHandle { u32 id = 0; };
struct TextureHandle { u32 id = 0; };

inline constexpr BufferHandle InvalidBuffer{};
inline constexpr TextureHandle InvalidTexture{};

// -----------------------------------------------------------------------------
// PASS INTERFACE
// -----------------------------------------------------------------------------
class RenderGraph;
class IRenderPass {
public:
    virtual ~IRenderPass() = default;
    virtual void Setup(RenderGraph& rg) = 0;
    virtual void Execute(CommandList* cmdList, const RenderGraph& rg) = 0;
    virtual String GetName() const = 0;
};

// -----------------------------------------------------------------------------
// RESOURCE ACCESS DESCRIPTION
// -----------------------------------------------------------------------------
enum class AccessType {
    Read,
    Write,
    ReadWrite,
};

struct BufferAccess {
    BufferHandle handle;
    AccessType access;
    ResourceState state;
};

struct TextureAccess {
    TextureHandle handle;
    AccessType access;
    ResourceState state;
    u32 mipLevel = 0;
    u32 arraySlice = 0;
};

// -----------------------------------------------------------------------------
// RENDER GRAPH BUILDER (used in Setup)
// -----------------------------------------------------------------------------
class RenderGraphBuilder {
public:
    RenderGraphBuilder(RenderGraph* rg) : graph(rg) {}

    // Import external resources
    BufferHandle ImportBuffer(const String& name, IBuffer* buffer);
    TextureHandle ImportTexture(const String& name, ITexture* texture);

    // Create transient resources
    BufferHandle CreateBuffer(const String& name, const BufferDesc& desc);
    TextureHandle CreateTexture(const String& name, const TextureDesc& desc);

    // Resource access (for barrier generation)
    void ReadBuffer(BufferHandle handle, ResourceState state = ResourceState::ShaderResource);
    void WriteBuffer(BufferHandle handle, ResourceState state = ResourceState::UnorderedAccess);
    void ReadTexture(TextureHandle handle, ResourceState state = ResourceState::ShaderResource);
    void WriteTexture(TextureHandle handle, ResourceState state = ResourceState::RenderTarget);

    // Render target / Depth stencil
    void SetRenderTarget(TextureHandle handle, u32 mipLevel = 0, u32 arraySlice = 0);
    void SetDepthStencil(TextureHandle handle, u32 mipLevel = 0, u32 arraySlice = 0);

    // Get actual resources for Execute phase
    IBuffer* GetBuffer(BufferHandle handle);
    ITexture* GetTexture(TextureHandle handle);

private:
    RenderGraph* graph;
};

// -----------------------------------------------------------------------------
// RENDER GRAPH
// -----------------------------------------------------------------------------
class RenderGraph {
public:
    struct PassNode {
        String name;
        std::unique_ptr<IRenderPass> pass;
        std::vector<BufferAccess> bufferReads;
        std::vector<BufferAccess> bufferWrites;
        std::vector<TextureAccess> textureReads;
        std::vector<TextureAccess> textureWrites;
        TextureHandle renderTarget = InvalidTexture;
        TextureHandle depthStencil = InvalidTexture;
        bool culled = false;
    };

    struct ResourceInfo {
        String name;
        enum class Type { Buffer, Texture, ImportedBuffer, ImportedTexture } type;
        bool transient = false;

        // For transient resources
        BufferDesc bufferDesc;
        TextureDesc textureDesc;

        // For imported resources
        IBuffer* importedBuffer = nullptr;
        ITexture* importedTexture = nullptr;

        // Actual resource (created during compile)
        IBuffer* actualBuffer = nullptr;
        ITexture* actualTexture = nullptr;

        // Access tracking
        std::vector<PassNode*> readers;
        std::vector<PassNode*> writers;
        PassNode* lastWriter = nullptr;
        ResourceState currentState = ResourceState::Common;
    };

    RenderGraph(IDevice* device) : device(device) {}
    ~RenderGraph() = default;

    // Add a render pass
    template<typename PassType, typename... Args>
    PassType* AddPass(StringView name, Args&&... args) {
        auto pass = std::make_unique<PassType>(std::forward<Args>(args)...);
        PassType* ptr = pass.get();

        PassNode node;
        node.name = name;
        node.pass = std::move(pass);

        PassNode* nodePtr = &passes.emplace_back(std::move(node));
        nodePtr->pass->Setup(*this);

        return ptr;
    }

    // Compile the graph (resolve resources, generate barriers, cull passes)
    void Compile();

    // Execute the compiled graph
    void Execute(ICommandList* cmdList);

    // Get resource handles for passes
    BufferHandle CreateBuffer(const String& name, const BufferDesc& desc);
    TextureHandle CreateTexture(const String& name, const TextureDesc& desc);

    BufferHandle ImportBuffer(const String& name, IBuffer* buffer);
    TextureHandle ImportTexture(const String& name, ITexture* texture);

    // Accessors for builder
    void ReadBuffer(PassNode* pass, BufferHandle handle, ResourceState state);
    void WriteBuffer(PassNode* pass, BufferHandle handle, ResourceState state);
    void ReadTexture(PassNode* pass, TextureHandle handle, ResourceState state, u32 mip = 0, u32 slice = 0);
    void WriteTexture(PassNode* pass, TextureHandle handle, ResourceState state, u32 mip = 0, u32 slice = 0);
    void SetRenderTarget(PassNode* pass, TextureHandle handle, u32 mip = 0, u32 slice = 0);
    void SetDepthStencil(PassNode* pass, TextureHandle handle, u32 mip = 0, u32 slice = 0);

    IBuffer* GetBuffer(BufferHandle handle);
    ITexture* GetTexture(TextureHandle handle);

    // Debug
    void DumpGraph(StringView outputFile) const;

private:
    IDevice* device = nullptr;
    std::vector<PassNode> passes;
    std::unordered_map<u32, ResourceInfo> buffers;
    std::unordered_map<u32, ResourceInfo> textures;
    u32 nextBufferId = 1;
    u32 nextTextureId = 1;

    // Compile phases
    void ComputeResourceLifetimes();
    void GenerateBarriers();
    void CullUnusedPasses();
    void AssignResourceMemory(); // Aliasing

    struct Barrier {
        enum Type { Buffer, Texture } type;
        u32 resourceId;
        ResourceState before;
        ResourceState after;
        u32 passIndex;
    };
    std::vector<Barrier> barriers;
};

// -----------------------------------------------------------------------------
// COMMON PASS BASE CLASS
// -----------------------------------------------------------------------------
class RenderPass : public IRenderPass {
public:
    explicit RenderPass(StringView name) : passName(name) {}

    virtual void Setup(RenderGraph&) override = 0;
    virtual void Execute(CommandList*, const RenderGraph&) override = 0;
    virtual String GetName() const override { return passName; }

protected:
    String passName;
    RenderGraphBuilder* builder = nullptr;

    friend class RenderGraph;
};

// -----------------------------------------------------------------------------
// BUILT-IN PASSES
// -----------------------------------------------------------------------------

// Clear pass
class ClearPass : public RenderPass {
public:
    ClearPass() : RenderPass("ClearPass") {}

    TextureHandle target;
    f32 color[4] = {0, 0, 0, 1};
    TextureHandle depthStencil;
    f32 depth = 1.0f;
    u8 stencil = 0;

    void Setup(RenderGraph& rg) override;
    void Execute(CommandList* cmd, const RenderGraph& rg) override;
};

// Blit/Copy pass
class BlitPass : public RenderPass {
public:
    BlitPass() : RenderPass("BlitPass") {}

    TextureHandle src;
    TextureHandle dst;

    void Setup(RenderGraph& rg) override;
    void Execute(CommandList* cmd, const RenderGraph& rg) override;
};

// Generate Mips pass
class GenerateMipsPass : public RenderPass {
public:
    GenerateMipsPass() : RenderPass("GenerateMipsPass") {}

    TextureHandle texture;

    void Setup(RenderGraph& rg) override;
    void Execute(CommandList* cmd, const RenderGraph& rg) override;
};

} // namespace cod3::render