// CoD3 Port - Render Graph Implementation
// ========================================

#include "RenderGraph.h"
#include "dx12/DeviceDX12.h"
#include <algorithm>
#include <queue>

namespace cod3::render {

// -----------------------------------------------------------------------------
// RENDER GRAPH BUILDER
// -----------------------------------------------------------------------------
BufferHandle RenderGraphBuilder::ImportBuffer(const String& name, IBuffer* buffer) {
    return graph->ImportBuffer(name, buffer);
}

TextureHandle RenderGraphBuilder::ImportTexture(const String& name, ITexture* texture) {
    return graph->ImportTexture(name, texture);
}

BufferHandle RenderGraphBuilder::CreateBuffer(const String& name, const BufferDesc& desc) {
    return graph->CreateBuffer(name, desc);
}

TextureHandle RenderGraphBuilder::CreateTexture(const String& name, const TextureDesc& desc) {
    return graph->CreateTexture(name, desc);
}

void RenderGraphBuilder::ReadBuffer(BufferHandle handle, ResourceState state) {
    // Tracked during pass setup
}

void RenderGraphBuilder::WriteBuffer(BufferHandle handle, ResourceState state) {
    // Tracked during pass setup
}

void RenderGraphBuilder::ReadTexture(TextureHandle handle, ResourceState state) {
    // Tracked during pass setup
}

void RenderGraphBuilder::WriteTexture(TextureHandle handle, ResourceState state) {
    // Tracked during pass setup
}

void RenderGraphBuilder::SetRenderTarget(TextureHandle handle, u32 mipLevel, u32 arraySlice) {
    // Tracked during pass setup
}

void RenderGraphBuilder::SetDepthStencil(TextureHandle handle, u32 mipLevel, u32 arraySlice) {
    // Tracked during pass setup
}

IBuffer* RenderGraphBuilder::GetBuffer(BufferHandle handle) {
    return graph->GetBuffer(handle);
}

ITexture* RenderGraphBuilder::GetTexture(TextureHandle handle) {
    return graph->GetTexture(handle);
}

// -----------------------------------------------------------------------------
// RENDER GRAPH
// -----------------------------------------------------------------------------
BufferHandle RenderGraph::CreateBuffer(const String& name, const BufferDesc& desc) {
    u32 id = nextBufferId++;
    ResourceInfo info;
    info.name = name;
    info.type = ResourceInfo::Type::Buffer;
    info.transient = true;
    info.bufferDesc = desc;
    buffers[id] = std::move(info);
    return BufferHandle{id};
}

TextureHandle RenderGraph::CreateTexture(const String& name, const TextureDesc& desc) {
    u32 id = nextTextureId++;
    ResourceInfo info;
    info.name = name;
    info.type = ResourceInfo::Type::Texture;
    info.transient = true;
    info.textureDesc = desc;
    textures[id] = std::move(info);
    return TextureHandle{id};
}

BufferHandle RenderGraph::ImportBuffer(const String& name, IBuffer* buffer) {
    u32 id = nextBufferId++;
    ResourceInfo info;
    info.name = name;
    info.type = ResourceInfo::Type::ImportedBuffer;
    info.transient = false;
    info.importedBuffer = buffer;
    info.actualBuffer = buffer;
    buffers[id] = std::move(info);
    return BufferHandle{id};
}

TextureHandle RenderGraph::ImportTexture(const String& name, ITexture* texture) {
    u32 id = nextTextureId++;
    ResourceInfo info;
    info.name = name;
    info.type = ResourceInfo::Type::ImportedTexture;
    info.transient = false;
    info.importedTexture = texture;
    info.actualTexture = texture;
    textures[id] = std::move(info);
    return TextureHandle{id};
}

void RenderGraph::ReadBuffer(PassNode* pass, BufferHandle handle, ResourceState state) {
    if (handle.id == 0) return;
    BufferAccess access{handle, AccessType::Read, state};
    pass->bufferReads.push_back(access);

    auto& res = buffers[handle.id];
    res.readers.push_back(pass);
}

void RenderGraph::WriteBuffer(PassNode* pass, BufferHandle handle, ResourceState state) {
    if (handle.id == 0) return;
    BufferAccess access{handle, AccessType::Write, state};
    pass->bufferWrites.push_back(access);

    auto& res = buffers[handle.id];
    res.writers.push_back(pass);
    res.lastWriter = pass;
}

void RenderGraph::ReadTexture(PassNode* pass, TextureHandle handle, ResourceState state, u32 mip, u32 slice) {
    if (handle.id == 0) return;
    TextureAccess access{handle, AccessType::Read, state, mip, slice};
    pass->textureReads.push_back(access);

    auto& res = textures[handle.id];
    res.readers.push_back(pass);
}

void RenderGraph::WriteTexture(PassNode* pass, TextureHandle handle, ResourceState state, u32 mip, u32 slice) {
    if (handle.id == 0) return;
    TextureAccess access{handle, AccessType::Write, state, mip, slice};
    pass->textureWrites.push_back(access);

    auto& res = textures[handle.id];
    res.writers.push_back(pass);
    res.lastWriter = pass;
}

void RenderGraph::SetRenderTarget(PassNode* pass, TextureHandle handle, u32 mip, u32 slice) {
    pass->renderTarget = handle;
    if (handle.id != 0) {
        WriteTexture(pass, handle, ResourceState::RenderTarget, mip, slice);
    }
}

void RenderGraph::SetDepthStencil(PassNode* pass, TextureHandle handle, u32 mip, u32 slice) {
    pass->depthStencil = handle;
    if (handle.id != 0) {
        WriteTexture(pass, handle, ResourceState::DepthWrite, mip, slice);
    }
}

IBuffer* RenderGraph::GetBuffer(BufferHandle handle) {
    if (handle.id == 0) return nullptr;
    auto it = buffers.find(handle.id);
    if (it == buffers.end()) return nullptr;
    return it->second.actualBuffer;
}

ITexture* RenderGraph::GetTexture(TextureHandle handle) {
    if (handle.id == 0) return nullptr;
    auto it = textures.find(handle.id);
    if (it == textures.end()) return nullptr;
    return it->second.actualTexture;
}

// -----------------------------------------------------------------------------
// COMPILE
// -----------------------------------------------------------------------------
void RenderGraph::Compile() {
    // 1. Create actual resources for transient ones
    AssignResourceMemory();

    // 2. Compute resource lifetimes (first/last use per pass)
    ComputeResourceLifetimes();

    // 3. Generate barriers
    GenerateBarriers();

    // 4. Cull unused passes
    CullUnusedPasses();
}

void RenderGraph::AssignResourceMemory() {
    // Create transient resources
    for (auto& [id, info] : buffers) {
        if (!info.transient || info.actualBuffer) continue;
        info.actualBuffer = device->CreateBuffer(info.bufferDesc).release();
        info.currentState = info.bufferDesc.usage == ResourceUsage::RenderTarget ?
            ResourceState::RenderTarget : ResourceState::Common;
    }

    for (auto& [id, info] : textures) {
        if (!info.transient || info.actualTexture) continue;
        info.actualTexture = device->CreateTexture(info.textureDesc).release();
        info.currentState = info.textureDesc.initialState;
    }
}

void RenderGraph::ComputeResourceLifetimes() {
    // For each resource, track first and last pass that uses it
    for (u32 passIndex = 0; passIndex < passes.size(); ++passIndex) {
        auto& pass = passes[passIndex];

        // Buffers
        for (auto& access : pass.bufferReads) {
            auto& res = buffers[access.handle.id];
            if (res.readers.empty() || res.readers.front() != pass) {
                res.readers.insert(res.readers.begin(), pass);
            }
        }
        for (auto& access : pass.bufferWrites) {
            auto& res = buffers[access.handle.id];
            if (res.writers.empty() || res.writers.back() != pass) {
                res.writers.push_back(pass);
            }
        }

        // Textures
        for (auto& access : pass.textureReads) {
            auto& res = textures[access.handle.id];
            if (res.readers.empty() || res.readers.front() != pass) {
                res.readers.insert(res.readers.begin(), pass);
            }
        }
        for (auto& access : pass.textureWrites) {
            auto& res = textures[access.handle.id];
            if (res.writers.empty() || res.writers.back() != pass) {
                res.writers.push_back(pass);
            }
        }
    }
}

void RenderGraph::GenerateBarriers() {
    barriers.clear();

    // Buffer barriers
    for (auto& [id, res] : buffers) {
        if (!res.actualBuffer) continue;

        PassNode* currentWriter = nullptr;
        ResourceState currentState = res.currentState;

        for (u32 passIndex = 0; passIndex < passes.size(); ++passIndex) {
            auto& pass = passes[passIndex];
            if (pass.culled) continue;

            // Check if this pass writes
            bool writes = false;
            ResourceState writeState = ResourceState::Common;
            for (auto& access : pass.bufferWrites) {
                if (access.handle.id == id) {
                    writes = true;
                    writeState = access.state;
                    break;
                }
            }

            // Check if this pass reads
            bool reads = false;
            ResourceState readState = ResourceState::Common;
            for (auto& access : pass.bufferReads) {
                if (access.handle.id == id) {
                    reads = true;
                    readState = access.state;
                    break;
                }
            }

            if (writes) {
                // Transition from currentState to writeState
                if (currentState != writeState) {
                    Barrier b;
                    b.type = Barrier::Buffer;
                    b.resourceId = id;
                    b.before = currentState;
                    b.after = writeState;
                    b.passIndex = passIndex;
                    barriers.push_back(b);
                    currentState = writeState;
                }
                currentWriter = &pass;
            } else if (reads && currentWriter != &pass) {
                // Transition from currentState to readState
                if (currentState != readState) {
                    Barrier b;
                    b.type = Barrier::Buffer;
                    b.resourceId = id;
                    b.before = currentState;
                    b.after = readState;
                    b.passIndex = passIndex;
                    barriers.push_back(b);
                    currentState = readState;
                }
            }
        }
    }

    // Texture barriers (similar logic)
    for (auto& [id, res] : textures) {
        if (!res.actualTexture) continue;

        ResourceState currentState = res.currentState;

        for (u32 passIndex = 0; passIndex < passes.size(); ++passIndex) {
            auto& pass = passes[passIndex];
            if (pass.culled) continue;

            bool writes = false;
            ResourceState writeState = ResourceState::Common;
            for (auto& access : pass.textureWrites) {
                if (access.handle.id == id) {
                    writes = true;
                    writeState = access.state;
                    break;
                }
            }

            bool reads = false;
            ResourceState readState = ResourceState::Common;
            for (auto& access : pass.textureReads) {
                if (access.handle.id == id) {
                    reads = true;
                    readState = access.state;
                    break;
                }
            }

            if (writes) {
                if (currentState != writeState) {
                    Barrier b;
                    b.type = Barrier::Texture;
                    b.resourceId = id;
                    b.before = currentState;
                    b.after = writeState;
                    b.passIndex = passIndex;
                    barriers.push_back(b);
                    currentState = writeState;
                }
            } else if (reads) {
                if (currentState != readState) {
                    Barrier b;
                    b.type = Barrier::Texture;
                    b.resourceId = id;
                    b.before = currentState;
                    b.after = readState;
                    b.passIndex = passIndex;
                    barriers.push_back(b);
                    currentState = readState;
                }
            }
        }
    }
}

void RenderGraph::CullUnusedPasses() {
    // Mark passes that have no side effects and no readers
    for (auto& pass : passes) {
        bool hasSideEffect = false;
        bool hasOutput = false;

        // Check if pass writes to any resource that is later read
        for (auto& access : pass.bufferWrites) {
            auto& res = buffers[access.handle.id];
            if (!res.readers.empty()) {
                hasOutput = true;
                break;
            }
        }
        for (auto& access : pass.textureWrites) {
            auto& res = textures[access.handle.id];
            if (!res.readers.empty()) {
                hasOutput = true;
                break;
            }
        }

        // Clear passes always have side effect
        if (pass.name.find("Clear") != String::npos ||
            pass.name.find("Present") != String::npos) {
            hasSideEffect = true;
        }

        pass.culled = !hasSideEffect && !hasOutput;
    }
}

// -----------------------------------------------------------------------------
// EXECUTE
// -----------------------------------------------------------------------------
void RenderGraph::Execute(ICommandList* cmdList) {
    u32 barrierIndex = 0;

    for (u32 passIndex = 0; passIndex < passes.size(); ++passIndex) {
        auto& pass = passes[passIndex];
        if (pass.culled) continue;

        // Execute barriers before this pass
        while (barrierIndex < barriers.size() && barriers[barrierIndex].passIndex == passIndex) {
            const auto& b = barriers[barrierIndex];
            if (b.type == Barrier::Buffer) {
                auto* buffer = static_cast<BufferDX12*>(GetBuffer(BufferHandle{b.resourceId}));
                if (buffer) {
                    cmdList->ResourceBarrier(buffer, b.before, b.after);
                }
            } else {
                auto* texture = static_cast<TextureDX12*>(GetTexture(TextureHandle{b.resourceId}));
                if (texture) {
                    cmdList->ResourceBarrier(texture, b.before, b.after);
                }
            }
            ++barrierIndex;
        }

        // Begin PIX event
        cmdList->BeginEvent(pass.name.c_str());

        // Execute pass
        pass.pass->Execute(cmdList, *this);

        // End PIX event
        cmdList->EndEvent();
    }

    // Execute remaining barriers
    while (barrierIndex < barriers.size()) {
        const auto& b = barriers[barrierIndex];
        if (b.type == Barrier::Buffer) {
            auto* buffer = static_cast<BufferDX12*>(GetBuffer(BufferHandle{b.resourceId}));
            if (buffer) cmdList->ResourceBarrier(buffer, b.before, b.after);
        } else {
            auto* texture = static_cast<TextureDX12*>(GetTexture(TextureHandle{b.resourceId}));
            if (texture) cmdList->ResourceBarrier(texture, b.before, b.after);
        }
        ++barrierIndex;
    }
}

// -----------------------------------------------------------------------------
// BUILT-IN PASSES IMPLEMENTATION
// -----------------------------------------------------------------------------
void ClearPass::Setup(RenderGraph& rg) {
    builder = &rg;
    if (target.id != 0) rg.WriteTexture(this, target, ResourceState::RenderTarget);
    if (depthStencil.id != 0) rg.WriteTexture(this, depthStencil, ResourceState::DepthWrite);
}

void ClearPass::Execute(CommandList* cmd, const RenderGraph& rg) {
    if (target.id != 0) {
        auto* tex = static_cast<const TextureDX12*>(rg.GetTexture(target));
        if (tex) {
            cmd->ClearRenderTargetView(tex->GetCPUDescriptorHandle(), color);
        }
    }
    if (depthStencil.id != 0) {
        auto* tex = static_cast<const TextureDX12*>(rg.GetTexture(depthStencil));
        if (tex) {
            cmd->ClearDepthStencilView(tex->GetCPUDescriptorHandle(), 1, depth, stencil);
        }
    }
}

void BlitPass::Setup(RenderGraph& rg) {
    builder = &rg;
    if (src.id != 0) rg.ReadTexture(this, src, ResourceState::ShaderResource);
    if (dst.id != 0) rg.WriteTexture(this, dst, ResourceState::RenderTarget);
}

void BlitPass::Execute(CommandList* cmd, const RenderGraph& rg) {
    // Implement blit via fullscreen triangle + copy shader
    // Simplified: just copy resource
    if (src.id != 0 && dst.id != 0) {
        auto* srcTex = static_cast<const TextureDX12*>(rg.GetTexture(src));
        auto* dstTex = static_cast<TextureDX12*>(rg.GetTexture(dst));
        if (srcTex && dstTex) {
            // Transition handled by render graph
            cmd->GetCmdList()->CopyTextureRegion(
                &D3D12_TEXTURE_COPY_LOCATION{dstTex->GetResource(), 0, {}},
                0, 0, 0,
                &D3D12_TEXTURE_COPY_LOCATION{srcTex->GetResource(), 0, {}},
                nullptr);
        }
    }
}

void GenerateMipsPass::Setup(RenderGraph& rg) {
    builder = &rg;
    if (texture.id != 0) rg.ReadWriteTexture(this, texture, ResourceState::UnorderedAccess);
}

void GenerateMipsPass::Execute(CommandList* cmd, const RenderGraph& rg) {
    // Dispatch compute shader to generate mip chain
    // Implementation depends on shader
}

} // namespace cod3::render