// ============================================================================
// RGB SERIAL COMMUNICATION  (minimal)
// ============================================================================
// The browser owns all animation logic (flash, fade, multi-beep tones).
// Firmware only applies atomic primitives it receives:
//
// RGB_SET,R,G,B                - Set colour (0-255)
// TONE_PLAY,frequency,duration - One blocking beep (duration max 255 ms)
// VOLTAGE_REQUEST              - Request battery voltage reading
// THRESHOLDS_GET               - Reply THRESHOLDS,<start_mV>,<stop_mV>
//
// Session handshake:
// EDITOR_HEARTBEAT -> EDITOR_ACTIVE
// EDITOR_OFF
//
// Monitor session (Designer "Monitor" tab, normal operation + live streaming):
// MONITOR_HEARTBEAT -> MONITOR_ACTIVE
// MONITOR_OFF
// ============================================================================

const byte RGB_SERIAL_BUFFER_SIZE = 24;  // longest line "RGB_SET,255,255,255" = 19 chars
char RGB_SERIAL_BUFFER[RGB_SERIAL_BUFFER_SIZE];
byte RGB_SERIAL_LENGTH = 0;
bool RGB_SERIAL_OVERFLOW = false;

// ============================================================================
// Parse n comma-separated unsigned decimals into v[]; true only if the whole
// string is consumed
// ============================================================================
static bool PARSE_ARGS(const char* p, uint16_t* v, byte n) {
  for (byte i = 0; i < n; i++) {
    if (*p < '0' || *p > '9') return false;
    uint16_t x = 0;
    while (*p >= '0' && *p <= '9') x = x * 10 + (*p++ - '0');
    v[i] = x;
    if (i < n - 1 && *p++ != ',') return false;
  }
  return *p == '\0';
}

// ============================================================================
// Process a complete RGB serial command
// ============================================================================
void PROCESS_RGB_SERIAL_COMMAND() {
  RGB_SERIAL_BUFFER[RGB_SERIAL_LENGTH] = '\0';

  if (strcmp_P(RGB_SERIAL_BUFFER, PSTR("EDITOR_HEARTBEAT")) == 0) {
    EDITOR_LAST_HEARTBEAT = millis();
    if (MONITOR_ACTIVE) MONITOR_STOP();  // Designer and Monitor tabs are mutually exclusive
    if (REMOTE_CONTROL_MODE_ACTIVE) {
      REMOTE_CONTROL_MODE_ACTIVE = false;
      RESET_FEEDBACK_TIMERS();
      FEEDBACK_LED_ACTIVE = false;
      FEEDBACK_OFF_ACTIVE = false;
      led.setColor(RED_INTENSITY, GREEN_INTENSITY, BLUE_INTENSITY);
    }
    Serial.println(F("EDITOR_ACTIVE"));
    return;
  }

  if (strcmp_P(RGB_SERIAL_BUFFER, PSTR("EDITOR_OFF")) == 0) {
    if (!REMOTE_CONTROL_MODE_ACTIVE) {
      REMOTE_CONTROL_MODE_ACTIVE = true;
      RESET_FEEDBACK_TIMERS();
      FEEDBACK_MODE(BATTERY_VOLTAGE_STATUS);
    }
    return;
  }

  // MONITOR_HEARTBEAT: normal operation (leaves editor mode) + streaming on.
  if (strcmp_P(RGB_SERIAL_BUFFER, PSTR("MONITOR_HEARTBEAT")) == 0) {
    MONITOR_LAST_HEARTBEAT = millis();
    if (!REMOTE_CONTROL_MODE_ACTIVE) {
      REMOTE_CONTROL_MODE_ACTIVE = true;
      RESET_FEEDBACK_TIMERS();
      FEEDBACK_MODE(BATTERY_VOLTAGE_STATUS);
    }
    if (!MONITOR_ACTIVE) MONITOR_START();
    Serial.println(F("MONITOR_ACTIVE"));
    return;
  }

  if (strcmp_P(RGB_SERIAL_BUFFER, PSTR("MONITOR_OFF")) == 0) {
    if (MONITOR_ACTIVE) MONITOR_STOP();
    return;
  }

  // VOLTAGE_REQUEST  (accepts optional "();" suffix)
  if (strncmp_P(RGB_SERIAL_BUFFER, PSTR("VOLTAGE_REQUEST"), 15) == 0) {
    if (CHARGING_ACTIVE) {
      // READ_BATTERY_VOLTAGE() never measures while charging (the charger would distort
      // the reading). Make the next periodic charge check due now instead: the charger is
      // paused, the voltage settles, the battery is measured and VBAT is sent.
      if (!CHARGING_PAUSED && !BATTERY_MEASUREMENT_ACTIVE) {
        LAST_TIME_VOLTAGE_READING = millis() - TIME_TO_CHECK_BATTERY_CHARGE_STATE;
      }
    } else {
      REQUEST_BATTERY_VOLTAGE_READING();
    }
    return;
  }

  // THRESHOLDS_GET -> THRESHOLDS,<start_mV>,<stop_mV>
  if (strcmp_P(RGB_SERIAL_BUFFER, PSTR("THRESHOLDS_GET")) == 0) {
    Serial.print(F("THRESHOLDS,"));
    Serial.print(START_CHARGING_VOLTAGE);
    Serial.print(',');
    Serial.println(STOP_CHARGING_VOLTAGE);
    SEND_CHARGE_STATE();  // the Designer also needs the current charging state after connecting
    return;
  }

  if (REMOTE_CONTROL_MODE_ACTIVE) return;

  uint16_t v[3];

  // TONE_PLAY,frequency,duration
  if (strncmp_P(RGB_SERIAL_BUFFER, PSTR("TONE_PLAY,"), 10) == 0) {
    if (PARSE_ARGS(RGB_SERIAL_BUFFER + 10, v, 2) && v[0] != 0) {
      if (v[1] == 0) v[1] = 1;
      if (v[1] > 255) v[1] = 255;       // MY_TONE takes a byte
      MY_TONE(v[0], (uint8_t)v[1], 1);  // single beep; browser sequences multiples
    }
    return;
  }

  // RGB_SET,R,G,B
  if (strncmp_P(RGB_SERIAL_BUFFER, PSTR("RGB_SET,"), 8) == 0) {
    if (PARSE_ARGS(RGB_SERIAL_BUFFER + 8, v, 3) && v[0] < 256 && v[1] < 256 && v[2] < 256) {
      RED_INTENSITY = v[0];
      GREEN_INTENSITY = v[1];
      BLUE_INTENSITY = v[2];
      led.setColor(RED_INTENSITY, GREEN_INTENSITY, BLUE_INTENSITY);
    }
  }
}

// ============================================================================
// Read and process incoming browser serial commands
// ============================================================================
void HANDLE_RGB_SERIAL() {
  while (Serial.available()) {
    char incoming = Serial.read();
    if (incoming == '\r') continue;
    if (incoming == '\n') {
      if (!RGB_SERIAL_OVERFLOW && RGB_SERIAL_LENGTH > 0) {
        PROCESS_RGB_SERIAL_COMMAND();
      }
      RGB_SERIAL_LENGTH = 0;
      RGB_SERIAL_OVERFLOW = false;
    } else if (!RGB_SERIAL_OVERFLOW) {
      if (RGB_SERIAL_LENGTH < RGB_SERIAL_BUFFER_SIZE - 1) {
        RGB_SERIAL_BUFFER[RGB_SERIAL_LENGTH++] = incoming;
      } else {
        RGB_SERIAL_OVERFLOW = true;
      }
    }
  }
}
