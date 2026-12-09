// ============================================================================
// ファイルの役割: 壁のコンクリート・鉄・木・塗装の、細かい凹凸の画像（法線マップ・くぼみ・粗さ）を読み込み、
// 壁と小物のシェーダー（litTexturePS）が読む t28・t29 に設定している。
// 主な技術: テクスチャ配列（Texture2DArray。材質ごとに1枚）、GPU で作るミップマップ（GenerateMips）
//
// ・画像は tools/generate_surface_textures.py が計算で作った物（assets/texture/surface）。上下左右につなぎ目なく繰り返せる。
// ・シェーダーはワールドの位置から3方向に貼る（トライプラナー。shader/surfaceTextures.hlsli）ので、モデルに UV が要らない。
// ・ミップマップを作っておかないと、遠くの壁で細かい凹凸がちらつくため、読み込んだ後に GPU で縮小画像を作っている。
// ============================================================================

#pragma once

#include <d3d11.h>
#include <wrl/client.h>

namespace Effect
{
    class SurfaceTextures
    {
    public:
        // 画像を読み込んでテクスチャ配列を作り、t28・t29 に設定している
        // （読めなければ false。そのときは平らで何も変えない1画素の配列を設定し、シェーダーは凹凸を足さない）
        bool Init();
        void Uninit();
        // t28・t29 に設定し直している（毎フレーム、本描画の前に呼ぶ）
        void Bind() const;

    private:
        Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_NormalView;
        Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_MaskView;
    };
}
