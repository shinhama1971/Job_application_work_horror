// ============================================================================
// ファイルの役割: 音の反響（リバーブ）。今いる場所の広さに合わせて、足音や物音が響くようにしている。
// 主な技術: XAudio2 のサブミックスボイスとリバーブのエフェクト（XAudio2CreateReverb）、I3DL2 の値から XAudio2 の値への変換、
//           音ごとの送り先（マスタリングボイスと反響のサブミックスボイス）と送る量
//
// ・反響させる音は、そのまま聞こえる音（マスタリングボイスへ）と、反響のサブミックスボイスへの2か所へ送っている。
//   サブミックスボイスに掛けたリバーブが、響きだけ（ウェット 100%）を作り、マスタリングボイスで元の音と混ざる。
// ・響き方（響きの長さ・最初の反射の遅れ・部屋の大きさ）と送る量は、Game が部屋の形から求めて渡す（ReverbProbe）。
//   急に変わると不自然なので、目標の値へなめらかに近づけ、ある程度変わったときだけエフェクトへ送り直している。
// ・位置付きの音は、遠い音ほど直接の音が小さくなる一方で響きは残るように、距離が離れるほど多めに送っている。
// ・リバーブを作れない環境では、反響なしで今までどおり鳴らす。
// ============================================================================

#include "Sound.h"

#include <xaudio2fx.h>

#include <algorithm>
#include <array>
#include <cmath>

namespace
{
	// 反響のサブミックスボイスの入力と、リバーブのエフェクトの出力のチャンネル数（どちらもステレオ）。
	// 入力をモノラル（1）・出力をステレオ（2）にすると、XAudio2 のリバーブの出力の片方に初期化されていないメモリが混ざり、
	// 起動するたびに違う値で、ときどき大きな「びーっ」という音が、何も鳴らしていないのに鳴り続けた（12回中4回。測ると inf や 9万）。
	// 入力もステレオにすると、16回起動して一度も出なかった
	constexpr UINT32 ReverbInputChannels = 2;
	constexpr UINT32 ReverbOutputChannels = 2;
	// 反響へ送る素材のチャンネル数の上限（効果音はモノラル、環境音はステレオ）
	constexpr UINT32 MaxReverbSourceChannels = 2;

	// 素材のどのチャンネルも、反響の左右へ同じ量で送っている（ステレオの素材は、左右を半分ずつ混ぜる）
	void SetReverbSend(IXAudio2SourceVoice* voice, IXAudio2SubmixVoice* reverbVoice, UINT32 sourceChannels, float send)
	{
		if (voice == nullptr || reverbVoice == nullptr || sourceChannels == 0 || sourceChannels > MaxReverbSourceChannels)
		{
			return;
		}
		std::array<float, MaxReverbSourceChannels * ReverbInputChannels> matrix{};
		matrix.fill(send / static_cast<float>(sourceChannels));
		voice->SetOutputMatrix(reverbVoice, sourceChannels, ReverbInputChannels, matrix.data());
	}
	// 響き方を目標へ近づける速さ（1秒あたり）。部屋を出入りしたとき、約0.5秒で響きが変わる
	constexpr float ReverbResponsePerSecond = 4.0f;
	// エフェクトへ送り直す変化の大きさ（響きの長さの秒、最初の反射の遅れのミリ秒、部屋の大きさのフィート）
	constexpr float ReverbDecayResendSeconds = 0.05f;
	constexpr float ReverbDelayResendMs = 1.0f;
	constexpr float ReverbRoomResendFeet = 2.0f;
	// XAudio2 のリバーブの値の範囲（xaudio2fx.h）：響きの長さ（秒）、最初の反射の遅れ（ミリ秒）、部屋の大きさ（フィート）
	constexpr float MinDecaySeconds = 0.1f;
	constexpr float MaxDecaySeconds = 20.0f;
	constexpr float MaxReflectionsDelayMs = 300.0f;
	constexpr float MinRoomSizeFeet = 1.0f;
	constexpr float MaxRoomSizeFeet = 100.0f;
	// 1秒をミリ秒に直す
	constexpr float MillisecondsPerSecond = 1000.0f;
	// 位置付きの音を反響へ送る量：近くの音（基準）と、遠い音（この距離で一番多く）、壁の向こうの音を減らす割合
	constexpr float SpatialNearSend = 0.55f;
	constexpr float SpatialFarSend = 1.0f;
	constexpr float SpatialFarDistance = 300.0f;
	constexpr float OccludedSendReduction = 0.4f;
	// 位置なしで鳴らす自分の足音などを反響へ送る量（自分の真下の音は、直接の音が大きいので少なめにしている）
	constexpr float CueSendScale = 0.7f;
}

// 反響させる音か。その場で鳴った音（足音・扉・物音・水音）は響かせ、環境音のループ・自分の心拍と呼吸・
// 携帯ラジオの雑音・雨音（どれも「その場で反射して聞こえる音」ではないもの）は響かせない
bool Sound::UsesReverb(SOUND_LABEL label)
{
	switch (label)
	{
	case SOUND_CUE_AMBIENCE_STAGE1:
	case SOUND_CUE_AMBIENCE_STAGE2:
	case SOUND_CUE_HEARTBEAT:
	case SOUND_CUE_BREATH:
	case SOUND_CUE_RADIO_STATIC:
	case SOUND_CUE_RAIN:
	case SOUND_CUE_PICKUP:
		return false;
	default:
		return true;
	}
}

// リバーブのエフェクトを掛けた、反響のサブミックスボイスを作っている
void Sound::CreateReverbVoice()
{
	if (m_pXAudio2 == nullptr || m_pMasteringVoice == nullptr)
	{
		return;
	}
	IUnknown* reverb = nullptr;
	if (FAILED(XAudio2CreateReverb(&reverb)))
	{
		return;
	}
	XAUDIO2_EFFECT_DESCRIPTOR descriptor{};
	descriptor.pEffect = reverb;
	descriptor.InitialState = TRUE;
	descriptor.OutputChannels = ReverbOutputChannels;
	XAUDIO2_EFFECT_CHAIN chain{ 1, &descriptor };

	XAUDIO2_VOICE_DETAILS masterDetails{};
	m_pMasteringVoice->GetVoiceDetails(&masterDetails);
	const HRESULT hr = m_pXAudio2->CreateSubmixVoice(
		&m_pReverbVoice, ReverbInputChannels, masterDetails.InputSampleRate, 0, 0, nullptr, &chain);
	// エフェクトはボイスが持つので、ここで作った参照は手放している
	reverb->Release();
	if (FAILED(hr))
	{
		m_pReverbVoice = nullptr;
		return;
	}
	// 最初は響かない状態（送る量0）から始め、Game が場所に合わせた値を渡す
	m_ReverbApplied = ReverbEnvironment{};
	m_ReverbApplied.DecaySeconds = -1.0f;
}

// 種類ごとのソースボイスを作っている。反響させる音は、マスタリングボイスと反響のサブミックスボイスの両方へ送る
HRESULT Sound::CreateCueVoice(int index, IXAudio2SourceVoice*& voice)
{
	const SOUND_LABEL label = static_cast<SOUND_LABEL>(index);
	if (m_pReverbVoice == nullptr || !UsesReverb(label))
	{
		return m_pXAudio2->CreateSourceVoice(&voice, &m_wfx[index].Format);
	}
	XAUDIO2_SEND_DESCRIPTOR sends[] = { { 0, m_pMasteringVoice }, { 0, m_pReverbVoice } };
	const XAUDIO2_VOICE_SENDS sendList{ static_cast<UINT32>(std::size(sends)), sends };
	const HRESULT hr = m_pXAudio2->CreateSourceVoice(&voice, &m_wfx[index].Format, 0, XAUDIO2_DEFAULT_FREQ_RATIO,
		nullptr, &sendList);
	if (FAILED(hr) || voice == nullptr)
	{
		return FAILED(hr) ? hr : E_FAIL;
	}
	// 今の響き方の量で反響へ送っている
	SetReverbSend(voice, m_pReverbVoice, m_wfx[index].Format.nChannels, m_ReverbCurrent.SendLevel * CueSendScale);
	return S_OK;
}

// 響き方を目標へ近づけ、変わった分をエフェクトと、位置なしの音の送る量に反映している
void Sound::UpdateReverb(float deltaTime)
{
	if (m_pReverbVoice == nullptr)
	{
		return;
	}
	const float response = 1.0f - std::exp(-ReverbResponsePerSecond * (std::max)(deltaTime, 0.0f));
	m_ReverbCurrent.SendLevel += (m_ReverbTarget.SendLevel - m_ReverbCurrent.SendLevel) * response;
	m_ReverbCurrent.DecaySeconds += (m_ReverbTarget.DecaySeconds - m_ReverbCurrent.DecaySeconds) * response;
	m_ReverbCurrent.ReflectionsDelayMs += (m_ReverbTarget.ReflectionsDelayMs - m_ReverbCurrent.ReflectionsDelayMs) * response;
	m_ReverbCurrent.RoomSizeFeet += (m_ReverbTarget.RoomSizeFeet - m_ReverbCurrent.RoomSizeFeet) * response;

	// エフェクトの値は、ある程度変わったときだけ送り直している（毎フレーム送ると、響きの計算がやり直しになるため）
	const bool parametersChanged =
		std::abs(m_ReverbCurrent.DecaySeconds - m_ReverbApplied.DecaySeconds) > ReverbDecayResendSeconds ||
		std::abs(m_ReverbCurrent.ReflectionsDelayMs - m_ReverbApplied.ReflectionsDelayMs) > ReverbDelayResendMs ||
		std::abs(m_ReverbCurrent.RoomSizeFeet - m_ReverbApplied.RoomSizeFeet) > ReverbRoomResendFeet;
	if (parametersChanged)
	{
		// 石の廊下の響き（I3DL2 の決まった値）をもとに、響きの長さと最初の反射の遅れだけを場所に合わせ、
		// 響きだけを出す（ウェット 100%。元の音はマスタリングボイスへ直接送っている）
		XAUDIO2FX_REVERB_I3DL2_PARAMETERS i3dl2 = XAUDIO2FX_I3DL2_PRESET_STONECORRIDOR;
		i3dl2.WetDryMix = 100.0f;
		i3dl2.DecayTime = (std::clamp)(m_ReverbCurrent.DecaySeconds, MinDecaySeconds, MaxDecaySeconds);
		i3dl2.ReflectionsDelay = (std::clamp)(m_ReverbCurrent.ReflectionsDelayMs, 0.0f, MaxReflectionsDelayMs) / MillisecondsPerSecond;
		XAUDIO2FX_REVERB_PARAMETERS native{};
		ReverbConvertI3DL2ToNative(&i3dl2, &native);
		native.RoomSize = (std::clamp)(m_ReverbCurrent.RoomSizeFeet, MinRoomSizeFeet, MaxRoomSizeFeet);
		if (SUCCEEDED(m_pReverbVoice->SetEffectParameters(0, &native, sizeof(native))))
		{
			m_ReverbApplied = m_ReverbCurrent;
		}
	}

	// 位置なしで鳴らす音（自分の足音など）の、反響へ送る量
	for (int index = 0; index < SOUND_LABEL_MAX; ++index)
	{
		IXAudio2SourceVoice* voice = m_pSourceVoice[index];
		if (voice == nullptr || !UsesReverb(static_cast<SOUND_LABEL>(index)))
		{
			continue;
		}
		SetReverbSend(voice, m_pReverbVoice, m_wfx[index].Format.nChannels, m_ReverbCurrent.SendLevel * CueSendScale);
	}
}

// 位置付きの音を反響へ送っている。遠い音ほど多めに送り（直接の音は小さくなるが、部屋の響きは残る）、
// 壁の向こうの音は少し減らしている
void Sound::ApplySpatialReverbSend(IXAudio2SourceVoice* voice, UINT32 sourceChannels, float distance, float occlusion) const
{
	const float farAmount = (std::min)((std::max)(distance, 0.0f) / SpatialFarDistance, 1.0f);
	const float send = m_ReverbCurrent.SendLevel *
		(SpatialNearSend + (SpatialFarSend - SpatialNearSend) * farAmount) *
		(1.0f - OccludedSendReduction * (std::clamp)(occlusion, 0.0f, 1.0f));
	SetReverbSend(voice, m_pReverbVoice, sourceChannels, send);
}
