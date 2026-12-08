#include "r_ui_backend.hpp"
#include "RmlUi/Core/RenderInterface.h"
#include "asset/asset_manager.hpp"
#include "core/camera.hpp"
#include "r_globals.hpp"
#include "r_pipeline_manager.hpp"

using namespace Rml;
using namespace PG;
using namespace Gfx;

struct BackendState
{
    mat4 projectionMatrix;
    CommandBuffer* cmdBuffer;
    bool isStencilEnabled;
    u32 stencilReferenceVal;
    int clipMaskOperation; // Rml::ClipMaskOperation, but with -1 as "no operation"
};

enum BackendPipelines
{
    PIPELINE_COLOR          = 0,
    PIPELINE_COLOR_CLIPMASK = 1,

    PIPELINE_COUNT
};

static Pipeline* s_pipelines[PIPELINE_COUNT];

class EngineRmlRenderInterface final : public RenderInterface
{
public:
    EngineRmlRenderInterface();
    ~EngineRmlRenderInterface() override;

    CompiledGeometryHandle CompileGeometry( Span<const Vertex> vertices, Span<const int> indices ) override;
    void RenderGeometry( CompiledGeometryHandle geometry, Vector2f translation, TextureHandle texture ) override;
    void ReleaseGeometry( CompiledGeometryHandle geometry ) override;

    TextureHandle LoadTexture( Vector2i& textureDimensions, const String& source ) override;
    TextureHandle GenerateTexture( Span<const byte> source, Vector2i sourceDimensions ) override;
    void ReleaseTexture( TextureHandle texture ) override;

    void EnableScissorRegion( bool enable ) override;
    void SetScissorRegion( Rectanglei region ) override;
    void EnableClipMask( bool enable ) override;
    void RenderToClipMask( ClipMaskOperation operation, CompiledGeometryHandle geometry, Vector2f translation ) override;
    void SetTransform( const Matrix4f* transform ) override;

    LayerHandle PushLayer() override;
    void CompositeLayers(
        LayerHandle source, LayerHandle destination, Rml::BlendMode blendMode, Span<const CompiledFilterHandle> filters ) override;
    void PopLayer() override;
    TextureHandle SaveLayerAsTexture() override;
    CompiledFilterHandle SaveLayerAsMaskImage() override;

    CompiledFilterHandle CompileFilter( const String& name, const Dictionary& parameters ) override;
    void ReleaseFilter( CompiledFilterHandle filter ) override;

    CompiledShaderHandle CompileShader( const String& name, const Dictionary& parameters ) override;
    void RenderShader( CompiledShaderHandle shader, CompiledGeometryHandle geometry, Vector2f translation, TextureHandle texture ) override;
    void ReleaseShader( CompiledShaderHandle shader ) override;

    BackendState state;
};

EngineRmlRenderInterface::EngineRmlRenderInterface()  = default;
EngineRmlRenderInterface::~EngineRmlRenderInterface() = default;

struct CompiledGeometryType
{
    Gfx::Buffer vertexBuffer;
    Gfx::Buffer indexBuffer;
    u32 numIndices;
};

CompiledGeometryHandle EngineRmlRenderInterface::CompileGeometry( Span<const Rml::Vertex> vertices, Span<const int> indices )
{
    static int s_vcount = 0;
    BufferCreateInfo createInfo{};
    createInfo.size               = vertices.size() * sizeof( Rml::Vertex );
    createInfo.bufferUsage        = BufferUsage::TRANSFER_DST | BufferUsage::VERTEX | BufferUsage::STORAGE;
    createInfo.addToBindlessArray = false; // since BindlessManager::AddMeshBuffers will take care of it
    createInfo.initalData         = (void*)vertices.data();

    CompiledGeometryType* geom = new CompiledGeometryType;
    geom->vertexBuffer         = rg.device.NewBuffer( createInfo, "rmlVertexBuffer_" + std::to_string( s_vcount ) );

    createInfo.bufferUsage = BufferUsage::TRANSFER_DST | BufferUsage::INDEX;
    createInfo.size        = indices.size() * sizeof( int );
    createInfo.initalData  = (void*)indices.data();
    geom->indexBuffer      = rg.device.NewBuffer( createInfo, "rmlIndexBuffer_" + std::to_string( s_vcount++ ) );
    geom->numIndices       = (u32)indices.size();

    return reinterpret_cast<CompiledGeometryHandle>( geom );
}

struct RmlPushConstants
{
    mat4 transform;
    uint64_t vertexAddress;
    vec2 translation;
    uint textureIndex;
    uint _padding;
};

struct PGTextureHandle
{
    Gfx::Texture* texture;
    bool generated;
};

void EngineRmlRenderInterface::RenderGeometry( CompiledGeometryHandle geometryHandle, Vector2f translation, TextureHandle textureHandle )
{
    CompiledGeometryType* geometry = reinterpret_cast<CompiledGeometryType*>( geometryHandle );

    PG_ASSERT( state.clipMaskOperation == -1, "todo" );
    Pipeline* pipeline = s_pipelines[PIPELINE_COLOR];

    state.cmdBuffer->SetStencilTestEnable( state.isStencilEnabled );
    // if ( state.isStencilEnabled )
    // {
    //     state.cmdBuffer->SetStencilReference( state.stencilReferenceVal );
    // }

    Gfx::Texture* texture = reinterpret_cast<PGTextureHandle*>( textureHandle )->texture;

    RmlPushConstants constants;
    constants.transform     = state.projectionMatrix;
    constants.vertexAddress = geometry->vertexBuffer.GetDeviceAddress();
    constants.translation.x = translation.x;
    constants.translation.y = translation.y;
    constants.textureIndex  = texture ? texture->GetBindlessIndex() : PG_INVALID_TEXTURE_INDEX;

    state.cmdBuffer->BindPipeline( pipeline );
    state.cmdBuffer->BindGlobalDescriptors();
    state.cmdBuffer->SetViewport( DisplaySizedViewport( false ) );
    state.cmdBuffer->SetScissor( DisplaySizedScissor() );

    state.cmdBuffer->PushConstants( constants );

    state.cmdBuffer->BindIndexBuffer( geometry->indexBuffer, IndexType::UNSIGNED_INT );
    state.cmdBuffer->DrawIndexed( 0, geometry->numIndices );
}

void EngineRmlRenderInterface::ReleaseGeometry( CompiledGeometryHandle geometryHandle )
{
    CompiledGeometryType* geometry = reinterpret_cast<CompiledGeometryType*>( geometryHandle );
    geometry->vertexBuffer.Free();
    geometry->indexBuffer.Free();
    delete geometry;
}

TextureHandle EngineRmlRenderInterface::LoadTexture( Vector2i& textureDimensions, const String& source )
{
    GfxImage* asset         = AssetManager::Get<GfxImage>( source );
    PGTextureHandle* handle = new PGTextureHandle;
    handle->generated       = false;
    handle->texture         = &asset->gpuTexture;

    textureDimensions.x = asset->width;
    textureDimensions.y = asset->height;

    return reinterpret_cast<TextureHandle>( handle );
}

TextureHandle EngineRmlRenderInterface::GenerateTexture( Span<const byte> source, Vector2i sourceDimensions )
{
    // PG_ASSERT( false, "Should not be called" );
    TextureCreateInfo createInfo = {};
    createInfo.format            = PixelFormat::R8_G8_B8_A8_UNORM;
    createInfo.width             = sourceDimensions.x;
    createInfo.height            = sourceDimensions.y;
    createInfo.usage             = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;

    Gfx::Texture* texture = new Gfx::Texture;
    rg.device.NewTextureInPlace( *texture, createInfo, "rmlui_generated_tex" );

    rg.device.AddUploadRequest( *texture, source.data() );
    rg.device.FlushUploadRequests();

    PGTextureHandle* handle = new PGTextureHandle;
    handle->generated       = true;
    handle->texture         = texture;
    return reinterpret_cast<TextureHandle>( handle );
}

void EngineRmlRenderInterface::ReleaseTexture( TextureHandle textureHandle )
{
    PGTextureHandle* handle = reinterpret_cast<PGTextureHandle*>( textureHandle );
    if ( handle->generated )
    {
        handle->texture->Free();
        delete handle->texture;
    }
    delete handle;
}

void EngineRmlRenderInterface::EnableScissorRegion( bool enable ) { PG_ASSERT( false ); }

void EngineRmlRenderInterface::SetScissorRegion( Rectanglei region ) { PG_ASSERT( false ); }

void EngineRmlRenderInterface::EnableClipMask( bool enable )
{
    state.isStencilEnabled = enable;

    if ( state.cmdBuffer )
    {
        state.cmdBuffer->SetStencilReference( enable ? state.stencilReferenceVal : 0 );
    }
    PG_ASSERT( false );
}

void EngineRmlRenderInterface::RenderToClipMask( ClipMaskOperation operation, CompiledGeometryHandle geometry, Vector2f translation )
{
    PG_ASSERT( false );
}

void EngineRmlRenderInterface::SetTransform( const Matrix4f* transform ) { PG_ASSERT( false ); }

LayerHandle EngineRmlRenderInterface::PushLayer()
{
    PG_ASSERT( false );
    return 0;
}
void EngineRmlRenderInterface::CompositeLayers(
    LayerHandle source, LayerHandle destination, Rml::BlendMode blendMode, Span<const CompiledFilterHandle> filters )
{
    PG_ASSERT( false );
}

void EngineRmlRenderInterface::PopLayer() { PG_ASSERT( false ); }

TextureHandle EngineRmlRenderInterface::SaveLayerAsTexture()
{
    PG_ASSERT( false );
    return 0;
}

CompiledFilterHandle EngineRmlRenderInterface::SaveLayerAsMaskImage()
{
    PG_ASSERT( false );
    return 0;
}

CompiledFilterHandle EngineRmlRenderInterface::CompileFilter( const String& name, const Dictionary& parameters )
{
    PG_ASSERT( false );
    return 0;
}

void EngineRmlRenderInterface::ReleaseFilter( CompiledFilterHandle filter ) { PG_ASSERT( false ); }

CompiledShaderHandle EngineRmlRenderInterface::CompileShader( const String& name, const Dictionary& parameters )
{
    PG_ASSERT( false );
    return 0;
}

void EngineRmlRenderInterface::RenderShader(
    CompiledShaderHandle shader, CompiledGeometryHandle geometry, Vector2f translation, TextureHandle texture )
{
    PG_ASSERT( false );
}

void EngineRmlRenderInterface::ReleaseShader( CompiledShaderHandle shader ) { PG_ASSERT( false ); }

namespace PG::Gfx::UIBackend
{

static EngineRmlRenderInterface s_renderer;

bool Init()
{
    s_pipelines[PIPELINE_COLOR]          = PipelineManager::GetPipeline( "rmlui_color" );
    s_pipelines[PIPELINE_COLOR_CLIPMASK] = PipelineManager::GetPipeline( "rmlui_color_clipMask" );

    for ( int i = 0; i < PIPELINE_COUNT; ++i )
    {
        if ( !s_pipelines[i] )
        {
            LOG_ERR( "Failed to load RmlUi backend pipeline %d!", i );
            return false;
        }
    }

    return true;
}

void Shutdown() {}

Rml::RenderInterface* GetRenderInterface() { return &s_renderer; }

void BeginFrame( CommandBuffer& cmdBuffer )
{
    BackendState& state       = s_renderer.state;
    state.projectionMatrix    = glm::ortho<float>( 0, (float)rg.displayWidth, 0, (float)rg.displayHeight );
    state.cmdBuffer           = &cmdBuffer;
    state.stencilReferenceVal = 0;
    state.clipMaskOperation   = -1;
}

void EndFrame() {}

} // namespace PG::Gfx::UIBackend
