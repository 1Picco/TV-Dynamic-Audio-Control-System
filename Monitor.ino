// ============================================================================
// MONITOR FUNCTIONS (live debug stream for the Designer "Monitor" tab)
// See the protocol description in the main sketch file.
// ============================================================================

// Audio window collected between two "A" lines.
static uint16_t MON_AUDIO_MIN = 1023;
static uint16_t MON_AUDIO_MAX = 0;
static uint8_t MON_STATE = 0;
static bool MON_HAVE_SAMPLE = false;
static unsigned long MON_LAST_FLUSH = 0;

// Last configuration sent, used to report changes only.
static bool MON_CFG_SENT = false;
static uint16_t MON_CFG_HIGH = 0;
static uint16_t MON_CFG_LOW = 0;
static int8_t MON_CFG_REACTION = 0;

// ============================================================================
// Battery voltage report: VBAT,<mV>. Always sent (not only in monitor mode),
// the Designer battery panel is fed from it.
// ============================================================================
void SEND_VBAT(uint16_t mV) {
  Serial.print(F("VBAT,"));
  Serial.println(mV);
}

// ============================================================================
// Charging state report: CHG,<0|1>. Always sent (not only in monitor mode),
// the Designer "Charging" badge is fed from it.
// ============================================================================
void SEND_CHARGE_STATE() {
  Serial.print(F("CHG,"));
  Serial.println(CHARGING_ACTIVE ? 1 : 0);
}

// Sends CHG whenever the charging state changes (and once after startup).
// Called every loop pass from HANDLE_STATUS().
void CHARGE_STATE_TICK() {
  static int8_t lastSent = -1;
  const int8_t current = CHARGING_ACTIVE ? 1 : 0;
  if (current != lastSent) {
    lastSent = current;
    SEND_CHARGE_STATE();
  }
}

// ============================================================================
// Event report: E,<code>[,<arg>]. Only sent while the monitor is active.
// ============================================================================
void MONITOR_EVENT(uint8_t code, int16_t arg) {
  if (!MONITOR_ACTIVE) return;

  Serial.print('E');
  Serial.print(',');
  Serial.print(code);
  if (arg != MON_NO_ARG) {
    Serial.print(',');
    Serial.print(arg);
  }
  Serial.println();
}

// ============================================================================
// Start / stop a monitor session.
// ============================================================================
void MONITOR_START() {
  MONITOR_ACTIVE = true;
  MON_AUDIO_MIN = 1023;
  MON_AUDIO_MAX = 0;
  MON_HAVE_SAMPLE = false;
  MON_CFG_SENT = false;  // force a CFG line right away
  MON_LAST_FLUSH = millis();

  if (VOLTAGE > 0) SEND_VBAT(VOLTAGE);
}

void MONITOR_STOP() {
  MONITOR_ACTIVE = false;
  GO_TO_SLEEP_START_TIME = millis();  // do not fall asleep the moment the monitor closes
}

// ============================================================================
// Called every loop pass from HANDLE_STATUS().
// Stops the session when the heartbeat is missing and reports baseline /
// reaction changes (CFG line).
// ============================================================================
void MONITOR_TICK() {
  if (!MONITOR_ACTIVE) return;

  if (millis() - MONITOR_LAST_HEARTBEAT >= MONITOR_HEARTBEAT_TIMEOUT) {
    MONITOR_STOP();
    return;
  }

  if (!MON_CFG_SENT || MON_CFG_HIGH != AUDIO_BASELINE_HIGH || MON_CFG_LOW != AUDIO_BASELINE_LOW
      || MON_CFG_REACTION != PREVIOUS_REACTION_DELAY) {

    MON_CFG_SENT = true;
    MON_CFG_HIGH = AUDIO_BASELINE_HIGH;
    MON_CFG_LOW = AUDIO_BASELINE_LOW;
    MON_CFG_REACTION = PREVIOUS_REACTION_DELAY;

    Serial.print(F("CFG,"));
    Serial.print(MON_CFG_HIGH);
    Serial.print(',');
    Serial.print(MON_CFG_LOW);
    Serial.print(',');
    Serial.println(MON_CFG_REACTION);
  }
}

// ============================================================================
// Called once per audio-control pass with the filtered audio value.
// Keeps the lowest and highest value seen in the current window, so loud
// peaks are not lost, and sends one "A" line per MONITOR_SAMPLE_INTERVAL_MS.
// ============================================================================
void MONITOR_SAMPLE(uint16_t audio, uint8_t audioState) {
  if (!MONITOR_ACTIVE) return;

  if (audio < MON_AUDIO_MIN) MON_AUDIO_MIN = audio;
  if (audio > MON_AUDIO_MAX) MON_AUDIO_MAX = audio;
  MON_STATE = audioState;
  MON_HAVE_SAMPLE = true;

  unsigned long now = millis();
  if (now - MON_LAST_FLUSH < MONITOR_SAMPLE_INTERVAL_MS) return;
  MON_LAST_FLUSH = now;

  Serial.print('A');
  Serial.print(',');
  Serial.print(MON_AUDIO_MIN);
  Serial.print(',');
  Serial.print(MON_AUDIO_MAX);
  Serial.print(',');
  Serial.print(MON_STATE);
  Serial.print(',');
  Serial.println(VOLUME_REDUCTION_COUNTER);

  MON_AUDIO_MIN = 1023;
  MON_AUDIO_MAX = 0;
  MON_HAVE_SAMPLE = false;
}
