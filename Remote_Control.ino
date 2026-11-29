// ============================================================================
// IR REMOTE FUNCTIONS
// ============================================================================

extern const uint8_t PHILIPS_CODES[];
extern const uint8_t SAMSUNG_CMD[];
extern const uint8_t IR_TO_SAMSUNG_SIZE;

// ============================================================================
// Function to handle IR remote control commands for TV control
// Processes IR signals and sends corresponding Samsung TV commands

void REMOTE_CONTROL_MODE() {

  // Any IR command cancels the delayed TV power off, except VOL+ / VOL-.
  if (FILTERED_CODE != 0x10 && FILTERED_CODE != 0x11) TV_AUTO_POWER_OFF_ACTIVE = false;

  MONITOR_EVENT(EV_IR_CODE, FILTERED_CODE);

  switch (FILTERED_CODE) {

    // VOL- (remote code: E0E0D02F)
    // Send Samsung Volume Down and provide red LED feedback.
    // A held/repeating command uses a steady LED; a single command flashes.
    case 0x11:

      sendSamsungCode(0x0B);  // Send Vol - signal
      MUTED = false;          // Deactivates TV MUTED function if was enabled.

      if (LOAD_TEST_ACTIVE) break;
      if (!CHARGING_ACTIVE) {  // If battery charging active, skip LED feedback.
        // If single button pess flash LED RED, else if button is hold pressed set LED RED.
        IR_CODE_REPEATING ? led.setColor(220, 20, 0) : led.flash(220, 20, 0, 35, 0, 1);
      }
      break;

    // VOL+ (remote code: E0E0E01F)
    // Send Samsung Volume Up and provide green LED feedback.
    // A held/repeating command uses a steady LED; a single command flashes.
    case 0x10:
      sendSamsungCode(0x07);  // Send Vol + signal
      MUTED = false;          //Deactivates TV MUTED function if was enabled.

      if (LOAD_TEST_ACTIVE) break;
      if (!CHARGING_ACTIVE) {  // If battery charging active, skip LED feedback.
        // If single button pess flash LED GREEN, else if button is hold pressed set LED GREEN.
        IR_CODE_REPEATING ? led.setColor(40, 220, 0) : led.flash(40, 220, 0, 35, 0, 1);
      }
      break;

    // DEADBAND - (shrink detection window)
    // Reduce the audio deadband so the system reacts to smaller changes
    // around the current audio baseline.
    // The adjustment is limited to MAX_SHRINK_STEPS.
    case 0x2B:
      if (DEADBAND_COUNTER > -MAX_SHRINK_STEPS) {
        DEADBAND_COUNTER--;
        AUDIO_BASELINE_HIGH = max(0, 660 + (DEADBAND_COUNTER * 40));
        AUDIO_BASELINE_LOW = min(1023, 340 - (DEADBAND_COUNTER * 40));
      }
      // At the minimum setting, give a different tone and white feedback
      // to indicate that no further adjustment is possible.
      if (DEADBAND_COUNTER <= -MAX_SHRINK_STEPS) {
        MY_TONE(3300, 0, 25, 2, 35);
        led.flash(220, 220, 200, 50, 50, 2);
      } else {
        MY_TONE(3300, 30, 1);
        led.flash(100, 0, 100, 50, 0, 1);
      }
      break;

    // DEADBAND + (expand detection window)
    // Increase the audio deadband so larger changes are required
    // before the audio level is considered to have changed.
    // The adjustment is limited to MAX_EXPAND_STEPS.
    case 0x28:

      if (DEADBAND_COUNTER < MAX_EXPAND_STEPS) {
        DEADBAND_COUNTER++;
        AUDIO_BASELINE_HIGH = 660 + (DEADBAND_COUNTER * 40);
        AUDIO_BASELINE_LOW = max(0, 340 - (DEADBAND_COUNTER * 40));
      }
      // At the maximum setting, give a different tone and white feedback
      // to indicate that no further adjustment is possible.
      if (DEADBAND_COUNTER >= MAX_EXPAND_STEPS) {
        MY_TONE(4000, 0, 25, 2, 35);
        led.flash(220, 220, 200, 50, 50, 2);
      } else {
        MY_TONE(4000, 30, 1);
        led.flash(0, 75, 220, 50, 0, 1);
      }
      break;

    // Charging manual start / stop toggle
    // Manually starts or stops the charging cycle and stores the new
    // charging state in EEPROM.
    case 0x38:
      {
        // A new cycle starts when the previous one is complete, otherwise it stops.
        const bool start = CHARGING_CYCLE_COMPLETE;

        if (start) {
          // Abort a running battery load test, otherwise BATTERY_MEASUREMENT_ACTIVE
          // stays set and BATTERY_CHARGE_CHECK() never gets past its early return.
          digitalWrite(PIN_BATTERY_LOAD, LOW);
          LOAD_TEST_ACTIVE = false;
          BATTERY_MEASUREMENT_ACTIVE = false;

          // Measure the battery with the charger still off. The charge LED color
          // is taken from this value, so no pause/measure/restart is needed later.
          VOLTAGE_DURING_PAUSED_CHARGING = GET_BATTERY_VOLTAGE();
          SEND_VBAT(VOLTAGE_DURING_PAUSED_CHARGING);

          // Battery already full: do not start charging.
          if (VOLTAGE_DURING_PAUSED_CHARGING >= STOP_CHARGING_VOLTAGE) {
            VOLTAGE = VOLTAGE_DURING_PAUSED_CHARGING;
            MONITOR_EVENT(EV_CHARGE_FULL);
            MY_TONE(4000, -235, 20, 3);
            led.flash(0, 220, 0, 30, 50, 2);
            delay(MS(200));
            break;
          }
        }

        CHARGING_CYCLE_COMPLETE = !start;

        MONITOR_EVENT(EV_CHARGE_USER, start);

        digitalWrite(PIN_CHARGE_CONTROL, start ? HIGH : LOW);
        eepromWearLevelWrite(EEPROM_CHARGING_ACTIVE_BASE, start);
        LOW_VOLTAGE_START_CHARGING = start;
        CHARGING_ACTIVE = start;
        PAUSE_CHARGING_TO_READ_VOLTAGE = 0;
        MY_TONE(start ? 3250 : 3750, start ? +250 : -250, 20, 2);

        if (start) {
          // Voltage was just measured, so the first pause for a stabilized
          // measurement is due after the normal TIME_TO_CHECK_BATTERY_CHARGE_STATE.
          LAST_TIME_VOLTAGE_READING = millis();
        } else {
          led.off();
          REQUEST_BATTERY_VOLTAGE_READING();
        }

        delay(MS(200));
        break;
      }

    // Reset
    // Flash cyan feedback and perform a hardware reset by pulling
    // arduino RESET pin LOW trough 1K resistor.
    case 0x31:
      led.flash(0, 100, 100, 80, 100, 2);
      arduinoReset();
      break;

    // Toggle Tone System
    // Enable or disable the tone feedback system.
    // When enabled, play a confirmation tone.
    case 0x3C:
      MY_TONE_ENABLED = !MY_TONE_ENABLED;
      if (MY_TONE_ENABLED) MY_TONE(4000, 30, 1);
      MY_TONE_ENABLED ? led.flash(0, 220, 0, 30, 50, 2) : led.flash(220, 0, 0, 30, 50, 2);

      MONITOR_EVENT(EV_TONE_FEEDBACK, MY_TONE_ENABLED);

      delay(MS(250));
      break;

    // Tone / Volume control toggle button
    // When the tone system is disabled, this button sends Samsung Mute.
    // Otherwise, it toggles automatic volume control on/off.
    case 0x0D:
      if (!MY_TONE_ENABLED) {
        sendSamsungCode(0x0F);  // Send MUTE signal.
        MUTED = !MUTED;
        MONITOR_EVENT(EV_TV_MUTE, MUTED);
      } else {
        VOLUME_CONTROL_ACTIVE = !VOLUME_CONTROL_ACTIVE;
        VOLUME_CONTROL_ACTIVE ? led.flash(0, 220, 0, 30, 50, 2) : led.flash(220, 0, 0, 30, 50, 2);
        MONITOR_EVENT(EV_VOLUME_CONTROL, VOLUME_CONTROL_ACTIVE);
      }

      delay(MS(250));
      break;

    // Netflix button repurposed to select Jellyfin or the TV source.
    // Uses the TV menu to select the required app/source instead of opening Netflix.
    // The current Jellyfin selection and HDMI selection state are stored in EEPROM.
    case 0x76:
      SELECT_JELLYFIN = !SELECT_JELLYFIN;
      SELECT_HDMI = false;
      eepromWearLevelWrite(EEPROM_JELLYFIN_SELECT_BASE, SELECT_JELLYFIN);
      eepromWearLevelWrite(EEPROM_HDMI_SELECT_BASE, SELECT_HDMI);

      // Open the TV menu (HOME) containing the Jellyfin app and TV source.
      sendSamsungCode(0x79);
      led.flash(SELECT_JELLYFIN ? 0 : 220, SELECT_JELLYFIN ? 100 : 220, SELECT_JELLYFIN ? 100 : 200, 250, 550, 1);

      // Move left or right twice to select Jellyfin or the TV source.
      for (byte repeat = 0; repeat < 2; repeat++) {
        sendSamsungCode(SELECT_JELLYFIN ? 0x65 : 0x62);  // Left x2 or Right x2
        led.flash(0, 50, 200, 100, 550, 1);
      }

      // Confirm the selected app/source with OK button.
      sendSamsungCode(0x68);

      // Final feedback indicates the selected Jellyfin/source state.
      led.flash(SELECT_JELLYFIN ? 0 : 220, SELECT_JELLYFIN ? 100 : 220, SELECT_JELLYFIN ? 100 : 200, 50, 85, 2);
      break;

    // Delayed TV Power Off
    // Start a 30-minute countdown. Any subsequent remote command
    // resets the countdown through RESET_FEEDBACK_TIMERS().
    case 0xBE:
      TV_AUTO_POWER_OFF_ACTIVE = true;
      MONITOR_EVENT(EV_POWER_OFF_SCHEDULED);
      led.flash(220, 100, 0, 100, 100, 5);
      break;

    case 0xD2:
      sendSamsungCode(0x6B);
      break;

    // Sleep
    // Enter sleep mode and allow the IR system to wake the controller.
    case 0x37:
      GO_TO_SLEEP(true);
      break;

    // Turn TV ON/OFF
    // Send the Samsung Power command and then put the controller to sleep.
    case 0x0C:
      sendSamsungCode(0x02);
      led.flash(220, 220, 200, 50, 1000, 1);
      GO_TO_SLEEP(true);
      break;

    // Verify battery voltage
    // Display the battery voltage using the dedicated LED feedback sequence.
    case 0x9F:
      MONITOR_EVENT(EV_BATTERY_BLINK);
      VERIFY_BATTERY_VOLTAGE();
      break;

    // PLAY
    case 0x2C:
      sendSamsungCode(0x47);
      break;

    // PAUSE
    case 0x30:
      sendSamsungCode(0x4A);
      break;

    // MULTIVIEW / HDMI Toggle
    // Toggle the HDMI selection and send the corresponding Samsung command.
    // The selected state is stored in EEPROM.
    case 0x5D:
      SELECT_HDMI = !SELECT_HDMI;
      sendSamsungCode(SELECT_HDMI ? 0x8B : 0x1B);
      eepromWearLevelWrite(EEPROM_HDMI_SELECT_BASE, SELECT_HDMI);

      MONITOR_EVENT(EV_HDMI_SOURCE, SELECT_HDMI);

      delay(MS(500));
      break;

    // Unmatched command -> fallback to generic repeat blink
    // For commands without an explicit case above, first provide the normal
    // battery-color feedback, then check the lookup table for a Samsung
    // command mapped to the received Philips remote code.
    default:
      if (!CHARGING_ACTIVE) FEEDBACK_MODE(BLINK);

      // Check PROGMEM Lookup table for non-explicit codes
      for (byte i = 0; i < IR_TO_SAMSUNG_SIZE; i++) {
        uint8_t irCode = pgm_read_byte(&PHILIPS_CODES[i]);

        // When a matching Philips code is found, send the corresponding
        // Samsung command from the lookup table.
        if (FILTERED_CODE == irCode) {
          sendSamsungCode(i, true);
          break;
        }
      }
      break;
  }

  // Short delay after every processed IR command.
  // Repeating commands use a shorter delay so held buttons remain responsive.
  delay(IR_CODE_REPEATING ? 1 : 150);
}
