/******************************************************************************\
 * Copyright (c) 2004-2026
 *
 * Author(s):
 *  Volker Fischer
 *
 * As of Jamulus 3.12.1dev (commit eb172d47): All new source code contributions must be licensed
 * under AGPL 3.0 or any later version.
 *
 * Existing code: Code contributed before 3.12.1dev (commit eb172d47) was licensed under GPL 2.0+.
 * This code will be licensed under GPL 3.0 (or any later version) from
 * 3.12.1dev (commit eb172d47).  When distributed as part of Jamulus, the AGPL 3.0 terms govern
 * the combined work, including network use provisions.
 *
 ******************************************************************************
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU Affero General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU Affero General Public License for more details.
 *
 * You should have received a copy of the GNU Affero General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 *
 * ---------------------------------------------------------------------------
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 *
\******************************************************************************/

#pragma once

#include <QHostAddress>
#include <QHostInfo>
#include <QString>
#include <QDateTime>
#include <QMutex>
#ifdef USE_OPUS_SHARED_LIB
#    include "opus/opus_custom.h"
#else
#    include "opus_custom.h"
#endif
#include "global.h"
#include "socket.h"
#include "channel.h"
#include "util.h"
#include "plugins/audioreverb.h"
#include "plugins/audioboost.h"
#include "plugins/audiooverdrive.h"
#include "plugins/audiodistortion.h"
#include "plugins/audioeq.h"
#include "plugins/audiochorus.h"
#include "plugins/audiodelay.h"
#include "buffer.h"
#include "signalhandler.h"

#if defined( _WIN32 ) && !defined( JACK_ON_WINDOWS )
#    include "sound/asio/sound.h"
#else
#    if ( defined( Q_OS_MACOS ) ) && !defined( JACK_REPLACES_COREAUDIO )
#        include "sound/coreaudio-mac/sound.h"
#    else
#        if defined( Q_OS_IOS )
#            include "sound/coreaudio-ios/sound.h"
#        else
#            ifdef ANDROID
#                include "sound/oboe/sound.h"
#            else
#                include "sound/jack/sound.h"
#                ifndef JACK_ON_WINDOWS // these headers are not available in Windows OS
#                    include <sched.h>
#                    include <netdb.h>
#                endif
#                include <socket.h>
#            endif
#        endif
#    endif
#endif

/* Definitions ****************************************************************/
// audio in fader range
#define AUD_FADER_IN_MIN    0
#define AUD_FADER_IN_MAX    100
#define AUD_FADER_IN_MIDDLE ( AUD_FADER_IN_MAX / 2 )

// audio reverberation range
#define AUD_REVERB_MAX 100

// jamony: reverb extended params (旋钮值 0..100 统一, 映射见 ReverbDecayToT60 等)
#define AUD_REVERB_DECAY_MAX    100  // -> 0.3..6.0s T60 (默认 14 ≈ 1.1s)
#define AUD_REVERB_PREDELAY_MAX 100  // -> 0..150ms
#define AUD_REVERB_DAMPING_MAX  100  // -> 0..0.85 damping pole

// audio boost range (0..100 maps to 0..+18 dB)
#define AUD_BOOST_MAX 100

// audio overdrive range (0..100 maps drive/level/tone)
#define AUD_OVERDRIVE_MAX 100

// audio distortion range (0..100 maps drive/level/tone)
#define AUD_DISTORTION_MAX 100

// audio eq: 7 bands + in/out level (0..100, midpoint 50 = 0dB)。AUD_EQ_BANDS/MAX 见 audioeq.h

// default delay period between successive gain updates (ms)
// this will be increased to double the ping time if connected to a distant server
#define DEFAULT_GAIN_DELAY_PERIOD_MS 50

// OPUS number of coded bytes per audio packet
// TODO we have to use new numbers for OPUS to avoid that old CELT packets
// are used in the OPUS decoder (which gives a bad noise output signal).
// Later on when the CELT is completely removed we could set the OPUS
// numbers back to the original CELT values (to reduce network load)

// calculation to get from the number of bytes to the code rate in bps:
// rate [pbs] = Fs / L * N * 8, where
// Fs: sampling rate (SYSTEM_SAMPLE_RATE_HZ)
// L:  number of samples per packet (SYSTEM_FRAME_SIZE_SAMPLES)
// N:  number of bytes per packet (values below)
#define OPUS_NUM_BYTES_MONO_LOW_QUALITY                   12
#define OPUS_NUM_BYTES_MONO_NORMAL_QUALITY                22
#define OPUS_NUM_BYTES_MONO_HIGH_QUALITY                  36
#define OPUS_NUM_BYTES_MONO_LOW_QUALITY_DBLE_FRAMESIZE    25
#define OPUS_NUM_BYTES_MONO_NORMAL_QUALITY_DBLE_FRAMESIZE 45
#define OPUS_NUM_BYTES_MONO_HIGH_QUALITY_DBLE_FRAMESIZE   82

#define OPUS_NUM_BYTES_STEREO_LOW_QUALITY                   24
#define OPUS_NUM_BYTES_STEREO_NORMAL_QUALITY                35
#define OPUS_NUM_BYTES_STEREO_HIGH_QUALITY                  73
#define OPUS_NUM_BYTES_STEREO_LOW_QUALITY_DBLE_FRAMESIZE    47
#define OPUS_NUM_BYTES_STEREO_NORMAL_QUALITY_DBLE_FRAMESIZE 71
#define OPUS_NUM_BYTES_STEREO_HIGH_QUALITY_DBLE_FRAMESIZE   165

/* Classes ********************************************************************/

class CClientChannel
{
public:
    int iServerChannelID; // unused channels will contain INVALID_INDEX
    int iJoinSequence;    // order of joining of session participants

    float oldGain, newGain; // for rate-limiting sending of gain messages
    float oldPan, newPan;   // for rate-limiting sending of pan messages

    uint16_t level; // last value of level meter received for channel

    // can store here other information about an active channel
};

class CClientSettings;

class CClient : public QObject
{
    Q_OBJECT

public:
    CClient ( const quint16  iPortNumber,
              const quint16  iQosNumber,
              const QString& strConnOnStartupAddress,
              const bool     bNoAutoJackConnect,
              const QString& strNClientName,
              const bool     bNEnableIPv6,
              const bool     bNMuteMeInPersonalMix,
              const QString& strNBindIfName = "" ); // jamony 1112 P1: --bind-if 绑物理网卡

    virtual ~CClient();

    // jamony 1119: 一次性入场票(--ticket 传入;公共成员直赋免动构造签名,不入 ini,进程内即弃;
    // 空=无票照连,由服务端观察/强制档仲裁)
    QString strTicket;

    // jamony 1119 v2 门口验票:主动呈票(连接发起即呈,不等服务器应答——门口验票的服务器
    // 收到票前零回应,旧「应答后才呈」会鸡生蛋僵死)。协议层 400ms 无收据重发自停。
    // 在 CClientDlg::Connect 的 try 块后调用:声音引擎可能被更早的路径拉起使 Start() 被跳过
    // (插桩实证),Start 末尾版够不着所有路径。
    void PresentTicket() { if ( !strTicket.isEmpty() ) Channel.CreateTicketMesPriority ( strTicket ); }

    void Start();
    void Stop();
    bool IsRunning() { return Sound.IsRunning(); }
    bool IsCallbackEntered() const { return Sound.IsCallbackEntered(); }
    bool SetServerAddr ( QString strNAddr );

    double GetLevelForMeterdBLeft() { return SignalLevelMeter.GetLevelForMeterdBLeftOrMono(); }
    double GetLevelForMeterdBRight() { return SignalLevelMeter.GetLevelForMeterdBRight(); }

    bool GetAndResetbJitterBufferOKFlag();

    bool IsConnected() { return Channel.IsConnected(); }

    EGUIDesign GetGUIDesign() const { return eGUIDesign; }
    void       SetGUIDesign ( const EGUIDesign eNGD ) { eGUIDesign = eNGD; }

    EMeterStyle GetMeterStyle() const { return eMeterStyle; }
    void        SetMeterStyle ( const EMeterStyle ) { eMeterStyle = MT_BAR_WIDE; /* jamony: 电平表固定电平条, 设置入口已删, 不读 INI */ }

    EAudioQuality GetAudioQuality() const { return eAudioQuality; }
    void          SetAudioQuality ( const EAudioQuality eNAudioQuality );

    EAudChanConf GetAudioChannels() const { return eAudioChannelConf; }
    void         SetAudioChannels ( const EAudChanConf eNAudChanConf );

    int  GetAudioInFader() const { return iAudioInFader; }
    void SetAudioInFader ( const int iNV ) { iAudioInFader = iNV; }

    int  GetReverbLevel() const { return iReverbLevel; }
    void SetReverbLevel ( const int iNL ) { iReverbLevel = iNL; }

    // jamony: reverb 扩展参数 (Decay/PreDelay/Damping)。映射 helper 保证旋钮值与物理量一致
    static float ReverbDecayToT60    ( const int iV ) { return 0.3f + static_cast<float> ( iV ) / AUD_REVERB_DECAY_MAX    * 5.7f; }
    static float ReverbPreDelayToMs  ( const int iV ) { return static_cast<float> ( iV ) / AUD_REVERB_PREDELAY_MAX * 150.0f; }
    static float ReverbDampingToPole ( const int iV ) { return static_cast<float> ( iV ) / AUD_REVERB_DAMPING_MAX  * 0.85f; }
    int  GetReverbDecay() const { return iReverbDecay; }
    void SetReverbDecay    ( const int iNV ) { iReverbDecay    = iNV; AudioReverb.SetDecay    ( ReverbDecayToT60    ( iNV ) ); }
    int  GetReverbPreDelay() const { return iReverbPreDelay; }
    void SetReverbPreDelay ( const int iNV ) { iReverbPreDelay = iNV; AudioReverb.SetPreDelay ( ReverbPreDelayToMs  ( iNV ) ); }
    int  GetReverbDamping() const { return iReverbDamping; }
    void SetReverbDamping  ( const int iNV ) { iReverbDamping  = iNV; AudioReverb.SetDamping  ( ReverbDampingToPole ( iNV ) ); }

    int  GetBoostLevel() const { return iBoostLevel; }
    void SetBoostLevel ( const int iNL ) { iBoostLevel = iNL; }

    bool GetBoostEnabled() const { return bBoostEnabled; }
    void SetBoostEnabled ( const bool bOn ) { bBoostEnabled = bOn; }

    int  GetOverdriveDrive() const { return iOverdriveDrive; }
    void SetOverdriveDrive ( const int iNV ) { iOverdriveDrive = iNV; }
    int  GetOverdriveLevel() const { return iOverdriveLevel; }
    void SetOverdriveLevel ( const int iNV ) { iOverdriveLevel = iNV; }
    int  GetOverdriveTone() const { return iOverdriveTone; }
    void SetOverdriveTone ( const int iNV ) { iOverdriveTone = iNV; }
    bool GetOverdriveEnabled() const { return bOverdriveEnabled; }
    void SetOverdriveEnabled ( const bool bOn ) { bOverdriveEnabled = bOn; }

    int  GetDistortionDrive() const { return iDistortionDrive; }
    void SetDistortionDrive ( const int iNV ) { iDistortionDrive = iNV; }
    int  GetDistortionLevel() const { return iDistortionLevel; }
    void SetDistortionLevel ( const int iNV ) { iDistortionLevel = iNV; }
    int  GetDistortionTone() const { return iDistortionTone; }
    void SetDistortionTone ( const int iNV ) { iDistortionTone = iNV; }
    bool GetDistortionEnabled() const { return bDistortionEnabled; }
    void SetDistortionEnabled ( const bool bOn ) { bDistortionEnabled = bOn; }

    int  GetEqBand ( const int iIdx ) const { return iEqBands[iIdx]; }
    void SetEqBand ( const int iIdx, const int iNV ) { iEqBands[iIdx] = iNV; }
    int  GetEqIn() const { return iEqIn; }
    void SetEqIn ( const int iNV ) { iEqIn = iNV; }
    int  GetEqOut() const { return iEqOut; }
    void SetEqOut ( const int iNV ) { iEqOut = iNV; }
    bool GetEqEnabled() const { return bEqEnabled; }
    void SetEqEnabled ( const bool bOn ) { bEqEnabled = bOn; }

    int  GetChorusRate() const { return iChorusRate; }
    void SetChorusRate ( const int iNV ) { iChorusRate = iNV; }
    int  GetChorusDepth() const { return iChorusDepth; }
    void SetChorusDepth ( const int iNV ) { iChorusDepth = iNV; }
    int  GetChorusMix() const { return iChorusMix; }
    void SetChorusMix ( const int iNV ) { iChorusMix = iNV; }
    bool GetChorusEnabled() const { return bChorusEnabled; }
    void SetChorusEnabled ( const bool bOn ) { bChorusEnabled = bOn; }

    int  GetDelayTime() const { return iDelayTime; }
    void SetDelayTime ( const int iNV ) { iDelayTime = iNV; }
    int  GetDelayFeedback() const { return iDelayFeedback; }
    void SetDelayFeedback ( const int iNV ) { iDelayFeedback = iNV; }
    int  GetDelayLevel() const { return iDelayLevel; }
    void SetDelayLevel ( const int iNV ) { iDelayLevel = iNV; }
    bool GetDelayEnabled() const { return bDelayEnabled; }
    void SetDelayEnabled ( const bool bOn ) { bDelayEnabled = bOn; }

    bool IsReverbOnLeftChan() const { return bReverbOnLeftChan; }
    void SetReverbOnLeftChan ( const bool bIL )
    {
        bReverbOnLeftChan = bIL;
        AudioReverb.Clear();
    }

    bool GetReverbEnabled() const { return bReverbEnabled; }
    void SetReverbEnabled ( const bool bOn ) { bReverbEnabled = bOn; }

    void SetDoAutoSockBufSize ( const bool bValue );
    bool GetDoAutoSockBufSize() const { return Channel.GetDoAutoSockBufSize(); }

    void SetSockBufNumFrames ( const int iNumBlocks, const bool bPreserve = false ) { Channel.SetSockBufNumFrames ( iNumBlocks, bPreserve ); }
    int  GetSockBufNumFrames() { return Channel.GetSockBufNumFrames(); }

    void SetServerSockBufNumFrames ( const int iNumBlocks )
    {
        iServerSockBufNumFrames = iNumBlocks;

        // if auto setting is disabled, inform the server about the new size
        if ( !GetDoAutoSockBufSize() )
        {
            Channel.CreateJitBufMes ( iServerSockBufNumFrames );
        }
    }
    int GetServerSockBufNumFrames() { return iServerSockBufNumFrames; }

    int GetUploadRateKbps() { return Channel.GetUploadRateKbps(); }

    // sound card device selection
    QStringList GetSndCrdDevNames() { return Sound.GetDevNames(); }

    QString SetSndCrdDev ( const QString strNewDev );
    QString GetSndCrdDev() { return Sound.GetDev(); }
    void    OpenSndCrdDriverSetup() { Sound.OpenDriverSetup(); }

    // sound card channel selection
    int     GetSndCrdNumInputChannels() { return Sound.GetNumInputChannels(); }
    QString GetSndCrdInputChannelName ( const int iDiD ) { return Sound.GetInputChannelName ( iDiD ); }
    void    SetSndCrdLeftInputChannel ( const int iNewChan );
    void    SetSndCrdRightInputChannel ( const int iNewChan );
    int     GetSndCrdLeftInputChannel() { return Sound.GetLeftInputChannel(); }
    int     GetSndCrdRightInputChannel() { return Sound.GetRightInputChannel(); }

    int     GetSndCrdNumOutputChannels() { return Sound.GetNumOutputChannels(); }
    QString GetSndCrdOutputChannelName ( const int iDiD ) { return Sound.GetOutputChannelName ( iDiD ); }
    void    SetSndCrdLeftOutputChannel ( const int iNewChan );
    void    SetSndCrdRightOutputChannel ( const int iNewChan );
    int     GetSndCrdLeftOutputChannel() { return Sound.GetLeftOutputChannel(); }
    int     GetSndCrdRightOutputChannel() { return Sound.GetRightOutputChannel(); }

    void SetSndCrdPrefFrameSizeFactor ( const int iNewFactor );
    int  GetSndCrdPrefFrameSizeFactor() { return iSndCrdPrefFrameSizeFactor; }

    void SetEnableOPUS64 ( const bool eNEnableOPUS64 );
    bool GetEnableOPUS64() { return bEnableOPUS64; }

    int GetSndCrdActualMonoBlSize()
    {
        // the actual sound card mono block size depends on whether a
        // sound card conversion buffer is used or not
        if ( bSndCrdConversionBufferRequired )
        {
            return iSndCardMonoBlockSizeSamConvBuff;
        }
        else
        {
            return iMonoBlockSizeSam;
        }
    }
    int GetSystemMonoBlSize() { return iMonoBlockSizeSam; }
    int GetSndCrdConvBufAdditionalDelayMonoBlSize()
    {
        if ( bSndCrdConversionBufferRequired )
        {
            // by introducing the conversion buffer we also introduce additional
            // delay which equals the "internal" mono buffer size
            return iMonoBlockSizeSam;
        }
        else
        {
            return 0;
        }
    }

    bool GetFraSiFactPrefSupported() { return bFraSiFactPrefSupported; }
    bool GetFraSiFactDefSupported() { return bFraSiFactDefSupported; }
    bool GetFraSiFactSafeSupported() { return bFraSiFactSafeSupported; }

    void SetMuteOutStream ( const bool bDoMute ) { bMuteOutStream = bDoMute; }

    void SetRemoteChanGain ( const int iId, const float fGain, const bool bIsMyOwnFader );
    void SetRemoteChanPan ( const int iId, const float fPan );
    void OnTimerRemoteChanGainOrPan();
    void StartTimerGainOrPan();

    void SetControllerInFaderLevel ( int iChannelIdx, int iValue ) { OnControllerInFaderLevel ( iChannelIdx, iValue ); }

    void SetInputBoost ( const int iNewBoost ) { iInputBoost = iNewBoost; }

    void SetRemoteInfo() { Channel.SetRemoteInfo ( ChannelInfo ); }

    void CreateChatTextMes ( const QString& strChatText ) { Channel.CreateChatTextMes ( strChatText ); }

    void CreateCLPingMes() { ConnLessProtocol.CreateCLPingMes ( Channel.GetAddress(), PreparePingMessage() ); }

    void CreateCLServerListPingMes ( const CHostAddress& InetAddr )
    {
        ConnLessProtocol.CreateCLPingWithNumClientsMes ( InetAddr, PreparePingMessage(), 0 /* dummy */ );
    }

    void CreateCLServerListReqVerAndOSMes ( const CHostAddress& InetAddr ) { ConnLessProtocol.CreateCLReqVersionAndOSMes ( InetAddr ); }

    void CreateCLServerListReqConnClientsListMes ( const CHostAddress& InetAddr ) { ConnLessProtocol.CreateCLReqConnClientsListMes ( InetAddr ); }

    void CreateCLReqServerListMes ( const CHostAddress& InetAddr ) { ConnLessProtocol.CreateCLReqServerListMes ( InetAddr ); }

    int EstimatedOverallDelay ( const int iPingTimeMs );

    // jamony 10-10: GP 走带指针专用——单向输出延迟估计（EstimatedOverallDelay 是双向合奏语义，
    // 含上行输入路径）。修正全部物理推导：①ping 取单程 ②声卡设备报的是 in+out 合计→取半；
    // 估计路径 3×块(输入2+输出1)→1×块 ③网络包填充/双端抖动缓冲/Opus半帧全保留（均在输出路径）
    int EstimatedPlaybackDelay ( const int iPingTimeMs );

    void GetBufErrorRates ( CVector<double>& vecErrRates, double& dLimit, double& dMaxUpLimit )
    {
        Channel.GetBufErrorRates ( vecErrRates, dLimit, dMaxUpLimit );
    }

    //### TODO: BEGIN ###//
    // Refactor this to use signal/slot mechanism. https://github.com/jamulussoftware/jamulus/pull/3479/files#r1976382416
    CProtocol* getConnLessProtocol() { return &ConnLessProtocol; }
    //### TODO: END ###//

    // MIDI control
    void        EnableMIDI ( bool bEnable ) { Sound.EnableMIDI ( bEnable ); }
    bool        IsMIDIEnabled() const { return Sound.IsMIDIEnabled(); }
    QStringList GetMIDIDevNames() { return Sound.GetMIDIDevNames(); }
    QString     GetMIDIDevice() { return Sound.GetMIDIDevice(); }
    void        SetMIDIDevice ( const QString& strDevice ) { Sound.SetMIDIDevice ( strDevice ); }

    // settings
    CChannelCoreInfo ChannelInfo;
    QString          strClientName;

public:
    void SetSettings ( CClientSettings* settings );

protected:
    // Signal handler must be declared before pSettings for correct init order
    CSignalHandler* pSignalHandler;
    // Pointer to settings for MIDI and other config
    CClientSettings* pSettings;
    // callback function must be static, otherwise it does not work
    static void AudioCallback ( CVector<short>& psData, void* arg );

    void Init();
    void ProcessSndCrdAudioData ( CVector<short>& vecsStereoSndCrd );
    void ProcessAudioDataIntern ( CVector<short>& vecsStereoSndCrd );

    int  PreparePingMessage();
    int  EvaluatePingMessage ( const int iMs );
    void CreateServerJitterBufferMessage();

    void ClearClientChannels();
    void FreeClientChannel ( const int iServerChannelID );
    int  FindClientChannel ( const int iServerChannelID, const bool bCreateIfNew ); // returns a client channel ID or INVALID_INDEX
    bool ReorderLevelList ( CVector<uint16_t>& vecLevelList );                      // modifies vecLevelList, passed by reference

    // only one channel is needed for client application
    CChannel  Channel;
    CProtocol ConnLessProtocol;

    // client channels, indexed by client channel ID,
    // containing server channel ID (INVALID_INDEX if free)
    CClientChannel clientChannels[MAX_NUM_CHANNELS];

    // client channel IDs, indexed by server channel ID
    // unused channels will contain INVALID_INDEX
    int clientChannelIDs[MAX_NUM_CHANNELS];

    int    iActiveChannels; // number of active channels
    int    iJoinSequence;   // order of joining of session participants
    QMutex MutexChannels;

    // audio encoder/decoder
    OpusCustomMode*        Opus64Mode;
    OpusCustomEncoder*     Opus64EncoderMono;
    OpusCustomDecoder*     Opus64DecoderMono;
    OpusCustomEncoder*     Opus64EncoderStereo;
    OpusCustomDecoder*     Opus64DecoderStereo;
    OpusCustomMode*        OpusMode;
    OpusCustomEncoder*     OpusEncoderMono;
    OpusCustomDecoder*     OpusDecoderMono;
    OpusCustomEncoder*     OpusEncoderStereo;
    OpusCustomDecoder*     OpusDecoderStereo;
    OpusCustomEncoder*     CurOpusEncoder;
    OpusCustomDecoder*     CurOpusDecoder;
    EAudComprType          eAudioCompressionType;
    int                    iCeltNumCodedBytes;
    int                    iOPUSFrameSizeSamples;
    EAudioQuality          eAudioQuality;
    EAudChanConf           eAudioChannelConf;
    int                    iNumAudioChannels;
    bool                   bIsInitializationPhase;
    bool                   bMuteOutStream;
    float                  fMuteOutStreamGain;
    CVector<unsigned char> vecCeltData;

    CHighPrioSocket         Socket;
    CSound                  Sound;
    CStereoSignalLevelMeter SignalLevelMeter;

    CVector<uint8_t> vecbyNetwData;

    int          iAudioInFader;
    bool         bReverbOnLeftChan;
    int          iReverbLevel;
    int          iReverbDecay;     // jamony: T60 旋钮值 0..100
    int          iReverbPreDelay;  // jamony: pre-delay 旋钮值 0..100
    int          iReverbDamping;   // jamony: damping 旋钮值 0..100
    bool         bReverbEnabled;
    CAudioReverb AudioReverb;
    int          iBoostLevel;
    bool         bBoostEnabled;
    CAudioBoost  AudioBoost;
    int          iOverdriveDrive;
    int          iOverdriveLevel;
    int          iOverdriveTone;
    bool         bOverdriveEnabled;
    CAudioOverdrive AudioOverdrive;
    int          iDistortionDrive;
    int          iDistortionLevel;
    int          iDistortionTone;
    bool         bDistortionEnabled;
    CAudioDistortion AudioDistortion;
    int          iEqBands[AUD_EQ_BANDS];
    int          iEqIn;
    int          iEqOut;
    bool         bEqEnabled;
    CAudioEq     AudioEq;
    int          iChorusRate;
    int          iChorusDepth;
    int          iChorusMix;
    bool         bChorusEnabled;
    CAudioChorus AudioChorus;
    int          iDelayTime;
    int          iDelayFeedback;
    int          iDelayLevel;
    bool         bDelayEnabled;
    CAudioDelay  AudioDelay;
    int          iInputBoost;

    int iSndCrdPrefFrameSizeFactor;
    int iSndCrdFrameSizeFactor;

    bool             bSndCrdConversionBufferRequired;
    int              iSndCardMonoBlockSizeSamConvBuff;
    CBuffer<int16_t> SndCrdConversionBufferIn;
    CBuffer<int16_t> SndCrdConversionBufferOut;
    CVector<int16_t> vecDataConvBuf;
    CVector<int16_t> vecsStereoSndCrdMuteStream;
    CVector<int16_t> vecZeros;

    bool bFraSiFactPrefSupported;
    bool bFraSiFactDefSupported;
    bool bFraSiFactSafeSupported;

    int iMonoBlockSizeSam;
    int iStereoBlockSizeSam;

    EGUIDesign  eGUIDesign;
    EMeterStyle eMeterStyle;
    bool        bEnableAudioAlerts;
    bool        bEnableOPUS64;

    bool   bJitterBufferOK;
    bool   bEnableIPv6;
    bool   bMuteMeInPersonalMix;
    QMutex MutexDriverReinit;

    // server settings
    int  iServerSockBufNumFrames;
    bool bRawAudioIsSupported;

    // for ping measurement
    QElapsedTimer PreciseTime;

    // for gain or pan rate limiting
    QMutex MutexGainOrPan;
    QTimer TimerGainOrPan;
    int    minGainOrPanId;
    int    maxGainOrPanId;
    int    iCurPingTime;

protected slots:
    void OnHandledSignal ( int sigNum );
    void OnSendProtMessage ( CVector<uint8_t> vecMessage );
    void OnInvalidPacketReceived ( CHostAddress RecHostAddr );

    void OnDetectedCLMessage ( CVector<uint8_t> vecbyMesBodyData, int iRecID, CHostAddress RecHostAddr );

    void OnReqJittBufSize() { CreateServerJitterBufferMessage(); }
    void OnJittBufSizeChanged ( int iNewJitBufSize );
    void OnReqChanInfo() { Channel.SetRemoteInfo ( ChannelInfo ); }
    void OnNewConnection();
    void OnCLDisconnection ( CHostAddress InetAddr )
    {
        if ( InetAddr == Channel.GetAddress() )
        {
            emit Disconnected();
        }
    }
    void OnCLPingReceived ( CHostAddress InetAddr, int iMs );

    void OnSendCLProtMessage ( CHostAddress InetAddr, CVector<uint8_t> vecMessage );

    void OnCLPingWithNumClientsReceived ( CHostAddress InetAddr, int iMs, int iNumClients );

    void OnSndCrdReinitRequest ( int iSndCrdResetType );
    void OnControllerInFaderLevel ( int iChannelIdx, int iValue );
    void OnControllerInPanValue ( int iChannelIdx, int iValue );
    void OnControllerInFaderIsSolo ( int iChannelIdx, bool bIsSolo );
    void OnControllerInFaderIsMute ( int iChannelIdx, bool bIsMute );
    void OnControllerInMuteMyself ( bool bMute );
    void OnClientIDReceived ( int iServerChanID );
    void OnRawAudioSupported();
    void OnMuteStateHasChangedReceived ( int iServerChanID, bool bIsMuted );
    void OnCLChannelLevelListReceived ( CHostAddress InetAddr, CVector<uint16_t> vecLevelList );
    void OnConClientListMesReceived ( CVector<CChannelInfo> vecChanInfo );

signals:
    void ConClientListMesReceived ( CVector<CChannelInfo> vecChanInfo );
    void ChatTextReceived ( QString strChatText );
    void ClientIDReceived ( int iChanID );
    void MuteStateHasChangedReceived ( int iChanID, bool bIsMuted );
    void LicenceRequired ( ELicenceType eLicenceType );
    void VersionAndOSReceived ( COSUtil::EOpSystemType eOSType, QString strVersion );
    void PingTimeReceived ( int iPingTime );
    void RecorderStateReceived ( ERecorderState eRecorderState );

    void CLServerListReceived ( CHostAddress InetAddr, CVector<CServerInfo> vecServerInfo );

    void CLRedServerListReceived ( CHostAddress InetAddr, CVector<CServerInfo> vecServerInfo );

    void CLConnClientsListMesReceived ( CHostAddress InetAddr, CVector<CChannelInfo> vecChanInfo );

    void CLPingTimeWithNumClientsReceived ( CHostAddress InetAddr, int iPingTime, int iNumClients );

    void CLVersionAndOSReceived ( CHostAddress InetAddr, COSUtil::EOpSystemType eOSType, QString strVersion );

    void CLChannelLevelListReceived ( CHostAddress InetAddr, CVector<uint16_t> vecLevelList );

    void Disconnected();
    void SoundDeviceChanged ( QString strError );
    void ControllerInFaderLevel ( int iChannelIdx, int iValue );
    void ControllerInPanValue ( int iChannelIdx, int iValue );
    void ControllerInFaderIsSolo ( int iChannelIdx, bool bIsSolo );
    void ControllerInFaderIsMute ( int iChannelIdx, bool bIsMute );
    void ControllerInMuteMyself ( bool bMute );
    void MidiCCReceived ( int ccNumber );

private slots:
    void OnMidiCCReceived ( int ccNumber );
};
