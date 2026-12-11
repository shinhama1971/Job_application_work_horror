// ============================================================================
// ファイルの役割: 床のつや（粗い反射）を時間方向に混ぜるための、前のフレームの反射の色（履歴）を持っている。
// 主な技術: 2枚の画像を交互に使う履歴（ピンポン）、MRT（床を描く間だけ描き先の2枚目に付ける）、前のフレームとの対応づけ
//
// ・床のつやの反射は、BVH のレイトレの光線1本を、ノイズでゆがめて粗い面のぼけを作っている。
//   ゆがめ方をフレームごとに変え、前のフレームの結果と混ぜていくと、何本もの光線を平均した本物の粗い反射に近づく。
// ・床のシェーダー（wetFloorPS）が、つやの反射の色を描き先の2枚目（このクラスの今の画像）にも書く。
//   次のフレームは、それを t27 で読み、床の位置を前のフレームのカメラで画面の位置へ戻して、前の深度と合うときだけ混ぜる。
// ・描き先の2枚目は、床（Ground）を描く間だけ付けている。ほかの物を描く間も付けたままにすると、
//   2枚目に何も書かないシェーダーの画素の扱いが D3D11 では当てにならず、履歴が壊れるおそれがあるため。
// ・前のフレームのカメラと深度は、SSR（ScreenSpaceReflection）が用意している物を使う。
// ============================================================================

#pragma once

#include <d3d11.h>
#include <wrl/client.h>

namespace Effect
{
    class SheenHistory
    {
    public:
        // 描画解像度の大きさで、半精度の RGBA の画像を2枚作っている
        void Init(int width, int height);
        void Uninit();

        // 本描画の前に呼ぶ。使うときは、今の画像を消し、前のフレームの画像があれば t27 に設定している
        void BeginFrame(bool enabled);
        // 床を描く直前・直後に呼ぶ。今の描き先の1枚目と深度はそのままに、2枚目に今の画像を付けている（外すときは元に戻す）
        void BindForFloor();
        void UnbindFromFloor();
        // 本描画の後に呼ぶ。t27 を外し、書いた画像を次のフレームの「前の画像」にしている
        void EndFrame();
        // 場面を切り替えたときに、前の画像を使わないようにしている
        void Invalidate() { m_PreviousValid = false; }

        // このフレームで履歴を書いているか（床がプレイヤーの視点で描くときだけ付ける）
        bool IsWriting() const { return m_Writing; }

    private:
        static constexpr int BufferCount = 2;
        Microsoft::WRL::ComPtr<ID3D11Texture2D> m_Textures[BufferCount];
        Microsoft::WRL::ComPtr<ID3D11RenderTargetView> m_TargetViews[BufferCount];
        Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_ResourceViews[BufferCount];
        // 今書いている画像の番号、このフレームで書いているか、前の画像が使えるか
        int m_Current = 0;
        bool m_Writing = false;
        bool m_PreviousValid = false;
        // 床を描く間に付け替える前の描き先と深度
        Microsoft::WRL::ComPtr<ID3D11RenderTargetView> m_SavedTarget;
        Microsoft::WRL::ComPtr<ID3D11DepthStencilView> m_SavedDepth;
    };
}
