#include "ui_system.hpp"
#include "RmlUi/Core.h"
#include "asset/asset_manager.hpp"
#include "core/input.hpp"
#include "core/lua.hpp"
#include "renderer/debug_marker.hpp"
#include "renderer/graphics_api/command_buffer.hpp"
#include "renderer/r_globals.hpp"
#include "renderer/r_pipeline_manager.hpp"
#include "renderer/r_ui_backend.hpp"
#include "ui_text.hpp"
#include <filesystem>

#include "ui_rml_demo.hpp"
DemoWindow* s_demoWindow                        = nullptr;
DemoEventListenerInstancer* s_demoEventListener = nullptr;

Rml::Context* s_rmlContext = nullptr;
bool s_rmlExampleCreated   = false;

class ProgressionRmlSystemInterface final : public Rml::SystemInterface
{
public:
    bool LogMessage( Rml::Log::Type type, const Rml::String& message ) override
    {
        switch ( type )
        {
        case Rml::Log::LT_ERROR:
        case Rml::Log::LT_ASSERT: LOG_ERR( "RmlUi: %s", message.c_str() ); break;
        case Rml::Log::LT_WARNING: LOG_WARN( "RmlUi: %s", message.c_str() ); break;
        default: LOG( "RmlUi: %s", message.c_str() ); break;
        }
        return true;
    }
};

class ProgressionRmlFileInterface final : public Rml::FileInterface
{
public:
    Rml::FileHandle Open( const Rml::String& path ) override
    {
        std::filesystem::path diskPath( path.c_str() );
        if ( diskPath.is_relative() )
            diskPath = std::filesystem::path( PG_ASSET_DIR ) / diskPath;

        const auto filename = diskPath.string();
        if ( auto* file = std::fopen( filename.c_str(), "rb" ) )
            return reinterpret_cast<Rml::FileHandle>( file );

        LOG_WARN( "RmlUi: Could not open '%s' (resolved to '%s')", path.c_str(), filename.c_str() );
        return 0;
    }

    void Close( Rml::FileHandle file ) override { std::fclose( reinterpret_cast<std::FILE*>( file ) ); }

    size_t Read( void* buffer, size_t size, Rml::FileHandle file ) override
    {
        return std::fread( buffer, 1, size, reinterpret_cast<std::FILE*>( file ) );
    }

    bool Seek( Rml::FileHandle file, long offset, int origin ) override
    {
        return std::fseek( reinterpret_cast<std::FILE*>( file ), offset, origin ) == 0;
    }

    size_t Tell( Rml::FileHandle file ) override { return static_cast<size_t>( std::ftell( reinterpret_cast<std::FILE*>( file ) ) ); }
};

static ProgressionRmlSystemInterface s_rmlSystemInterface;
static ProgressionRmlFileInterface s_rmlFileInterface;

namespace PG::UI
{

static PG::Lua::ScriptInstance* s_mainMenuScriptInstance;

#if USING( ASSET_LIVE_UPDATE )
void AssetLiveUpdateCallback( const AssetManager::AssetLiveUpdateList& updateList )
{
    for ( const auto& assetOldNewPair : updateList )
    {
        if ( s_mainMenuScriptInstance->scriptAsset == assetOldNewPair.first )
        {
            Script* newScript                     = static_cast<Script*>( assetOldNewPair.second.asset );
            s_mainMenuScriptInstance->scriptAsset = newScript;
            if ( !newScript->scriptText.empty() )
            {
                PG::Lua::State().script( newScript->scriptText, s_mainMenuScriptInstance->env );
                s_mainMenuScriptInstance->updateFunction = s_mainMenuScriptInstance->env["Update"];
            }
            s_mainMenuScriptInstance->hasUpdateFunction = s_mainMenuScriptInstance->updateFunction.valid();
        }
    }
}
#endif // #if USING( ASSET_LIVE_UPDATE )

bool Init()
{
    if ( !AssetManager::LoadFastFile( "ui_required" ) )
    {
        return false;
    }

    UI::Text::Init();

#if USING( ASSET_LIVE_UPDATE )
    AssetManager::AddLiveUpdateCallback( ASSET_TYPE_SCRIPT, AssetLiveUpdateCallback );
#endif // #if USING( ASSET_LIVE_UPDATE )

    // using namespace Input;
    // InputContext* context = GetContext( InputContextID::MAIN_MENU );
    // context->SetBlockLevel( InputContextBlockLevel::BLOCK_MAPPED_CONTROLS );
    // context->AddRawButtonToAction(  Action::QUIT_GAME );
    // context->AddRawAxisToAxis();

    if ( !Gfx::UIBackend::Init() )
        return false;

    Rml::SetSystemInterface( &s_rmlSystemInterface );
    Rml::SetRenderInterface( Gfx::UIBackend::GetRenderInterface() );
    Rml::SetFileInterface( &s_rmlFileInterface );

    // RmlUi initialisation.
    if ( !Rml::Initialise() )
    {
        LOG_ERR( "Failed to initialise RmlUi!" );
        return false;
    }

    // Create the main RmlUi context.
    Rml::Context* context = Rml::CreateContext( "main", Rml::Vector2i( PG::Gfx::rg.displayWidth, PG::Gfx::rg.displayHeight ) );
    if ( !context )
    {
        LOG_ERR( "Failed to create RmlUi context!" );
        Rml::Shutdown();
        Gfx::UIBackend::Shutdown();
        return false;
    }
    s_rmlContext = context;

    s_demoWindow        = new DemoWindow;
    s_demoEventListener = new DemoEventListenerInstancer{ s_demoWindow };
    Rml::Factory::RegisterEventListenerInstancer( s_demoEventListener );

    if ( !s_demoWindow->Initialize( "Demo sample", s_rmlContext ) )
    {
        LOG_ERR( "Could not init the rmlui demo window!" );
        return false;
    }

    // Rml::Debugger::Initialise( context );

    return true;
}

void Shutdown()
{
    Gfx::rg.device.WaitForIdle();
    delete s_mainMenuScriptInstance;
    Rml::Shutdown();
    s_rmlContext = nullptr;
    Gfx::UIBackend::Shutdown();
    UI::Text::Shutdown();
}

void BootMainMenu()
{
    Script* script           = AssetManager::Get<Script>( "main_menu" );
    s_mainMenuScriptInstance = new Lua::ScriptInstance( script );
}

void Update()
{
    PGP_ZONE_SCOPEDN( "UI_Update" );
    s_rmlContext->SetDimensions( Rml::Vector2i( Gfx::rg.displayWidth, Gfx::rg.displayHeight ) );
    s_rmlContext->Update();
}

void Render( Gfx::CommandBuffer& cmdBuf )
{
    PGP_ZONE_SCOPEDN( "UI_Render" );
    Gfx::UIBackend::BeginFrame( Gfx::rg.GetFrameData().primaryCmdBuffer );
    s_rmlContext->Render();
    Gfx::UIBackend::EndFrame();
}

} // namespace PG::UI
