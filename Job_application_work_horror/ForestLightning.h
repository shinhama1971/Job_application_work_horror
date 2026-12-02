// ============================================================================
// ファイルの役割: 森の稲光の光（一瞬だけ強く光る点光源）。森の場面（ForestScene）と、タイトル画面の後ろの森（ForestBackdrop）で使う。
// 主な技術: 点光源の一覧への追加（CollectPointLights）。光っている間の影は、使う側が Game::RequestEventShadowLight で頼む
//
// ・光源の形は描かない。光っている間（強さが0より大きい間）だけ、照らす範囲と色と強さを点光源の一覧に足している。
// ・以前は ForestScene.cpp の中にあったクラスを、タイトルでも使えるようにここへ移した（中身は同じ。範囲と色を外から決める）。
// ============================================================================

#pragma once

#include "Object.h"

#include <SimpleMath.h>

#include <vector>

class ForestLightning final : public Object
{
public:
    void Init() override {}
    void Update() override {}
    void Draw(Camera*) override {}
    void Uninit() override {}

    // 照らす範囲と色（光らせる前に一度決める）
    void SetLight(float range, const DirectX::SimpleMath::Vector3& color)
    {
        m_Range = range;
        m_Color = color;
    }
    // 今の明るさ（0なら光っていない）
    void SetStrength(float strength) { m_Strength = strength; }
    float GetRange() const { return m_Range; }

    void CollectPointLights(std::vector<ENVIRONMENT_POINT_LIGHT>& lights) const override
    {
        if (m_Strength > 0.0f)
        {
            lights.push_back({ DirectX::SimpleMath::Vector4(m_Position.x, m_Position.y, m_Position.z, m_Range),
                DirectX::SimpleMath::Vector4(m_Color.x, m_Color.y, m_Color.z, m_Strength) });
        }
    }

private:
    float m_Strength = 0.0f;
    float m_Range = 0.0f;
    DirectX::SimpleMath::Vector3 m_Color = DirectX::SimpleMath::Vector3::One;
};
