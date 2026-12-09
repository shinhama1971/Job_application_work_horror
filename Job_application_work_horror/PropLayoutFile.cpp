// ============================================================================
// ファイルの役割: ステージの小物の配置を、テキストファイルから読んでいる（書式は PropLayoutFile.h を参照）。
// 主な技術: 1行1つの簡単な書式の読み込み、色の名前の表、間違いの行番号の報告、コメントを残したままの書き戻し
// ============================================================================

#include "PropLayoutFile.h"

#include "SceneLayoutBuilder.h"
#include "Wall.h"
#include "Utility.h"

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <unordered_map>

using namespace DirectX::SimpleMath;

namespace
{
    // PBR の粗さの下限（0に近いと、点の光が細かすぎてちらつくため）
    constexpr float MinimumRoughness = 0.045f;
}

namespace
{
    constexpr float LayoutPollIntervalSeconds = 0.5f;

    // 数を短く書いている（小数3桁まで。後ろの0と小数点は省く）
    std::string FormatNumber(float value)
    {
        // 配置値を小数3桁まで文字列にするための作業領域（終端文字を含む）。
        constexpr std::size_t LayoutNumberTextCapacity = 32;
        char text[LayoutNumberTextCapacity];
        std::snprintf(text, sizeof(text), "%.3f", value);
        std::string result(text);
        result.erase(result.find_last_not_of('0') + 1);
        if (!result.empty() && result.back() == '.')
        {
            result.pop_back();
        }
        return result == "-0" ? "0" : result;
    }

    // ファイルに書く値（位置・大きさ・色の名前・光沢・当たり判定・影・古さ・光）が同じか
    bool IsSameProp(const PropDescription& a, const PropDescription& b)
    {
        return a.Position == b.Position && a.Scale == b.Scale &&
            a.DiffuseName == b.DiffuseName && a.EmissionName == b.EmissionName &&
            a.Shininess == b.Shininess && a.Collision == b.Collision &&
            a.CastsShadow == b.CastsShadow && a.Weathering == b.Weathering && a.Facade == b.Facade &&
            a.Room == b.Room && a.Model == b.Model &&
            a.GlowRange == b.GlowRange && a.GlowStrength == b.GlowStrength;
    }

    // prop の行なら小物の名前を、そうでなければ空の文字列を返している
    std::string PropNameOfLine(const std::string& text)
    {
        std::istringstream line(text.substr(0, text.find('#')));
        std::string command, name;
        if ((line >> command >> name) && command == "prop")
        {
            return name;
        }
        return {};
    }
}

namespace PropLayoutFile
{
    namespace
    {
        // 1行を読むときの間違いの文章（空なら読めた）
        using ParseError = std::string;

        // 名前で探し、あれば値を置き換え、なければ後ろに足している（色と仕上げの表で使う）
        template<class Entries, class Value>
        void SetNamedEntry(Entries& entries, const std::string& name, const Value& value)
        {
            const auto existing = std::find_if(entries.begin(), entries.end(),
                [&name](const auto& entry) { return entry.first == name; });
            if (existing != entries.end())
            {
                existing->second = value;
            }
            else
            {
                entries.emplace_back(name, value);
            }
        }

        // color の行の surface の後ろの名前を、貼る細かい凹凸の画像の種類に直している（知らない名前なら負）
        float ParseSurfaceKind(const std::string& name)
        {
            if (name == "concrete") return SIGNAL_LOST_SURFACE_KIND_CONCRETE;
            if (name == "metal") return SIGNAL_LOST_SURFACE_KIND_METAL;
            if (name == "wood") return SIGNAL_LOST_SURFACE_KIND_WOOD;
            if (name == "paint") return SIGNAL_LOST_SURFACE_KIND_PAINT;
            if (name == "none") return SIGNAL_LOST_SURFACE_KIND_NONE;
            return -1.0f;
        }

        // color 名前 r g b [metal 粗さ [金属らしさ]] [rough 粗さ] [surface 画像の種類]
        ParseError ParseColorLine(std::istringstream& line, PropLayout& layout)
        {
            std::string name;
            float r = 0.0f, g = 0.0f, b = 0.0f;
            if (!(line >> name >> r >> g >> b))
            {
                return "color の後に 名前 r g b が必要";
            }
            SetNamedEntry(layout.Colors, name, Color(r, g, b, 1.0f));

            // 色の後ろに付けるPBRの仕上げ（metal 粗さ ／ rough 粗さ）と、貼る細かい凹凸の画像（surface 種類）
            PropSurfaceFinish finish;
            bool hasFinish = false;
            std::string option;
            while (line >> option)
            {
                if (option == "surface")
                {
                    std::string kindName;
                    const float kind = (line >> kindName) ? ParseSurfaceKind(kindName) : -1.0f;
                    if (kind < 0.0f)
                    {
                        return "surface の後ろには concrete・metal・wood・paint・none のどれかを書く: " + kindName;
                    }
                    finish.SurfaceKind = kind;
                    hasFinish = true;
                    continue;
                }
                float roughness = 0.0f;
                if ((option != "metal" && option != "rough") || !(line >> roughness))
                {
                    return "color の後ろには metal 粗さ [金属らしさ] か rough 粗さ か surface 種類 を書く: " + option;
                }
                // metal の後ろには、金属らしさ（0〜1。汚れや酸化の膜がある金属ほど低い）を続けて書ける。省くと1
                float metallic = option == "metal" ? 1.0f : 0.0f;
                if (option == "metal")
                {
                    const std::streampos beforeAmount = line.tellg();
                    if (!(line >> metallic))
                    {
                        line.clear();
                        line.seekg(beforeAmount);
                        metallic = 1.0f;
                    }
                }
                finish.Metallic = std::clamp(metallic, 0.0f, 1.0f);
                finish.Roughness = std::clamp(roughness, MinimumRoughness, 1.0f);
                hasFinish = true;
            }
            if (hasFinish)
            {
                SetNamedEntry(layout.Finishes, name, finish);
            }
            return {};
        }

        // spot 組の名前 x y z（同じ組の名前を何行も書くと、候補が増える）
        ParseError ParseSpotLine(std::istringstream& line, PropLayout& layout)
        {
            std::string group;
            DirectX::SimpleMath::Vector3 position;
            if (!(line >> group >> position.x >> position.y >> position.z))
            {
                return "spot の後に 組の名前 x y z が必要";
            }
            auto existing = std::find_if(layout.Spots.begin(), layout.Spots.end(),
                [&group](const auto& spots) { return spots.first == group; });
            if (existing == layout.Spots.end())
            {
                layout.Spots.emplace_back(group, std::vector<DirectX::SimpleMath::Vector3>{});
                existing = layout.Spots.end() - 1;
            }
            existing->second.push_back(position);
            return {};
        }

        // place 名前 x y z [yaw 度] [size 幅 高さ 奥行き]
        ParseError ParsePlaceLine(std::istringstream& line, PropLayout& layout, int lineNumber)
        {
            PropPlacement placement;
            if (!(line >> placement.Name >> placement.Position.x >> placement.Position.y >> placement.Position.z))
            {
                return "place の値が足りない（名前 位置3つ）";
            }
            std::string option;
            while (line >> option)
            {
                if (option == "yaw")
                {
                    float degrees = 0.0f;
                    if (!(line >> degrees))
                    {
                        return "yaw の後に向き（度）が必要";
                    }
                    placement.Yaw = DirectX::XMConvertToRadians(degrees);
                    placement.HasYaw = true;
                }
                else if (option == "size")
                {
                    if (!(line >> placement.Size.x >> placement.Size.y >> placement.Size.z))
                    {
                        return "size の後に 幅 高さ 奥行き が必要";
                    }
                    placement.HasSize = true;
                }
                else if (option == "glow")
                {
                    if (!(line >> placement.GlowRange >> placement.GlowStrength))
                    {
                        return "glow の後に 範囲 強さ が必要";
                    }
                    placement.HasGlow = true;
                }
                else
                {
                    return "place の知らない指定: " + option;
                }
            }
            for (const PropPlacement& existing : layout.Placements)
            {
                if (existing.Name == placement.Name)
                {
                    return "同じ名前の place が2回ある: " + placement.Name;
                }
            }
            placement.Line = lineNumber;
            layout.Placements.push_back(placement);
            return {};
        }

        // prop の後ろに付ける指定（影なし・壁の古さ・部屋の形・外壁・光る範囲・見た目のモデル）
        ParseError ParsePropOptions(std::istringstream& line, PropDescription& prop)
        {
            std::string option;
            while (line >> option)
            {
                if (option == "noshadow")
                {
                    prop.CastsShadow = false;
                }
                else if (option == "weathering")
                {
                    prop.Weathering = true;
                }
                else if (option == "room")
                {
                    prop.Room = true;
                }
                else if (option == "facade")
                {
                    // 研究所の外壁の材質（facadePS。型枠の跡・Pコンの穴・雨だれ・根元の苔）で描く箱
                    prop.Facade = true;
                }
                else if (option == "glow")
                {
                    if (!(line >> prop.GlowRange >> prop.GlowStrength))
                    {
                        return "glow の後に 範囲 強さ が必要";
                    }
                }
                else if (option == "model")
                {
                    if (!(line >> prop.Model) || !Wall::IsKnownVisualModel(prop.Model))
                    {
                        return "model の後に、Wall.cpp の一覧にあるモデルの名前が必要: " + prop.Model;
                    }
                }
                else
                {
                    return "知らない指定: " + option;
                }
            }
            return {};
        }

        // prop 名前 x y z 幅 高さ 奥行き 色 光る色 光沢 当たり判定 [指定...]
        ParseError ParsePropLine(std::istringstream& line, PropLayout& layout, int lineNumber)
        {
            PropDescription prop;
            std::string diffuseName, emissionName;
            int collision = 0;
            if (!(line >> prop.Name >>
                prop.Position.x >> prop.Position.y >> prop.Position.z >>
                prop.Scale.x >> prop.Scale.y >> prop.Scale.z >>
                diffuseName >> emissionName >> prop.Shininess >> collision))
            {
                return "prop の値が足りない（名前 位置3つ 大きさ3つ 色 光る色 光沢 当たり判定）";
            }
            const Color* diffuse = FindColor(layout, diffuseName);
            const Color* emission = FindColor(layout, emissionName);
            if (diffuse == nullptr || emission == nullptr)
            {
                return "color で決めていない色の名前: " + (diffuse == nullptr ? diffuseName : emissionName);
            }
            prop.Diffuse = *diffuse;
            prop.Emission = *emission;
            prop.Finish = FindFinish(layout, diffuseName);
            prop.DiffuseName = diffuseName;
            prop.EmissionName = emissionName;
            prop.Collision = collision != 0;
            prop.Line = lineNumber;
            if (ParseError error = ParsePropOptions(line, prop); !error.empty())
            {
                return error;
            }
            for (const PropDescription& existing : layout.Props)
            {
                if (existing.Name == prop.Name)
                {
                    return "同じ名前が2回ある: " + prop.Name;
                }
            }
            layout.Props.push_back(prop);
            return {};
        }
    }

    PropLayout Load(const std::string& path)
    {
        PropLayout layout;
        std::ifstream file(path);
        if (!file)
        {
            layout.Error = "ファイルを開けない: " + path;
            return layout;
        }

        // 色の名前の表（none は光らないことを表す黒）
        layout.Colors.emplace_back("none", Color(0.0f, 0.0f, 0.0f, 1.0f));
        const auto fail = [&layout](int line, const std::string& message)
        {
            layout.Props.clear();
            layout.Error = message;
            layout.ErrorLine = line;
            return layout;
        };

        std::string text;
        int lineNumber = 0;
        while (std::getline(file, text))
        {
            ++lineNumber;
            layout.SourceLines.push_back(text);
            // # から行の終わりまでは読まない
            const size_t comment = text.find('#');
            if (comment != std::string::npos)
            {
                text.erase(comment);
            }
            std::istringstream line(text);
            std::string command;
            if (!(line >> command))
            {
                continue;
            }

            ParseError error;
            if (command == "color") error = ParseColorLine(line, layout);
            else if (command == "spot") error = ParseSpotLine(line, layout);
            else if (command == "place") error = ParsePlaceLine(line, layout, lineNumber);
            else if (command == "prop") error = ParsePropLine(line, layout, lineNumber);
            else error = "知らない行: " + command;
            if (!error.empty())
            {
                return fail(lineNumber, error);
            }
        }
        if (file.bad() || !file.eof())
        {
            return fail(lineNumber + 1, "ファイルを最後まで読めない: " + path);
        }
        return layout;
    }

    void Apply(Wall& wall, const PropDescription& description)
    {
        wall.SetPosition(description.Position.x, description.Position.y, description.Position.z);
        wall.SetScale(description.Scale.x, description.Scale.y, description.Scale.z);
        wall.SetAppearance(description.Diffuse, description.Emission, description.Shininess);
        wall.SetSurfaceFinish(description.Finish.Metallic, description.Finish.Roughness);
        wall.SetSurfaceKind(description.Finish.SurfaceKind);
        wall.SetCollisionEnabled(description.Collision);
        wall.SetCastsShadow(description.CastsShadow);
        wall.SetWeatheringSurface(description.Weathering);
        // 外壁の材質の印を付けている。どのシェーダーで描くかは次の SetVisualModel が決めるので、その前に付けている
        wall.SetFacadeSurface(description.Facade);
        wall.SetGlowLight(description.GlowRange, description.GlowStrength);
        // 見た目のモデルは、大きさと色を決めた後で作っている（箱の一番長い向きと、配置の色を使うため）
        wall.SetVisualModel(description.Model);
        wall.SetVisible(true);
    }

    const PropPlacement& GetPlacement(const PropLayout& layout, const std::string& name)
    {
        const auto found = std::find_if(layout.Placements.begin(), layout.Placements.end(),
            [&name](const PropPlacement& placement) { return placement.Name == name; });
        if (found == layout.Placements.end())
        {
            Utility::ReportFatalError("配置のファイルに place " + name + " がありません。");
        }
        return *found;
    }

    const std::vector<DirectX::SimpleMath::Vector3>& GetSpots(const PropLayout& layout, const std::string& group)
    {
        const auto found = std::find_if(layout.Spots.begin(), layout.Spots.end(),
            [&group](const auto& spots) { return spots.first == group; });
        if (found == layout.Spots.end() || found->second.empty())
        {
            Utility::ReportFatalError("配置のファイルに spot " + group + " がありません。");
        }
        return found->second;
    }

    int ReapplyPlacements(const PropLayout& layout, const PlacementBindings& bindings)
    {
        int applied = 0;
        for (const auto& [name, apply] : bindings)
        {
            const auto found = std::find_if(layout.Placements.begin(), layout.Placements.end(),
                [&name](const PropPlacement& placement) { return placement.Name == name; });
            if (found != layout.Placements.end())
            {
                apply(*found);
                ++applied;
            }
        }
        return applied;
    }

    bool FileChangeWatcher::HasChanged(const std::string& path, float deltaTime)
    {
        m_Timer -= deltaTime;
        if (m_Timer > 0.0f)
        {
            return false;
        }
        m_Timer = LayoutPollIntervalSeconds;
        std::error_code error;
        const auto lastWrite = std::filesystem::last_write_time(path, error);
        if (error)
        {
            return false;
        }
        const bool changed = m_HasLastWrite && lastWrite != m_LastWrite;
        m_LastWrite = lastWrite;
        m_HasLastWrite = true;
        return changed;
    }

    std::vector<DirectX::SimpleMath::Vector4> CollectRoomFootprints(const PropLayout& layout)
    {
        std::vector<DirectX::SimpleMath::Vector4> footprints;
        for (const PropDescription& description : layout.Props)
        {
            if (description.Room)
            {
                footprints.emplace_back(description.Position.x, description.Position.z,
                    description.Scale.x * 0.5f, description.Scale.z * 0.5f);
            }
        }
        return footprints;
    }

    SpawnedProps Spawn(SceneLayoutBuilder& builder, const PropLayout& layout)
    {
        SpawnedProps props;
        props.reserve(layout.Props.size());
        for (const PropDescription& description : layout.Props)
        {
            Wall* wall = builder.Create<Wall>(description.Name);
            Apply(*wall, description);
            props.emplace_back(description.Name, wall);
        }
        return props;
    }

    bool Reload(SceneLayoutBuilder& builder, const PropLayout& layout, SpawnedProps& props, std::string& error)
    {
        for (const PropDescription& description : layout.Props)
        {
            if (builder.HasNamedObject(description.Name) &&
                std::ranges::find(props, description.Name, &SpawnedProps::value_type::first) == props.end())
            {
                error = "配置のファイルの" + std::to_string(description.Line) + "行目で既存の名前と重複: " + description.Name;
                return false;
            }
        }

        // いったん全部を隠し、ファイルにある名前の物だけを置き直して表示している（ファイルから消えた物は隠れたまま）
        for (auto& [name, wall] : props)
        {
            wall->SetVisible(false);
        }
        for (const PropDescription& description : layout.Props)
        {
            const auto found = std::find_if(props.begin(), props.end(),
                [&description](const auto& prop) { return prop.first == description.Name; });
            if (found != props.end())
            {
                Apply(*found->second, description);
            }
            else
            {
                // 新しく足した名前は、ここで作っている
                Wall* wall = builder.Create<Wall>(description.Name);
                Apply(*wall, description);
                props.emplace_back(description.Name, wall);
            }
        }
        return true;
    }

    PropSurfaceFinish FindFinish(const PropLayout& layout, const std::string& name)
    {
        for (const auto& [colorName, finish] : layout.Finishes)
        {
            if (colorName == name)
            {
                return finish;
            }
        }
        return PropSurfaceFinish{};
    }

    const Color* FindColor(const PropLayout& layout, const std::string& name)
    {
        for (const auto& [colorName, color] : layout.Colors)
        {
            if (colorName == name)
            {
                return &color;
            }
        }
        return nullptr;
    }

    std::string FormatProp(const PropDescription& description)
    {
        // 名前の後ろをそろえ、位置・大きさ・見た目の間を広めに空けて、手で書いた行と見た目を合わせている
        std::string text = "prop " + description.Name;
        // 名前の列の幅（これより長い名前の後ろは空白1つ）
        constexpr size_t NameColumnWidth = 24;
        text.append(description.Name.size() < NameColumnWidth ? NameColumnWidth - description.Name.size() : 1, ' ');
        text += FormatNumber(description.Position.x) + " " + FormatNumber(description.Position.y) + " " +
            FormatNumber(description.Position.z) + "   ";
        text += FormatNumber(description.Scale.x) + " " + FormatNumber(description.Scale.y) + " " +
            FormatNumber(description.Scale.z) + "   ";
        text += description.DiffuseName + " " + description.EmissionName + " " +
            FormatNumber(description.Shininess) + " " + (description.Collision ? "1" : "0");
        if (!description.CastsShadow)
        {
            text += " noshadow";
        }
        if (description.Weathering)
        {
            text += " weathering";
        }
        if (description.Room)
        {
            text += " room";
        }
        if (description.Facade)
        {
            text += " facade";
        }
        if (description.GlowRange > 0.0f)
        {
            text += " glow " + FormatNumber(description.GlowRange) + " " + FormatNumber(description.GlowStrength);
        }
        if (!description.Model.empty())
        {
            text += " model " + description.Model;
        }
        return text;
    }

    bool Save(const std::string& path, const PropLayout& layout, std::string& error)
    {
        // 今のファイルを読み直し、書き換える前の値と行を知っている（読めないファイルには上書きしない）
        const PropLayout current = Load(path);
        if (!current.IsValid())
        {
            error = "保存する前のファイルの" + std::to_string(current.ErrorLine) + "行目が読めない " + current.Error;
            return false;
        }
        if (current.SourceLines != layout.SourceLines)
        {
            error = "編集中に配置のファイルが更新された。Reload file で読み直してください: " + path;
            return false;
        }
        const auto& lines = current.SourceLines;

        std::unordered_map<std::string, const PropDescription*> before;
        for (const PropDescription& prop : current.Props)
        {
            before[prop.Name] = &prop;
        }
        std::unordered_map<std::string, const PropDescription*> after;
        // 新しい小物は、元にした小物の行（Line）の後ろへ足す。行が分からなければファイルの最後へ足す
        std::vector<std::vector<std::string>> insertedAfterLine(lines.size() + 1);
        std::vector<std::string> appended;
        for (const PropDescription& prop : layout.Props)
        {
            after[prop.Name] = &prop;
            if (before.count(prop.Name) != 0)
            {
                continue;
            }
            if (prop.Line > 0 && static_cast<size_t>(prop.Line) <= lines.size())
            {
                insertedAfterLine[static_cast<size_t>(prop.Line)].push_back(FormatProp(prop));
            }
            else
            {
                appended.push_back(FormatProp(prop));
            }
        }

        std::ostringstream output;
        for (size_t index = 0; index < lines.size(); ++index)
        {
            const std::string& text = lines[index];
            const std::string name = PropNameOfLine(text);
            const auto edited = after.find(name);
            if (name.empty())
            {
                output << text << "\r\n";
            }
            else if (edited != after.end())
            {
                const auto original = before.find(name);
                if (original != before.end() && IsSameProp(*original->second, *edited->second))
                {
                    output << text << "\r\n";
                }
                else
                {
                    // 値が変わった行だけを書き直し、行の後ろのコメントは残している
                    output << FormatProp(*edited->second);
                    const size_t comment = text.find('#');
                    if (comment != std::string::npos)
                    {
                        output << "   " << text.substr(comment);
                    }
                    output << "\r\n";
                }
            }
            // （ファイルから消した小物の行は書かない）
            for (const std::string& added : insertedAfterLine[index + 1])
            {
                output << added << "\r\n";
            }
        }
        if (!appended.empty())
        {
            output << "\r\n# --- 配置エディタで足した小物\r\n";
            for (const std::string& added : appended)
            {
                output << added << "\r\n";
            }
        }

        using Utility::AtomicWriteResult;
        const auto result = Utility::WriteTextAtomically(path, output.str(), [&]
        {
            const PropLayout latest = Load(path);
            return latest.IsValid() && latest.SourceLines == current.SourceLines;
        });
        switch (result)
        {
        case AtomicWriteResult::Success:
            return true;
        case AtomicWriteResult::TemporaryFileFailed:
            error = "保存用の一時ファイルを作れない: " + path;
            break;
        case AtomicWriteResult::WriteFailed:
            error = "配置を最後まで書き込めない: " + path;
            break;
        case AtomicWriteResult::DestinationChanged:
            error = "保存中に配置のファイルが更新された: " + path;
            break;
        case AtomicWriteResult::ReplaceFailed:
            error = "配置のファイルを置き換えられない: " + path;
            break;
        }
        return false;
    }
}
