// ============================================================================
// ファイルの役割: Debug版の配置エディタ（小物を画面で選んで動かし、配置のファイルへ書き戻す）。説明は PropLayoutEditor.h を参照。
// 主な技術: Dear ImGui、画面のクリック位置から伸ばした光線と箱の当たり判定（スラブ法）での選択
// ============================================================================

#include "PropLayoutEditor.h"

#include "Camera.h"
#include "DebugUI.h"
#include "SceneLayoutBuilder.h"
#include "Wall.h"

#if defined(ENABLE_IMGUI)
#include "imgui.h"
#endif

#include <algorithm>
#include <cmath>
#include <cstring>

using namespace DirectX::SimpleMath;

namespace
{
    // 平面にほぼ平行な光線を扱うときは、方向成分での除算を避ける。
    constexpr float RayParallelTolerance = 1.0e-6f;
    // 箱との交差をワールドのX・Y・Z軸ごとに確かめる。
    constexpr int WorldAxisCount = 3;
    // 編集範囲を十分に超える距離を、交差なしの初期値として使う。
    constexpr float NoPropHitDistance = 1.0e9f;
    // 床の高さ（全ステージ共通）
    constexpr float FloorY = -100.0f;

    // --- 編集の窓：最初の位置（画面の右端からの距離と上からの距離）と大きさ、一覧の高さ、保存していない印の色
    constexpr float WindowRightMargin = 440.0f;
    constexpr float WindowTop = 20.0f;
    constexpr float WindowWidth = 420.0f;
    constexpr float WindowHeight = 600.0f;
    constexpr float PropListHeight = 170.0f;
    const Color UnsavedColor(0.95f, 0.76f, 0.25f, 1.0f);
    // ドラッグで値を変える細かさと範囲：位置、大きさ（最小・最大）、光沢（最大）、光の届く距離（最大）と強さ（最大）
    constexpr float PositionDragSpeed = 0.25f;
    constexpr float SizeDragSpeed = 0.1f;
    constexpr float MinimumSize = 0.1f;
    constexpr float MaximumSize = 1000.0f;
    constexpr float ShininessDragSpeed = 0.2f;
    constexpr float MaximumShininess = 128.0f;
    constexpr float GlowRangeDragSpeed = 0.5f;
    constexpr float MaximumGlowRange = 300.0f;
    constexpr float GlowStrengthDragSpeed = 0.05f;
    constexpr float MaximumGlowStrength = 10.0f;
    // 新しく足す小物を置く、カメラの前の距離。複製した小物を横へずらすすき間
    constexpr float NewPropDistance = 40.0f;
    constexpr float DuplicateGap = 2.0f;
    // 選んだ小物を光らせる色と、点滅の速さ
    const Color HighlightColor(0.55f, 0.42f, 0.05f, 0.0f);
    constexpr float HighlightPulseRate = 6.0f;

    // 光線が箱（中心と大きさ）に当たるかを、軸ごとの出入りの範囲（スラブ法）で調べ、当たった距離を返している
    bool RayHitsBox(const Vector3& origin, const Vector3& direction, const Vector3& center, const Vector3& size, float& distance)
    {
        const float origins[WorldAxisCount] = { origin.x, origin.y, origin.z };
        const float directions[WorldAxisCount] = { direction.x, direction.y, direction.z };
        const float centers[WorldAxisCount] = { center.x, center.y, center.z };
        const float halves[WorldAxisCount] = { std::abs(size.x) * 0.5f, std::abs(size.y) * 0.5f, std::abs(size.z) * 0.5f };
        float enter = 0.0f;
        float leave = NoPropHitDistance;
        for (int axis = 0; axis < WorldAxisCount; ++axis)
        {
            const float minimum = centers[axis] - halves[axis];
            const float maximum = centers[axis] + halves[axis];
            if (std::abs(directions[axis]) < RayParallelTolerance)
            {
                // この軸に平行な光線は、範囲の外なら当たらない
                if (origins[axis] < minimum || origins[axis] > maximum)
                {
                    return false;
                }
                continue;
            }
            float axisEnter = (minimum - origins[axis]) / directions[axis];
            float axisLeave = (maximum - origins[axis]) / directions[axis];
            if (axisEnter > axisLeave)
            {
                std::swap(axisEnter, axisLeave);
            }
            enter = (std::max)(enter, axisEnter);
            leave = (std::min)(leave, axisLeave);
            if (enter > leave)
            {
                return false;
            }
        }
        distance = enter;
        return true;
    }
}

void PropLayoutEditor::SetLayout(const PropLayout& layout)
{
    m_Layout = layout;
    m_Loaded = true;
    m_Dirty = false;
    if (FindDescription(m_Selected) == nullptr)
    {
        m_Selected.clear();
    }
}

PropDescription* PropLayoutEditor::FindDescription(const std::string& name)
{
    for (PropDescription& description : m_Layout.Props)
    {
        if (description.Name == name)
        {
            return &description;
        }
    }
    return nullptr;
}

Wall* PropLayoutEditor::FindWall(PropLayoutFile::SpawnedProps& props, const std::string& name)
{
    for (auto& [propName, wall] : props)
    {
        if (propName == name)
        {
            return wall;
        }
    }
    return nullptr;
}

void PropLayoutEditor::PickAlongRay(const Vector3& origin, const Vector3& direction)
{
    float nearest = NoPropHitDistance;
    for (const PropDescription& description : m_Layout.Props)
    {
        if (m_IgnoreWeatheredSurfaces && description.Weathering)
        {
            continue;
        }
        float distance = 0.0f;
        if (RayHitsBox(origin, direction, description.Position, description.Scale, distance) && distance < nearest)
        {
            nearest = distance;
            m_Selected = description.Name;
        }
    }
}

void PropLayoutEditor::RestoreHighlight(PropLayoutFile::SpawnedProps& props)
{
    if (m_Highlighted.empty())
    {
        return;
    }
    // 消した小物は隠れたままにするため、表示は変えずに色だけを戻している
    const PropDescription* description = FindDescription(m_Highlighted);
    Wall* wall = FindWall(props, m_Highlighted);
    if (description != nullptr && wall != nullptr)
    {
        wall->SetAppearance(description->Diffuse, description->Emission, description->Shininess);
    }
    m_Highlighted.clear();
}

#if defined(ENABLE_IMGUI) && defined(ENABLE_LAYOUT_EDITOR)

PropLayoutEditor::Action PropLayoutEditor::Draw(
    SceneLayoutBuilder& builder, PropLayoutFile::SpawnedProps& props, const Camera& camera)
{
    if (!Debug::UI::IsVisible())
    {
        RestoreHighlight(props);
        return Action::None;
    }
    if (!m_Loaded)
    {
        SetLayout(PropLayoutFile::Load(m_Path));
    }

    PickFromMouse(camera);

    const ImGuiIO& io = ImGui::GetIO();
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x - WindowRightMargin, WindowTop), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(WindowWidth, WindowHeight), ImGuiCond_FirstUseEver);
    ImGui::Begin("Prop Layout Editor");
    const Action action = DrawFileControls(props, camera);
    DrawPropList();
    DrawSelectedProp(builder, props, camera);
    ImGui::End();

    UpdateHighlight(props);
    return action;
}

// 窓の外（景色）をクリックしたら、カーソルの位置から奥へ伸ばした光線で小物を選んでいる
void PropLayoutEditor::PickFromMouse(const Camera& camera)
{
    const ImGuiIO& io = ImGui::GetIO();
    if (!io.WantCaptureMouse && ImGui::IsMouseClicked(ImGuiMouseButton_Left) &&
        io.DisplaySize.x > 0.0f && io.DisplaySize.y > 0.0f)
    {
        Matrix view;
        Matrix projection;
        camera.GetMainMatrices(view, projection);
        const Matrix inverse = (view * projection).Invert();
        const float x = io.MousePos.x / io.DisplaySize.x * 2.0f - 1.0f;
        const float y = 1.0f - io.MousePos.y / io.DisplaySize.y * 2.0f;
        const Vector3 nearPoint = DirectX::XMVector3TransformCoord(Vector3(x, y, 0.0f), inverse);
        const Vector3 farPoint = DirectX::XMVector3TransformCoord(Vector3(x, y, 1.0f), inverse);
        Vector3 direction = farPoint - nearPoint;
        direction.Normalize();
        PickAlongRay(nearPoint, direction);
    }
}

// ファイルの名前と、保存・読み直し・視線の先で選ぶボタン
PropLayoutEditor::Action PropLayoutEditor::DrawFileControls(PropLayoutFile::SpawnedProps& props, const Camera& camera)
{
    Action action = Action::None;
    ImGui::TextUnformatted(m_Path.c_str());
    if (m_Dirty)
    {
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(UnsavedColor.R(), UnsavedColor.G(), UnsavedColor.B(), UnsavedColor.A()), "(unsaved)");
    }
    if (ImGui::Button("Save to file"))
    {
        RestoreHighlight(props);
        if (PropLayoutFile::Save(m_Path, m_Layout, m_Error))
        {
            m_Dirty = false;
            m_Status = "Saved.";
            action = Action::Saved;
        }
        else
        {
            m_Status = "Save failed (reason shown on the HUD).";
            action = Action::SaveFailed;
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Reload file (discard)"))
    {
        m_Status = "Reloaded.";
        action = Action::ReloadFile;
    }
    ImGui::SameLine();
    if (ImGui::Button("Pick in view"))
    {
        PickAlongRay(camera.GetPosition(), camera.GetForward());
    }
    ImGui::Checkbox("Ignore weathered surfaces (ceiling)", &m_IgnoreWeatheredSurfaces);
    ImGui::TextDisabled("Click a prop in the scene to select it.");
    if (!m_Status.empty())
    {
        ImGui::TextUnformatted(m_Status.c_str());
    }
    return action;
}

// 小物の一覧（名前の一部で絞り込める）
void PropLayoutEditor::DrawPropList()
{
    ImGui::InputText("Filter", m_Filter, sizeof(m_Filter));
    if (ImGui::BeginListBox("##props", ImVec2(-1.0f, PropListHeight)))
    {
        for (const PropDescription& description : m_Layout.Props)
        {
            if (m_Filter[0] != '\0' && description.Name.find(m_Filter) == std::string::npos)
            {
                continue;
            }
            const bool selected = description.Name == m_Selected;
            if (ImGui::Selectable(description.Name.c_str(), selected))
            {
                m_Selected = description.Name;
            }
            if (selected && ImGui::IsWindowAppearing())
            {
                ImGui::SetScrollHereY();
            }
        }
        ImGui::EndListBox();
    }
}

// 選んだ小物の値（変えたらすぐWallへ当てはめている）
void PropLayoutEditor::DrawSelectedProp(SceneLayoutBuilder& builder, PropLayoutFile::SpawnedProps& props, const Camera& camera)
{
    PropDescription* description = FindDescription(m_Selected);
    Wall* wall = description != nullptr ? FindWall(props, description->Name) : nullptr;
    if (description == nullptr || wall == nullptr)
    {
        ImGui::TextDisabled("No prop selected.");
        return;
    }
    ImGui::SeparatorText(description->Name.c_str());
    bool changed = false;
    changed |= ImGui::DragFloat3("Position", &description->Position.x, PositionDragSpeed);
    changed |= ImGui::DragFloat3("Size", &description->Scale.x, SizeDragSpeed, MinimumSize, MaximumSize);

    // 色は color で付けた名前から選ぶ（ファイルに名前で書き戻すため）
    const auto colorCombo = [this, &changed](const char* label, std::string& name, Color& color)
    {
        if (ImGui::BeginCombo(label, name.c_str()))
        {
            for (const auto& [colorName, value] : m_Layout.Colors)
            {
                if (ImGui::Selectable(colorName.c_str(), colorName == name))
                {
                    name = colorName;
                    color = value;
                    changed = true;
                }
            }
            ImGui::EndCombo();
        }
    };
    colorCombo("Color", description->DiffuseName, description->Diffuse);
    // PBRの仕上げは色の名前で決まるので、色を選び直したら合わせている
    description->Finish = PropLayoutFile::FindFinish(m_Layout, description->DiffuseName);
    colorCombo("Emission", description->EmissionName, description->Emission);
    changed |= ImGui::DragFloat("Shininess", &description->Shininess, ShininessDragSpeed, 0.0f, MaximumShininess);
    changed |= ImGui::Checkbox("Collision", &description->Collision);
    ImGui::SameLine();
    changed |= ImGui::Checkbox("Shadow", &description->CastsShadow);
    ImGui::SameLine();
    changed |= ImGui::Checkbox("Weathering", &description->Weathering);
    changed |= ImGui::DragFloat("Glow range", &description->GlowRange, GlowRangeDragSpeed, 0.0f, MaximumGlowRange);
    changed |= ImGui::DragFloat("Glow strength", &description->GlowStrength, GlowStrengthDragSpeed, 0.0f, MaximumGlowStrength);

    if (ImGui::Button("Snap to floor"))
    {
        description->Position.y = FloorY + std::abs(description->Scale.y) * 0.5f;
        changed = true;
    }
    ImGui::SameLine();
    if (ImGui::Button("Bring in front"))
    {
        // 目の前（水平に40）へ持ってくる。高さはそのまま
        Vector3 forward = camera.GetForward();
        forward.y = 0.0f;
        forward.Normalize();
        description->Position.x = camera.GetPosition().x + forward.x * NewPropDistance;
        description->Position.z = camera.GetPosition().z + forward.z * NewPropDistance;
        changed = true;
    }
    if (changed)
    {
        PropLayoutFile::Apply(*wall, *description);
        m_Dirty = true;
    }

    ImGui::SameLine();
    if (ImGui::Button("Duplicate"))
    {
        DuplicateSelected(builder, props, *description);
    }
    ImGui::SameLine();
    if (ImGui::Button("Delete"))
    {
        DeleteSelected(props, *wall);
    }
}

// 名前の後ろに番号を付けて複製し、少し横へずらしている。ファイルでは元の行の後ろに足される
void PropLayoutEditor::DuplicateSelected(SceneLayoutBuilder& builder, PropLayoutFile::SpawnedProps& props, const PropDescription& original)
{
    PropDescription copy = original;
    int number = 2;
    do
    {
        copy.Name = original.Name + "_" + std::to_string(number++);
    } while (FindDescription(copy.Name) != nullptr ||
        (builder.HasNamedObject(copy.Name) && FindWall(props, copy.Name) == nullptr));
    copy.Position.x += std::abs(copy.Scale.x) + DuplicateGap;
    // 前に消した同じ名前の小物があれば、それを使い直している
    Wall* copyWall = FindWall(props, copy.Name);
    if (copyWall == nullptr)
    {
        copyWall = builder.Create<Wall>(copy.Name);
        props.emplace_back(copy.Name, copyWall);
    }
    PropLayoutFile::Apply(*copyWall, copy);
    RestoreHighlight(props);
    const auto source = std::find_if(m_Layout.Props.begin(), m_Layout.Props.end(),
        [this](const PropDescription& prop) { return prop.Name == m_Selected; });
    m_Selected = copy.Name;
    m_Layout.Props.insert(source + 1, copy);
    m_Dirty = true;
}

// 選んだ小物を隠し、配置から外している
void PropLayoutEditor::DeleteSelected(PropLayoutFile::SpawnedProps& props, Wall& wall)
{
    RestoreHighlight(props);
    wall.SetVisible(false);
    m_Layout.Props.erase(std::remove_if(m_Layout.Props.begin(), m_Layout.Props.end(),
        [this](const PropDescription& prop) { return prop.Name == m_Selected; }), m_Layout.Props.end());
    m_Selected.clear();
    m_Dirty = true;
}

// 選んだ小物を黄色く明滅させている（選び直したら、前の小物の色を戻す）
void PropLayoutEditor::UpdateHighlight(PropLayoutFile::SpawnedProps& props)
{
    if (m_Highlighted != m_Selected)
    {
        RestoreHighlight(props);
    }
    const PropDescription* description = FindDescription(m_Selected);
    Wall* wall = description != nullptr ? FindWall(props, m_Selected) : nullptr;
    if (description != nullptr && wall != nullptr)
    {
        const float pulse = 0.5f + 0.5f * std::sin(static_cast<float>(ImGui::GetTime()) * HighlightPulseRate);
        wall->SetAppearance(description->Diffuse,
            description->Emission + HighlightColor * pulse,
            description->Shininess);
        m_Highlighted = m_Selected;
    }
}

#else

PropLayoutEditor::Action PropLayoutEditor::Draw(
    SceneLayoutBuilder& builder, PropLayoutFile::SpawnedProps& props, const Camera& camera)
{
    (void)builder;
    (void)props;
    (void)camera;
    return Action::None;
}

#endif
