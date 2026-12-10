// based on: https://github.com/DomiStyle/esphome-panasonic-ac
#include "gree_ac_cnt.h"
#include "esphome/core/helpers.h"
#include "esphome/core/log.h"
#include "esphome/core/util.h"
#include <cmath>
#include <cstring>
#include <cstdio>

namespace esphome {
namespace gree_ac {
namespace CNT {

static const char *const TAG = "gree_ac.serial";

static const uint8_t ALLOWED_PACKETS[] = {
    protocol::CMD_IN_UNIT_REPORT,
    protocol::CMD_IN_INDOOR_REPORT,
    protocol::CMD_IN_OUTDOOR_REPORT,
    protocol::CMD_IN_MODEL_ID,
};

void GreeACCNT::setup()
{
    GreeAC::setup();
    ESP_LOGD(TAG, "Using serial protocol for Gree AC");

    this->startup_special_sent_ = false;
    this->mac_packets_pending_ = 3;
    this->last_mac_sequence_millis_ = 0;
    this->last_telemetry_query_sent_ = millis() - protocol::TIME_TELEMETRY_QUERY_PERIOD_MS;
    this->last_packet_duration_ms_ = 0;
    this->waiting_telemetry_response_ = false;
    this->telemetry_query_stage_ = TelemetryQueryStage::Idle;
    this->has_indoor_report_ = false;
    this->last_indoor_report_received_ = 0;
    this->has_outdoor_report_ = false;
    this->last_outdoor_report_received_ = 0;
    this->ifeel_temp_pending_ = false;
    this->last_ifeel_temp_sent_ = millis() - protocol::TIME_IFEEL_UPDATE_PERIOD_MS;
    /* allow immediate transmission of the first packet */
    this->last_packet_sent_ = millis() - protocol::TIME_REFRESH_PERIOD_MS - 1000;
}

void GreeACCNT::loop()
{
    /* this reads data from UART */
    GreeAC::loop();

    uint32_t now = millis();

    /* we have a frame from AC */
    if (this->serialProcess_.state == STATE_COMPLETE)
    {
        /* log for ESPHome debug */
        log_packet(this->serialProcess_.data, this->serialProcess_.size);

        /* mark that we have received a response (even if it might be invalid) */
        this->wait_response_ = false;
        this->waiting_telemetry_response_ = false;

        if (verify_packet())  /* Verify length, header, counter and checksum */
        {
            this->last_packet_received_ = now;  /* Set the time at which we received our last packet */

            /* A valid recieved packet of accepted type marks module as being ready */
            if (this->state_ != ACState::Ready)
            {
                this->state_ = ACState::Ready;
                Component::status_clear_error();
            }

            handle_packet(); /* this will update state of components in HA as well as internal settings */
            yield();
        }

        /* restart for next packet */
        this->serialProcess_.size = 0;
        this->serialProcess_.state = STATE_WAIT_SYNC;
    }

    /* Check if we are still waiting for a response from the AC unit */
    if (this->wait_response_)
    {
        const unsigned long timeout = this->waiting_telemetry_response_
            ? protocol::TIME_QUERY_RESPONSE_TIMEOUT_MS
            : protocol::TIME_WAIT_RESPONSE_TIMEOUT_MS;
        if (now - this->last_packet_sent_ >= timeout)
        {
            if (this->waiting_telemetry_response_)
            {
                ESP_LOGD(TAG, "Timed out waiting for telemetry response from AC unit");
            }
            else
            {
                ESP_LOGW(TAG, "Timed out waiting for response from AC unit");
            }
            this->wait_response_ = false;
            this->waiting_telemetry_response_ = false;
        }
    }

    if (this->state_ == ACState::Ready && this->ifeel_state_ && this->has_ifeel_external_temp_ &&
        (now - this->last_ifeel_temp_sent_) >= protocol::TIME_IFEEL_UPDATE_PERIOD_MS)
    {
        this->ifeel_temp_pending_ = true;
    }

    /* we will send a packet to the AC as a response to indicate changes */
    /* Check for 330ms gap since last packet finished transmission */
    if (!this->wait_response_ &&
        now - this->last_packet_sent_ >= (protocol::TIME_REFRESH_PERIOD_MS + this->last_packet_duration_ms_))
    {
        if (!this->startup_special_sent_)
        {
            send_special_startup_packet();
        }
        else if (this->mac_packets_pending_ > 0)
        {
            send_mac_report_packet();
            this->mac_packets_pending_--;
            if (this->mac_packets_pending_ == 0)
            {
                this->last_mac_sequence_millis_ = now;
            }
        }
        else if (this->update_ != ACUpdate::NoUpdate)
        {
            send_params_set_packet();
        }
        else if (this->ifeel_temp_pending_ && this->ifeel_state_ && this->has_ifeel_external_temp_)
        {
            this->update_ = ACUpdate::UpdateIFeelTemp;
            send_params_set_packet();
        }
        else if (this->telemetry_query_stage_ == TelemetryQueryStage::Outdoor)
        {
            this->telemetry_query_stage_ = TelemetryQueryStage::Idle;
            send_report_query_packet(protocol::REPORT_QUERY_SEL_OUTDOOR);
        }
        else if (now - this->last_telemetry_query_sent_ >= protocol::TIME_TELEMETRY_QUERY_PERIOD_MS)
        {
            this->last_telemetry_query_sent_ = now;
            this->telemetry_query_stage_ = TelemetryQueryStage::Outdoor;
            send_report_query_packet(protocol::REPORT_QUERY_SEL_INDOOR);
        }
        else if (now - this->last_mac_sequence_millis_ >= protocol::TIME_MAC_CYCLE_PERIOD_MS)
        {
            this->mac_packets_pending_ = 6;
            /* next loop will start sending them */
        }
        else
        {
            send_params_set_packet();
        }
    }

    /* if there are no packets for some time - mark module as not ready */
    if (millis() - this->last_packet_received_ >= protocol::TIME_TIMEOUT_INACTIVE_MS)
    {
        if (this->state_ != ACState::Initializing)
        {
            this->state_ = ACState::Initializing;
            Component::status_set_error();
        }
    }
}

/*
 * ESPHome control request
 */

void GreeACCNT::mark_for_update_() {
    this->reqmodechange = true;
    this->update_ = ACUpdate::UpdateStart;
}

void GreeACCNT::control(const climate::ClimateCall &call)
{
    if (this->state_ != ACState::Ready)
        return;

    if (call.get_mode().has_value())
    {
        ESP_LOGV(TAG, "Requested mode change");
        this->mark_for_update_();
        this->mode = *call.get_mode();

        if (this->light_mode_ == LightMode::Auto)
        {
            this->light_state_ = (this->mode != climate::CLIMATE_MODE_OFF);
        }
    }

    if (call.get_target_temperature().has_value())
    {
        ESP_LOGV(TAG, "Requested target teperature change");
        this->mark_for_update_();
        this->target_temperature = *call.get_target_temperature();
        if (this->target_temperature < MIN_TEMPERATURE)
        {
            this->target_temperature = MIN_TEMPERATURE;
        }
        else if (this->target_temperature > MAX_TEMPERATURE)
        {
            this->target_temperature = MAX_TEMPERATURE;
        }
    }

    if (call.get_fan_mode().has_value())
    {
        ESP_LOGV(TAG, "Requested fan mode change");
        this->mark_for_update_();
        this->fan_mode = *call.get_fan_mode();
        this->clear_custom_fan_mode_();

        /* Requirement 3: When the fan mode gets changed while turbo is on, the turbo mode must be deactivated.
           Also for quiet mode. */
        this->update_turbo(false);
        this->update_quiet(QuietMode::Off);
    }

    if (call.has_custom_fan_mode())
    {
        ESP_LOGV(TAG, "Requested custom fan mode change");
        this->mark_for_update_();
        this->set_custom_fan_mode_(call.get_custom_fan_mode());
        this->fan_mode.reset();

        /* Requirement 3: When the fan mode gets changed while turbo is on, the turbo mode must be deactivated.
           Also for quiet mode. */
        this->update_turbo(false);
        this->update_quiet(QuietMode::Off);
    }

    if (call.get_swing_mode().has_value())
    {
        ESP_LOGV(TAG, "Requested swing mode change");
        this->mark_for_update_();
        switch (*call.get_swing_mode()) {
            case climate::CLIMATE_SWING_BOTH:
                this->vertical_swing_state_   = VerticalSwing::Full;
                this->horizontal_swing_state_ = HorizontalSwing::Full;
                break;
            case climate::CLIMATE_SWING_OFF:
                /* both center */
                this->vertical_swing_state_   = VerticalSwing::CMid;
                this->horizontal_swing_state_ = HorizontalSwing::CMid;
                break;
            case climate::CLIMATE_SWING_VERTICAL:
                /* vertical full, horizontal center */
                this->vertical_swing_state_   = VerticalSwing::Full;
                this->horizontal_swing_state_ = HorizontalSwing::CMid;
                break;
            case climate::CLIMATE_SWING_HORIZONTAL:
                /* horizontal full, vertical center */
                this->vertical_swing_state_   = VerticalSwing::CMid;
                this->horizontal_swing_state_ = HorizontalSwing::Full;
                break;
            default:
                ESP_LOGV(TAG, "Unsupported swing mode requested");
                /* both center */
                this->vertical_swing_state_   = VerticalSwing::CMid;
                this->horizontal_swing_state_ = HorizontalSwing::CMid;
                break;
        }
    }
}

void GreeACCNT::transmit_packet(const uint8_t *packet, size_t length)
{
    this->last_packet_sent_ = millis();
    this->last_packet_duration_ms_ = (length * 11000) / 4800;

    log_packet(packet, length, true);

    if (this->enable_tx_switch_ == nullptr || this->enable_tx_switch_->state) {
        write_array(packet, length);
    }
    yield();
}

void GreeACCNT::send_special_startup_packet()
{
    uint8_t packet[] = {
        0x7E, 0x7E, 0x10, 0x02,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x03, 0x00,
        0x28, 0x1E, 0x19, 0x23, 0x23, 0x00, 0xBA
    };
    transmit_packet(packet, sizeof(packet));
    this->startup_special_sent_ = true;
    ESP_LOGD(TAG, "Sent special startup packet");
}

/*
 * Send a raw packet, as is
 */
void GreeACCNT::send_params_set_packet()
{
    uint8_t full_packet[protocol::SET_PACKET_LEN + 5] = {};
    full_packet[0] = protocol::SYNC;
    full_packet[1] = protocol::SYNC;
    full_packet[2] = protocol::SET_PACKET_LEN + 2;
    full_packet[3] = protocol::CMD_OUT_PARAMS_SET;
    uint8_t *payload = &full_packet[4];

    payload[protocol::SET_CONST_02_BYTE] = protocol::SET_CONST_02_VAL; /* Some always 0x02 byte... */
    payload[protocol::SET_CONST_BIT_BYTE] = protocol::SET_CONST_BIT_MASK; /* Some always true bit */

    /* Prepare the rest of the frame */
    /* this handles tricky part of 0xAF value and flag marking that WiFi does not apply any changes */
    switch(this->update_)
    {
        default:
        case ACUpdate::NoUpdate:
            // payload[protocol::SET_NOCHANGE_BYTE] |= protocol::SET_NOCHANGE_MASK; // Bit 0x08 at byte 11 indicates no change
            break;
        case ACUpdate::UpdateStart:
            payload[protocol::SET_AF_BYTE] = protocol::SET_AF_VAL;
            if (this->ifeel_state_ && this->has_ifeel_external_temp_)
            {
                payload[protocol::SET_AF_BYTE] |= protocol::SET_IFEEL_LATCH_MASK;
                this->ifeel_temp_pending_ = false;
                this->last_ifeel_temp_sent_ = millis();
            }
            break;
        case ACUpdate::UpdateIFeelTemp:
            if (this->ifeel_state_ && this->has_ifeel_external_temp_)
            {
                payload[protocol::SET_AF_BYTE] = protocol::SET_AF_VAL | protocol::SET_IFEEL_LATCH_MASK;
                this->ifeel_temp_pending_ = false;
                this->last_ifeel_temp_sent_ = millis();
            }
            break;
        case ACUpdate::UpdateDisplayReset:
            payload[protocol::SET_AF_BYTE] = protocol::SET_AF_VAL;
            break;
        case ACUpdate::UpdateClear:
            break;
    }

    /* MODE and POWER --------------------------------------------------------------------------- */
    uint8_t mode = protocol::REPORT_MODE_AUTO;
    bool power = false;
    switch (this->mode)
    {
        case climate::CLIMATE_MODE_AUTO:
            mode = protocol::REPORT_MODE_AUTO;
            power = true;
            break;
        case climate::CLIMATE_MODE_COOL:
            mode = protocol::REPORT_MODE_COOL;
            power = true;
            break;
        case climate::CLIMATE_MODE_DRY:
            mode = protocol::REPORT_MODE_DRY;
            power = true;
            break;
        case climate::CLIMATE_MODE_FAN_ONLY:
            mode = protocol::REPORT_MODE_FAN;
            power = true;
            break;
        case climate::CLIMATE_MODE_HEAT:
            mode = protocol::REPORT_MODE_HEAT;
            power = true;
            break;
        default:
        case climate::CLIMATE_MODE_OFF:
            /* In case of MODE_OFF we will not alter the last mode setting recieved from AC, see determine_mode() */
            switch (this->mode_internal_)
            {
                case climate::CLIMATE_MODE_AUTO:
                    mode = protocol::REPORT_MODE_AUTO;
                    break;
                case climate::CLIMATE_MODE_COOL:
                    mode = protocol::REPORT_MODE_COOL;
                    break;
                case climate::CLIMATE_MODE_DRY:
                    mode = protocol::REPORT_MODE_DRY;
                    break;
                case climate::CLIMATE_MODE_FAN_ONLY:
                    mode = protocol::REPORT_MODE_FAN;
                    break;
                case climate::CLIMATE_MODE_HEAT:
                    mode = protocol::REPORT_MODE_HEAT;
                    break;
                default:
                    break;
            }
            power = false;
            break;
    }

    payload[protocol::REPORT_MODE_BYTE] |= (mode << protocol::REPORT_MODE_POS);
    if (power)
    {
        payload[protocol::REPORT_PWR_BYTE] |= protocol::REPORT_PWR_MASK;
    }

    // TARGET TEMPERATURE
    uint8_t target_temperature = static_cast<uint8_t>(round(this->target_temperature));
    payload[protocol::REPORT_TEMP_SET_BYTE] |= ((target_temperature - protocol::REPORT_TEMP_SET_OFF) << protocol::REPORT_TEMP_SET_POS) & protocol::REPORT_TEMP_SET_MASK;

    // FAN STATE
    uint8_t fan_mode_payload4 = 0x00;
    uint8_t fan_mode_payload18 = 0x00;

    if (this->fan_mode.has_value()) {
        switch (*this->fan_mode) {
            case climate::CLIMATE_FAN_AUTO:
                fan_mode_payload4 = 0x00;
                fan_mode_payload18 = 0x00;
                break;
            case climate::CLIMATE_FAN_LOW:
                fan_mode_payload4 = 0x02;
                fan_mode_payload18 = 0x02;
                break;
            case climate::CLIMATE_FAN_MEDIUM:
                fan_mode_payload4 = 0x02;
                fan_mode_payload18 = 0x03;
                break;
            case climate::CLIMATE_FAN_HIGH:
                fan_mode_payload4 = 0x03;
                fan_mode_payload18 = 0x04;
                break;
            default:
                break;
        }
    }

    if (this->has_custom_fan_mode()) {
        const auto custom_fan_mode = this->get_custom_fan_mode();

        if (custom_fan_mode == fan_modes::FAN_MIN) {
            fan_mode_payload4 = 0x01;
            fan_mode_payload18 = 0x01;
        } else if (custom_fan_mode == fan_modes::FAN_MAX) {
            fan_mode_payload4 = 0x03;
            fan_mode_payload18 = 0x05;
        }
    }

    payload[protocol::REPORT_FAN_SPD1_BYTE] = 0;
    payload[protocol::REPORT_FAN_SPD1_BYTE] |= (fan_mode_payload18 & protocol::REPORT_FAN_SPD1_MASK);

    // Clear the bits for fan speed 2 and set them according to the desired fan mode
    payload[protocol::REPORT_FAN_SPD2_BYTE] &= ~protocol::REPORT_FAN_SPD2_MASK;
    payload[protocol::REPORT_FAN_SPD2_BYTE] |= (fan_mode_payload4 & protocol::REPORT_FAN_SPD2_MASK);

    // TURBO STATE
    if (this->turbo_state_)
    {
        payload[protocol::REPORT_FAN_TURBO_BYTE] |= protocol::REPORT_FAN_TURBO_MASK;
    }

    // QUIET STATE
    if (this->quiet_state_ == QuietMode::On)
    {
        payload[protocol::REPORT_FAN_QUIET_BYTE] |= protocol::REPORT_FAN_QUIET_MASK;
    }
    else if (this->quiet_state_ == QuietMode::Auto)
    {
        payload[protocol::REPORT_FAN_QUIET_BYTE] |= protocol::REPORT_FAN_QUIET_AUTO_MASK;
    }

    // VERTICAL SWING
    uint8_t mode_vertical_swing = protocol::REPORT_VSWING_OFF;
    switch (this->vertical_swing_state_) {
        case VerticalSwing::Off:   mode_vertical_swing = protocol::REPORT_VSWING_OFF;   break;
        case VerticalSwing::Full:  mode_vertical_swing = protocol::REPORT_VSWING_FULL;  break;
        case VerticalSwing::Down:  mode_vertical_swing = protocol::REPORT_VSWING_DOWN;  break;
        case VerticalSwing::MidD:  mode_vertical_swing = protocol::REPORT_VSWING_MIDD;  break;
        case VerticalSwing::Mid:   mode_vertical_swing = protocol::REPORT_VSWING_MID;   break;
        case VerticalSwing::MidU:  mode_vertical_swing = protocol::REPORT_VSWING_MIDU;  break;
        case VerticalSwing::Up:    mode_vertical_swing = protocol::REPORT_VSWING_UP;    break;
        case VerticalSwing::CDown: mode_vertical_swing = protocol::REPORT_VSWING_CDOWN; break;
        case VerticalSwing::CMidD: mode_vertical_swing = protocol::REPORT_VSWING_CMIDD; break;
        case VerticalSwing::CMid:  mode_vertical_swing = protocol::REPORT_VSWING_CMID;  break;
        case VerticalSwing::CMidU: mode_vertical_swing = protocol::REPORT_VSWING_CMIDU; break;
        case VerticalSwing::CUp:   mode_vertical_swing = protocol::REPORT_VSWING_CUP;   break;
        default: break;
    }

    payload[protocol::REPORT_VSWING_BYTE] |= (mode_vertical_swing << protocol::REPORT_VSWING_POS);

    // HORIZONTAL SWING
    uint8_t mode_horizontal_swing = protocol::REPORT_HSWING_OFF;
    switch (this->horizontal_swing_state_) {
        case HorizontalSwing::Off:    mode_horizontal_swing = protocol::REPORT_HSWING_OFF;    break;
        case HorizontalSwing::Full:   mode_horizontal_swing = protocol::REPORT_HSWING_FULL;   break;
        case HorizontalSwing::CLeft:  mode_horizontal_swing = protocol::REPORT_HSWING_CLEFT;  break;
        case HorizontalSwing::CMidL:  mode_horizontal_swing = protocol::REPORT_HSWING_CMIDL;  break;
        case HorizontalSwing::CMid:   mode_horizontal_swing = protocol::REPORT_HSWING_CMID;   break;
        case HorizontalSwing::CMidR:  mode_horizontal_swing = protocol::REPORT_HSWING_CMIDR;  break;
        case HorizontalSwing::CRight: mode_horizontal_swing = protocol::REPORT_HSWING_CRIGHT; break;
        default: break;
    }
    payload[protocol::REPORT_HSWING_BYTE] |= (mode_horizontal_swing << protocol::REPORT_HSWING_POS);

    /* DISPLAY --------------------------------------------------------------------------- */
    uint8_t display_mode = protocol::REPORT_DISP_MODE_SET;
    if (this->mode != climate::CLIMATE_MODE_OFF && this->update_ != ACUpdate::UpdateDisplayReset)
    {
        if (this->display_state_ == DisplayMode::Set)
        {
            display_mode = protocol::REPORT_DISP_MODE_SET;
        }
        else if (this->display_state_ == DisplayMode::Act)
        {
            display_mode = protocol::REPORT_DISP_MODE_ACT;
        }
    }
    else
    {
        // When the AC is off or resetting display mode to re-trigger Actual, send "set".
        display_mode = protocol::REPORT_DISP_MODE_SET;
    }

    payload[protocol::REPORT_DISP_MODE_BYTE] |= (display_mode << protocol::REPORT_DISP_MODE_POS);

    if (this->light_state_)
    {
        payload[protocol::REPORT_DISP_ON_BYTE] |= protocol::REPORT_DISP_ON_MASK;
    }

    /* DISPLAY UNIT --------------------------------------------------------------------------- */
    if (this->display_unit_state_ == DisplayUnit::DegF)
    {
        payload[protocol::REPORT_DISP_F_BYTE] |= protocol::REPORT_DISP_F_MASK;
    }

    /* IONIZER -------------------------------------------------------------------------- */
    if (this->ionizer_state_)
    {
        payload[protocol::REPORT_IONIZER1_BYTE] |= protocol::REPORT_IONIZER1_MASK;
        payload[protocol::REPORT_IONIZER2_BYTE] |= protocol::REPORT_IONIZER2_MASK;
    }

    /* BEEPER --------------------------------------------------------------------------- */
    if (!this->beeper_state_ || this->update_ == ACUpdate::UpdateIFeelTemp ||
        this->update_ == ACUpdate::UpdateDisplayReset)
    {
        payload[protocol::REPORT_BEEPER_BYTE] |= protocol::REPORT_BEEPER_MASK;
    }

    /* SLEEP --------------------------------------------------------------------------- */
    if (this->sleep_state_)
    {
        payload[protocol::REPORT_SLEEP_BYTE] |= protocol::REPORT_SLEEP_MASK;
    }

    /* XFAN --------------------------------------------------------------------------- */
    if (this->xfan_state_)
    {
        payload[protocol::REPORT_XFAN_BYTE] |= protocol::REPORT_XFAN_MASK;
    }

    /* POWERSAVE --------------------------------------------------------------------------- */
    if (this->powersave_state_)
    {
        payload[protocol::REPORT_POWERSAVE_BYTE] |= protocol::REPORT_POWERSAVE_MASK;
    }

    /* IFEEL --------------------------------------------------------------------------- */
    if (this->ifeel_state_)
    {
        payload[protocol::REPORT_IFEEL_BYTE] |= protocol::REPORT_IFEEL_MASK;
        if (this->has_ifeel_external_temp_)
        {
            payload[protocol::REPORT_IFEEL_TEMP_BYTE] = this->ifeel_external_temp_;
        }
    }

    finalize_checksum_(full_packet, sizeof(full_packet));

    this->wait_response_ = true;
    this->waiting_telemetry_response_ = false;
    transmit_packet(full_packet, sizeof(full_packet));

    /* update setting state-machine */
    switch(this->update_)
    {
        case ACUpdate::NoUpdate:
            break;
        case ACUpdate::UpdateStart:
            this->update_ = ACUpdate::NoUpdate; // Transition directly to NoUpdate to send AF only once
            break;
        case ACUpdate::UpdateDisplayReset:
            this->update_ = ACUpdate::UpdateStart; // Follow immediately with Actual temperature
            break;
        case ACUpdate::UpdateClear:
            this->update_ = ACUpdate::NoUpdate;
            break;
        default:
            this->update_ = ACUpdate::NoUpdate;
            break;
    }
}

void GreeACCNT::send_mac_report_packet()
{
    uint8_t full_packet[16];
    uint8_t mac[6];
    get_mac_address_raw(mac);

    full_packet[0] = protocol::SYNC;
    full_packet[1] = protocol::SYNC;
    full_packet[2] = 0x0D; // Length
    full_packet[3] = protocol::CMD_OUT_MAC_REPORT;
    full_packet[4] = 0x07;
    full_packet[5] = 0x00;
    full_packet[6] = 0x00;
    full_packet[7] = 0x00;
    memcpy(&full_packet[8], mac, 6);
    full_packet[14] = 0x00;

    finalize_checksum_(full_packet, sizeof(full_packet));

    ESP_LOGD(TAG, "Sending MAC report: %02X:%02X:%02X:%02X:%02X:%02X", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    transmit_packet(full_packet, 16);
}

void GreeACCNT::send_report_query_packet(uint8_t primary_selector, uint8_t secondary_selector)
{
    uint8_t full_packet[protocol::REPORT_QUERY_FRAME_LEN] = {};
    full_packet[0] = protocol::SYNC;
    full_packet[1] = protocol::SYNC;
    full_packet[2] = protocol::REPORT_QUERY_LEN;
    full_packet[3] = protocol::CMD_OUT_REPORT_QUERY;
    full_packet[4] = primary_selector;
    full_packet[14] = secondary_selector;
    full_packet[26] = protocol::REPORT_QUERY_MODULE_ONLINE;

    finalize_checksum_(full_packet, sizeof(full_packet));

    ESP_LOGD(TAG, "Sending report query packet (primary=0x%02X, secondary=0x%02X)", primary_selector, secondary_selector);
    this->wait_response_ = true;
    this->waiting_telemetry_response_ = true;
    transmit_packet(full_packet, sizeof(full_packet));
}

/*
 * Packet handling
 */

uint8_t GreeACCNT::calculate_checksum_(const uint8_t *data, size_t len) {
    uint8_t checksum = 0;
    for (size_t i = 2; i < len - 1; i++) {
        checksum += data[i];
    }
    return checksum;
}

void GreeACCNT::finalize_checksum_(uint8_t *data, size_t len) {
    data[len - 1] = calculate_checksum_(data, len);
}

bool GreeACCNT::verify_checksum_(const uint8_t *data, size_t len) {
    return data[len - 1] == calculate_checksum_(data, len);
}

bool GreeACCNT::verify_packet()
{
    /* At least 2 sync bytes + length + type + checksum */
    if (this->serialProcess_.size < 5)
    {
        ESP_LOGW(TAG, "Dropping invalid packet (length)");
        return false;
    }

    /* The header (aka sync bytes) was checked by GreeAC::loop() */

    /* The frame len was assumed by GreeAC::loop() */

    /* Check if this packet type sould be processed */
    bool commandAllowed = false;
    for (uint8_t packet : ALLOWED_PACKETS)
    {
        if (this->serialProcess_.data[3] == packet)
        {
            commandAllowed = true;
            break;
        }
    }
    if (!commandAllowed)
    {
        ESP_LOGW(TAG, "Dropping invalid packet (command [%02X] not allowed)", this->serialProcess_.data[3]);
        return false;
    }

    if (!verify_checksum_(this->serialProcess_.data, this->serialProcess_.size))
    {
        ESP_LOGD(TAG, "Dropping invalid packet (checksum)");
        return false;
    }

    return true;
}

void GreeACCNT::handle_packet()
{
    const uint8_t cmd = this->serialProcess_.data[3];
    const uint8_t *payload = &this->serialProcess_.data[4];
    const size_t payload_len = this->serialProcess_.size - 5;

    if (cmd == protocol::CMD_IN_UNIT_REPORT)
    {
        if (this->update_ != ACUpdate::NoUpdate) {
            return;
        }

        if (payload_len <= protocol::REPORT_TEMP_ACT_BYTE) {
            ESP_LOGW(TAG, "Unit report packet too short");
            return;
        }

        /* now process the data */
        bool hasChanged = this->processUnitReport(payload, payload_len);

        if (hasChanged || reqmodechange)
        {
            ESP_LOGD(TAG, "State update: hasChanged=%d, reqmodechange=%d", hasChanged, reqmodechange);
            this->publish_state();
            reqmodechange = false;
        }
    }
    else if (cmd == protocol::CMD_IN_INDOOR_REPORT)
    {
        this->processIndoorReport(payload, payload_len);
    }
    else if (cmd == protocol::CMD_IN_OUTDOOR_REPORT)
    {
        this->processOutdoorReport(payload, payload_len);
    }
    else if (cmd == protocol::CMD_IN_MODEL_ID)
    {
        if (this->serialProcess_.size < 7) {
            ESP_LOGW(TAG, "Model ID packet too short");
            return;
        }
        uint8_t b1 = this->serialProcess_.data[4];
        uint8_t b2 = this->serialProcess_.data[5];
        uint8_t b3 = this->serialProcess_.data[6];

        uint32_t raw_model_id = (static_cast<uint32_t>(b1) << 16) |
                                (static_cast<uint32_t>(b2) << 8) |
                                static_cast<uint32_t>(b3);
        if (raw_model_id != this->model_id_raw_) {
            this->model_id_raw_ = raw_model_id;
            char buf[12];
            snprintf(buf, sizeof(buf), "%u%02u%02u", b1, b2, b3);
            ESP_LOGI(TAG, "Received Model ID: %s", buf);

            if (this->model_id_text_sensor_ != nullptr) {
                this->model_id_text_sensor_->publish_state(buf);
            }
        }
    }
    else
    {
        ESP_LOGD(TAG, "Received unknown packet type: 0x%02X", this->serialProcess_.data[3]);
    }
}

/*
 * This decodes frame recieved from AC Unit
 */
bool GreeACCNT::processUnitReport(const uint8_t *payload, size_t payload_len)
{
    bool hasChanged = false;
    bool modeChanged = false;

    climate::ClimateMode newMode = determine_mode(payload);
    if (this->mode != newMode) {
        this->mode = newMode;
        hasChanged = true;
        modeChanged = true;

        if (this->light_mode_ == LightMode::Auto)
        {
            bool new_light_state = (this->mode != climate::CLIMATE_MODE_OFF);
            if (this->light_state_ != new_light_state) {
                this->light_state_ = new_light_state;
                this->update_ = ACUpdate::UpdateStart;
            }
        }
    }
   
    uint8_t temset = (payload[protocol::REPORT_TEMP_SET_BYTE] & protocol::REPORT_TEMP_SET_MASK) >> protocol::REPORT_TEMP_SET_POS;
    hasChanged |= this->update_target_temperature((float)(temset + protocol::REPORT_TEMP_SET_OFF));
    const bool ifeel = determine_ifeel(payload);
    const uint32_t now = millis();
    if (ifeel || !this->is_indoor_report_fresh_(now)) {
        const uint8_t raw_act = payload[protocol::REPORT_TEMP_ACT_BYTE];
        if (raw_act > 0 && raw_act < protocol::REPORT_TEMP_RAW_MAX) {
            hasChanged |= this->update_current_temperature(
                static_cast<float>(static_cast<int>(raw_act) - protocol::REPORT_TEMP_ACT_OFF));
        }
    }
    const uint8_t raw_ifeel_temp = payload[protocol::REPORT_IFEEL_TEMP_BYTE];
    if (raw_ifeel_temp >= protocol::IFEEL_TEMP_MIN && raw_ifeel_temp <= protocol::IFEEL_TEMP_MAX) {
        this->update_sensor_(this->ifeel_temperature_sensor_, static_cast<float>(raw_ifeel_temp));
    } else if (raw_ifeel_temp == 0) {
        this->update_sensor_(this->ifeel_temperature_sensor_, NAN);
    }
    if (!this->is_outdoor_report_fresh_(now) && payload_len > protocol::REPORT_TEMP_OUT_BYTE) {
        const uint8_t raw_out = payload[protocol::REPORT_TEMP_OUT_BYTE];
        if (raw_out > 0 && raw_out < protocol::REPORT_TEMP_RAW_MAX) {
            this->update_sensor_(
                this->outdoor_temperature_sensor_,
                static_cast<float>(static_cast<int>(raw_out) - protocol::REPORT_TEMP_ACT_OFF));
        }
    }

    VerticalSwing verticalSwing = determine_vertical_swing(payload);
    hasChanged |= this->update_swing_vertical(verticalSwing);

    HorizontalSwing horizontalSwing = determine_horizontal_swing(payload);
    hasChanged |= this->update_swing_horizontal(horizontalSwing);

    climate::ClimateSwingMode newSwingMode;
    if (verticalSwing == VerticalSwing::Full && horizontalSwing == HorizontalSwing::Full)
        newSwingMode = climate::CLIMATE_SWING_BOTH;
    else if (verticalSwing == VerticalSwing::Full)
        newSwingMode = climate::CLIMATE_SWING_VERTICAL;
    else if (horizontalSwing == HorizontalSwing::Full)
        newSwingMode = climate::CLIMATE_SWING_HORIZONTAL;
    else
        newSwingMode = climate::CLIMATE_SWING_OFF;
    
    if (this->swing_mode != newSwingMode) {
        this->swing_mode = newSwingMode;
        hasChanged = true;
    }

    DisplayMode display = determine_display(payload);
    if (this->mode != climate::CLIMATE_MODE_OFF) {
        if (modeChanged && this->display_state_ == DisplayMode::Act) {
            // Unit just turned ON and we want Actual temperature.
            // Force an update to re-apply the setting.
            this->update_ = ACUpdate::UpdateStart;
        }
        hasChanged |= this->update_display(display);
    } else {
        // When OFF, AC unit always reports "Set temperature".
        // We only follow it if it's "Actual" (unlikely when OFF) or if we don't have a state yet.
        if (this->display_state_ == DisplayMode::Unset || display == DisplayMode::Act) {
            hasChanged |= this->update_display(display);
        }
    }

    bool light_reported = determine_light(payload);
    if (this->light_state_ != light_reported || (this->light_select_ != nullptr && !this->light_select_->active_index().has_value())) {
        if (this->light_mode_ == LightMode::Auto)
        {
            if (!modeChanged) {
                // Remote override: AC power state did not change, but light status changed.
                // We accept the new status as our desired state.
                this->light_state_ = light_reported;
            }
            // else: Mode changed, we keep our calculated light_state_ and UpdateStart set above.

            hasChanged |= this->update_light(this->light_state_);
        }
        else if (this->light_mode_ == LightMode::Off)
        {
            if (light_reported == true) {
                // Enforce OFF: unit reported light ON, so we force it back to OFF.
                this->update_ = ACUpdate::UpdateStart;
                this->light_state_ = false;
            } else {
                hasChanged |= this->update_light(false);
            }
        }
        else if (this->light_mode_ == LightMode::On)
        {
            if (light_reported == false) {
                // Enforce ON: unit reported light OFF, so we force it back to ON.
                this->update_ = ACUpdate::UpdateStart;
                this->light_state_ = true;
            } else {
                hasChanged |= this->update_light(true);
            }
        }
    }

    hasChanged |= this->update_display_unit(determine_display_unit(payload));
    hasChanged |= this->update_ionizer(determine_ionizer(payload));
    hasChanged |= this->update_sleep(determine_sleep(payload));
    hasChanged |= this->update_xfan(determine_xfan(payload));
    hasChanged |= this->update_powersave(determine_powersave(payload));
    hasChanged |= this->update_turbo(determine_turbo(payload));
    const bool was_ifeel = this->ifeel_state_;
    hasChanged |= this->update_ifeel(ifeel);
    if (!was_ifeel && ifeel && this->has_ifeel_external_temp_) {
        this->ifeel_temp_pending_ = true;
    }
    hasChanged |= this->update_quiet(determine_quiet(payload));
    hasChanged |= this->update_fan_mode(determine_fan_mode(payload));

    return hasChanged;
}

void GreeACCNT::processIndoorReport(const uint8_t *payload, size_t payload_len)
{
    if (payload_len <= protocol::INDOOR_CPS_TEMP_BYTE) {
        ESP_LOGW(TAG, "Indoor report packet too short (%u bytes)", static_cast<unsigned>(payload_len));
        return;
    }

    const uint8_t raw_act = payload[protocol::INDOOR_TEMP_ACT_BYTE];
    if (raw_act > 0 && raw_act < protocol::REPORT_TEMP_RAW_MAX) {
        float raw_env_temp = static_cast<float>(static_cast<int>(raw_act) - protocol::REPORT_TEMP_ACT_OFF);
        if ((payload[protocol::INDOOR_DFPOINT_BYTE] & protocol::INDOOR_TEMP_ACT_HALF_MASK) != 0) {
            raw_env_temp += 0.5f;
        }
        this->update_sensor_(this->indoor_raw_temperature_sensor_, raw_env_temp);

        const uint8_t cps_temp =
            (payload[protocol::INDOOR_CPS_TEMP_BYTE] & protocol::INDOOR_CPS_TEMP_MASK) >> protocol::INDOOR_CPS_TEMP_POS;
        const float current_temp = raw_env_temp - static_cast<float>(cps_temp);

        this->has_indoor_report_ = true;
        this->last_indoor_report_received_ = millis();
        if (!this->ifeel_state_ && this->update_current_temperature(current_temp)) {
            ESP_LOGD(TAG, "Updated current temperature from 0x34 report: %.1f °C (raw %.1f °C, cps -%u °C)",
                     current_temp, raw_env_temp, cps_temp);
            this->publish_state();
        }
    }

    const uint8_t raw_evap = payload[protocol::INDOOR_TEMP_EVAP_BYTE];
    if (raw_evap > 0 && raw_evap < protocol::REPORT_TEMP_RAW_MAX) {
        float evap_temp = static_cast<float>(static_cast<int>(raw_evap) - protocol::REPORT_TEMP_ACT_OFF);
        if ((payload[protocol::INDOOR_DFPOINT_BYTE] & protocol::INDOOR_TEMP_EVAP_HALF_MASK) != 0) {
            evap_temp += 0.5f;
        }
        this->update_sensor_(this->indoor_evaporator_temperature_sensor_, evap_temp);
    }
}

void GreeACCNT::processOutdoorReport(const uint8_t *payload, size_t payload_len)
{
    if (payload_len <= protocol::OUTDOOR_TEMP_DISCH_BYTE) {
        ESP_LOGW(TAG, "Outdoor report packet too short (%u bytes)", static_cast<unsigned>(payload_len));
        return;
    }

    this->has_outdoor_report_ = true;
    this->last_outdoor_report_received_ = millis();

    const uint8_t raw_amb = payload[protocol::OUTDOOR_TEMP_AMB_BYTE];
    if (raw_amb > 0 && raw_amb < protocol::REPORT_TEMP_RAW_MAX) {
        this->update_sensor_(
            this->outdoor_temperature_sensor_,
            static_cast<float>(static_cast<int>(raw_amb) - protocol::REPORT_TEMP_ACT_OFF));
    }

    const uint8_t raw_coil = payload[protocol::OUTDOOR_TEMP_COIL_BYTE];
    if (raw_coil > 0 && raw_coil < protocol::REPORT_TEMP_RAW_MAX) {
        this->update_sensor_(
            this->outdoor_coil_temperature_sensor_,
            static_cast<float>(static_cast<int>(raw_coil) - protocol::REPORT_TEMP_ACT_OFF));
    }

    const uint8_t raw_disch = payload[protocol::OUTDOOR_TEMP_DISCH_BYTE];
    if (raw_disch > 0 && raw_disch < protocol::REPORT_TEMP_RAW_MAX) {
        this->update_sensor_(
            this->compressor_discharge_temperature_sensor_,
            static_cast<float>(static_cast<int>(raw_disch) - protocol::REPORT_TEMP_ACT_OFF));
    }
}

climate::ClimateMode GreeACCNT::determine_mode(const uint8_t *payload)
{
    uint8_t mode = (payload[protocol::REPORT_MODE_BYTE] & protocol::REPORT_MODE_MASK) >> protocol::REPORT_MODE_POS;

    /* as mode presented by climate component incorporates both power and mode we will store this separately for Gree
       in _internal_ fields */
    /* check unit power flag */
    this->power_internal_ = (payload[protocol::REPORT_PWR_BYTE] & protocol::REPORT_PWR_MASK) != 0;

    /* check unit mode */
    switch (mode)
    {
        case protocol::REPORT_MODE_AUTO:
            this->mode_internal_ = climate::CLIMATE_MODE_AUTO;
            break;
        case protocol::REPORT_MODE_COOL:
            this->mode_internal_ = climate::CLIMATE_MODE_COOL;
            break;
        case protocol::REPORT_MODE_DRY:
            this->mode_internal_ = climate::CLIMATE_MODE_DRY;
            break;
        case protocol::REPORT_MODE_FAN:
            this->mode_internal_ = climate::CLIMATE_MODE_FAN_ONLY;
            break;
        case protocol::REPORT_MODE_HEAT:
            this->mode_internal_ = climate::CLIMATE_MODE_HEAT;
            break;
        default:
            ESP_LOGW(TAG, "Received unknown climate mode");
            this->mode_internal_ = climate::CLIMATE_MODE_OFF;
            break;
    }

    /* if unit is powered on - return the mode, otherwise return CLIMATE_MODE_OFF */
    if (this->power_internal_)
    {
        return this->mode_internal_;
    }
    else
    {
        return climate::CLIMATE_MODE_OFF;
    }
}

FanMode GreeACCNT::determine_fan_mode(const uint8_t *payload)
{
    /* fan setting has quite complex representation in the packet, brace for it */
    uint8_t fan_mode = (payload[protocol::REPORT_FAN_SPD1_BYTE] & protocol::REPORT_FAN_SPD1_MASK);

    switch (fan_mode) {
        case 0x01:
            return FanMode::Min;
        case 0x02:
            return FanMode::Low;
        case 0x03:
            return FanMode::Med;
        case 0x04:
            return FanMode::High;
        case 0x05:
            return FanMode::Max;
        case 0x00:
            return FanMode::Auto;
        default:
            ESP_LOGW(TAG, "Received unknown fan mode: %d", fan_mode);
            return FanMode::Auto;
    }
}

VerticalSwing GreeACCNT::determine_vertical_swing(const uint8_t *payload)
{
    uint8_t mode = (payload[protocol::REPORT_VSWING_BYTE] & protocol::REPORT_VSWING_MASK) >> protocol::REPORT_VSWING_POS;

    switch (mode) {
        case protocol::REPORT_VSWING_OFF:   return VerticalSwing::Off;
        case protocol::REPORT_VSWING_FULL:  return VerticalSwing::Full;
        case protocol::REPORT_VSWING_CUP:   return VerticalSwing::CUp;
        case protocol::REPORT_VSWING_CMIDU: return VerticalSwing::CMidU;
        case protocol::REPORT_VSWING_CMID:  return VerticalSwing::CMid;
        case protocol::REPORT_VSWING_CMIDD: return VerticalSwing::CMidD;
        case protocol::REPORT_VSWING_CDOWN: return VerticalSwing::CDown;
        case protocol::REPORT_VSWING_DOWN:  return VerticalSwing::Down;
        case protocol::REPORT_VSWING_MIDD:  return VerticalSwing::MidD;
        case protocol::REPORT_VSWING_MID:   return VerticalSwing::Mid;
        case protocol::REPORT_VSWING_MIDU:  return VerticalSwing::MidU;
        case protocol::REPORT_VSWING_UP:    return VerticalSwing::Up;
        default:
            ESP_LOGW(TAG, "Received unknown vertical swing mode");
            return VerticalSwing::Off;
    }
}

HorizontalSwing GreeACCNT::determine_horizontal_swing(const uint8_t *payload)
{
    uint8_t mode = (payload[protocol::REPORT_HSWING_BYTE] & protocol::REPORT_HSWING_MASK) >> protocol::REPORT_HSWING_POS;

    switch (mode) {
        case protocol::REPORT_HSWING_OFF:    return HorizontalSwing::Off;
        case protocol::REPORT_HSWING_FULL:   return HorizontalSwing::Full;
        case protocol::REPORT_HSWING_CLEFT:  return HorizontalSwing::CLeft;
        case protocol::REPORT_HSWING_CMIDL:  return HorizontalSwing::CMidL;
        case protocol::REPORT_HSWING_CMID:   return HorizontalSwing::CMid;
        case protocol::REPORT_HSWING_CMIDR:  return HorizontalSwing::CMidR;
        case protocol::REPORT_HSWING_CRIGHT: return HorizontalSwing::CRight;
        default:
            ESP_LOGW(TAG, "Received unknown horizontal swing mode");
            return HorizontalSwing::Off;
    }
}

DisplayMode GreeACCNT::determine_display(const uint8_t *payload)
{
    uint8_t mode = (payload[protocol::REPORT_DISP_MODE_BYTE] & protocol::REPORT_DISP_MODE_MASK) >> protocol::REPORT_DISP_MODE_POS;

    switch (mode) {
        case protocol::REPORT_DISP_MODE_AUTO:
            return DisplayMode::Set;
        case protocol::REPORT_DISP_MODE_SET:
            return DisplayMode::Set;
        case protocol::REPORT_DISP_MODE_ACT:
            return DisplayMode::Act;
        case protocol::REPORT_DISP_MODE_OUT:
            ESP_LOGW(TAG, "Outside temperature display mode is not supported and was requested by the unit. Falling back to Set temperature.");
            return DisplayMode::Set;
        default:
            ESP_LOGW(TAG, "Received unknown display mode: %d. Falling back to Set temperature.", mode);
            return DisplayMode::Set;
    }
}

bool GreeACCNT::determine_light(const uint8_t *payload)
{
    return (payload[protocol::REPORT_DISP_ON_BYTE] & protocol::REPORT_DISP_ON_MASK) != 0;
}

DisplayUnit GreeACCNT::determine_display_unit(const uint8_t *payload)
{
    if (payload[protocol::REPORT_DISP_F_BYTE] & protocol::REPORT_DISP_F_MASK)
    {
        return DisplayUnit::DegF;
    }
    else
    {
        return DisplayUnit::DegC;
    }
}

bool GreeACCNT::determine_ionizer(const uint8_t *payload){
    bool ionizer1 = (payload[protocol::REPORT_IONIZER1_BYTE] & protocol::REPORT_IONIZER1_MASK) != 0;
    bool ionizer2 = (payload[protocol::REPORT_IONIZER2_BYTE] & protocol::REPORT_IONIZER2_MASK) != 0;
    return ionizer1 || ionizer2;
}

bool GreeACCNT::determine_sleep(const uint8_t *payload){
    return (payload[protocol::REPORT_SLEEP_BYTE] & protocol::REPORT_SLEEP_MASK) != 0;
}

bool GreeACCNT::determine_xfan(const uint8_t *payload){
    return (payload[protocol::REPORT_XFAN_BYTE] & protocol::REPORT_XFAN_MASK) != 0;
}

bool GreeACCNT::determine_powersave(const uint8_t *payload){
    return (payload[protocol::REPORT_POWERSAVE_BYTE] & protocol::REPORT_POWERSAVE_MASK) != 0;
}

bool GreeACCNT::determine_turbo(const uint8_t *payload){
    return (payload[protocol::REPORT_FAN_TURBO_BYTE] & protocol::REPORT_FAN_TURBO_MASK) != 0;
}

bool GreeACCNT::determine_ifeel(const uint8_t *payload){
    return (payload[protocol::REPORT_IFEEL_BYTE] & protocol::REPORT_IFEEL_MASK) != 0;
}

QuietMode GreeACCNT::determine_quiet(const uint8_t *payload){
    if (payload[protocol::REPORT_FAN_QUIET_BYTE] & protocol::REPORT_FAN_QUIET_MASK)
        return QuietMode::On;
    if (payload[protocol::REPORT_FAN_QUIET_BYTE] & protocol::REPORT_FAN_QUIET_AUTO_MASK)
        return QuietMode::Auto;
    return QuietMode::Off;
}


/*
 * Sensor handling
 */

void GreeACCNT::on_vertical_swing_change(VerticalSwing swing)
{
    if (this->state_ != ACState::Ready)
        return;

    ESP_LOGD(TAG, "Setting vertical swing position");

    this->mark_for_update_();
    this->vertical_swing_state_ = swing;
}

void GreeACCNT::on_horizontal_swing_change(HorizontalSwing swing)
{
    if (this->state_ != ACState::Ready)
        return;

    ESP_LOGD(TAG, "Setting horizontal swing position");

    this->mark_for_update_();
    this->horizontal_swing_state_ = swing;
}

void GreeACCNT::on_display_change(DisplayMode display)
{
    if (this->state_ != ACState::Ready)
        return;

    ESP_LOGD(TAG, "Setting display mode");

    this->mark_for_update_();
    this->display_state_ = display;
}

void GreeACCNT::on_show_actual_temperature()
{
    if (this->state_ != ACState::Ready || this->mode == climate::CLIMATE_MODE_OFF)
    {
        ESP_LOGD(TAG, "Ignoring show actual temperature request (ready=%d, off=%d)",
                 this->state_ == ACState::Ready, this->mode == climate::CLIMATE_MODE_OFF);
        return;
    }

    ESP_LOGD(TAG, "Triggering actual temperature display");

    if (this->display_state_ == DisplayMode::Act)
    {
        this->reqmodechange = true;
        this->update_ = ACUpdate::UpdateDisplayReset;
    }
    else
    {
        this->display_state_ = DisplayMode::Act;
        this->mark_for_update_();
    }
}

void GreeACCNT::on_display_unit_change(DisplayUnit display_unit)
{
    if (this->state_ != ACState::Ready)
        return;

    ESP_LOGD(TAG, "Setting display unit");

    this->mark_for_update_();
    this->display_unit_state_ = display_unit;
}

void GreeACCNT::on_light_mode_change(LightMode mode)
{
    if (this->state_ != ACState::Ready)
        return;

    ESP_LOGD(TAG, "Setting light mode to %u", static_cast<uint8_t>(mode));

    this->mark_for_update_();
    this->light_mode_ = mode;

    if (this->light_mode_ == LightMode::Auto)
    {
        this->light_state_ = (this->mode != climate::CLIMATE_MODE_OFF);
    }
    else if (this->light_mode_ == LightMode::On)
    {
        this->light_state_ = true;
    }
    else
    {
        this->light_state_ = false;
    }
}

void GreeACCNT::on_ionizer_change(bool ionizer)
{
    if (this->state_ != ACState::Ready)
        return;

    ESP_LOGD(TAG, "Setting ionizer");

    this->mark_for_update_();
    this->ionizer_state_ = ionizer;
}

void GreeACCNT::on_beeper_change(bool beeper)
{
    ESP_LOGD(TAG, "Setting beeper to %s", beeper ? "ON" : "OFF");
    this->beeper_state_ = beeper;
}

void GreeACCNT::on_sleep_change(bool sleep)
{
    if (this->state_ != ACState::Ready)
        return;

    ESP_LOGD(TAG, "Setting sleep");

    this->mark_for_update_();
    this->sleep_state_ = sleep;
}

void GreeACCNT::on_xfan_change(bool xfan)
{
    if (this->state_ != ACState::Ready)
        return;

    ESP_LOGD(TAG, "Setting xfan");

    this->mark_for_update_();
    this->xfan_state_ = xfan;
}

void GreeACCNT::on_powersave_change(bool powersave)
{
    if (this->state_ != ACState::Ready)
        return;

    ESP_LOGD(TAG, "Setting powersave");

    this->mark_for_update_();
    this->powersave_state_ = powersave;
}

void GreeACCNT::on_turbo_change(bool turbo)
{
    if (this->state_ != ACState::Ready)
        return;

    ESP_LOGD(TAG, "Setting turbo");

    this->mark_for_update_();
    this->turbo_state_ = turbo;

    /* Requirement 1: when turbo gets on, quite must get off. */
    if (turbo) {
        this->update_quiet(QuietMode::Off);
    }
}

void GreeACCNT::on_ifeel_change(bool ifeel)
{
    if (this->state_ != ACState::Ready)
        return;

    ESP_LOGD(TAG, "Setting ifeel to %s", ifeel ? "ON" : "OFF");

    this->mark_for_update_();
    this->ifeel_state_ = ifeel;
    this->ifeel_temp_pending_ = (ifeel && this->has_ifeel_external_temp_);
}

void GreeACCNT::on_ifeel_temperature_change(uint8_t temperature)
{
    if (this->state_ != ACState::Ready || !this->ifeel_state_)
        return;

    ESP_LOGD(TAG, "Queueing I-Feel temperature update: %u °C", temperature);
    this->ifeel_temp_pending_ = true;
}

void GreeACCNT::on_quiet_change(QuietMode quiet)
{
    if (this->state_ != ACState::Ready)
        return;

    ESP_LOGD(TAG, "Setting quiet mode");

    this->mark_for_update_();
    this->quiet_state_ = quiet;

    /* Requirement 1: when gets on/auto then turbo must go off. */
    if (quiet != QuietMode::Off) {
        this->update_turbo(false);
    }
}

}  // namespace CNT
}  // namespace gree_ac
}  // namespace esphome
