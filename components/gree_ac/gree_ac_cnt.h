// based on: https://github.com/DomiStyle/esphome-panasonic-ac
#pragma once

#include "esphome/components/climate/climate.h"
#include "esphome/components/climate/climate_mode.h"
#include "gree_ac.h"

namespace esphome {
namespace gree_ac {
namespace CNT {

enum class ACState {
    Initializing, /* no data for quite a long time */
    Ready,        /* AC talking to us */
};

enum class ACUpdate {
    NoUpdate,           /* no parameters changed - normally process data, static flag set */
    UpdateStart,        /* start update with 0xAF (or 0xEF with I-Feel temp) */
    UpdateIFeelTemp,    /* silent I-Feel temperature update with 0xEF and muted beeper */
    UpdateDisplayReset, /* silent temporary Set-display step before re-triggering Actual display */
    UpdateClear,        /* update without 0xAF and cleared static flag */
};

enum class TelemetryQueryStage : uint8_t {
    Idle,
    Outdoor,
};

namespace protocol {
    /* SYNC */
    static const uint8_t SYNC                  = 0x7E;
    /* packet types */
    static const uint8_t CMD_IN_UNIT_REPORT    = 0x31;
    static const uint8_t CMD_IN_INDOOR_REPORT  = 0x34;
    static const uint8_t CMD_IN_OUTDOOR_REPORT = 0x35;
    static const uint8_t CMD_OUT_PARAMS_SET    = 0x01;
    static const uint8_t CMD_OUT_REPORT_QUERY  = 0x03;
    static const uint8_t CMD_OUT_MAC_REPORT    = 0x04; /* 7e 7e 0d 04 04 00 00 00 AA BB CC DD EE FF 00 -> AA BB CC DD EE FF = MAC address */
    static const uint8_t CMD_OUT_UNKNOWN_1     = 0x02; /* 7e 7e 10 02 00 00 00 00 00 00 03 00 28 1e 19 23 23 00 ba */
    static const uint8_t CMD_IN_MODEL_ID       = 0x44; /* 7e 7e 1a 44 01 00 01 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 01 */
    static const uint8_t CMD_IN_UNKNOWN_2      = 0x33; /* 7e 7e 2f 33 00 00 40 00 09 20 19 0a 00 10 00 14 17 5b 08 08 00 00 00 00 00 00 00 00 01 00 00 0d 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 */

    /* RTL8720CF 29-byte command 0x03 report query */
    static const uint8_t REPORT_QUERY_FRAME_LEN      = 29;
    static const uint8_t REPORT_QUERY_LEN            = 0x1A;
    static const uint8_t REPORT_QUERY_MODULE_ONLINE  = 0x01;
    static const uint8_t REPORT_QUERY_SEL_STATUS     = 0x00;
    static const uint8_t REPORT_QUERY_SEL_INDOOR     = 0x02;
    static const uint8_t REPORT_QUERY_SEL_OUTDOOR    = 0x04;

    /* byte indexes are AFTER we remove first 4 bytes from the packet (sync, length, type) as well as a checksum */
    /* unit report packet data fields, for binary values there is no need to define bit offset/position */
    static const uint8_t REPORT_PWR_BYTE       = 4;
    static const uint8_t REPORT_PWR_MASK       = 0b10000000;

    static const uint8_t REPORT_MODE_BYTE      = 4;
    static const uint8_t REPORT_MODE_MASK      = 0b01110000;
    static const uint8_t REPORT_MODE_POS       = 4;
    static const uint8_t REPORT_MODE_AUTO      = 0;
    static const uint8_t REPORT_MODE_COOL      = 1;
    static const uint8_t REPORT_MODE_DRY       = 2;
    static const uint8_t REPORT_MODE_FAN       = 3;
    static const uint8_t REPORT_MODE_HEAT      = 4;

    static const uint8_t REPORT_FAN_SPD1_BYTE  = 18;
    static const uint8_t REPORT_FAN_SPD1_MASK  = 0b00000111; //0b00001111;
    static const uint8_t REPORT_FAN_SPD2_BYTE  = 4;
    static const uint8_t REPORT_FAN_SPD2_MASK  = 0b00000111;
    static const uint8_t REPORT_FAN_MODE_MASK  = 0b00000111;
    static const uint8_t REPORT_FAN_QUIET_BYTE = 16;
    static const uint8_t REPORT_FAN_QUIET_MASK = 0b00001000;
    static const uint8_t REPORT_FAN_QUIET_AUTO_MASK = 0b00000100;
    static const uint8_t REPORT_FAN_TURBO_BYTE = 6;
    static const uint8_t REPORT_FAN_TURBO_MASK = 0b00000001;

    static const uint8_t REPORT_TEMP_SET_BYTE  = 5;
    static const uint8_t REPORT_TEMP_SET_MASK  = 0b11110000;
    static const uint8_t REPORT_TEMP_SET_POS   = 4;
    static const uint8_t REPORT_TEMP_SET_OFF   = 16; /* temperature offset from value in packet */

    static const uint8_t REPORT_TEMP_ACT_BYTE  = 42;
    static const uint8_t REPORT_TEMP_OUT_BYTE  = 44;
    static const uint8_t REPORT_TEMP_ACT_OFF   = 40; /* temperature offset from value in packet */
    static const uint8_t REPORT_TEMP_RAW_MAX   = 240;

    /* 0x34 indoor report payload fields */
    static const uint8_t INDOOR_DFPOINT_BYTE       = 6;
    static const uint8_t INDOOR_TEMP_ACT_HALF_MASK = 0b00001000;
    static const uint8_t INDOOR_TEMP_EVAP_HALF_MASK = 0b00100000;
    static const uint8_t INDOOR_TEMP_ACT_BYTE      = 8;
    static const uint8_t INDOOR_TEMP_EVAP_BYTE     = 10;
    static const uint8_t INDOOR_CPS_TEMP_BYTE      = 11;
    static const uint8_t INDOOR_CPS_TEMP_MASK      = 0b00011110;
    static const uint8_t INDOOR_CPS_TEMP_POS       = 1;

    /* 0x35 outdoor report payload fields */
    static const uint8_t OUTDOOR_TEMP_AMB_BYTE     = 13;
    static const uint8_t OUTDOOR_TEMP_COIL_BYTE    = 14;
    static const uint8_t OUTDOOR_TEMP_DISCH_BYTE   = 15;

    static const uint8_t REPORT_HSWING_BYTE    = 8;
    static const uint8_t REPORT_HSWING_MASK    = 0b00000111;
    static const uint8_t REPORT_HSWING_POS     = 0;
    static const uint8_t REPORT_HSWING_OFF         = 0;
    static const uint8_t REPORT_HSWING_FULL        = 1;
    static const uint8_t REPORT_HSWING_CLEFT       = 2;
    static const uint8_t REPORT_HSWING_CMIDL       = 3;
    static const uint8_t REPORT_HSWING_CMID        = 4;
    static const uint8_t REPORT_HSWING_CMIDR       = 5;
    static const uint8_t REPORT_HSWING_CRIGHT      = 6;

    static const uint8_t REPORT_VSWING_BYTE    = 8;
    static const uint8_t REPORT_VSWING_MASK    = 0b11110000;
    static const uint8_t REPORT_VSWING_POS     = 4;
    static const uint8_t REPORT_VSWING_OFF         = 0;
    static const uint8_t REPORT_VSWING_FULL        = 1;
    static const uint8_t REPORT_VSWING_CUP         = 2;
    static const uint8_t REPORT_VSWING_CMIDU       = 3;
    static const uint8_t REPORT_VSWING_CMID        = 4;
    static const uint8_t REPORT_VSWING_CMIDD       = 5;
    static const uint8_t REPORT_VSWING_CDOWN       = 6;
    static const uint8_t REPORT_VSWING_DOWN        = 7;
    static const uint8_t REPORT_VSWING_MIDD        = 8;
    static const uint8_t REPORT_VSWING_MID         = 9;
    static const uint8_t REPORT_VSWING_MIDU        = 10;
    static const uint8_t REPORT_VSWING_UP          = 11;

    static const uint8_t REPORT_DISP_ON_BYTE   = 6;
    static const uint8_t REPORT_DISP_ON_MASK   = 0b00000010;
    static const uint8_t REPORT_DISP_MODE_BYTE = 9;
    static const uint8_t REPORT_DISP_MODE_MASK = 0b00110000;
    static const uint8_t REPORT_DISP_MODE_POS  = 4;
    static const uint8_t REPORT_DISP_MODE_AUTO     = 0;
    static const uint8_t REPORT_DISP_MODE_SET      = 1;
    static const uint8_t REPORT_DISP_MODE_ACT      = 2;
    static const uint8_t REPORT_DISP_MODE_OUT      = 3;

    static const uint8_t REPORT_DISP_F_BYTE    = 7;
    static const uint8_t REPORT_DISP_F_MASK    = 0b10000000;

    static const uint8_t REPORT_IONIZER1_BYTE    = 6;
    static const uint8_t REPORT_IONIZER1_MASK    = 0b00000100;
    static const uint8_t REPORT_IONIZER2_BYTE    = 0;
    static const uint8_t REPORT_IONIZER2_MASK    = 0b00000100;

    static const uint8_t REPORT_SLEEP_BYTE       = 4;
    static const uint8_t REPORT_SLEEP_MASK       = 0b00001000;

    static const uint8_t REPORT_XFAN_BYTE        = 6;
    static const uint8_t REPORT_XFAN_MASK        = 0b00001000;

    static const uint8_t REPORT_POWERSAVE_BYTE   = 11;
    static const uint8_t REPORT_POWERSAVE_MASK   = 0b01000000;

    static const uint8_t REPORT_IFEEL_BYTE       = 9;
    static const uint8_t REPORT_IFEEL_MASK       = 0b01000000;
    static const uint8_t REPORT_IFEEL_TEMP_BYTE  = 24; /* remote temp in direct °C (no +40 offset) */
    static const uint8_t IFEEL_TEMP_MIN          = 1;
    static const uint8_t IFEEL_TEMP_MAX          = 50;

    static const uint8_t REPORT_BEEPER_BYTE    = 40;
    static const uint8_t REPORT_BEEPER_MASK    = 0b00000001;

    /* SET packet shares all the byte definition with REPORT */
    static const uint8_t SET_PACKET_LEN        = 45;
    
    static const uint8_t SET_CONST_02_BYTE     = 39;
    static const uint8_t SET_CONST_02_VAL      = 0x02;

    static const uint8_t SET_AF_BYTE           = 3;
    static const uint8_t SET_AF_VAL            = 0xAF;
    static const uint8_t SET_IFEEL_LATCH_MASK  = 0x40; /* Bit 6 latches payload[24] when combined with 0xAF (0xEF) */

    static const uint8_t SET_NOCHANGE_BYTE     = 11;
    static const uint8_t SET_NOCHANGE_MASK     = 0b00001000;

    static const uint8_t SET_CONST_BIT_BYTE    = 7;
    static const uint8_t SET_CONST_BIT_MASK    = 0b00000010;

    /* time constraints */
    static const unsigned long TIME_REFRESH_PERIOD_MS        =  330;
    static const unsigned long TIME_MAC_CYCLE_PERIOD_MS      = 60000;
    static const unsigned long TIME_IFEEL_UPDATE_PERIOD_MS   = 60000;
    static const unsigned long TIME_TELEMETRY_QUERY_PERIOD_MS = 15000;
    static const unsigned long TIME_INDOOR_REPORT_TIMEOUT_MS = 45000;
    static const unsigned long TIME_OUTDOOR_REPORT_TIMEOUT_MS = 45000;
    static const unsigned long TIME_TIMEOUT_INACTIVE_MS      = 10000;
    static const unsigned long TIME_WAIT_RESPONSE_TIMEOUT_MS = 10000;
    static const unsigned long TIME_QUERY_RESPONSE_TIMEOUT_MS = 1500;
}

class GreeACCNT : public GreeAC {
    public:
        void control(const climate::ClimateCall &call) override;

        void on_horizontal_swing_change(HorizontalSwing swing) override;
        void on_vertical_swing_change(VerticalSwing swing) override;

        void on_display_change(DisplayMode display) override;
        void on_show_actual_temperature() override;
        void on_display_unit_change(DisplayUnit display_unit) override;

        void on_light_mode_change(LightMode mode) override;
        void on_ionizer_change(bool ionizer) override;
        void on_beeper_change(bool beeper) override;
        void on_sleep_change(bool sleep) override;
        void on_xfan_change(bool xfan) override;
        void on_powersave_change(bool powersave) override;
        void on_turbo_change(bool turbo) override;
        void on_ifeel_change(bool ifeel) override;
        void on_ifeel_temperature_change(uint8_t temperature) override;
        void on_quiet_change(QuietMode quiet) override;

        void setup() override;
        void loop() override;

    protected:
        uint8_t calculate_checksum_(const uint8_t *data, size_t len);
        void finalize_checksum_(uint8_t *data, size_t len);
        bool verify_checksum_(const uint8_t *data, size_t len);

        void mark_for_update_();

        ACState state_ = ACState::Initializing; /* Stores if the AC is responsive or not */
        ACUpdate update_ = ACUpdate::NoUpdate;  /* Stores if we need tu send update to AC or no */

        bool startup_special_sent_ = false;
        uint8_t mac_packets_pending_ = 0;
        uint32_t last_mac_sequence_millis_ = 0;
        uint32_t last_telemetry_query_sent_ = 0;
        uint32_t last_packet_duration_ms_ = 0;
        bool waiting_telemetry_response_ = false;
        TelemetryQueryStage telemetry_query_stage_ = TelemetryQueryStage::Idle;
        bool has_indoor_report_ = false;
        uint32_t last_indoor_report_received_ = 0;
        bool has_outdoor_report_ = false;
        uint32_t last_outdoor_report_received_ = 0;
        bool ifeel_temp_pending_ = false;
        uint32_t last_ifeel_temp_sent_ = 0;

        bool is_indoor_report_fresh_(uint32_t now) const {
            return this->has_indoor_report_ &&
                   (now - this->last_indoor_report_received_) < protocol::TIME_INDOOR_REPORT_TIMEOUT_MS;
        }
        bool is_outdoor_report_fresh_(uint32_t now) const {
            return this->has_outdoor_report_ &&
                   (now - this->last_outdoor_report_received_) < protocol::TIME_OUTDOOR_REPORT_TIMEOUT_MS;
        }

        climate::ClimateMode mode_internal_;
        bool power_internal_;

        uint32_t model_id_raw_{0xFFFFFFFFu};
        bool display_power_internal_;

        bool processUnitReport(const uint8_t *payload, size_t payload_len);
        void processIndoorReport(const uint8_t *payload, size_t payload_len);
        void processOutdoorReport(const uint8_t *payload, size_t payload_len);

        void send_params_set_packet();
        void send_mac_report_packet();
        void send_report_query_packet(uint8_t primary_selector, uint8_t secondary_selector = 0x00);
        void send_special_startup_packet();

        void transmit_packet(const uint8_t *packet, size_t length);

        bool reqmodechange = false;

        bool verify_packet();
        void handle_packet();

        climate::ClimateMode determine_mode(const uint8_t *payload);
        FanMode determine_fan_mode(const uint8_t *payload);

        VerticalSwing determine_vertical_swing(const uint8_t *payload);
        HorizontalSwing determine_horizontal_swing(const uint8_t *payload);

        DisplayMode determine_display(const uint8_t *payload);
        DisplayUnit determine_display_unit(const uint8_t *payload);

        bool determine_light(const uint8_t *payload);
        bool determine_ionizer(const uint8_t *payload);
        bool determine_sleep(const uint8_t *payload);
        bool determine_xfan(const uint8_t *payload);
        bool determine_powersave(const uint8_t *payload);
        bool determine_turbo(const uint8_t *payload);
        bool determine_ifeel(const uint8_t *payload);
        QuietMode determine_quiet(const uint8_t *payload);
};

}  // namespace CNT
}  // namespace gree_ac
}  // namespace esphome
