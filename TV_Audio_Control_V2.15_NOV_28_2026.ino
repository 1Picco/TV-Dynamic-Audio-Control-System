/*
   TV Dynamic Audio Control System
   Copyright (C) 2026 Attila

   This program is free software: you can redistribute it and/or modify
   it under the terms of the GNU General Public License as published by
   the Free Software Foundation, either version 3 of the License, or
   (at your option) any later version.

   This program is distributed in the hope that it will be useful,
   but WITHOUT ANY WARRANTY; without even the implied warranty of
   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
   GNU General Public License for more details.

   You should have received a copy of the GNU General Public License
   along with this program. If not, see <https://www.gnu.org/licenses/>.
*/

// TV Dynamic Audio Control System
// This Arduino project automatically adjusts TV volume based on audio levels
// and provides IR remote control functionality for Samsung TVs

#include <util/atomic.h>
#include <avr/sleep.h>
#include <avr/power.h>
#include <IRremote.h>
#include <RGBLed.h>
#include <EEPROM.h>

#include <string.h>
// Serial communication function declarations
void HANDLE_RGB_SERIAL();

// ============================================================================
// PIN DEFINITIONS - Hardware connections
// ============================================================================

const uint8_t PIN_AUDIO = A0;            // Audio input pin - connects to microphone/audio sensor
const uint8_t PIN_REACT = A1;            // Reactivity potentiometer pin - controls system responsiveness
const uint8_t PIN_BATTERY_VOLTAGE = A3;  // Battery VOLTAGE monitoring pin - VOLTAGE divider input
const uint8_t PERIPHERAL_POWER = A5;     // Controls 3.3V power to external peripherals
const uint8_t PIN_IR_RECEIVER = 2;       // IR receiver pin - receives remote control signals
const uint8_t PIN_IR_LED = 3;            // IR LED pin - sends commands to TV
const uint8_t PIN_CHARGE_CONTROL = 4;    // Battery CHARGE_CONTROL control pin - enables/disables charging
const uint8_t RESET_PIN = 5;             // Arduino RESET pin
const uint8_t PIN_BATTERY_LOAD = 7;      // Battery load pin - applies load when measuring voltage during charging pause

// ============================================================================
// HARDWARE OBJECTS - IR and LED interfaces
// ============================================================================

RGBLed led(10, 6, 9, RGBLed::COMMON_ANODE);  // RGB LED object - pins 10,6,9 for R,G,B

IRrecv irrecv(PIN_IR_RECEIVER);  // IR receiver object - listens for remote signals
decode_results results;          // IR code results object - stores decoded IR data

// ============================================================================
// STATE DEFINITIONS - LED feedback modes
// ============================================================================
// LED feedback modes should NOT be #define macros.
// Using an enum prevents name collisions (especially with the word "IR") and
// makes debugging easier.
// ============================================================================

enum FEEDBACK_MODE : uint8_t {
  BLINK = 0,               // IR detected state - LED feedback when IR signal received
  BATTERY_VOLTAGE_STATUS,  // Battery VOLTAGE status - LED shows current battery level
  RGB_LED_OFF              // LED feedback turned off state
};

// ============================================================================
// AUDIO PROCESSING CONSTANTS
// ============================================================================
// Audio processing constants should NOT be #define macros.
// Using const makes them type-safe and easier to debug.
// ============================================================================

#define MAX_EXPAND_STEPS 6  // 6 steps * 40 = 240 max range
#define MAX_SHRINK_STEPS 3  // 3 steps * 40 = 120 min range (or whatever you want)

uint16_t AUDIO_BASELINE_HIGH = 660;         // Upper threshold for loud audio detection
uint16_t AUDIO_BASELINE_LOW = 340;          // Lower threshold for loud audio detection
const uint16_t ANALOG_READ_DELAY_MS = 500;  // Delay between analog readings

// ============================================================================
// EEPROM WEAR LEVELING - Spread writes to reduce wear
// ============================================================================
// EEPROM addresses and sizes should NOT be #define macros.
// Using const makes them type-safe and prevents macro name collisions.
// ============================================================================

const uint8_t EEPROM_JELLYFIN_SELECT_BASE = 0;   // Base address for JELLYFIN select (uses 0-7)
const uint8_t EEPROM_HDMI_SELECT_BASE = 8;       // Base address for HDMI select (uses 8-15)
const uint8_t EEPROM_CHARGING_ACTIVE_BASE = 24;  // Base address for charging active state (uses 24-31)
const uint8_t EEPROM_CYCLE_SIZE = 8;             // slots per setting (must divide 64)

// ============================================================================
// REGISTER BIT MANIPULATION MACROS
// ============================================================================
// Helper macros used to set or clear individual bits in AVR hardware registers
// for low-level control and configuration.
// ============================================================================

#define cbi(sfr, bit) (_SFR_BYTE(sfr) &= ~_BV(bit))
#define sbi(sfr, bit) (_SFR_BYTE(sfr) |= _BV(bit))

// ============================================================================
// TIMING CONSTANTS
// ============================================================================
// Battery Management Timing

#define MS(x) ((unsigned long)(x))
#define SECONDS(x) ((unsigned long)(x)*1000UL)
#define MINUTES(x) ((unsigned long)(x)*60UL * 1000UL)
#define HOURS(x) ((unsigned long)(x)*60UL * 60UL * 1000UL)


const unsigned long TIME_TO_CHECK_BATTERY_CHARGE_STATE = MINUTES(15);
const unsigned long WAITE_FOR_VOLTAGE_STABILIZATION = SECONDS(5);
const unsigned long TIME_TO_READ_BATTERY_VOLTAGE = MINUTES(30);

const uint16_t STOP_CHARGING_VOLTAGE = 4200;   // Stop charging if voltage is  4.20V
const uint16_t BATTERY_HIGH_VOLTAGE = 3580;    // Battery voltage considered high if it is over 3.58V
const uint16_t BATTERY_MEDIUM_VOLTAGE = 3500;  // Battery voltage considered medioum if it is over 3.50V
const uint16_t START_CHARGING_VOLTAGE = 3450;  // Start charging if voltage is 3.45V

// ============================================================================
// BATTERY VARIABLES (all voltage values in millivolts)
// ============================================================================

static bool LOAD_TEST_ACTIVE = false;
static bool VOLTAGE_CAPTURED = false;
static unsigned long LOAD_TEST_TIMER = 0;

const uint8_t BATTERY_VOLTAGE_OFFSET = 24;  // Calibration correction in mV (tune against a multimeter)
uint16_t VOLTAGE = 0;
uint16_t VOLTAGE_DURING_PAUSED_CHARGING = 0;
unsigned long PREVIOUS_VOLTAGE_READING = 0;
unsigned long LAST_TIME_VOLTAGE_READING = 0;
unsigned long PAUSE_CHARGING_TO_READ_VOLTAGE = 0;

const uint8_t VOLTAGE_EPSILON_MV = 5;  // Millivolt comparison tolerance
static bool FIRST_VOLTAGE_READING_TAKEN = true;
static bool CHARGING_ACTIVE = false;
static bool CHARGING_PAUSED = false;
static bool LOW_VOLTAGE_START_CHARGING = false;
static bool CHARGING_CYCLE_COMPLETE = false;
bool BATTERY_MEASUREMENT_ACTIVE = false;

// ============================================================================
// LED CONTROL VARIABLES
// ============================================================================

byte RED_INTENSITY = 0, GREEN_INTENSITY = 0, BLUE_INTENSITY = 0;

unsigned int FEEDBACK_LED_DYNAMIC_FADE_OUT = 0;
unsigned long RGB_FEEDBACK_START_TIME = 0;
unsigned long FEEDBACK_OFF_START_TIME = 0;

static bool FEEDBACK_LED_ACTIVE = false;
static bool FEEDBACK_OFF_ACTIVE = false;
bool FEEDBACK_PATTERN_RESTART = false;

// ============================================================================
// RGB MODE VARIABLES
// ============================================================================

static bool REMOTE_CONTROL_MODE_ACTIVE = true;
const unsigned long EDITOR_HEARTBEAT_TIMEOUT = 5000;
unsigned long EDITOR_LAST_HEARTBEAT = 0;

// ============================================================================
// AUDIO CONTROL VARIABLES
// ============================================================================

int8_t DEADBAND_COUNTER = 0;
int8_t VOLUME_REDUCTION_COUNTER = 0;
int8_t PREVIOUS_REACTION_DELAY = -1;

volatile bool VOLUME_CONTROL_ACTIVE = true;
bool MUTED = false;
const unsigned long VOLUME_COMMAND_INTERVAL = 200;  // 200 ms between commands

// ============================================================================
// IR CONTROL VARIABLES
// ============================================================================

uint8_t FILTERED_CODE = 0;
uint8_t LAST_IR_CODE = 0;
uint8_t CONSECUTIVE_IR_CODE_COUNT = 0;
unsigned long LAST_IR_SIGNAL_TIME = 0;
unsigned long LAST_PROCESSED_SIGNAL_TIME = 0;
const uint8_t SIGNAL_INTERVAL = 5;
const uint8_t REPEAT_INTERVAL = 1;
static bool IR_CODE_REPEATING = false;

// ============================================================================
// SYSTEM STATE FLAGS
// ============================================================================

static bool TV_AUTO_POWER_OFF_ACTIVE = false;
static bool SELECT_JELLYFIN = false;
static bool SELECT_HDMI = false;
bool MY_TONE_ENABLED = true;

// ============================================================================
// POWER MANAGEMENT VARIABLES
// ============================================================================

uint32_t GO_TO_SLEEP_START_TIME = 0;
static bool ARDUINO_WAITING_TO_SLEEP = false;
volatile bool WAKE_UP_TRIGGERED = false;
volatile bool STAY_AWAKE = false;

// ============================================================================
// FUNCTION DECLARATIONS
// ============================================================================
// Utility function declarations
void READ_ANALOG_DATA(bool READ_NOW = false);

// LED feedback function declarations
void FEEDBACK_ON(uint32_t MINUTES = 0, uint32_t SECONDS = 0);
void FEEDBACK_OFF(uint32_t MINUTES = 0, uint32_t SECONDS = 0);

// Remote control function declarations
void sendSamsungCode(uint8_t cmd, bool use_lookup = false);

// Power management function declarations
void GO_TO_SLEEP(bool SLEEP_NOW = false, uint32_t HOURS = 0, uint32_t MINUTES = 0, uint32_t SECONDS = 0);

// ============================================================================
// FADE — provides LED fade feedback using selectable timing patterns.
//
// Used for:
// - Deadband feedback.
// - Audio warning: indicates that the volume has been lowered and the system
//   is waiting for silence before restoring the volume.
//
// The audioLowered parameter selects the corresponding fade timing.
// ============================================================================
// Wrapper for FEEDBACK_PATTERN() with selectable fade timing.
// ============================================================================

static inline void FADE(
  byte minRed, byte maxRed,
  byte minGreen, byte maxGreen,
  byte minBlue, byte maxBlue,
  bool audioLowered = false) {
  FEEDBACK_PATTERN(
    minRed, maxRed,
    minGreen, maxGreen,
    minBlue, maxBlue,
    0,  // Blink count. If 0 it fades continuously.
    //            -audioLowered- -DEADBAND-       // Timing
    audioLowered ? MS(500) : MS(150),     // Fade IN
    audioLowered ? MS(50) : MS(500),      // Stay ON
    audioLowered ? MS(300) : MS(250),     // Fade OFF
    audioLowered ? MS(500) : SECONDS(2),  // Stay OFF
    false,                                // Use charge logic?
    0                                     // Voltage during charging(related to charge logic)
  );
}

// ============================================================================
// MONITOR (live debug stream for the Designer page, "Monitor" tab)
// ============================================================================
// Replaces the old compile-time serial debug switch. Nothing is streamed unless the
// Designer page sends MONITOR_HEARTBEAT (every ~2 s). While the monitor is
// active the normal operating mode runs (audio logic, IR, LED feedback) and
// sleep is blocked. If the heartbeat stops, streaming stops after 5 s.
//
// Lines sent to the browser:
//   A,<audioMin>,<audioMax>,<state>,<volSteps>   every MONITOR_SAMPLE_INTERVAL_MS
//   CFG,<baselineHigh>,<baselineLow>,<reaction>  on change (reaction x10 = ms)
//   E,<code>[,<arg>]                             event, codes below
//   VBAT,<mV>                                    battery voltage (always sent)
//   CHG,<0|1>                                    charging state, on change (always sent)
//
// <state> = State enum index of the audio state machine:
//   0 Init, 1 WaitForLoud, 2 LoudFound, 3 LoudConfirmed, 4 WaitForSilence,
//   5 SilenceFound, 6 SilenceConfirmed, 7 AbortingRestore
// ============================================================================

enum MonitorEvent : uint8_t {
  EV_VOLUME_DOWN = 1,         // arg = volume reduction steps made so far
  EV_VOLUME_UP = 2,           // arg = steps still left to restore
  EV_LOUD_CONFIRMED = 3,      // loud audio confirmed, lowering the volume
  EV_VOLUME_LOWERED = 4,      // lowering finished, waiting for silence
  EV_RESTORE_ABORT = 5,       // loud audio during restore, restore aborted
  EV_VOLUME_RESTORED = 6,     // original volume fully restored
  EV_CHARGE_START_LOW = 7,    // low voltage, charging started, arg = mV
  EV_CHARGE_PAUSE = 8,        // charging paused to measure the battery
  EV_CHARGE_COMPLETE = 9,     // charging complete
  EV_CHARGE_RESUME = 10,      // charging resumed after measurement
  EV_CHARGE_USER = 11,        // charging toggled by remote, arg = 1 start / 0 stop
  EV_CHARGE_FULL = 12,        // manual start refused, battery already full
  EV_IR_CODE = 13,            // accepted IR command, arg = command byte
  EV_TONE_FEEDBACK = 14,      // tone feedback toggled, arg = 1 on / 0 off
  EV_VOLUME_CONTROL = 15,     // automatic volume control toggled, arg = 1 on / 0 off
  EV_TV_MUTE = 16,            // TV mute toggled, arg = 1 muted / 0 unmuted
  EV_HDMI_SOURCE = 17,        // HDMI source toggled, arg = 1 HDMI / 0 TV
  EV_POWER_OFF_SCHEDULED = 18,  // delayed TV power off armed (30 min)
  EV_BATTERY_BLINK = 19       // battery voltage blink sequence requested
};

const int16_t MON_NO_ARG = -32768;  // "event has no argument"
const unsigned long MONITOR_HEARTBEAT_TIMEOUT = 5000;
const unsigned long MONITOR_SAMPLE_INTERVAL_MS = 40;  // 25 Hz; set 20 for 50 Hz

static bool MONITOR_ACTIVE = false;
unsigned long MONITOR_LAST_HEARTBEAT = 0;

// Monitor function declarations (default argument must be declared here)
void MONITOR_EVENT(uint8_t code, int16_t arg = MON_NO_ARG);

// ============================================================================
// IR CODE INSPECTION MODE
// ============================================================================
// Set to 1 to replace normal operation with IR code inspection.
// Set to 0 for normal system operation.
// ============================================================================

#define IR_CODE_INSPECTION 0

#if IR_CODE_INSPECTION

#define NORMAL_OPERATION INSPECT_IR_CODE

#else

void NORMAL_OPERATION() {
  HANDLE_AUDIO_CONTROL();    // Automatic audio control or volume-control feedback
  BATTERY_CHARGE_CHECK();    // System maintenance
  HANDLE_FEEDBACK();         // Feedback and deadband handling
  DELAYED_AUTO_POWER_OFF();  // Delayed auto power off TV and Arduino
  HANDLE_STATUS();           // Designer serial link and monitor timeout
  HANDLE_IR();               // IR reception and repeat timeout handling
}

#endif

// ============================================================================
// AsyncDelay Class - Non-blocking delay timer for state machine timing
// Provides asynchronous delay functionality without blocking the main loop

class AsyncDelay {
private:
  unsigned long startedAt = 0;  // Timestamp when delay was started
  bool running = false;         // Flag indicating if delay is currently active

public:

  void Reset() {
    startedAt = 0;    // Reset start time
    running = false;  // Mark as not running
  }

  bool Reached(unsigned long ms) {
    if (!running) {
      startedAt = millis();  // Start timing when first called
      running = true;        // Mark as running
    }
    //auto result = (millis() >= startedAt + ms);  // Check if delay time has elapsed
    auto result = (millis() - startedAt >= ms);
    if (result)
      Reset();      // Reset timer when delay is complete
    return result;  // Return true if delay time has been reached
  }
};

// ============================================================================
// Counter Class - Event counter for state machine logic
// Counts events and resets when target value is reached

class Counter {
private:
  uint8_t currentValue = 0;  // Current count value

public:
  void Reset() {
    currentValue = 0;  // Reset counter to zero
  }

  bool Reached(uint8_t value) {
    auto result = (++currentValue >= value);  // Increment and check if target reached
    if (result)
      Reset();      // Reset counter when target is reached
    return result;  // Return true if target value has been reached
  }
};

// ============================================================================
// Function pointer to perform Arduino reset when invoked.

void arduinoReset() {
  digitalWrite(RESET_PIN, LOW);  // Triggers Arduino reset
}

// ============================================================================
// Update voltage and show battery color when finished

void REQUEST_BATTERY_VOLTAGE_READING() {

  // Force the 10-minute interval check to pass instantly
  PREVIOUS_VOLTAGE_READING = millis() - TIME_TO_READ_BATTERY_VOLTAGE;
  FIRST_VOLTAGE_READING_TAKEN = true;
}

// ============================================================================
// Setup function - Initialize all hardware and system variables
// ============================================================================
void setup() {

  // Pin configuration
  pinMode(PIN_CHARGE_CONTROL, OUTPUT);  // Set CHARGE_CONTROL pin as output for battery charging control
  pinMode(PIN_BATTERY_VOLTAGE, INPUT);  // Set BATTERY_VOLTAGE as input for VOLTAGE monitoring
  pinMode(PIN_BATTERY_LOAD, OUTPUT);    // Set BATTERY_LOAD pin as output for applying load during voltage measurement
  pinMode(PERIPHERAL_POWER, OUTPUT);    // Configure peripheral power control
  pinMode(RESET_PIN, INPUT_PULLUP);     // Pin HIGH by default via internal pull-up
  pinMode(RESET_PIN, OUTPUT);           // Then make it output - stays HIGH
  pinMode(PIN_REACT, INPUT);            // Set PIN_REACT as input for reactivity potentiometer
  pinMode(PIN_AUDIO, INPUT);            // Set PIN_AUDIO as input for audio sensor

  digitalWrite(PERIPHERAL_POWER, LOW);  // Power up external peripherals: P-channel MOSFET gate LOW turns it ON
  digitalWrite(PIN_BATTERY_LOAD, LOW);  // Keep load off initially

  // Serial communication and ADC configuration
  Serial.begin(57600);

  // ADC prescaler = 32
  // 8 MHz / 32 = 250 kHz ADC clock
  sbi(ADCSRA, ADPS2);
  cbi(ADCSRA, ADPS1);
  sbi(ADCSRA, ADPS0);

  // Initialize timing variables
  PREVIOUS_VOLTAGE_READING = millis();
  LAST_TIME_VOLTAGE_READING = millis();
  PAUSE_CHARGING_TO_READ_VOLTAGE = millis();
  FIRST_VOLTAGE_READING_TAKEN = true;

  // IR communication initialization
  IrSender.begin(PIN_IR_LED, DISABLE_LED_FEEDBACK);
  IrReceiver.start();

  // Restore persistent settings
  RESTORE_EEPROM_SETTINGS();
  RESTORE_CHARGING_STATE();

  // Final startup initialization
  WAKE_UP_TRIGGERED = false;
  READ_ANALOG_DATA(true);  // Force initial analog reading
}

// ============================================================================
// Restore persistent settings from EEPROM
// ============================================================================
void RESTORE_EEPROM_SETTINGS() {

  SELECT_JELLYFIN = eepromWearLevelRead(EEPROM_JELLYFIN_SELECT_BASE);
  SELECT_HDMI = eepromWearLevelRead(EEPROM_HDMI_SELECT_BASE);
}

// ============================================================================
// Restore charging state from EEPROM
// ============================================================================
void RESTORE_CHARGING_STATE() {

  bool chargingWasActive = eepromWearLevelRead(EEPROM_CHARGING_ACTIVE_BASE);

  digitalWrite(PIN_CHARGE_CONTROL, chargingWasActive ? HIGH : LOW);
  FIRST_VOLTAGE_READING_TAKEN = !chargingWasActive;
  LOW_VOLTAGE_START_CHARGING = chargingWasActive;
  CHARGING_CYCLE_COMPLETE = !chargingWasActive;
  CHARGING_ACTIVE = chargingWasActive;
}

// ============================================================================
// Main loop function - Core system operation
// ============================================================================
void loop() {

  NORMAL_OPERATION();
  GO_TO_SLEEP(false, HOURS(1));  // Put Arduino to sleep after 1 hour of inactivity
}

// ============================================================================
// Check delayed TV power-off countdown.
// The timer is automatically reset whenever another remote command is received.
// ============================================================================
void DELAYED_AUTO_POWER_OFF() {

  if (TV_AUTO_POWER_OFF_ACTIVE && (millis() - GO_TO_SLEEP_START_TIME >= MINUTES(30))) {

    TV_AUTO_POWER_OFF_ACTIVE = false;  // Resets delayed TV Power Off countdown flag
    sendSamsungCode(0x02);             // Send Samsung TV Power Off command  0x02
    GO_TO_SLEEP(true);                 // Enter deep sleep immediately
  }
}
// ============================================================================
// Handle feedback LED and deadband indication
// ============================================================================

void HANDLE_FEEDBACK() {

  if (!REMOTE_CONTROL_MODE_ACTIVE) return;

  uint16_t voltage_snapshot = VOLTAGE;

  // 1. Run deadband pulse pattern if active
  if (DEADBAND_COUNTER != 0) DEADBAND_FEEDBACK();

  // 2. Handle Wake-up trigger reset
  if (WAKE_UP_TRIGGERED) {
    WAKE_UP_TRIGGERED = false;  // Clear wake-up flag
  }
  // 3. Feedback timer active for shorter time if battery low and only if not charging.
  if (TV_AUTO_POWER_OFF_ACTIVE) {
    led.setColor(15, 15, 0);
  } else if (!CHARGING_ACTIVE && VOLUME_CONTROL_ACTIVE && !MUTED) {
    const bool batteryLow = voltage_snapshot < BATTERY_HIGH_VOLTAGE;
    FEEDBACK_ON(SECONDS(batteryLow ? 10 : 20));
    FEEDBACK_OFF(SECONDS(batteryLow ? 3 : 1));
  }
}

// ============================================================================
// Handle IR reception, filtering and repeat timeout
// ============================================================================
void HANDLE_IR() {
  if (!REMOTE_CONTROL_MODE_ACTIVE) return;

  if (irrecv.decode(&results)) {

    if (!SIGNAL_FILTER()) {
      irrecv.resume();
      return;
    }

    REMOTE_CONTROL_MODE();
    irrecv.resume();
    delay(MS(5));
  }


  // Check for IR repeat timeout (2 second)
  //if (IR_CODE_REPEATING && (millis() - LAST_IR_SIGNAL_TIME) > SECONDS(2)) {
  if ((millis() - LAST_IR_SIGNAL_TIME) > SECONDS(2)) {
    // Timeout - user released the button
    IR_CODE_REPEATING = false;
    CONSECUTIVE_IR_CODE_COUNT = 1;
    LAST_IR_CODE = 0;         // Reset last IR code
    LAST_IR_SIGNAL_TIME = 0;  // Reset IR signal timer
  }
}

// ============================================================================
// Handle automatic audio control and volume-control feedback
// ============================================================================
void HANDLE_AUDIO_CONTROL() {
  if (!REMOTE_CONTROL_MODE_ACTIVE) return;

  if (MUTED)
    // Microphone listening disabled - show volume-control feedback pattern
    FEEDBACK_PATTERN(0, 220, 0, 220, 0, 200, 0, MS(100), MS(1760), MS(100), MS(1760), false, 0);
  else if (!VOLUME_CONTROL_ACTIVE)
    // Microphone listening disabled - show volume-control feedback pattern
    FEEDBACK_PATTERN(30, 220, 0, 220, 0, 200, 0, MS(300), MS(200), SECONDS(1), SECONDS(3), false, 0);
  else
    // Microphone listening enabled - automatic audio adjustment
    AUDIO_CONTROL_MODE();
}

// ============================================================================
// Handle the Designer serial link (editor / monitor sessions)
// ============================================================================
void HANDLE_STATUS() {

  HANDLE_RGB_SERIAL();
  CHARGE_STATE_TICK();  // report charging start / stop to the Designer

  // Editor session timed out (browser closed or cable removed): back to normal.
  if (!REMOTE_CONTROL_MODE_ACTIVE && millis() - EDITOR_LAST_HEARTBEAT >= EDITOR_HEARTBEAT_TIMEOUT) {

    REMOTE_CONTROL_MODE_ACTIVE = true;
    RESET_FEEDBACK_TIMERS();
    FEEDBACK_MODE(BATTERY_VOLTAGE_STATUS);
    Serial.println(F("EDITOR_INACTIVE"));
  }

  // Monitor session timeout and configuration reports.
  MONITOR_TICK();
}
