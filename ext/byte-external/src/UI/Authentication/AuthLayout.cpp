#include "AuthLayout.h"
#include "UI/Components/Layout.h"
#include "UI/Theme/Theme.h"
#include "Renderer/Texture.h"
#include "Utilities/EmbeddedAssets.h"
#include "Utilities/ImageDecoder.h"
#include "Resources.h"

namespace UI::Authentication::Layout
{
    namespace
    {
        Renderer::Texture& BrandMark()
        {
            static Renderer::Texture texture;
            return texture;
        }
    }

    void Initialize(ID3D11Device* device)
    {
        const Utilities::EmbeddedAsset asset = Utilities::LoadEmbeddedAsset(IDR_IMAGE_BYTE_MARK);
        Utilities::DecodedImage image = Utilities::DecodeImage(asset.Data, asset.Size);
        if (image.IsValid())
        {
            Utilities::ResampleImage(image, 33, 36);
            BrandMark().Create(device, image.Frames.front().Pixels.data(), image.Width, image.Height);
        }
    }

    float LogoHeight()
    {
        return 36.0f;
    }

    void DrawBrand(ImVec2 origin, float width)
    {
        const ThemeTypography& typography = Theme::Get().Typography();
        const ThemeColors& colors = Theme::Get().Colors();
        const float textWidth = Components::TextWidth(BrandName, typography.Heading);
        const float groupWidth = 33.0f + 10.0f + textWidth;
        const float groupX = origin.x + (width - groupWidth) * 0.5f;

        if (BrandMark().IsValid())
        {
            ImGui::GetWindowDrawList()->AddImage(
                reinterpret_cast<ImTextureID>(BrandMark().View()),
                ImVec2(groupX, origin.y), ImVec2(groupX + 33.0f, origin.y + 36.0f));
        }

        Components::DrawTextAt(
            ImVec2(groupX + 43.0f, origin.y + (36.0f - Components::TextHeight(typography.Heading)) * 0.5f),
            BrandName, typography.Heading, colors.TextPrimary);
    }
}