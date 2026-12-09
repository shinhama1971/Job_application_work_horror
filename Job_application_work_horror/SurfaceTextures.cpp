// ============================================================================
// ファイルの役割: 壁のコンクリート・鉄・木・塗装の細かい凹凸の画像を、材質ごとに1枚ずつ並べたテクスチャ配列にして、シェーダーへ渡している。
// 主な技術: stb_image での PNG の読み込み、Texture2DArray の各段への書き込み（UpdateSubresource）、GenerateMips
// ============================================================================

#include "SurfaceTextures.h"

#include "Renderer.h"
#include "stb_image.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <string>

namespace
{
    // ピクセルシェーダーの番号（shader/surfaceTextures.hlsli と同じ）
    constexpr UINT NormalSlot = SIGNAL_LOST_SURFACE_NORMAL_TEXTURE_SLOT;
    constexpr UINT MaskSlot = SIGNAL_LOST_SURFACE_MASK_TEXTURE_SLOT;

    // 配列の段の並び（shader/surfaceTextures.hlsli の SURFACE_LAYER_* と同じ）。0 = コンクリート、1 = 鉄、2 = 木、3 = 塗装
    constexpr std::array<const char*, SIGNAL_LOST_SURFACE_LAYER_COUNT> LayerNames{ "concrete", "metal", "wood", "paint" };
    constexpr const char* TextureFolder = "assets/texture/surface/";
    // RGBA の1画素のバイト数
    constexpr int BytesPerPixel = 4;

    // name_suffix.png を全部の段ぶん読み、ミップマップ付きのテクスチャ配列を作っている
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> LoadArray(const char* suffix)
    {
        ID3D11Device* device = Renderer::GetDevice();
        ID3D11DeviceContext* context = Renderer::GetDeviceContext();
        Microsoft::WRL::ComPtr<ID3D11Texture2D> texture;
        Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> view;
        UINT mipLevels = 0;

        for (UINT layer = 0; layer < LayerNames.size(); ++layer)
        {
            const std::string path = std::string(TextureFolder) + LayerNames[layer] + "_" + suffix + ".png";
            int width = 0;
            int height = 0;
            int channels = 0;
            stbi_uc* pixels = stbi_load(path.c_str(), &width, &height, &channels, BytesPerPixel);
            if (pixels == nullptr)
            {
                std::cout << path << " Load error" << std::endl;
                return nullptr;
            }

            // 1枚目の大きさで配列を作る（全部の段が同じ大きさであること）
            if (texture == nullptr)
            {
                D3D11_TEXTURE2D_DESC desc{};
                desc.Width = static_cast<UINT>(width);
                desc.Height = static_cast<UINT>(height);
                desc.MipLevels = 0;   // 1画素まで全部の段を作る
                desc.ArraySize = static_cast<UINT>(LayerNames.size());
                // 法線と粗さは色ではないので、sRGB ではなくそのままの値で読む
                desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
                desc.SampleDesc.Count = 1;
                desc.Usage = D3D11_USAGE_DEFAULT;
                // GenerateMips で縮小画像を作るため、描き先にもできるようにしている
                desc.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
                desc.MiscFlags = D3D11_RESOURCE_MISC_GENERATE_MIPS;
                if (FAILED(device->CreateTexture2D(&desc, nullptr, texture.GetAddressOf())))
                {
                    stbi_image_free(pixels);
                    return nullptr;
                }
                texture->GetDesc(&desc);
                mipLevels = desc.MipLevels;
            }
            else
            {
                D3D11_TEXTURE2D_DESC desc{};
                texture->GetDesc(&desc);
                if (desc.Width != static_cast<UINT>(width) || desc.Height != static_cast<UINT>(height))
                {
                    std::cout << path << " size mismatch" << std::endl;
                    stbi_image_free(pixels);
                    return nullptr;
                }
            }

            // この段の一番大きい画像（ミップ0）に書き込んでいる
            context->UpdateSubresource(texture.Get(), D3D11CalcSubresource(0, layer, mipLevels), nullptr,
                pixels, static_cast<UINT>(width * BytesPerPixel), 0);
            stbi_image_free(pixels);
        }

        if (FAILED(device->CreateShaderResourceView(texture.Get(), nullptr, view.GetAddressOf())))
        {
            return nullptr;
        }
        context->GenerateMips(view.Get());
        return view;
    }

    // 画像が読めなかったときの代わり：1画素の「平らで何も変えない」値を全部の段に入れた配列
    // （設定しないとシェーダーが 0 を読み、法線が壊れるため）
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> CreateNeutralArray(std::uint32_t packedValue)
    {
        std::array<std::uint32_t, SIGNAL_LOST_SURFACE_LAYER_COUNT> pixels{};
        pixels.fill(packedValue);
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width = 1;
        desc.Height = 1;
        desc.MipLevels = 1;
        desc.ArraySize = SIGNAL_LOST_SURFACE_LAYER_COUNT;
        desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        desc.SampleDesc.Count = 1;
        desc.Usage = D3D11_USAGE_IMMUTABLE;
        desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        std::array<D3D11_SUBRESOURCE_DATA, SIGNAL_LOST_SURFACE_LAYER_COUNT> data{};
        for (std::size_t layer = 0; layer < data.size(); ++layer)
        {
            data[layer].pSysMem = &pixels[layer];
            data[layer].SysMemPitch = sizeof(std::uint32_t);
        }
        Microsoft::WRL::ComPtr<ID3D11Texture2D> texture;
        Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> view;
        if (SUCCEEDED(Renderer::GetDevice()->CreateTexture2D(&desc, data.data(), texture.GetAddressOf())))
        {
            Renderer::GetDevice()->CreateShaderResourceView(texture.Get(), nullptr, view.GetAddressOf());
        }
        return view;
    }

    // 平らな法線 (0.5, 0.5, 1) と高さ 0.5、くぼみなし (1)・粗さと色は変えない (0.5)・錆なし (0)。R が一番下のバイト
    constexpr std::uint32_t NeutralNormalHeight = 0x80FF8080u;
    constexpr std::uint32_t NeutralMask = 0x008080FFu;
}

namespace Effect
{
    bool SurfaceTextures::Init()
    {
        m_NormalView = LoadArray("normal");
        m_MaskView = LoadArray("mask");
        const bool loaded = m_NormalView != nullptr && m_MaskView != nullptr;
        if (!loaded)
        {
            m_NormalView = CreateNeutralArray(NeutralNormalHeight);
            m_MaskView = CreateNeutralArray(NeutralMask);
        }
        Bind();
        return loaded;
    }

    void SurfaceTextures::Uninit()
    {
        m_NormalView.Reset();
        m_MaskView.Reset();
    }

    void SurfaceTextures::Bind() const
    {
        if (m_NormalView == nullptr || m_MaskView == nullptr)
        {
            return;
        }
        ID3D11DeviceContext* context = Renderer::GetDeviceContext();
        context->PSSetShaderResources(NormalSlot, 1, m_NormalView.GetAddressOf());
        context->PSSetShaderResources(MaskSlot, 1, m_MaskView.GetAddressOf());
    }
}
