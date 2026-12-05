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

Rml::Context* s_rmlContext = nullptr;
bool s_rmlExampleCreated   = false;

inline float Width() { return (float)PG::Gfx::rg.displayWidth; }
inline float Height() { return (float)PG::Gfx::rg.displayHeight; }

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

    Rml::SetRenderInterface( Gfx::UIBackend::GetRenderInterface() );

    // RmlUi initialisation.
    if ( !Rml::Initialise() )
    {
        LOG_ERR( "Failed to initialise RmlUi!" );
        return false;
    }

    // Create the main RmlUi context.
    std::string n         = "main";
    Rml::Context* context = Rml::CreateContext( n, Rml::Vector2i( PG::Gfx::rg.displayWidth, PG::Gfx::rg.displayHeight ) );
    if ( !context )
    {
        LOG_ERR( "Failed to create RmlUi context!" );
        Rml::Shutdown();
        Gfx::UIBackend::Shutdown();
        return false;
    }
    s_rmlContext = context;

    if ( !Rml::LoadFontFace( PG_ASSET_DIR "fonts/arial.ttf" ) )
    {
        LOG_ERR( "Failed to load font face!" );
        return false;
    }
    Rml::ElementDocument* document = s_rmlContext->LoadDocumentFromMemory( R"RML(
                <rml>
                    <head>
                        <style>
                            body { margin: 0; font-family: Arial; color: #e8edf7; }
                            .panel { position: absolute; left: 32px; top: 32px; width: 420px; padding: 24px;
                                background-color: #202b3d; border: 2px solid #7285a3; border-radius: 10px; }
                            h1 { margin: 0 0 12px; color: #93c5fd; font-size: 28px; }
                            p { margin: 0; font-size: 17px; }
                        </style>
                    </head>
                    <body>
                        <div class="panel">
                            <h1>RmlUi + Progression</h1>
                            <p>This card is rendered by RmlUi through the engine's Vulkan UI pass.</p>
                        </div>
                    </body>
                </rml>
            )RML",
        "rmlui-example.rml" );
    if ( !document )
    {
        LOG_ERR( "Failed to load RmlUi example document!" );
        return false;
    }
    document->Show();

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

void BeginFrame()
{
    s_rmlContext->SetDimensions( Rml::Vector2i( Gfx::rg.displayWidth, Gfx::rg.displayHeight ) );
    s_rmlContext->Update();

    //if ( s_mainMenuScriptInstance && s_mainMenuScriptInstance->hasUpdateFunction )
    //    CHECK_SOL_FUNCTION_CALL( s_mainMenuScriptInstance->updateFunction() );
}

void EndFrame() { Gfx::UIBackend::EndFrame(); }

void Render( Gfx::CommandBuffer& cmdBuf )
{
    PGP_ZONE_SCOPEDN( "UIRender" );
    Gfx::UIBackend::BeginFrame( Gfx::rg.GetFrameData().primaryCmdBuffer );
    s_rmlContext->Render();
}

} // namespace PG::UI
