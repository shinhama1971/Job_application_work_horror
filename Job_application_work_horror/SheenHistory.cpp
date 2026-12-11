// ============================================================================
// ファイルの役割: 床のつやを時間方向に混ぜるための履歴の画像を、作って交互に使っている（説明は SheenHistory.h）。
// ============================================================================

#include "SheenHistory.h"
#include "shader/renderingConfig.hlsli"

#include "Renderer.h"
#include "Utility.h"

namespace
{
    // 前のフレームの履歴を読むテクスチャの番号（wetFloorPS.hlsl の g_SheenHistory）
    constexpr UINT HistorySlot = SIGNAL_LOST_SHEEN_HISTORY_TEXTURE_SLOT;
    // 履歴の形式（反射の明るさは1を超えるので、半精度の浮動小数点）。a は「この画素に履歴がある」印
    constexpr DXGI_FORMAT HistoryFormat = DXGI_FORMAT_R16G16B16A16_FLOAT;
    // 描き先の1枚目と2枚目
    constexpr UINT FloorTargetCount = 2;
}

namespace Effect
{
    void SheenHistory::Init(int width, int height)
    {
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width = static_cast<UINT>(width);
        desc.Height = static_cast<UINT>(height);
        desc.MipLevels = 1;
        desc.ArraySize = 1;
        desc.Format = HistoryFormat;
        desc.SampleDesc.Count = 1;
        desc.Usage = D3D11_USAGE_DEFAULT;
        desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
        ID3D11Device* device = Renderer::GetDevice();
        for (int index = 0; index < BufferCount; ++index)
        {
            if (FAILED(device->CreateTexture2D(&desc, nullptr, m_Textures[index].ReleaseAndGetAddressOf())) ||
                FAILED(device->CreateRenderTargetView(m_Textures[index].Get(), nullptr, m_TargetViews[index].ReleaseAndGetAddressOf())) ||
                FAILED(device->CreateShaderResourceView(m_Textures[index].Get(), nullptr, m_ResourceViews[index].ReleaseAndGetAddressOf())))
            {
                Utility::ReportFatalError("床のつやの履歴のテクスチャの作成に失敗しました。");
            }
        }
        m_PreviousValid = false;
    }

    void SheenHistory::Uninit()
    {
        for (int index = 0; index < BufferCount; ++index)
        {
            m_ResourceViews[index].Reset();
            m_TargetViews[index].Reset();
            m_Textures[index].Reset();
        }
        m_SavedTarget.Reset();
        m_SavedDepth.Reset();
        m_Writing = false;
        m_PreviousValid = false;
    }

    void SheenHistory::BeginFrame(bool enabled)
    {
        ID3D11DeviceContext* context = Renderer::GetDeviceContext();
        ID3D11ShaderResourceView* nullResource = nullptr;
        context->PSSetShaderResources(HistorySlot, 1, &nullResource);
        m_Writing = enabled && m_TargetViews[0] != nullptr;
        if (!m_Writing)
        {
            m_PreviousValid = false;
            return;
        }
        // 書く画像を入れ替え、今の画像を「履歴なし」（a = 0）で消している。前の画像は t27 で読む
        m_Current = (m_Current + 1) % BufferCount;
        constexpr float Cleared[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
        context->ClearRenderTargetView(m_TargetViews[m_Current].Get(), Cleared);
        if (m_PreviousValid)
        {
            ID3D11ShaderResourceView* previous = m_ResourceViews[(m_Current + 1) % BufferCount].Get();
            context->PSSetShaderResources(HistorySlot, 1, &previous);
        }
    }

    void SheenHistory::BindForFloor()
    {
        if (!m_Writing)
        {
            return;
        }
        ID3D11DeviceContext* context = Renderer::GetDeviceContext();
        context->OMGetRenderTargets(1, m_SavedTarget.ReleaseAndGetAddressOf(), m_SavedDepth.ReleaseAndGetAddressOf());
        ID3D11RenderTargetView* targets[FloorTargetCount] = { m_SavedTarget.Get(), m_TargetViews[m_Current].Get() };
        context->OMSetRenderTargets(FloorTargetCount, targets, m_SavedDepth.Get());
    }

    void SheenHistory::UnbindFromFloor()
    {
        if (!m_Writing)
        {
            return;
        }
        ID3D11DeviceContext* context = Renderer::GetDeviceContext();
        ID3D11RenderTargetView* target = m_SavedTarget.Get();
        context->OMSetRenderTargets(1, &target, m_SavedDepth.Get());
        m_SavedTarget.Reset();
        m_SavedDepth.Reset();
    }

    void SheenHistory::EndFrame()
    {
        ID3D11ShaderResourceView* nullResource = nullptr;
        Renderer::GetDeviceContext()->PSSetShaderResources(HistorySlot, 1, &nullResource);
        // 書いたフレームだけ、次のフレームで前の画像として使う
        m_PreviousValid = m_Writing;
        m_Writing = false;
    }
}
