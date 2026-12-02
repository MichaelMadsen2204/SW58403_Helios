/*
 * test_app_audio_ctrl.c — TST-01, TST-03 og TST-04 (app_audio_ctrl, #12).
 *
 * Integrationstest af politik-laget mod de rigtige services svc_mute, svc_volume og svc_input.
 * Hardwaren er mocks: mock_drv_volctl (volumen), mock_drv_mbexp (U26: input-relæer, −6 dB,
 * output-mute), mock_svc_dac og mock_svc_iostatus (svc_dac og svc_iostatus testes for sig, #15)
 * og mock_drv_time. Dækker inputskift analogt og
 * digitalt med Helios' relæbits, −6 dB, hold og maxInp (TST-03), mute-politikken med user-mute,
 * auto-mute, menu, mute-låsen og failsafe (TST-01, NFR-005) og USB-lock-gaten (TST-04).
 * Skabelon: D333 `tests/test_app_audio_ctrl.c` @ fe1787d.
 */
#include "unity.h"
#include "app/app_audio_ctrl.h"
#include "svc/svc_mute.h"
#include "svc/svc_volume.h"
#include "mock_drv_volctl.h"
#include "mock_drv_mbexp.h"
#include "mock_svc_dac.h"
#include "mock_svc_iostatus.h"
#include "mock_drv_time.h"

static uint32_t s_now;

/* Main-loopets rækkefølge: svc_volume, svc_mute, app_audio_ctrl. Ét tick pr. ms. */
static void Loop(uint32_t ms)
{
    for (uint32_t i = 0u; i < ms; i++)
    {
        MockDrvTime_SetMs(s_now);
        SvcVolume_Tick();
        SvcMute_Tick();
        AppAudioCtrl_Tick();
        s_now++;
    }
}

static uint8_t Relays(void)
{
    return (uint8_t)(MockDrvMbexp_GetByte0() & DRVMBEXP_INPUT_MASK);
}

static AppAudioCtrl_State_t State(void)
{
    AppAudioCtrl_State_t st;
    AppAudioCtrl_GetState(&st);
    return st;
}

/* Vælg inp og spil på level, når holdet er udløbet. */
static void Playing(uint8_t inp, uint8_t level)
{
    TEST_ASSERT_EQUAL(APPAUDIO_OK, AppAudioCtrl_SetInput(inp));
    Loop(300u);                             /* skift og kort hold (niveau 0) */
    if (level > 0u)
    {
        TEST_ASSERT_EQUAL(APPAUDIO_OK, AppAudioCtrl_SetVolume(level));
        Loop(100u);
    }
    TEST_ASSERT_EQUAL_UINT8(inp, State().input);
    TEST_ASSERT_FALSE(State().inputMuted);
}

static void SetAv(uint8_t mask)
{
    AppAudioCtrl_Settings_t s = { mask, { 0u, 0u, 0u, 0u, 0u, 0u }, true };
    TEST_ASSERT_EQUAL(APPAUDIO_OK, AppAudioCtrl_SetSettings(&s));
}

/* Har mbexp fået en INPUT_RELAY-skrivning fra kald nr. from (0-baseret)? */
static bool RelayWrittenSince(uint32_t from)
{
    for (uint32_t i = from; i < MockDrvMbexp_GetCallCount(); i++)
    {
        if (MockDrvMbexp_GetCall(i).op == MOCKDRVMBEXP_OP_INPUT_RELAY)
        {
            return true;
        }
    }
    return false;
}

static uint32_t Minus6dbWritesSince(uint32_t from)
{
    uint32_t n = 0u;
    for (uint32_t i = from; i < MockDrvMbexp_GetCallCount(); i++)
    {
        if (MockDrvMbexp_GetCall(i).op == MOCKDRVMBEXP_OP_MINUS6DB)
        {
            n++;
        }
    }
    return n;
}

void setUp(void)
{
    s_now = 1000u;
    MockDrvTime_Reset();
    MockDrvTime_SetMs(s_now);
    MockDrvVolctl_Reset();
    MockDrvMbexp_Reset();
    MockSvcDac_Reset();
    MockSvcIostatus_Reset();
    SvcVolume_Init();
    AppAudioCtrl_Init();
    MockSvcIostatus_SetModules(true, true);
    AppAudioCtrl_SetReady(true);
}

void tearDown(void) {}

/* ---------------------------------------------------------------- inputvalg (FR-207, §9.23) */

void test_AppAudio_SetInputRejectedBeforeReady(void)
{
    AppAudioCtrl_SetReady(false);
    TEST_ASSERT_EQUAL(APPAUDIO_REJECTED, AppAudioCtrl_SetInput(1u));
}

void test_AppAudio_SetInputRejectsInputsMissingInModules(void)
{
    MockSvcIostatus_SetModules(false, false);

    TEST_ASSERT_EQUAL(APPAUDIO_REJECTED, AppAudioCtrl_SetInput(6u));    /* phono mangler */
    TEST_ASSERT_EQUAL(APPAUDIO_REJECTED, AppAudioCtrl_SetInput(7u));    /* DAC mangler */
    TEST_ASSERT_EQUAL(APPAUDIO_REJECTED, AppAudioCtrl_SetInput(0u));
    TEST_ASSERT_EQUAL(APPAUDIO_REJECTED, AppAudioCtrl_SetInput(12u));
    TEST_ASSERT_EQUAL(APPAUDIO_OK, AppAudioCtrl_SetInput(5u));
}

void test_AppAudio_MaxInpFromModules(void)
{
    MockSvcIostatus_SetModules(false, false);
    TEST_ASSERT_EQUAL_UINT8(5u, State().maxInp);
    MockSvcIostatus_SetModules(true, false);
    TEST_ASSERT_EQUAL_UINT8(6u, State().maxInp);
    MockSvcIostatus_SetModules(false, true);
    TEST_ASSERT_EQUAL_UINT8(11u, State().maxInp);
}

void test_AppAudio_ReselectDoesNothing(void)
{
    Playing(2u, 20u);
    const uint32_t mbexp = MockDrvMbexp_GetCallCount();
    const uint32_t volctl = MockDrvVolctl_GetWriteCount();

    TEST_ASSERT_EQUAL(APPAUDIO_OK, AppAudioCtrl_SetInput(2u));
    Loop(100u);

    TEST_ASSERT_EQUAL_UINT32(mbexp, MockDrvMbexp_GetCallCount());
    TEST_ASSERT_EQUAL_UINT32(volctl, MockDrvVolctl_GetWriteCount());
    TEST_ASSERT_FALSE(State().inputMuted);
}

/* ---------------------------------------------------------------- inputskift (TST-03) */

void test_AppAudio_AnalogSwitchOpensRelaysAndClosesNewAfterLongHold(void)
{
    Playing(1u, 20u);
    TEST_ASSERT_EQUAL_HEX8(0x01u, Relays());

    TEST_ASSERT_EQUAL(APPAUDIO_OK, AppAudioCtrl_SetInput(2u));
    Loop(50u);
    TEST_ASSERT_EQUAL_HEX8(0x00u, Relays());     /* mutet med åbne relæer */
    TEST_ASSERT_TRUE(State().inputMuted);

    Loop(1900u);                                 /* niveau > 0: holdet er 2000 ms */
    TEST_ASSERT_EQUAL_HEX8(0x00u, Relays());

    Loop(200u);
    TEST_ASSERT_EQUAL_HEX8(0x02u, Relays());     /* FR-201: input 2 = bit 1 */
    TEST_ASSERT_FALSE(State().inputMuted);
}

void test_AppAudio_Minus6dBFollowsInputs4And5(void)
{
    Playing(4u, 20u);
    TEST_ASSERT_EQUAL_HEX8(DRVMBEXP_MINUS6DB_BIT, MockDrvMbexp_GetByte2());
    TEST_ASSERT_EQUAL_HEX8(0x08u, Relays());

    TEST_ASSERT_EQUAL(APPAUDIO_OK, AppAudioCtrl_SetInput(5u));
    Loop(2200u);
    TEST_ASSERT_EQUAL_HEX8(DRVMBEXP_MINUS6DB_BIT, MockDrvMbexp_GetByte2());

    TEST_ASSERT_EQUAL(APPAUDIO_OK, AppAudioCtrl_SetInput(3u));
    Loop(2200u);
    TEST_ASSERT_EQUAL_HEX8(0x00u, MockDrvMbexp_GetByte2());
    TEST_ASSERT_EQUAL_HEX8(0x04u, Relays());
}

void test_AppAudio_HoldIsShortAtLevel0AndStaysAutoMuted(void)
{
    Playing(1u, 0u);
    TEST_ASSERT_TRUE(State().autoMuted);

    TEST_ASSERT_EQUAL(APPAUDIO_OK, AppAudioCtrl_SetInput(2u));
    Loop(50u);
    TEST_ASSERT_TRUE(State().inputMuted);
    Loop(200u);                                  /* TIM-08: 200 ms ved niveau 0 */
    TEST_ASSERT_FALSE(State().inputMuted);
    TEST_ASSERT_EQUAL_HEX8(0x00u, Relays());     /* FR-202: ingen unmute ved niveau 0 */
    TEST_ASSERT_TRUE(State().autoMuted);
}

void test_AppAudio_AvInputHoldsLongAndUnmutesAtLevel0WithIndex66(void)
{
    SetAv(APPAUDIO_AV_INP3);
    Playing(1u, 0u);

    TEST_ASSERT_EQUAL(APPAUDIO_OK, AppAudioCtrl_SetInput(3u));
    Loop(300u);
    TEST_ASSERT_TRUE(State().inputMuted);        /* AV: langt hold, også ved niveau 0 */
    Loop(2000u);

    TEST_ASSERT_EQUAL_HEX8(0x04u, Relays());
    TEST_ASSERT_FALSE(State().autoMuted);
    TEST_ASSERT_TRUE(State().isAv);
    TEST_ASSERT_EQUAL_UINT8(66u, SvcVolume_GetIndex(SVCVOLUME_CH_LEFT));   /* FR-355 */
}

void test_AppAudio_AnalogToSpdifSelectsDacAndUnmutesAfterHold(void)
{
    Playing(1u, 20u);

    TEST_ASSERT_EQUAL(APPAUDIO_OK, AppAudioCtrl_SetInput(8u));
    Loop(50u);
    TEST_ASSERT_EQUAL_UINT8(8u, MockSvcDac_GetLastSelected());
    TEST_ASSERT_EQUAL_HEX8(0x00u, Relays());
    TEST_ASSERT_TRUE(MockSvcDac_IsChannelMuted());

    Loop(2100u);
    TEST_ASSERT_EQUAL_HEX8(0x40u, Relays());     /* FR-201: digitale inputs deler bit 6 */
    TEST_ASSERT_FALSE(MockSvcDac_IsChannelMuted());
}

/* FR-202: digital → digital uden analog mute (ingen relæ- eller volumenskrivning), men med hold. */
void test_AppAudio_DigitalToDigitalSkipsAnalogMuteButHolds(void)
{
    Playing(8u, 20u);
    const uint32_t mbexp = MockDrvMbexp_GetCallCount();
    const uint32_t volctl = MockDrvVolctl_GetWriteCount();

    TEST_ASSERT_EQUAL(APPAUDIO_OK, AppAudioCtrl_SetInput(9u));
    Loop(100u);

    TEST_ASSERT_FALSE(RelayWrittenSince(mbexp));
    TEST_ASSERT_EQUAL_UINT32(volctl, MockDrvVolctl_GetWriteCount());
    TEST_ASSERT_EQUAL_HEX8(0x40u, Relays());
    TEST_ASSERT_EQUAL_UINT8(9u, MockSvcDac_GetLastSelected());
    TEST_ASSERT_TRUE(MockSvcDac_IsChannelMuted());
    TEST_ASSERT_TRUE(State().inputMuted);
    TEST_ASSERT_EQUAL(APPAUDIO_REJECTED, AppAudioCtrl_VolumeStep(true));   /* under holdet */

    Loop(2000u);
    TEST_ASSERT_FALSE(MockSvcDac_IsChannelMuted());
    TEST_ASSERT_FALSE(State().inputMuted);
}

void test_AppAudio_LatestInputWins(void)
{
    Playing(1u, 20u);
    const uint32_t mbexp = MockDrvMbexp_GetCallCount();

    TEST_ASSERT_EQUAL(APPAUDIO_OK, AppAudioCtrl_SetInput(2u));
    TEST_ASSERT_EQUAL(APPAUDIO_OK, AppAudioCtrl_SetInput(3u));
    Loop(2200u);

    TEST_ASSERT_EQUAL_UINT8(3u, State().input);
    TEST_ASSERT_EQUAL_HEX8(0x04u, Relays());
    TEST_ASSERT_EQUAL_UINT32(1u, Minus6dbWritesSince(mbexp));   /* ét skift, ikke to */
}

/* Et analogt valg lige efter, at et digitalt skift er startet: relæerne må ikke skifte uden mute. */
void test_AppAudio_AnalogRequestDuringDigitalSwitchStillMutes(void)
{
    Playing(8u, 20u);
    const uint32_t mbexp = MockDrvMbexp_GetCallCount();
    const uint32_t selects = MockSvcDac_GetSelectCount();

    TEST_ASSERT_EQUAL(APPAUDIO_OK, AppAudioCtrl_SetInput(9u));
    Loop(1u);                                    /* svc_mute har taget den digitale transition */
    TEST_ASSERT_EQUAL(APPAUDIO_OK, AppAudioCtrl_SetInput(2u));
    Loop(2300u);

    TEST_ASSERT_EQUAL_UINT8(2u, State().input);
    TEST_ASSERT_EQUAL_HEX8(0x02u, Relays());
    TEST_ASSERT_EQUAL_UINT32(selects, MockSvcDac_GetSelectCount());   /* input 9 blev aldrig valgt */
    TEST_ASSERT_TRUE(MockDrvMbexp_GetCallCount() > mbexp);
    MockDrvMbexp_Call_t first = { MOCKDRVMBEXP_OP_MINUS6DB, 0u, 0u };
    for (uint32_t i = mbexp; i < MockDrvMbexp_GetCallCount(); i++)
    {
        if (MockDrvMbexp_GetCall(i).op == MOCKDRVMBEXP_OP_INPUT_RELAY)
        {
            first = MockDrvMbexp_GetCall(i);
            break;
        }
    }
    TEST_ASSERT_EQUAL(MOCKDRVMBEXP_OP_INPUT_RELAY, first.op);
    TEST_ASSERT_EQUAL_HEX8(0x00u, first.value);  /* første relæskrivning åbner (mute) */
}

void test_AppAudio_AnalogSwitchCancelsDacSelect(void)
{
    Playing(8u, 20u);
    const uint32_t cancels = MockSvcDac_GetCancelCount();

    TEST_ASSERT_EQUAL(APPAUDIO_OK, AppAudioCtrl_SetInput(1u));
    Loop(2200u);

    TEST_ASSERT_TRUE(MockSvcDac_GetCancelCount() > cancels);
}

/* ---------------------------------------------------------------- volumen (FR-202, FR-305, FR-355) */

void test_AppAudio_VolumeRejectedDuringSwitchAndHold(void)
{
    Playing(1u, 20u);

    TEST_ASSERT_EQUAL(APPAUDIO_OK, AppAudioCtrl_SetInput(2u));
    TEST_ASSERT_EQUAL(APPAUDIO_REJECTED, AppAudioCtrl_VolumeStep(true));   /* bestilt */
    Loop(50u);
    TEST_ASSERT_EQUAL(APPAUDIO_REJECTED, AppAudioCtrl_VolumeStep(true));   /* hold */
    TEST_ASSERT_EQUAL(APPAUDIO_REJECTED, AppAudioCtrl_SetVolume(10u));
    Loop(2100u);
    TEST_ASSERT_EQUAL(APPAUDIO_OK, AppAudioCtrl_VolumeStep(true));
}

void test_AppAudio_VolumeRejectedOnAvButMuteAllowed(void)
{
    SetAv(APPAUDIO_AV_INP4);
    Playing(1u, 0u);
    TEST_ASSERT_EQUAL(APPAUDIO_OK, AppAudioCtrl_SetInput(4u));
    Loop(2300u);                                 /* AV: langt hold */

    TEST_ASSERT_EQUAL(APPAUDIO_REJECTED, AppAudioCtrl_VolumeStep(true));
    TEST_ASSERT_EQUAL(APPAUDIO_REJECTED, AppAudioCtrl_SetVolume(10u));
    TEST_ASSERT_EQUAL(APPAUDIO_OK, AppAudioCtrl_ToggleUserMute());   /* FR-310: AV ved niveau 0 */
    Loop(100u);
    TEST_ASSERT_TRUE(State().userMuted);
    TEST_ASSERT_TRUE(State().muteIndicated);     /* AV er ikke stilhed (D333 #174) */
}

void test_AppAudio_LevelZeroAutoMutesAndVolUpUnmutes(void)
{
    Playing(1u, 1u);
    TEST_ASSERT_EQUAL_HEX8(0x01u, Relays());

    TEST_ASSERT_EQUAL(APPAUDIO_OK, AppAudioCtrl_VolumeStep(false));
    Loop(100u);
    TEST_ASSERT_EQUAL_HEX8(0x00u, Relays());
    TEST_ASSERT_TRUE(State().autoMuted);
    TEST_ASSERT_FALSE(State().userMuted);        /* auto-mute er ikke user-mute */

    TEST_ASSERT_EQUAL(APPAUDIO_OK, AppAudioCtrl_VolumeStep(true));
    Loop(100u);
    TEST_ASSERT_EQUAL_HEX8(0x01u, Relays());
    TEST_ASSERT_FALSE(State().autoMuted);
}

void test_AppAudio_VolDownNeverUnmutesUserMuteVolUpDoes(void)
{
    Playing(1u, 20u);
    TEST_ASSERT_EQUAL(APPAUDIO_OK, AppAudioCtrl_ToggleUserMute());
    Loop(100u);
    TEST_ASSERT_EQUAL_HEX8(0x00u, Relays());

    TEST_ASSERT_EQUAL(APPAUDIO_OK, AppAudioCtrl_VolumeStep(false));
    Loop(100u);
    TEST_ASSERT_TRUE(State().userMuted);
    TEST_ASSERT_EQUAL_HEX8(0x00u, Relays());

    TEST_ASSERT_EQUAL(APPAUDIO_OK, AppAudioCtrl_VolumeStep(true));
    Loop(100u);
    TEST_ASSERT_FALSE(State().userMuted);
    TEST_ASSERT_EQUAL_HEX8(0x01u, Relays());
}

/* ---------------------------------------------------------------- user-mute (FR-310, §9.13) */

void test_AppAudio_ToggleUserMuteRejectedAtLevel0OffAv(void)
{
    Playing(1u, 0u);
    TEST_ASSERT_EQUAL(APPAUDIO_REJECTED, AppAudioCtrl_ToggleUserMute());
}

void test_AppAudio_UserMuteOnDigitalMutesRelaysAndDac(void)
{
    Playing(8u, 20u);
    TEST_ASSERT_FALSE(MockSvcDac_IsChannelMuted());

    TEST_ASSERT_EQUAL(APPAUDIO_OK, AppAudioCtrl_ToggleUserMute());
    Loop(100u);
    TEST_ASSERT_EQUAL_HEX8(0x00u, Relays());
    TEST_ASSERT_TRUE(MockSvcDac_IsChannelMuted());
    TEST_ASSERT_TRUE(State().muteIndicated);

    TEST_ASSERT_EQUAL(APPAUDIO_OK, AppAudioCtrl_ToggleUserMute());
    Loop(100u);
    TEST_ASSERT_EQUAL_HEX8(0x40u, Relays());
    TEST_ASSERT_FALSE(MockSvcDac_IsChannelMuted());
}

/* §9.13 (set i marken på 1.0): user-mute holder ved skift mellem digitale inputs. */
void test_AppAudio_UserMuteHoldsAcrossSpdifSwitch(void)
{
    Playing(8u, 20u);
    TEST_ASSERT_EQUAL(APPAUDIO_OK, AppAudioCtrl_ToggleUserMute());
    Loop(100u);

    TEST_ASSERT_EQUAL(APPAUDIO_OK, AppAudioCtrl_SetInput(9u));
    Loop(2500u);

    TEST_ASSERT_EQUAL_UINT8(9u, State().input);
    TEST_ASSERT_TRUE(MockSvcDac_IsChannelMuted());
    TEST_ASSERT_EQUAL_HEX8(0x00u, Relays());
    TEST_ASSERT_TRUE(State().userMuted);
}

/* ---------------------------------------------------------------- menu (FR-314) */

void test_AppAudio_MenuEntryMutesAndExitUnmutes(void)
{
    Playing(1u, 20u);

    AppAudioCtrl_MenuEntry();
    Loop(100u);
    TEST_ASSERT_EQUAL_HEX8(0x00u, Relays());

    AppAudioCtrl_MenuExit();
    Loop(100u);
    TEST_ASSERT_EQUAL_HEX8(0x01u, Relays());
    TEST_ASSERT_FALSE(State().userMuted);
}

void test_AppAudio_MenuExitRespectsUserMuteAtEntry(void)
{
    Playing(1u, 20u);
    TEST_ASSERT_EQUAL(APPAUDIO_OK, AppAudioCtrl_ToggleUserMute());
    Loop(100u);

    AppAudioCtrl_MenuEntry();
    AppAudioCtrl_MenuExit();
    Loop(100u);

    TEST_ASSERT_TRUE(State().userMuted);
    TEST_ASSERT_EQUAL_HEX8(0x00u, Relays());
}

void test_AppAudio_MenuExitAtLevel0StaysAutoMuted(void)
{
    Playing(1u, 20u);
    AppAudioCtrl_MenuEntry();
    Loop(100u);
    TEST_ASSERT_EQUAL(APPAUDIO_OK, AppAudioCtrl_SetVolume(0u));
    Loop(100u);

    AppAudioCtrl_MenuExit();
    Loop(100u);

    TEST_ASSERT_EQUAL_HEX8(0x00u, Relays());
    TEST_ASSERT_TRUE(State().autoMuted);
    TEST_ASSERT_FALSE(State().userMuted);
}

void test_AppAudio_MenuExitReappliesChangedLevelMatch(void)
{
    Playing(1u, 20u);
    const uint8_t before = SvcVolume_GetIndex(SVCVOLUME_CH_LEFT);

    AppAudioCtrl_MenuEntry();
    Loop(100u);
    AppAudioCtrl_Settings_t s = { 0u, { 4u, 0u, 0u, 0u, 0u, 0u }, true };
    TEST_ASSERT_EQUAL(APPAUDIO_OK, AppAudioCtrl_SetSettings(&s));
    AppAudioCtrl_MenuExit();
    Loop(100u);

    TEST_ASSERT_EQUAL_UINT8((uint8_t)(before + 4u), SvcVolume_GetIndex(SVCVOLUME_CH_LEFT));
}

/* ---------------------------------------------------------------- auto-politik */

void test_AppAudio_AutoMuteSelfHealsWhenInputBecomesAv(void)
{
    Playing(3u, 0u);
    TEST_ASSERT_TRUE(State().autoMuted);

    SetAv(APPAUDIO_AV_INP3);
    Loop(100u);

    TEST_ASSERT_FALSE(State().autoMuted);
    TEST_ASSERT_EQUAL_HEX8(0x04u, Relays());
}

/* D333 #205: et sluk i en åben menu må ikke efterlade menu-gaten, så politikken er død. */
void test_AppAudio_SetReadyFalseResetsMenuGate(void)
{
    Playing(3u, 0u);
    AppAudioCtrl_MenuEntry();
    AppAudioCtrl_SetReady(false);
    SvcMute_Abort();
    AppAudioCtrl_SetReady(true);

    SetAv(APPAUDIO_AV_INP3);
    Loop(100u);

    TEST_ASSERT_FALSE(State().autoMuted);
}

void test_AppAudio_DacTickOnlyWhileReady(void)
{
    AppAudioCtrl_SetReady(false);
    Loop(10u);
    TEST_ASSERT_EQUAL_UINT32(0u, MockSvcDac_GetTickCount());

    AppAudioCtrl_SetReady(true);
    Loop(10u);
    TEST_ASSERT_EQUAL_UINT32(10u, MockSvcDac_GetTickCount());
}

/* ---------------------------------------------------------------- USB-lock-gate (TST-04, FR-404) */

void test_AppAudio_UsbLockGateAllFourCombinationsWhilePlaying(void)
{
    Playing(7u, 20u);
    TEST_ASSERT_EQUAL_HEX8(0x40u, Relays());
    TEST_ASSERT_TRUE(MockSvcDac_IsChannelMuted());   /* intet kabel, ingen lock */

    MockSvcDac_SetStatus(true, true);
    Loop(5u);
    TEST_ASSERT_FALSE(MockSvcDac_IsChannelMuted());

    MockSvcDac_SetStatus(true, false);               /* lock tabt under afspilning */
    Loop(5u);
    TEST_ASSERT_TRUE(MockSvcDac_IsChannelMuted());

    MockSvcDac_SetStatus(true, true);
    Loop(5u);
    TEST_ASSERT_FALSE(MockSvcDac_IsChannelMuted());

    MockSvcDac_SetStatus(false, true);               /* kablet ud */
    Loop(5u);
    TEST_ASSERT_TRUE(MockSvcDac_IsChannelMuted());

    MockSvcDac_SetStatus(false, false);
    Loop(5u);
    TEST_ASSERT_TRUE(MockSvcDac_IsChannelMuted());
}

void test_AppAudio_SpdifNeedsNoLockUsbDoes(void)
{
    Playing(7u, 20u);
    TEST_ASSERT_TRUE(MockSvcDac_IsChannelMuted());

    TEST_ASSERT_EQUAL(APPAUDIO_OK, AppAudioCtrl_SetInput(8u));
    Loop(2200u);
    TEST_ASSERT_FALSE(MockSvcDac_IsChannelMuted());  /* S/PDIF: DAC'ens automute klarer det */

    TEST_ASSERT_EQUAL(APPAUDIO_OK, AppAudioCtrl_SetInput(7u));
    Loop(2200u);
    TEST_ASSERT_TRUE(MockSvcDac_IsChannelMuted());   /* USB uden kabel og lock */

    MockSvcDac_SetStatus(true, true);
    Loop(5u);
    TEST_ASSERT_FALSE(MockSvcDac_IsChannelMuted());
}

void test_AppAudio_UsbLockDoesNotUnmuteDuringHold(void)
{
    Playing(8u, 20u);
    MockSvcDac_SetStatus(true, true);

    TEST_ASSERT_EQUAL(APPAUDIO_OK, AppAudioCtrl_SetInput(7u));
    Loop(1500u);
    TEST_ASSERT_TRUE(MockSvcDac_IsChannelMuted());   /* holdet er ikke udløbet */

    Loop(700u);
    TEST_ASSERT_FALSE(MockSvcDac_IsChannelMuted());
}

/* §9.19: mens et fejlet DAC-valg venter, står DAC'en på det gamle input; gaten er lukket. */
void test_AppAudio_GateClosedWhileDacSelectPending(void)
{
    MockSvcDac_SetSelectReturn(SVCDAC_ERR_DRIVER);
    Playing(8u, 20u);
    TEST_ASSERT_TRUE(MockSvcDac_IsChannelMuted());
    TEST_ASSERT_EQUAL_HEX8(0x40u, Relays());

    MockSvcDac_SetSelectPending(false);              /* gen-forsøget lykkedes */
    Loop(5u);
    TEST_ASSERT_FALSE(MockSvcDac_IsChannelMuted());
}

/* ---------------------------------------------------------------- failsafe (NFR-005) */

void test_AppAudio_VolumeFaultEndsMutedReportsAndRecovers(void)
{
    Playing(1u, 20u);
    TEST_ASSERT_FALSE(AppAudioCtrl_TakeFault());

    MockDrvVolctl_SetReturnValue(DRVVOLCTL_ERR_I2C);
    TEST_ASSERT_EQUAL(APPAUDIO_OK, AppAudioCtrl_VolumeStep(true));
    Loop(100u);

    TEST_ASSERT_EQUAL_HEX8(0x00u, Relays());     /* ender mutet */
    TEST_ASSERT_TRUE(SvcMute_IsFailsafeMuted());
    TEST_ASSERT_TRUE(AppAudioCtrl_TakeFault());  /* rapporteret opad, læs og ryd */
    TEST_ASSERT_FALSE(AppAudioCtrl_TakeFault());

    MockDrvVolctl_SetReturnValue(DRVVOLCTL_OK);  /* forbigående fejl */
    TEST_ASSERT_EQUAL(APPAUDIO_OK, AppAudioCtrl_VolumeStep(true));
    Loop(100u);
    TEST_ASSERT_EQUAL_HEX8(0x01u, Relays());
    TEST_ASSERT_FALSE(SvcMute_IsFailsafeMuted());
}

void test_AppAudio_RelayWriteErrorIsReported(void)
{
    Playing(1u, 20u);
    MockDrvMbexp_SetReturnValue(DRVMBEXP_ERR_I2C_TRANSIENT);

    TEST_ASSERT_EQUAL(APPAUDIO_OK, AppAudioCtrl_ToggleUserMute());
    Loop(100u);

    TEST_ASSERT_TRUE(AppAudioCtrl_TakeFault());
    TEST_ASSERT_EQUAL_HEX8(0x00u, Relays());     /* shadowen: flushes ved næste skrivning */
}

/* D333 #231: fejler −6 dB-skrivningen, må relæet ikke lukkes, før −6 dB er skrevet, ellers
   spiller input 4 6 dB for højt. Unmuten skriver −6 dB igen først. */
void test_AppAudio_FailedMinus6dbIsRewrittenBeforeRelayCloses(void)
{
    Playing(1u, 20u);
    const uint32_t mark = MockDrvMbexp_GetCallCount();
    MockDrvMbexp_FailOnNthCall(mark + 2u, DRVMBEXP_ERR_I2C_TRANSIENT);   /* 1: åbn, 2: −6 dB */

    TEST_ASSERT_EQUAL(APPAUDIO_OK, AppAudioCtrl_SetInput(4u));
    Loop(2300u);

    TEST_ASSERT_EQUAL(MOCKDRVMBEXP_OP_MINUS6DB, MockDrvMbexp_GetCall(mark + 1u).op);
    TEST_ASSERT_TRUE(AppAudioCtrl_TakeFault());  /* den fejlede skrivning er rapporteret */
    TEST_ASSERT_EQUAL(MOCKDRVMBEXP_OP_MINUS6DB, MockDrvMbexp_GetCall(mark + 2u).op);     /* igen */
    TEST_ASSERT_EQUAL(MOCKDRVMBEXP_OP_INPUT_RELAY, MockDrvMbexp_GetCall(mark + 3u).op);  /* så luk */
    TEST_ASSERT_EQUAL_HEX8(0x08u, Relays());
    TEST_ASSERT_EQUAL_HEX8(DRVMBEXP_MINUS6DB_BIT, MockDrvMbexp_GetByte2());
}

/* Kan −6 dB stadig ikke skrives, forbliver der mutet på niveau 0, og fejlen rapporteres (NFR-005).
   Brugerens næste unmute prøver igen. */
void test_AppAudio_PersistentMinus6dbFailureKeepsMuted(void)
{
    Playing(1u, 20u);
    MockDrvMbexp_SetOpReturn(MOCKDRVMBEXP_OP_MINUS6DB, DRVMBEXP_ERR_I2C_PERMANENT);

    TEST_ASSERT_EQUAL(APPAUDIO_OK, AppAudioCtrl_SetInput(4u));
    Loop(2300u);

    TEST_ASSERT_EQUAL_HEX8(0x00u, Relays());     /* relæet er ikke lukket */
    TEST_ASSERT_TRUE(SvcMute_IsUnmuteFailed());
    TEST_ASSERT_EQUAL_UINT8(0u, SvcVolume_GetIndex(SVCVOLUME_CH_LEFT));   /* niveauet står på 0 */
    TEST_ASSERT_TRUE(AppAudioCtrl_TakeFault());

    MockDrvMbexp_SetOpReturn(MOCKDRVMBEXP_OP_MINUS6DB, DRVMBEXP_OK);
    TEST_ASSERT_EQUAL(APPAUDIO_OK, AppAudioCtrl_ToggleUserMute());   /* brugeren prøver igen */
    Loop(100u);

    TEST_ASSERT_EQUAL_HEX8(0x08u, Relays());
    TEST_ASSERT_EQUAL_HEX8(DRVMBEXP_MINUS6DB_BIT, MockDrvMbexp_GetByte2());
    TEST_ASSERT_FALSE(SvcMute_IsUnmuteFailed());
    TEST_ASSERT_FALSE(AppAudioCtrl_TakeFault());
}

/* Et sluk før post-actionen må ikke efterlade et ventende skift, der spærrer volumen. */
void test_AppAudio_SetReadyFalseClearsPendingSwitch(void)
{
    Playing(1u, 20u);
    TEST_ASSERT_EQUAL(APPAUDIO_OK, AppAudioCtrl_SetInput(2u));
    AppAudioCtrl_SetReady(false);                /* STOPPING-indgangen */
    SvcMute_Abort();
    AppAudioCtrl_SetReady(true);
    Loop(10u);

    TEST_ASSERT_FALSE(State().inputMuted);
    TEST_ASSERT_EQUAL(APPAUDIO_OK, AppAudioCtrl_VolumeStep(true));
}

/* En fejlet DAC-kanal-skrivning rapporteres og prøves igen (kontrakten i svc_dac.h). */
void test_AppAudio_DacMuteFailureIsReportedAndRetried(void)
{
    MockSvcDac_SetStatus(true, true);
    Playing(7u, 20u);
    TEST_ASSERT_FALSE(MockSvcDac_IsChannelMuted());

    MockSvcDac_SetMuteReturn(SVCDAC_ERR_DRIVER);
    MockSvcDac_SetStatus(true, false);           /* lock tabt */
    Loop(5u);
    TEST_ASSERT_TRUE(AppAudioCtrl_TakeFault());
    TEST_ASSERT_FALSE(MockSvcDac_IsChannelMuted());

    MockSvcDac_SetMuteReturn(SVCDAC_OK);
    Loop(SVCMUTE_T_DAC_RETRY_MS + 10u);
    TEST_ASSERT_TRUE(MockSvcDac_IsChannelMuted());
}

/* Før første SetInput er intet input valgt: ingen relæskrivning og ingen falsk fejl. */
void test_AppAudio_NoRelayCloseBeforeFirstInput(void)
{
    Loop(50u);                                   /* niveau 0: auto-mute */
    TEST_ASSERT_TRUE(State().autoMuted);
    TEST_ASSERT_EQUAL(APPAUDIO_OK, AppAudioCtrl_SetVolume(10u));   /* vol-op: auto-unmute */
    Loop(200u);

    for (uint32_t i = 0u; i < MockDrvMbexp_GetCallCount(); i++)
    {
        const MockDrvMbexp_Call_t c = MockDrvMbexp_GetCall(i);
        TEST_ASSERT_FALSE((c.op == MOCKDRVMBEXP_OP_INPUT_RELAY) && (c.value != 0u));
    }
    TEST_ASSERT_FALSE(AppAudioCtrl_TakeFault());
}

/* ---------------------------------------------------------------- mute-lås (§9.32) */

void test_AppAudio_MuteLockHoldsOutputMuteThroughUnmutesAndSwitches(void)
{
    Playing(1u, 20u);
    SvcMute_LockMuted();
    TEST_ASSERT_EQUAL_HEX8(0x00u, MockDrvMbexp_GetByte0() & DRVMBEXP_OUTPUT_UNMUTE_BIT);

    TEST_ASSERT_EQUAL(APPAUDIO_OK, AppAudioCtrl_ToggleUserMute());
    Loop(100u);
    TEST_ASSERT_EQUAL(APPAUDIO_OK, AppAudioCtrl_ToggleUserMute());
    Loop(100u);
    TEST_ASSERT_EQUAL(APPAUDIO_OK, AppAudioCtrl_SetInput(2u));
    Loop(2500u);

    TEST_ASSERT_EQUAL_HEX8(0x00u, MockDrvMbexp_GetByte0());   /* output-mute og åbne relæer */
    TEST_ASSERT_EQUAL_UINT8(2u, State().input);                /* skiftet sker stadig */
}

/* ---------------------------------------------------------------- DAC-status (#15, FR-403) */

void test_AppAudio_ForwardsDacSampleFromIostatusToSvcDac(void)
{
    MockSvcIostatus_PushDacSample(0x2105u, DRVDACEXP_ERR_I2C_PERMANENT);
    Loop(1u);
    TEST_ASSERT_EQUAL_UINT32(1u, MockSvcDac_GetUpdateCount());
    TEST_ASSERT_EQUAL_HEX16(0x2105u, MockSvcDac_GetLastRaw());
    TEST_ASSERT_EQUAL(DRVDACEXP_ERR_I2C_PERMANENT, MockSvcDac_GetLastReadStatus());
    Loop(10u);
    TEST_ASSERT_EQUAL_UINT32(1u, MockSvcDac_GetUpdateCount());   /* én prøve, ét kald */
}

void test_AppAudio_DacStatusReadOnlyOnDigitalInput(void)
{
    /* Niveau 0, så hvert skift får det korte hold og er færdigt inden for Playing's 300 ms. */
    Playing(2u, 0u);
    TEST_ASSERT_FALSE(MockSvcIostatus_GetDigitalInputActive());
    Playing(8u, 0u);
    TEST_ASSERT_TRUE(MockSvcIostatus_GetDigitalInputActive());
    Playing(1u, 0u);
    TEST_ASSERT_FALSE(MockSvcIostatus_GetDigitalInputActive());
}

void test_AppAudio_DacNotInstalledKeepsChannelUntouchedWithoutFault(void)
{
    MockSvcDac_SetInstalled(false);                       /* init fejlede; E31 kommer fra svc_dac */
    Playing(8u, 0u);
    TEST_ASSERT_EQUAL(APPAUDIO_OK, AppAudioCtrl_SetVolume(20u));   /* unmute: gaten evalueres */
    Loop(3000u);
    TEST_ASSERT_EQUAL_UINT32(0u, MockSvcDac_GetSetMuteCount());
    TEST_ASSERT_FALSE(AppAudioCtrl_TakeFault());
}

int main(void)
{
    UNITY_BEGIN();
    /* inputvalg */
    RUN_TEST(test_AppAudio_SetInputRejectedBeforeReady);
    RUN_TEST(test_AppAudio_SetInputRejectsInputsMissingInModules);
    RUN_TEST(test_AppAudio_MaxInpFromModules);
    RUN_TEST(test_AppAudio_ReselectDoesNothing);
    /* inputskift */
    RUN_TEST(test_AppAudio_AnalogSwitchOpensRelaysAndClosesNewAfterLongHold);
    RUN_TEST(test_AppAudio_Minus6dBFollowsInputs4And5);
    RUN_TEST(test_AppAudio_HoldIsShortAtLevel0AndStaysAutoMuted);
    RUN_TEST(test_AppAudio_AvInputHoldsLongAndUnmutesAtLevel0WithIndex66);
    RUN_TEST(test_AppAudio_AnalogToSpdifSelectsDacAndUnmutesAfterHold);
    RUN_TEST(test_AppAudio_DigitalToDigitalSkipsAnalogMuteButHolds);
    RUN_TEST(test_AppAudio_LatestInputWins);
    RUN_TEST(test_AppAudio_AnalogRequestDuringDigitalSwitchStillMutes);
    RUN_TEST(test_AppAudio_AnalogSwitchCancelsDacSelect);
    /* volumen */
    RUN_TEST(test_AppAudio_VolumeRejectedDuringSwitchAndHold);
    RUN_TEST(test_AppAudio_VolumeRejectedOnAvButMuteAllowed);
    RUN_TEST(test_AppAudio_LevelZeroAutoMutesAndVolUpUnmutes);
    RUN_TEST(test_AppAudio_VolDownNeverUnmutesUserMuteVolUpDoes);
    /* user-mute */
    RUN_TEST(test_AppAudio_ToggleUserMuteRejectedAtLevel0OffAv);
    RUN_TEST(test_AppAudio_UserMuteOnDigitalMutesRelaysAndDac);
    RUN_TEST(test_AppAudio_UserMuteHoldsAcrossSpdifSwitch);
    /* menu */
    RUN_TEST(test_AppAudio_MenuEntryMutesAndExitUnmutes);
    RUN_TEST(test_AppAudio_MenuExitRespectsUserMuteAtEntry);
    RUN_TEST(test_AppAudio_MenuExitAtLevel0StaysAutoMuted);
    RUN_TEST(test_AppAudio_MenuExitReappliesChangedLevelMatch);
    /* auto-politik */
    RUN_TEST(test_AppAudio_AutoMuteSelfHealsWhenInputBecomesAv);
    RUN_TEST(test_AppAudio_SetReadyFalseResetsMenuGate);
    RUN_TEST(test_AppAudio_DacTickOnlyWhileReady);
    /* USB-lock-gate */
    RUN_TEST(test_AppAudio_UsbLockGateAllFourCombinationsWhilePlaying);
    RUN_TEST(test_AppAudio_SpdifNeedsNoLockUsbDoes);
    RUN_TEST(test_AppAudio_UsbLockDoesNotUnmuteDuringHold);
    RUN_TEST(test_AppAudio_GateClosedWhileDacSelectPending);
    /* failsafe */
    RUN_TEST(test_AppAudio_VolumeFaultEndsMutedReportsAndRecovers);
    RUN_TEST(test_AppAudio_RelayWriteErrorIsReported);
    RUN_TEST(test_AppAudio_FailedMinus6dbIsRewrittenBeforeRelayCloses);
    RUN_TEST(test_AppAudio_PersistentMinus6dbFailureKeepsMuted);
    RUN_TEST(test_AppAudio_SetReadyFalseClearsPendingSwitch);
    RUN_TEST(test_AppAudio_DacMuteFailureIsReportedAndRetried);
    RUN_TEST(test_AppAudio_NoRelayCloseBeforeFirstInput);
    /* mute-lås */
    RUN_TEST(test_AppAudio_MuteLockHoldsOutputMuteThroughUnmutesAndSwitches);
    /* DAC-status (#15) */
    RUN_TEST(test_AppAudio_ForwardsDacSampleFromIostatusToSvcDac);
    RUN_TEST(test_AppAudio_DacStatusReadOnlyOnDigitalInput);
    RUN_TEST(test_AppAudio_DacNotInstalledKeepsChannelUntouchedWithoutFault);
    return UNITY_END();
}
