// ============================================================================
// ファイルの役割: 自動撮影のプレイ動画に入れる音を、XAudio2 から1コマずつ写し取っている（CaptureAudio.h に全体の説明）。
// ============================================================================

#include "CaptureAudio.h"

#include "CaptureMode.h"

#include <windows.h>
#include <mmsystem.h>
#include <xapo.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstring>
#include <mutex>

// XAPO の土台のライブラリ（xapobase.lib）は、ゲームが使う静的な C ランタイムとぶつかるので使わず、IXAPO を自分で実装している
#pragma comment(lib, "winmm.lib")

namespace
{
    // 5.1ch などをステレオにまとめるとき、中央と後ろのスピーカーの音を左右へ混ぜる割合（-3dB）
    constexpr float DownmixSideGain = 0.7071f;
    // 1コマ分の音がそろうまで待つ時間の上限（音の出力が止まっている PC でも、撮影が止まらないように）
    constexpr auto FrameWaitLimit = std::chrono::milliseconds(1000);
    // 待つ間の1回の休み（timeBeginPeriod(1) で 1 ミリ秒単位にしている）
    constexpr DWORD WaitSleepMilliseconds = 1;
    // 16 ビットの値に直すときの倍率
    constexpr float Int16Scale = 32767.0f;

    // 写し取ったステレオの音（float の左・右を交互に並べた物）。音のスレッドが足し、撮影のスレッドが取り出す
    std::mutex g_BufferMutex;
    std::vector<float> g_Buffer;

    // マスタリングボイスに付けるエフェクト：音をそのまま通しながら、ステレオにまとめて g_Buffer へ足している
    // XAPO の決まり：入力と出力は同じ形・同じバッファ（その場で処理する）、入力と出力は1つずつ
    constexpr UINT32 TapFlags = XAPO_FLAG_CHANNELS_MUST_MATCH | XAPO_FLAG_FRAMERATE_MUST_MATCH |
        XAPO_FLAG_BITSPERSAMPLE_MUST_MATCH | XAPO_FLAG_BUFFERCOUNT_MUST_MATCH |
        XAPO_FLAG_INPLACE_SUPPORTED | XAPO_FLAG_INPLACE_REQUIRED;

    class __declspec(uuid("6E1A1C52-9B3F-4C8D-A2E7-5D41F0B8C3A9")) CaptureTap final : public IXAPO
    {
    public:
        // IUnknown（XAudio2 が持っている間は消えないよう、参照の数を数えている）
        STDMETHOD(QueryInterface)(REFIID riid, void** object) override
        {
            if (object == nullptr)
            {
                return E_POINTER;
            }
            if (riid == __uuidof(IUnknown) || riid == __uuidof(IXAPO))
            {
                *object = static_cast<IXAPO*>(this);
                AddRef();
                return S_OK;
            }
            *object = nullptr;
            return E_NOINTERFACE;
        }
        STDMETHOD_(ULONG, AddRef)() override { return ++m_References; }
        STDMETHOD_(ULONG, Release)() override
        {
            const ULONG remaining = --m_References;
            if (remaining == 0)
            {
                delete this;
            }
            return remaining;
        }

        // 登録の情報は、XAudio2 が XAPOFree で解放する決まりなので、XAPOAlloc で写しを作って渡している
        STDMETHOD(GetRegistrationProperties)(XAPO_REGISTRATION_PROPERTIES** properties) override
        {
            if (properties == nullptr)
            {
                return E_POINTER;
            }
            auto* copy = static_cast<XAPO_REGISTRATION_PROPERTIES*>(XAPOAlloc(sizeof(XAPO_REGISTRATION_PROPERTIES)));
            if (copy == nullptr)
            {
                return E_OUTOFMEMORY;
            }
            *copy = s_Registration;
            *properties = copy;
            return S_OK;
        }
        // 32 ビットの小数の音なら、入力と同じ形で受け付ける
        STDMETHOD(IsInputFormatSupported)(const WAVEFORMATEX* outputFormat, const WAVEFORMATEX* requestedInputFormat,
            WAVEFORMATEX** supportedInputFormat) override
        {
            (void)outputFormat;
            if (supportedInputFormat != nullptr)
            {
                *supportedInputFormat = nullptr;
            }
            return IsFloatFormat(requestedInputFormat) ? S_OK : XAPO_E_FORMAT_UNSUPPORTED;
        }
        STDMETHOD(IsOutputFormatSupported)(const WAVEFORMATEX* inputFormat, const WAVEFORMATEX* requestedOutputFormat,
            WAVEFORMATEX** supportedOutputFormat) override
        {
            (void)inputFormat;
            if (supportedOutputFormat != nullptr)
            {
                *supportedOutputFormat = nullptr;
            }
            return IsFloatFormat(requestedOutputFormat) ? S_OK : XAPO_E_FORMAT_UNSUPPORTED;
        }
        STDMETHOD(Initialize)(const void* data, UINT32 dataByteSize) override
        {
            (void)data;
            (void)dataByteSize;
            return S_OK;
        }
        STDMETHOD_(void, Reset)() override {}
        STDMETHOD(LockForProcess)(UINT32 inputCount, const XAPO_LOCKFORPROCESS_BUFFER_PARAMETERS* inputs,
            UINT32 outputCount, const XAPO_LOCKFORPROCESS_BUFFER_PARAMETERS* outputs) override
        {
            (void)outputs;
            if (inputCount != 1 || outputCount != 1 || inputs == nullptr || inputs[0].pFormat == nullptr)
            {
                return E_INVALIDARG;
            }
            m_Channels = inputs[0].pFormat->nChannels;
            return S_OK;
        }
        STDMETHOD_(void, UnlockForProcess)() override {}
        STDMETHOD_(UINT32, CalcInputFrames)(UINT32 outputFrameCount) override { return outputFrameCount; }
        STDMETHOD_(UINT32, CalcOutputFrames)(UINT32 inputFrameCount) override { return inputFrameCount; }

        STDMETHOD_(void, Process)(UINT32 inputCount, const XAPO_PROCESS_BUFFER_PARAMETERS* inputs,
            UINT32 outputCount, XAPO_PROCESS_BUFFER_PARAMETERS* outputs, BOOL isEnabled) override
        {
            (void)isEnabled;
            if (inputCount == 0 || outputCount == 0)
            {
                return;
            }
            const XAPO_PROCESS_BUFFER_PARAMETERS& input = inputs[0];
            const UINT32 frames = input.ValidFrameCount;
            // 無音のときも、その長さの0を足している（音の長さと映像の長さをそろえるため）
            const float* samples = input.BufferFlags == XAPO_BUFFER_VALID ? static_cast<const float*>(input.pBuffer) : nullptr;
            {
                std::lock_guard<std::mutex> lock(g_BufferMutex);
                const size_t start = g_Buffer.size();
                g_Buffer.resize(start + static_cast<size_t>(frames) * Tools::CaptureAudio::Channels, 0.0f);
                if (samples != nullptr && m_Channels > 0)
                {
                    float* destination = g_Buffer.data() + start;
                    for (UINT32 frame = 0; frame < frames; ++frame)
                    {
                        const float* source = samples + static_cast<size_t>(frame) * m_Channels;
                        float left = source[0];
                        float right = m_Channels >= 2 ? source[1] : source[0];
                        // 3ch 以上は中央（2番目）を、6ch 以上は後ろの左右（4・5番目）も混ぜる（低音の 3番目は入れない）
                        if (m_Channels >= 3)
                        {
                            left += source[2] * DownmixSideGain;
                            right += source[2] * DownmixSideGain;
                        }
                        if (m_Channels >= 6)
                        {
                            left += source[4] * DownmixSideGain;
                            right += source[5] * DownmixSideGain;
                        }
                        destination[frame * 2] = left;
                        destination[frame * 2 + 1] = right;
                    }
                }
            }
            // 自動撮影は裏で動かすので、写し取った後のスピーカーへの出力は無音にしている（同じバッファで処理する作り）
            if (samples != nullptr)
            {
                memset(input.pBuffer, 0, static_cast<size_t>(frames) * m_Channels * sizeof(float));
            }
            outputs[0].ValidFrameCount = frames;
            outputs[0].BufferFlags = XAPO_BUFFER_SILENT;
        }

    private:
        static bool IsFloatFormat(const WAVEFORMATEX* format)
        {
            if (format == nullptr || format->wBitsPerSample != 32)
            {
                return false;
            }
            if (format->wFormatTag == WAVE_FORMAT_IEEE_FLOAT)
            {
                return true;
            }
            return format->wFormatTag == WAVE_FORMAT_EXTENSIBLE &&
                reinterpret_cast<const WAVEFORMATEXTENSIBLE*>(format)->SubFormat == KSDATAFORMAT_SUBTYPE_IEEE_FLOAT;
        }

        static const XAPO_REGISTRATION_PROPERTIES s_Registration;
        std::atomic<ULONG> m_References{ 1 };
        UINT32 m_Channels = 2;
    };

    const XAPO_REGISTRATION_PROPERTIES CaptureTap::s_Registration =
    {
        __uuidof(CaptureTap), L"SignalLostCaptureTap", L"", 1, 0, TapFlags, 1, 1, 1, 1
    };

    IXAudio2* g_Engine = nullptr;
    IXAudio2MasteringVoice* g_Master = nullptr;
    CaptureTap* g_Tap = nullptr;
    bool g_Available = false;
    // 1コマずつ進め始めたか（最初の CaptureFrame で始める）、進めたコマの数、取り出した音の長さ（サンプル数）
    bool g_Stepping = false;
    uint64_t g_FrameIndex = 0;
    uint64_t g_SamplesTaken = 0;

    size_t BufferedFrames()
    {
        std::lock_guard<std::mutex> lock(g_BufferMutex);
        return g_Buffer.size() / Tools::CaptureAudio::Channels;
    }
}

namespace Tools::CaptureAudio
{
    void Attach(IXAudio2* engine, IXAudio2MasteringVoice* master)
    {
        // 自動撮影の動画を書くときだけ（計測モードは動画を書かない）
        if (engine == nullptr || master == nullptr || !Tools::CaptureMode::IsActive() || Tools::CaptureMode::IsBenchmark())
        {
            return;
        }
        XAUDIO2_VOICE_DETAILS details{};
        master->GetVoiceDetails(&details);
        // 動画の音（AAC）は 48kHz にしているので、マスタリングボイスも同じ速さのときだけ写し取る
        if (details.InputSampleRate != SampleRate || details.InputChannels == 0)
        {
            return;
        }
        g_Tap = new CaptureTap();
        XAUDIO2_EFFECT_DESCRIPTOR effect{};
        effect.pEffect = static_cast<IXAPO*>(g_Tap);
        effect.InitialState = TRUE;
        effect.OutputChannels = details.InputChannels;
        XAUDIO2_EFFECT_CHAIN chain{ 1, &effect };
        if (FAILED(master->SetEffectChain(&chain)))
        {
            g_Tap->Release();
            g_Tap = nullptr;
            return;
        }
        g_Engine = engine;
        g_Master = master;
        g_Available = true;
    }

    void Detach()
    {
        if (g_Master != nullptr)
        {
            g_Master->SetEffectChain(nullptr);
        }
        // 1コマずつ進めるために止めていたエンジンを、後片付けのために動かし直している
        if (g_Stepping && g_Engine != nullptr)
        {
            g_Engine->StartEngine();
            timeEndPeriod(1);
        }
        if (g_Tap != nullptr)
        {
            g_Tap->Release();
            g_Tap = nullptr;
        }
        g_Engine = nullptr;
        g_Master = nullptr;
        g_Available = false;
        g_Stepping = false;
        g_FrameIndex = 0;
        g_SamplesTaken = 0;
        std::lock_guard<std::mutex> lock(g_BufferMutex);
        g_Buffer.clear();
    }

    bool IsAvailable()
    {
        return g_Available;
    }

    bool CaptureFrame(std::vector<int16_t>& stereo)
    {
        stereo.clear();
        if (!g_Available)
        {
            return false;
        }
        // 最初のコマ：エンジンを止め、動画の始まりより前に鳴った音を捨てている
        if (!g_Stepping)
        {
            g_Engine->StopEngine();
            timeBeginPeriod(1);
            std::lock_guard<std::mutex> lock(g_BufferMutex);
            g_Buffer.clear();
            g_Stepping = true;
        }
        // このコマの終わりまでの音の長さ（フレームの番号 × 48000 ÷ 30。割り切れなくても積み重ねでずれない）
        ++g_FrameIndex;
        const uint64_t target = g_FrameIndex * SampleRate / Tools::CaptureMode::PlayVideoFps;
        const size_t need = static_cast<size_t>(target - g_SamplesTaken);

        // 足りない分だけエンジンを動かし、そろったら止めている（エンジンは 10 ミリ秒ずつ作るので、少し多めにできた分は次のコマへ回す）
        bool complete = BufferedFrames() >= need;
        if (!complete)
        {
            g_Engine->StartEngine();
            const auto deadline = std::chrono::steady_clock::now() + FrameWaitLimit;
            while (!(complete = BufferedFrames() >= need) && std::chrono::steady_clock::now() < deadline)
            {
                Sleep(WaitSleepMilliseconds);
            }
            g_Engine->StopEngine();
        }

        // ちょうど1コマ分を取り出し、16 ビットに直している（足りなかったときは無音で埋め、長さはそろえる）
        stereo.assign(need * Channels, 0);
        {
            std::lock_guard<std::mutex> lock(g_BufferMutex);
            const size_t available = (std::min)(g_Buffer.size(), need * Channels);
            for (size_t index = 0; index < available; ++index)
            {
                const float value = (std::clamp)(g_Buffer[index], -1.0f, 1.0f);
                stereo[index] = static_cast<int16_t>(std::lround(value * Int16Scale));
            }
            g_Buffer.erase(g_Buffer.begin(), g_Buffer.begin() + static_cast<std::ptrdiff_t>(available));
        }
        g_SamplesTaken = target;
        return complete;
    }
}
