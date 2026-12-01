// ============================================================================
// ファイルの役割: 1面の施設（壁・照明・ヒューズ・端末・扉・演出用の人影）を作って配置している。
// 主な技術: 配置のデータを進行から分ける設計、作るときにポインタを受け取る仕組み、名前の一覧の一元管理
// ============================================================================

#include "Stage1LayoutBuilder.h"
#include "Stage1CeilingGeometry.h"

#include "SceneLayoutBuilder.h"

#include "BatteryItem.h"
#include "CaptureMode.h"
#include "CeilingLight.h"
#include "LayoutExtras.h"
#include "Door.h"
#include "DrainValve.h"
#include "ExitTrigger.h"
#include "FlashlightWriting.h"
#include "FuseBox.h"
#include "Game.h"
#include "Ground.h"
#include "Item.h"
#include "KeyItem.h"
#include "PipeProp.h"
#include "PropLayoutFile.h"
#include "Player.h"
#include "ScareTrigger.h"
#include "ScreenDustOverlay.h"
#include "ShadowMan.h"
#include "StoryText.h"
#include "VoiceRecorder.h"
#include "Wall.h"
#include "Utility.h"

#include <SimpleMath.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>
#include <functional>
#include <random>
#include <string>
#include <utility>

using namespace DirectX::SimpleMath;

namespace
{
    using Stage1Layout::CeilingLightSpec;

    // --- 1面の配置の値
    // 開始地点の奥のドアと最後のドアの中心の高さ・高さ・厚み（どちらも同じ形）
    constexpr float StageDoorCenterY = -74.0f;
    constexpr float StageDoorHeight = 50.0f;
    constexpr float StageDoorThickness = 4.0f;
    // 部屋の壁の中心の高さと高さ（床 y=-99 から天井の下 y=-37 まで。stage1_props.txt の壁と同じ）
    constexpr float StageRoomWallCenterY = Stage1CeilingGeometry::WallCenterY;
    constexpr float StageRoomWallHeight = Stage1CeilingGeometry::WallHeight;
    // 扉の上をふさぐ壁（扉の上の端から天井まで。天井を上げたので、高さ50の扉の上が空いている）：厚み（壁と同じ）、扉の幅から左右へはみ出す長さ
    constexpr float DoorLintelThickness = 4.0f;
    constexpr float DoorLintelOverlap = 2.0f;
    // 扉が z の向きに並んでいる（90度回っている）とみなす、回した角度の sin の大きさ
    constexpr float DoorAlongZThreshold = 0.5f;
    // ドアの上の赤い表示：位置と大きさは配置ファイルの place Stage1ExitSign から読む。
    // glow が書いてないときの、周りを照らす範囲と強さ、色、光沢
    constexpr float DoorSignGlowRange = 60.0f;
    constexpr float DoorSignGlowStrength = 2.2f;
    const Color DoorSignDiffuse(0.24f, 0.025f, 0.018f, 1.0f);
    const Color DoorSignEmission(0.30f, 0.005f, 0.002f, 1.0f);
    constexpr float DoorSignShininess = 30.0f;
    // 開始地点の奥のドアの裏側の通路：長さ（移った直後に振り返っても、暗い廊下が続いて見える長さ）、壁の厚み、ドアの横からのゆとり
    constexpr float StartPassageLength = 100.0f;
    constexpr float StartPassageWallThickness = 4.0f;
    constexpr float StartPassageSideMargin = 2.0f;
    // 西棟の排水バルブの上の警告灯：赤い光、地の色はその割合、光沢、光の届く距離と強さ
    const Color ValveLampRed(0.90f, 0.08f, 0.05f, 1.0f);
    constexpr float ValveLampDiffuseRatio = 0.6f;
    constexpr float ValveLampShininess = 24.0f;
    constexpr float ValveLampGlowRange = 45.0f;
    constexpr float ValveLampGlowIntensity = 1.8f;
    // 光らない物の発光色
    const Color NoEmission(0.0f, 0.0f, 0.0f, 1.0f);
    // 扉の状態を示すランプ（停電中は赤）
    const Color DoorIndicatorDiffuse(0.26f, 0.025f, 0.018f, 1.0f);
    const Color DoorIndicatorEmission(0.30f, 0.005f, 0.002f, 1.0f);
    constexpr float DoorIndicatorShininess = 28.0f;
    // ループ廊下の周回の赤い目印
    const Color LoopMarkerDiffuse(0.22f, 0.012f, 0.008f, 1.0f);
    constexpr float LoopMarkerShininess = 20.0f;
    // 監視カメラの端末の上の、緑に光る目印
    const Color EvidenceMarkerDiffuse(0.025f, 0.11f, 0.09f, 1.0f);
    const Color EvidenceMarkerEmission(0.02f, 0.24f, 0.16f, 1.0f);
    constexpr float EvidenceMarkerShininess = 36.0f;
    // 曲がり角の暗がりを補う通常の器具の大きさ
    const Vector3 CornerFixtureScale = CeilingLight::StandardSize;

    // 施設の8灯（StageObjects::CeilingLightAt の番号の順）
    constexpr CeilingLightSpec MainCeilingLights[] =
    {
        { "CeilingLight1", true, 0.0f },
        { "CeilingLight2", false, 0.8f },
        { "CeilingLight3", true, 1.7f },
        { "CeilingLight4", true, 2.4f },
        { "CeilingLight5", false, 3.1f },
        { "CeilingLight6", true, 3.8f },
        { "CeilingLight7", false, 4.5f },
        { "CeilingLight8", true, 6.2f },
    };
    // 南西の広間（停電中は1つだけ赤い非常灯がともり、電力が戻ると両方が点く）
    constexpr CeilingLightSpec SouthWestHallLights[] =
    {
        { "Stage1SouthWestHallLight1", false, 5.0f },
        { "Stage1SouthWestHallLight2", true, 5.7f },
    };
    // 西棟（停電中は入口側の1つだけが赤い非常灯。奥とポンプ室は懐中電灯とバルブのランプが頼り）
    constexpr CeilingLightSpec WestWingLights[] =
    {
        { "Stage1WestWingLight1", true, 2.9f },
        { "Stage1WestWingLight2", false, 3.4f },
        { "Stage1WestWingLight3", false, 4.1f },
    };
    static_assert(std::size(WestWingLights) == Stage1Layout::WestWingLightCount);
    // CornerFixtures の並びに対応する。施設の8灯とは別の、部屋の入口に足した器具。
    constexpr std::size_t MainPowerCornerFixture = 3;
    // 曲がり角の器具（進む先の照明の誘導で使う）
    constexpr CeilingLightSpec CornerFixtures[] =
    {
        { "Stage1LeftEntranceLight", false, 7.3f },
        { "Stage1RightEntranceLight", false, 8.6f },
        { "Stage1WestEntranceLight", false, 9.7f },
        { "Stage1MainPowerLight", false, 10.9f },
    };
}

namespace Stage1Layout
{
    Stage1Builder::Stage1Builder(Core::Game& game, StageObjects& objects, const PropLayout& layout)
        : m_Builder(game, objects.objectNames), m_Objects(objects), m_Layout(layout),
        m_FuseRandom(Tools::CaptureMode::MakeRandomSeed(Tools::CaptureMode::RandomSeed::Stage1FusePlacement))
    {
    }

    // プレイヤー（開始地点は南の区画の中央）と、床・西棟の浸水・天井の雨漏り
    void Stage1Builder::BuildPlayerAndGround()
    {
        m_Objects.player = m_Builder.Create<Player>("Player");
        PropLayoutFile::ApplyPlacement(*m_Objects.player, At("Player"));

        // 床（建物全体を覆う1000x1000の濡れた床）
        Ground* ground = m_Builder.Create<Ground>("Ground");
        Place(*ground, "Ground");
        // 西棟は床一面が水に浸かっている（水たまりと同じ反射・波紋を、範囲全体に出している）。
        ground->SetFloodRegion(
            Vector2(Stage1WestWing::MinX, Stage1WestWing::MinZ),
            Vector2(Stage1WestWing::MaxX, Stage1WestWing::MaxZ));
        m_Objects.ground = ground;
        // 西棟の周りの天井の雨漏り（水滴が落ち続け、真下の水たまりが約2分かけて広がる）。
        // 位置と、広がりきったときの水たまりの大きさ（size の幅 = 直径）は配置ファイルの place Stage1Leak1〜3 に書いている。
        // 広がりきるまでの秒数は、雨漏りごとにずらしてここで決めている（同時に広がりきらないように）
        constexpr std::pair<const char*, float> leaks[] =
        {
            { "Stage1Leak1", 120.0f },
            { "Stage1Leak2", 140.0f },
            { "Stage1Leak3", 160.0f },
        };
        for (const auto& [leakName, growSeconds] : leaks)
        {
            const PropPlacement& leak = At(leakName);
            ground->AddLeak(Vector2(leak.Position.x, leak.Position.z), leak.Size.x * 0.5f, growSeconds);
        }
    }

    // 建物の壁と柱・天井の板・配管・幅木・棚・机・崩れた資材・木箱・色の付いた警告灯・暖かい電球など、進行のコードが使わない物（prop 行）
    void Stage1Builder::BuildLayoutProps()
    {
        m_Objects.layoutProps = PropLayoutFile::Spawn(m_Builder, m_Layout);
        // 部屋の角の暗がりの計算用に、room を付けた建物の壁を上から見た長方形を記録している
        m_Objects.wallFootprints = PropLayoutFile::CollectRoomFootprints(m_Layout);
    }

    // 西棟の排水バルブ（南・西・東の壁に1つずつ）。上のランプは、回す前は赤く、回したら緑に光る（色はStage1WestWingが変える）。
    // バルブの配管は床から天井まで壁を伝い、ランプは配管の横に付けている。
    // バルブの位置と向き、ランプの位置と大きさは、配置のファイルの place 行から読んでいる。
    void Stage1Builder::BuildWestWingValves()
    {
        const auto createDrainValve = [this](const char* valveName, const char* lampName)
        {
            DrainValve* valve = m_Builder.Create<DrainValve>(valveName);
            Place(*valve, valveName);
            Wall* lamp = m_Builder.Create<Wall>(lampName);
            Place(*lamp, lampName);
            lamp->SetAppearance(Color(ValveLampRed.R() * ValveLampDiffuseRatio, ValveLampRed.G() * ValveLampDiffuseRatio,
                ValveLampRed.B() * ValveLampDiffuseRatio, 1.0f), ValveLampRed, ValveLampShininess);
            lamp->SetCollisionEnabled(false);
            lamp->SetCastsShadow(false);
            lamp->SetGlowLight(ValveLampGlowRange, ValveLampGlowIntensity);
            // 見た目は、光るレンズを金属の枠と格子で囲んだ警告灯（Mayaで作ったモデル。色が変わるとレンズの色も変わる）
            lamp->SetVisualModel("warning_lamp");
            return std::pair<DrainValve*, Wall*>(valve, lamp);
        };
        const auto southValve = createDrainValve("Stage1WestWingValveSouth", "PropWestWingValveLampSouth");
        const auto westValve = createDrainValve("Stage1WestWingValveWest", "PropWestWingValveLampWest");
        const auto eastValve = createDrainValve("Stage1WestWingValveEast", "PropWestWingValveLampEast");
        m_Objects.westWing.valves = { southValve.first, westValve.first, eastValve.first };
        m_Objects.westWing.valveLamps = { southValve.second, westValve.second, eastValve.second };
    }

    // 光の安全地帯（暖かい電球の下）の範囲。電球そのものは小物のファイルに置いている（PropSafeLight...）。
    // 下にいると落ち着き、ライトを消して休むと電池が戻る（Stage1SafeLights）。
    // 範囲の中心と大きさ（size の幅 = 直径）は配置ファイルの place SafeZone_... に書いている。
    // 1つ目：中央ホールの西、配電盤と西棟の扉の間の裸電球（何度も通る場所の休み所）
    // 2つ目：南西の広間の机の上の電気スタンド（寄り道の先の休み所）
    void Stage1Builder::BuildSafeZones()
    {
        for (const char* zoneName : { "SafeZone_CentralHall", "SafeZone_SouthWestHall" })
        {
            const PropPlacement& zone = At(zoneName);
            m_Objects.safeZones.push_back({ zone.Position, zone.Size.x * 0.5f });
        }
    }

    // 扉の状態を示すランプ（停電中は赤。色は進行のコードが変えるので、小物のファイルではなくここで作っている）と、
    // ループ廊下で、周回によって現れる赤い目印（最初は隠している）
    void Stage1Builder::BuildDoorIndicatorAndLoopMarkers()
    {
        Wall* doorIndicator = CreatePlacedStageProp("PropDoorIndicator", DoorIndicatorDiffuse,
            DoorIndicatorEmission, DoorIndicatorShininess, false);
        // 見た目は、光る表示面を金属の枠で囲んだ表示灯（Mayaで作ったモデル。光るのは表示面だけ）
        doorIndicator->SetVisualModel("door_indicator");
        m_Objects.doorIndicator = doorIndicator;

        const auto createLoopMarker = [this](const char* name)
        {
            Wall* marker = CreatePlacedStageProp(name, LoopMarkerDiffuse, NoEmission, LoopMarkerShininess, false);
            marker->SetCastsShadow(false);
            marker->SetVisible(false);
            return marker;
        };
        m_Objects.loopMarkers = {
            createLoopMarker("PropLoopMarker1"),
            createLoopMarker("PropLoopMarker2"),
            createLoopMarker("PropLoopMarker3") };
    }

    // 施設の天井照明。照明の見た目で、施設に電気が来ているかを直接伝えている（非常灯は停電中も赤く光る）。
    void Stage1Builder::BuildMainCeilingLights()
    {
        static_assert(std::size(MainCeilingLights) == StageObjects::CeilingLightCount, "1面の天井照明の数をそろえる");
        for (std::size_t index = 0; index < std::size(MainCeilingLights); ++index)
        {
            m_Objects.ceilingLights[index] = CreateCeilingLight(MainCeilingLights[index]);
        }
    }

    // ヒューズ。どの部屋にあるかは固定し（目的表示と演出の流れを保つため）、部屋の中のどこに落ちているかを、プレイごとに候補からランダムに選んでいる。
    // 覚えた場所へ走るのではなく、毎回ライトで部屋を探させるためである。
    // 候補の場所は、配置のファイルの spot 行（1本目 Stage1FirstFuse：開始地点の区画の配管の陰・左奥・右奥、
    // 2本目 Stage1SecondFuse：左の倉庫。倉庫の演出（StageScene::UpdateStorageScare）が始まる x<-110, z<-108 の範囲の中だけ、
    // 3本目 Stage1ThirdFuse：西棟の一番奥のポンプ室。西棟の鍵を拾って扉を開け、排水バルブで水を抜くまで現れない）。
    // あわせて、西棟の鍵と扉も作っている
    void Stage1Builder::BuildFusesAndWestWingDoor()
    {
        Item* item1 = m_Builder.Create<Item>("Item1");
        PlaceAtRandomSpot(*item1, "Stage1FirstFuse");

        // 2本目と3本目は、進行に合わせて出すので最初は隠している
        Item* item2 = m_Builder.Create<Item>("Item2");
        PlaceAtRandomSpot(*item2, "Stage1SecondFuse");
        item2->SetActive(false);

        Item* item3 = m_Builder.Create<Item>("Item3");
        PlaceAtRandomSpot(*item3, "Stage1ThirdFuse");
        item3->SetActive(false);

        // 3本目のもう1つの手に入れ方：暗証番号の扉の先の部屋の奥（place Stage1KeypadRoomFuse）。3本目を探す段階まで隠している
        Item* keypadRoomFuse = m_Builder.Create<Item>("Item3Keypad");
        Place(*keypadRoomFuse, "Stage1KeypadRoomFuse");
        keypadRoomFuse->SetActive(false);
        m_Objects.keypadRoomFuse = keypadRoomFuse;

        // 西棟の鍵。右の倉庫（前は3本目のヒューズがあった部屋）のどこかに、2周目のループの後に現れる（spot Stage1WestWingKey）。
        KeyItem* westWingKey = m_Builder.Create<KeyItem>("Stage1WestWingKey");
        PlaceAtRandomSpot(*westWingKey, "Stage1WestWingKey");
        westWingKey->SetActive(false);

        // 西棟の扉（西側の外壁の z=-35〜-5）。鍵を拾うまで開かない。
        Door* westWingDoor = m_Builder.Create<Door>("Stage1WestWingDoor");
        Place(*westWingDoor, "Stage1WestWingDoor");
        westWingDoor->SetLocked(true);
        CreateDoorLintel(*westWingDoor, "Stage1WestWingDoorLintel");

        m_Objects.westWing.door = westWingDoor;
        m_Objects.westWing.key = westWingKey;
        m_Objects.westWing.fuse = item3;
        m_Objects.westWing.ground = m_Objects.ground;
        m_Objects.firstFuse = item1;
        m_Objects.secondFuse = item2;
        m_Objects.thirdFuse = item3;
    }

    // 寄り道のごほうびの電池（西棟の広間・崩れた資材置き場・南西の広間の奥の棚の一角の木箱の陰）と、
    // ボイスレコーダー（研究員たちの録音）。中央ホールの木箱の上・南西の広間の机・西棟の机・書類保管室の奥の机。
    // 4つ目（調査員の録音）は、1面の途中で届く無線が「予備のヒューズを置いてきた」と嘘をつく机に置いている（Stage1Transmissions）
    void Stage1Builder::BuildBatteriesAndRecorders()
    {
        for (const char* batteryName : { "Stage1WestWingBattery", "Stage1DebrisRoomBattery", "Stage1SouthWestHallBattery" })
        {
            BatteryItem* battery = m_Builder.Create<BatteryItem>(batteryName);
            Place(*battery, batteryName);
        }

        constexpr const char* recorderNames[] =
        {
            "Stage1RecorderHall", "Stage1RecorderSouthWestHall", "Stage1RecorderWestWing", "Stage1RecorderArchive"
        };
        static_assert(std::size(recorderNames) == StoryText::RecordingCount,
            "レコーダーの配置名と録音を同じ件数にする");
        for (int i = 0; i < StoryText::RecordingCount; ++i)
        {
            VoiceRecorder* recorder = m_Builder.Create<VoiceRecorder>(recorderNames[i]);
            recorder->SetRecordingIndex(i);
            Place(*recorder, recorderNames[i]);
            m_Objects.recorders[static_cast<std::size_t>(i)] = recorder;
        }
    }

    // 南西の広間と西棟の天井の照明
    void Stage1Builder::BuildSideRoomLights()
    {
        for (const CeilingLightSpec& spec : SouthWestHallLights)
        {
            CreateCeilingLight(spec);
        }
        for (std::size_t index = 0; index < WestWingLightCount; ++index)
        {
            m_WestWingLights[index] = CreateCeilingLight(WestWingLights[index]);
        }
    }

    // 中央の扉（ループ廊下へ続く）・主電源の配電盤・出口の送電盤・非常用充電器・監視カメラの端末と、その上の緑の目印。
    // 任意で探索するごほうびは、最短の道筋から外して置いている（素早く脱出するか、全部探索するかを選ばせるため）
    void Stage1Builder::BuildPowerControls()
    {
        Door* door = m_Builder.Create<Door>("Door");
        Place(*door, "Door");
        CreateDoorLintel(*door, "DoorLintel");
        m_Objects.loopDoor = door;
        FuseBox* fuseBox = m_Builder.Create<FuseBox>("FuseBox");
        Place(*fuseBox, "FuseBox");

        // 出口の送電盤（主電源が戻った後に操作する）
        FuseBox* exitPowerPanel = m_Builder.Create<FuseBox>("ExitPowerPanel");
        exitPowerPanel->SetExitControl(true);
        Place(*exitPowerPanel, "ExitPowerPanel");
        m_Objects.exitPowerPanel = exitPowerPanel;

        // 非常用充電器（懐中電灯の電池を回復できる）
        FuseBox* emergencyCharger = m_Builder.Create<FuseBox>("Stage1EmergencyCharger");
        emergencyCharger->SetManualControl("非常用充電器を使う");
        emergencyCharger->SetManualInteractionAllowed(true);
        Place(*emergencyCharger, "Stage1EmergencyCharger");
        m_Objects.emergencyCharger = emergencyCharger;

        FuseBox* evidenceTerminal = m_Builder.Create<FuseBox>("Stage1EvidenceTerminal");
        evidenceTerminal->SetManualControl("監視カメラを確認する");
        evidenceTerminal->SetManualInteractionAllowed(true);
        Place(*evidenceTerminal, "Stage1EvidenceTerminal");
        m_Objects.evidenceTerminal = evidenceTerminal;
        Wall* evidenceMarker = CreatePlacedStageProp(
            "Stage1EvidenceMarker", EvidenceMarkerDiffuse, EvidenceMarkerEmission, EvidenceMarkerShininess, false);
        evidenceMarker->SetCastsShadow(false);
        m_Objects.evidenceMarker = evidenceMarker;
    }

    // 1面の最後のドア・開かずの扉・最後のドアの上の表示・開始地点の奥のドアとその裏の通路・通路側の表示
    void Stage1Builder::BuildEndAndStartDoors()
    {
        // 1面の最後のドア。ループ廊下の突き当たりをふさいでいる（蝶番は北側で、廊下側へ開く）。
        // 電力が戻る前は開けて通ると次の周回へ、出口の送電が終わった後は開けて通ると2面へ進む（StageSceneが判定）。
        // 見える扉を調べて通ったときだけ進むので、廊下を歩きながら操作キーを押しただけで反応することはない。
        Door* stageExitDoor = m_Builder.Create<Door>("Stage1ExitDoor");
        stageExitDoor->SetPosition(Stage1EndDoorX, StageDoorCenterY, Stage1EndDoorZ);
        stageExitDoor->SetRotation(Vector3(0.0f, DirectX::XM_PIDIV2, 0.0f));
        stageExitDoor->SetScale(Vector3(Stage1EndDoorHalfWidth * 2.0f, StageDoorHeight, StageDoorThickness));
        CreateDoorLintel(*stageExitDoor, "Stage1ExitDoorLintel");
        m_Objects.exitDoor = stageExitDoor;

        // 監視カメラの異常用に、壁際へ開かずの扉を置いている。開いても先は壁。
        for (int index = 0; index < StageSealedDoorCount; ++index)
        {
            const StageSealedDoor& sealed = StageSealedDoors[index];
            Door* sealedDoor = m_Builder.Create<Door>(sealed.Name);
            sealedDoor->SetPosition(
                sealed.Position[0], sealed.Position[1], sealed.Position[2]);
            sealedDoor->ResetClosed(0);
            sealedDoor->SetLocked(true);
            m_Objects.sealedDoors[static_cast<std::size_t>(index)] = sealedDoor;
        }

        // 最後のドアの上の赤い非常口の表示（廊下側の面）。位置・大きさ・照らす範囲と強さは、下で配置ファイルから読む
        Wall* stageExitSign = CreateStageProp(
            "PropStage1ExitSign", Vector3::Zero, Vector3::One,
            DoorSignDiffuse, DoorSignEmission, DoorSignShininess, false);
        stageExitSign->SetCastsShadow(false);
        m_Objects.exitSign = stageExitSign;

        // 開始地点の奥の壁のドア（最後のドアと同じ形・同じ大きさ）。普段は鍵がかかっていて、開始地点の側からは開かない。
        // 最後のドアを90度回した向きに置き、蝶番も同じ側（通る向きの左）にしている。
        Door* startDoor = m_Builder.Create<Door>("Stage1StartDoor");
        startDoor->SetPosition(Stage1StartDoorX, StageDoorCenterY, Stage1StartDoorZ);
        startDoor->SetScale(Vector3(Stage1EndDoorHalfWidth * 2.0f, StageDoorHeight, StageDoorThickness));
        startDoor->SetLocked(true);
        CreateDoorLintel(*startDoor, "Stage1StartDoorLintel");
        m_Objects.startDoor = startDoor;

        // ドアの裏側の通路（建物の外へ張り出した、最後の廊下の突き当たりと同じ幅・高さの行き止まり）。
        const float passageCenterZ = Stage1StartDoorZ - StartPassageLength * 0.5f;
        const float passageWallX = Stage1EndDoorHalfWidth + StartPassageSideMargin;
        Wall* passageWest = m_Builder.Create<Wall>("Stage1StartPassageWest");
        passageWest->SetPosition(Stage1StartDoorX - passageWallX, StageRoomWallCenterY, passageCenterZ);
        passageWest->SetScale(StartPassageWallThickness, StageRoomWallHeight, StartPassageLength);
        Wall* passageEast = m_Builder.Create<Wall>("Stage1StartPassageEast");
        passageEast->SetPosition(Stage1StartDoorX + passageWallX, StageRoomWallCenterY, passageCenterZ);
        passageEast->SetScale(StartPassageWallThickness, StageRoomWallHeight, StartPassageLength);
        Wall* passageEnd = m_Builder.Create<Wall>("Stage1StartPassageEnd");
        passageEnd->SetPosition(Stage1StartDoorX, StageRoomWallCenterY,
            Stage1StartDoorZ - StartPassageLength - StartPassageWallThickness * 0.5f);
        passageEnd->SetScale(passageWallX * 2.0f + StartPassageWallThickness, StageRoomWallHeight, StartPassageWallThickness);
        for (Wall* passageWall : { passageWest, passageEast, passageEnd })
        {
            passageWall->SetWeatheringSurface(true);
        }

        // 最後のドアの上の表示と同じ物を、通路側の同じ位置に置いている（移った瞬間に景色が変わらないように）。
        // 最後のドアから見た位置を、周回で移るときと同じに水平に90度回して（(x, z) → (-z, x)）、奥のドアから同じだけ離している
        Wall* startDoorSign = CreateStageProp(
            "PropStage1StartDoorSign", Vector3::Zero, Vector3::One,
            DoorSignDiffuse, DoorSignEmission, DoorSignShininess, false);
        startDoorSign->SetCastsShadow(false);
        m_Objects.startDoorSign = startDoorSign;
        const auto placeDoorSigns = [stageExitSign, startDoorSign](const PropPlacement& placement)
        {
            const Vector3& position = placement.Position;
            const Vector3& size = placement.Size;
            stageExitSign->SetPosition(position.x, position.y, position.z);
            stageExitSign->SetScale(size.x, size.y, size.z);
            const float fromDoorX = position.x - Stage1EndDoorX;
            const float fromDoorZ = position.z - Stage1EndDoorZ;
            startDoorSign->SetPosition(Stage1StartDoorX - fromDoorZ, position.y, Stage1StartDoorZ + fromDoorX);
            startDoorSign->SetScale(size.z, size.y, size.x);
            const float glowRange = placement.HasGlow ? placement.GlowRange : DoorSignGlowRange;
            const float glowStrength = placement.HasGlow ? placement.GlowStrength : DoorSignGlowStrength;
            for (Wall* sign : { stageExitSign, startDoorSign })
            {
                sign->SetGlowLight(glowRange, glowStrength);
                sign->SetVisualModel(sign->GetVisualModel());
            }
        };
        placeDoorSigns(At("Stage1ExitSign"));
        Bind("Stage1ExitSign", placeDoorSigns);
    }

    // 曲がり角の器具と、配置ファイルの ExtraLight_・ExtraBattery_ で始まる照明と電池、進み具合ごとの進む先の照明の並び
    void Stage1Builder::BuildRouteLights()
    {
        // 曲がり角の暗がりを補う通常の器具。進む先の照明の誘導（下の routeLights）で使うので、名前の決まった place にしている。
        // 位置・向き・大きさは配置ファイルの place から読んでいる（Unity のマップエディターで動かせる）
        std::array<CeilingLight*, std::size(CornerFixtures)> corners{};
        for (std::size_t index = 0; index < corners.size(); ++index)
        {
            CeilingLight* light = m_Builder.Create<CeilingLight>(CornerFixtures[index].Name);
            light->SetScale(CornerFixtureScale.x, CornerFixtureScale.y, CornerFixtureScale.z);
            Place(*light, CornerFixtures[index].Name);
            light->SetEmergencyLight(CornerFixtures[index].Emergency, CornerFixtures[index].FlickerOffset);
            corners[index] = light;
        }
        CeilingLight* leftEntranceLight = corners[0];
        CeilingLight* rightEntranceLight = corners[1];
        CeilingLight* westEntranceLight = corners[2];
        CeilingLight* mainPowerLight = corners[MainPowerCornerFixture];

        // 通路と部屋の天井に、照明を一通り並べている。懐中電灯を消すとほとんど何も見えないため、
        // 足した照明はすべて非常回路につなぎ、停電中も赤い非常灯の光だまりが点々と続くようにしている（電力が戻ると普通の照明になる）。
        // 照明の間には暗がりが残る間隔にしている（P.T. やサイレントヒルのように、光だまりと闇が交互に続く）。
        // 名前で探さない物なので、Unity のマップエディターでコピーして足したり、消したりできる
        LayoutExtras::Spawn(m_Builder, m_Layout, m_Objects.placementBindings);

        // 進み具合ごとに、進む先の照明を手前から奥の順に並べている。色や明るさは変えず、そのうち1灯だけをちかちかさせる。
        const auto light = [this](int number) { return m_Objects.CeilingLightAt(number); };
        const auto route = [this](Stage1RouteLight which) -> std::vector<CeilingLight*>&
        {
            return m_Objects.routeLights[static_cast<std::size_t>(which)];
        };
        CeilingLight* westWingLight1 = m_WestWingLights[0];
        CeilingLight* westWingLight2 = m_WestWingLights[1];
        CeilingLight* westWingLight3 = m_WestWingLights[2];
        route(Stage1RouteLight::StartSearch) = { light(Stage1LightNumber::StartRoom) };
        route(Stage1RouteLight::HallEntrance) = { light(Stage1LightNumber::MiddleCorridor) };
        route(Stage1RouteLight::CorridorDoor) = { light(Stage1LightNumber::MiddleCorridor), light(Stage1LightNumber::CentralHall), light(Stage1LightNumber::NorthCorner), light(Stage1LightNumber::LoopExitCorridor) };
        route(Stage1RouteLight::LeftStorage) = { leftEntranceLight, light(Stage1LightNumber::LeftStorage) };
        route(Stage1RouteLight::RightStorage) = { rightEntranceLight, light(Stage1LightNumber::RightStorage) };
        route(Stage1RouteLight::WestWing) = { westEntranceLight, westWingLight1 };
        route(Stage1RouteLight::PumpRoom) = { westWingLight2, westWingLight3 };
        route(Stage1RouteLight::MainPower) = { westWingLight2, westWingLight1, mainPowerLight };
        route(Stage1RouteLight::ExitPower) = { light(Stage1LightNumber::MiddleCorridor), light(Stage1LightNumber::CentralHall), light(Stage1LightNumber::NorthCorner), light(Stage1LightNumber::LoopExitCorridor) };
        route(Stage1RouteLight::ExitDoor) = { light(Stage1LightNumber::LoopExitCorridor) };
        // 暗証番号の扉（x=45・z=110）は、中央の廊下の CeilingLight5 のすぐ東
        route(Stage1RouteLight::KeypadRoom) = { light(Stage1LightNumber::MiddleCorridor), light(Stage1LightNumber::CentralHall) };
    }

    // 置き場所から別の形で置く物（壁の文字・ロッカー・裸電球など）の置き直し方を覚えている
    void Stage1Builder::Bind(const char* name, std::function<void(const PropPlacement&)> apply)
    {
        m_Objects.placementBindings.emplace_back(name, std::move(apply));
    }

    // 扉の上の端から天井までをふさぐ壁を作っている（扉の向きに合わせて、幅を x か z に向ける）
    void Stage1Builder::CreateDoorLintel(const Door& door, const char* name)
    {
        const Vector3 position = door.GetPosition();
        const Vector3 scale = door.GetScale();
        const float doorTop = position.y + scale.y * 0.5f;
        const float wallTop = Stage1CeilingGeometry::WallTopY;
        const float height = wallTop - doorTop;
        if (height <= 0.0f)
        {
            return;
        }
        const float width = scale.x + DoorLintelOverlap * 2.0f;
        const bool alongZ = std::fabs(std::sin(door.GetRotation().y)) > DoorAlongZThreshold;
        Wall* lintel = m_Builder.Create<Wall>(name);
        lintel->SetPosition(position.x, doorTop + height * 0.5f, position.z);
        lintel->SetScale(alongZ ? DoorLintelThickness : width, height, alongZ ? width : DoorLintelThickness);
        lintel->SetWeatheringSurface(true);
        // 壁の当たり判定は上から見た四角だけで高さを見ないので、頭より上の壁でも通り道をふさいでしまう。当たり判定は切っている
        lintel->SetCollisionEnabled(false);
    }

    // Wallを、色と当たり判定の有無を指定した小物として作る（進行のコードが色や表示を変える物だけに使っている。
    // それ以外の小物は、小物のファイルから読んでいる）
    Wall* Stage1Builder::CreateStageProp(const char* name, const Vector3& position, const Vector3& scale,
        const Color& diffuse, const Color& emission, float shininess, bool collisionEnabled)
    {
        Wall* prop = m_Builder.Create<Wall>(name);
        prop->SetPosition(position.x, position.y, position.z);
        prop->SetScale(scale.x, scale.y, scale.z);
        prop->SetAppearance(diffuse, emission, shininess);
        prop->SetCollisionEnabled(collisionEnabled);
        return prop;
    }

    // 置き場所（位置と大きさ）を配置のファイルの place 行から読んで、小物を作る
    Wall* Stage1Builder::CreatePlacedStageProp(const char* name, const Color& diffuse, const Color& emission,
        float shininess, bool collisionEnabled)
    {
        const PropPlacement& placement = At(name);
        Wall* wall = CreateStageProp(name, placement.Position, placement.Size, diffuse, emission, shininess, collisionEnabled);
        Bind(name, [wall](const PropPlacement& moved)
        {
            wall->SetPosition(moved.Position.x, moved.Position.y, moved.Position.z);
            wall->SetScale(moved.Size.x, moved.Size.y, moved.Size.z);
            wall->SetVisualModel(wall->GetVisualModel());
        });
        return wall;
    }

    // 天井の照明を作り、置き場所に置いて、非常灯にするかと点滅の周期のずらしを決めている
    CeilingLight* Stage1Builder::CreateCeilingLight(const CeilingLightSpec& spec)
    {
        CeilingLight* light = m_Builder.Create<CeilingLight>(spec.Name);
        Place(*light, spec.Name);
        light->SetEmergencyLight(spec.Emergency, spec.FlickerOffset);
        return light;
    }

    // 1面の施設をすべて作り、進行で使うObjectのポインタを入れて返している。座標の単位は全ステージ共通（床の高さはy=-100）。
    // 作る順番は前と同じにしている（描く順番と、置き直しの登録の順番が変わらないように）
    StageObjects Build(Core::Game& game)
    {
        StageObjects objects;

        // 建物の壁と柱・小物（prop 行）と、扉・照明・電池・端末などの置き場所（place 行）は、
        // テキストファイル（assets/layout/stage1_props.txt）から読んでいる（PropLayoutFile）。
        // ビルドし直さずに配置を直せ、Debug版ではゲームを動かしたまま F5 で小物を読み直せる（StageScene）。
        const PropLayout propLayout = PropLayoutFile::Load(PropLayoutPath);
        if (!propLayout.IsValid())
        {
            Utility::ReportFatalError("1面の配置を読めませんでした（" + std::to_string(propLayout.ErrorLine) +
                "行目）: " + propLayout.Error);
        }

        Stage1Builder builder(game, objects, propLayout);
        builder.BuildPlayerAndGround();
        builder.BuildLayoutProps();
        builder.BuildWestWingValves();
        builder.BuildSafeZones();
        builder.BuildDoorIndicatorAndLoopMarkers();
        builder.BuildMainCeilingLights();
        builder.BuildFusesAndWestWingDoor();
        builder.BuildBatteriesAndRecorders();
        builder.BuildSideRoomLights();
        builder.BuildPowerControls();
        builder.BuildEndAndStartDoors();
        builder.BuildWallWritings();
        builder.BuildKeypadRoom();
        builder.BuildEventsAndShadows();
        builder.BuildRouteLights();
        return objects;
    }
}
