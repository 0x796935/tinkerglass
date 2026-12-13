/* Host unit test for mods/qol/rules.h */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "../rules.h"

static void test_utf16(void)
{
    uint16_t s[] = { 'C', 'a', 'm', 'e', 'r', 'a', ' ', 'C', 'a', 'l', 'i', 'b', 'r', 'a', 't', 'i', 'o', 'n', '\n', 0x00e4, 0 };
    char out[64];
    const size_t n = qol_utf16_ascii_lower(s, out, sizeof out);
    assert(n == 20);
    assert(strcmp(out, "camera calibration ?") == 0);

    /* Truncation */
    char small[7];
    assert(qol_utf16_ascii_lower(s, small, sizeof small) == 6);
    assert(strcmp(small, "camera") == 0);

    /* NULL / low pointer / unaligned pointer safety */
    assert(qol_utf16_ascii_lower(NULL, out, sizeof out) == 0 && out[0] == '\0');
    assert(qol_utf16_ascii_lower((const uint16_t *)(uintptr_t)0x100, out, sizeof out) == 0 && out[0] == '\0');
    assert(qol_utf16_ascii_lower((const uint16_t *)((uintptr_t)s + 1), out, sizeof out) == 0 && out[0] == '\0');
}

static void test_notifications(void)
{
    const unsigned ALL_NOTE = QOL_HIDE_CAL_ERROR | QOL_HIDE_GEO_WARNINGS | QOL_HIDE_SD_WARNINGS | QOL_HIDE_LOW_POWER;

    /* Calibration errors */
    assert(qol_note_hidden(QOL_HIDE_CAL_ERROR, 1, 2, "Camera Calibration Error", "") == 1);
    assert(qol_note_hidden(QOL_HIDE_CAL_ERROR, 1, 2, "", "Vision Sensor Calibration Required") == 1);
    assert(qol_note_hidden(QOL_HIDE_CAL_ERROR, 1, 2, "Kamera kalibrieren", "") == 1);
    assert(qol_note_hidden(0u, 1, 2, "Camera Calibration Error", "") == 0);

    /* GEO / airspace warnings */
    assert(qol_note_hidden(QOL_HIDE_GEO_WARNINGS, 2, 3, "In Warning Zone. Fly with caution", "") == 1);
    assert(qol_note_hidden(QOL_HIDE_GEO_WARNINGS, 2, 3, "", "Authorization Zone nearby") == 1);
    assert(qol_note_hidden(QOL_HIDE_GEO_WARNINGS, 2, 3, "FlySafe database notice", "") == 1);
    assert(qol_note_hidden(QOL_HIDE_CAL_ERROR, 2, 3, "In Warning Zone", "") == 0);

    /* SD card nags */
    assert(qol_note_hidden(QOL_HIDE_SD_WARNINGS, 3, 4, "No SD Card", "") == 1);
    assert(qol_note_hidden(QOL_HIDE_SD_WARNINGS, 3, 4, "", "SD card slow. Recording stopped") == 1);
    assert(qol_note_hidden(QOL_HIDE_SD_WARNINGS, 3, 4, "Keine SD-Karte eingesetzt", "") == 1);
    assert(qol_note_hidden(QOL_HIDE_CAL_ERROR, 3, 4, "No SD Card", "") == 0);

    /* Low-power mode banners */
    assert(qol_note_hidden(QOL_HIDE_LOW_POWER, 4, 5, "Low-Power Mode Enabled", "") == 1);
    assert(qol_note_hidden(QOL_HIDE_LOW_POWER, 4, 5, "", "Air Unit in low power mode") == 1);

    /* Critical safety allowlist: NEVER suppressed even if ALL_NOTE is enabled */
    assert(qol_note_hidden(ALL_NOTE, 9, 1, "Air Unit Overheating", "") == 0);
    assert(qol_note_hidden(ALL_NOTE, 9, 2, "Goggles Battery Low", "") == 0);
    assert(qol_note_hidden(ALL_NOTE, 9, 3, "Critically Low Battery: calibration zone", "") == 0);
    assert(qol_note_hidden(ALL_NOTE, 9, 4, "High Temperature Warning", "") == 0);
    assert(qol_note_hidden(ALL_NOTE, 9, 5, "Returning Home (RTH)", "") == 0);
    assert(qol_note_hidden(ALL_NOTE, 9, 6, "Failsafe activated", "") == 0);
    assert(qol_note_hidden(ALL_NOTE, 9, 7, "Compass error: calibrate compass", "") == 0);

    /* mods/analog's own notifications (6, 16) and (8, 12) are NEVER touched */
    assert(qol_note_hidden(ALL_NOTE, 6, 16, "Camera Calibration Error", "") == 0);
    assert(qol_note_hidden(ALL_NOTE, 8, 12, "No SD Card", "") == 0);
}

static void test_osd_and_diopter(void)
{
    assert(qol_osd_class_bit("__vmt_DuOSDGlassBatteryIndicator", 0) == QOL_OSD_GOGGLES_BAT);
    assert(qol_osd_class_bit("__vmt_DuOSDSDStateGroup", 0) == QOL_OSD_SD);
    assert(qol_osd_class_bit("__vmt_DuOSDRecordAndCapture", 0) == QOL_OSD_REC);
    assert(qol_osd_class_bit("__vmt_DuOSDScreenRecordIcon", 0) == QOL_OSD_REC);
    assert(qol_osd_class_bit("__vmt_ViewsImage", 0) == QOL_OSD_CROSSHAIR);
    assert(qol_osd_class_bit("__vmt_DuSafetyFrameSafetyFrameView", 0) == QOL_OSD_CROSSHAIR);
    assert(qol_osd_class_bit("__vmt_DuOSDAuxiliaryLineView", 0) == QOL_OSD_CROSSHAIR);
    assert(qol_osd_class_bit("__vmt_DuOSDSignalStrengthView", 0) == QOL_OSD_LINK);
    assert(qol_osd_class_bit("__vmt_DuOSDVideoBitrateView", 0) == QOL_OSD_LINK);
    assert(qol_osd_class_bit("__vmt_DuOSDUavBatteryIndicator", 0) == QOL_OSD_AIRCRAFT);
    assert(qol_osd_class_bit("__vmt_DuOSDFlightModeView", 0) == QOL_OSD_AIRCRAFT);
    assert(qol_osd_class_bit("__vmt_SomeOAWidget", 1) == QOL_OSD_AIRCRAFT);
    /* Non-OSD views outside OA layer are never touched */
    assert(qol_osd_class_bit("__vmt_CoreSimpleTouchHandler", 0) == 0u);
    assert(qol_osd_class_bit("__vmt_DuDrawerContainer", 0) == 0u);

    /* Diopter matcher */
    assert(qol_is_diopter_vmt("__vmt_DuDiopterAdjustDialog") == 1);
    assert(qol_is_diopter_vmt("__vmt_DuInterpupillaryPopup") == 1);
    assert(qol_is_diopter_vmt("__vmt_DuNotificationViewToast") == 0);
    assert(qol_is_diopter_vmt("__vmt_CoreGroup") == 0);
}

static void test_armed_tap_gate(void)
{
    int64_t grace = 0;
    assert(qol_armed_step(0, 0, 1000, &grace) == 0);
    assert(qol_armed_step(1, 0, 2000, &grace) == 0);
    /* Armed */
    assert(qol_armed_step(1, 1, 3000, &grace) == 1);
    assert(qol_tap_allowed(QOL_BLOCK_TAP_ARMED, 1, 0) == 0); /* blocked from opening */
    assert(qol_tap_allowed(QOL_BLOCK_TAP_ARMED, 1, 1) == 1); /* always allow closing */
    assert(qol_tap_allowed(0u, 1, 0) == 1);                  /* setting off -> allowed */

    /* Post-disarm grace period (5 s) */
    assert(qol_armed_step(1, 0, 7999, &grace) == 1);
    assert(qol_armed_step(1, 0, 8000, &grace) == 0);
    assert(qol_tap_allowed(QOL_BLOCK_TAP_ARMED, 0, 0) == 1);
}

int main(int argc, char **argv)
{
    if (argc > 1 && strcmp(argv[1], "--keys") == 0) {
        for (int i = 0; i < QOL_NCFG; i++)
            printf("%s=%d\n", QOL_CFG_SPECS[i].key, QOL_CFG_SPECS[i].def);
        return 0;
    }
    test_utf16();
    test_notifications();
    test_osd_and_diopter();
    test_armed_tap_gate();
    printf("qol_rules: ok\n");
    return 0;
}
