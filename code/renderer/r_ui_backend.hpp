#pragma once

namespace Rml
{
class RenderInterface;
} // namespace Rml

namespace PG::Gfx
{
class CommandBuffer;
} // namespace PG::Gfx

namespace PG::Gfx::UIBackend
{

bool Init();
void Shutdown();
void BeginFrame( CommandBuffer& cmdBuffer );
void EndFrame();
Rml::RenderInterface* GetRenderInterface();

} // namespace PG::Gfx::UIBackend
