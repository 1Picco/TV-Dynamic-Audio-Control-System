// ============================================================================
// AUTOMATIC AUDIO CONTROL FUNCTIONS
// ============================================================================

// Separate timers for lower and restore
AsyncDelay lowerVolumeTimer,
  restoreVolumeTimer;

// ============================================================================
// Audio Processing Delay Timers

AsyncDelay FirstLoudFoundDelay,  // Timer for first loud audio detection
  DetectSilenceDelay,            // Timer for silence detection
  LoudConfirmedDelay,            // Timer for loud audio confirmation
  SilenceFoundDelay,             // Timer for silence confirmation
  AbortRestoreDelay;             // Timer for delaying after aborting restore

// Audio Processing Counters - Count various audio events
Counter CycleCounter,  // Counts audio processing cycles
  LoudCounter,         // Counts loud audio events
  QuietCounter,        // Counts quiet audio events
  SilenceCounter;      // Counts silence events

// State Machine Enumeration - Defines all possible states
enum State {
  Init,              // Initial state - reset all timers and counters and immediately goes to next state
  WaitForLoud,       // Waiting for loud audio to be detected
  LoudFound,         // Loud audio was found, counting to confirm
  LoudConfirmed,     // Loud audio confirmed, reducing volume
  WaitForSilence,    // Waiting for audio to become quiet
  SilenceFound,      // Silence was found, counting to confirm
  SilenceConfirmed,  // Silence confirmed, restoring volume
  AbortingRestore
};
State state = Init;  // Initialize state machine to Init state

// ============================================================================
// Restore TV volume to its original level.
// Sends VOL+ commands equal to the number of VOL- commands previously sent.
//
// Important:
// - This function is non-blocking and must be called repeatedly.
// - AUDIO_VOLUME_RESTORED becomes true ONLY when restore fully completes.
// - If loud audio happens again mid-restore, restore is aborted cleanly.
// ============================================================================

void RESTORE_VOLUME_TO_ORIGINAL_VALUE() {

  // Restore volume only when there are volume steps left to restore
  // and the required interval between Volume Up commands has elapsed.
  if (VOLUME_REDUCTION_COUNTER == 0 || !restoreVolumeTimer.Reached(VOLUME_COMMAND_INTERVAL)) return;

  // Show green feedback while restoring the original TV volume.
  // LED feedback is disabled while charging.
  if (!CHARGING_ACTIVE && !TV_AUTO_POWER_OFF_ACTIVE) led.setColor(0, 250, 0);

  // Send one Volume Up command to the Samsung TV.
  sendSamsungCode(0x07);
  restoreVolumeTimer.Reset();

  // One volume step has been restored.
  ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
    VOLUME_REDUCTION_COUNTER--;
  }

  // Report how many volume reduction steps are still left to restore.
  MONITOR_EVENT(EV_VOLUME_UP, VOLUME_REDUCTION_COUNTER);
}

// ============================================================================

void LOWER_THE_VOLUME() {

  // Lower the volume only while remote control mode is active,
  // fewer than 5 reduction steps have been made, and the required
  // interval between Volume Down commands has elapsed.
  if (VOLUME_REDUCTION_COUNTER >= 5 || !REMOTE_CONTROL_MODE_ACTIVE || !lowerVolumeTimer.Reached(VOLUME_COMMAND_INTERVAL)) return;

  // Show red feedback while lowering the TV volume.
  // LED feedback is disabled while charging.
  if (!CHARGING_ACTIVE && !TV_AUTO_POWER_OFF_ACTIVE) led.setColor(250, 10, 0);

  // Send one Volume Down command to the Samsung TV.
  sendSamsungCode(0x0B);
  lowerVolumeTimer.Reset();

  // One additional volume reduction step has been made.
  ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
    VOLUME_REDUCTION_COUNTER++;
  }

  // Report how many volume reduction steps have been made.
  MONITOR_EVENT(EV_VOLUME_DOWN, VOLUME_REDUCTION_COUNTER);
}

// ============================================================================
// Audio Level Detection Functions - Determine if audio is loud or quiet

bool AUDIO_IS_LOUD(int audio) {
  // Check if audio level is outside the DEADBAND range around baseline
  return (audio > (AUDIO_BASELINE_HIGH)) || (audio < (AUDIO_BASELINE_LOW));  // Audio is loud if above or below threshold
}

bool AUDIO_IS_QUIET(int audio) {
  // Inclusive range prevents edge-case dead zones exactly at baseline limits
  return ((audio <= (AUDIO_BASELINE_HIGH)) && (audio >= (AUDIO_BASELINE_LOW)));
}

// ============================================================================
// Main Finite State Machine (FSM) - Core audio processing logic
// Processes audio input and controls TV volume based on audio levels
void AUDIO_CONTROL_MODE() {

  auto audio = analogReadFiltered();  // Read current audio level

  READ_ANALOG_DATA();        // Read analog values every 500ms

  switch (state) {
    case Init:  // Initial state - resets all timers and counters and immediately goes to next state

      // Reset all delay timers
      FirstLoudFoundDelay.Reset();
      DetectSilenceDelay.Reset();
      LoudConfirmedDelay.Reset();
      SilenceFoundDelay.Reset();
      lowerVolumeTimer.Reset();
      restoreVolumeTimer.Reset();
      AbortRestoreDelay.Reset();

      // Reset all counters
      CycleCounter.Reset();
      LoudCounter.Reset();
      QuietCounter.Reset();
      SilenceCounter.Reset();

      state = WaitForLoud;  // Transition to waiting for loud audio
      break;

    case WaitForLoud:                              // wait for a loud sound, the next state counts them.
                                                   //  if during the wait we get long silent period,
                                                   // we reset the counter of loud waves
      if (DetectSilenceDelay.Reached(PREVIOUS_REACTION_DELAY))  // every ReactDelay increment the
        if (SilenceCounter.Reached(50))                         // SilenceCounter, when reached
          LoudCounter.Reset();                                  // we reset the LoudCounter (counter of the number of loud waves found)

      if (AUDIO_IS_LOUD(audio)) {
        DetectSilenceDelay.Reset();  // Reset delay for silence detection
        CycleCounter.Reset();        // Reset counter of silent cycles found
        state = LoudFound;           // Transition to loud found state
      }
      break;

    case LoudFound:  // a loud wave found from the previous state
                     //we increment the number of times it was found
                     // if it's more than 10 then a loud part confirmed

      // using an AsyncDelay in this case is more dynamic than YieldDelay because
      // it allows us to update the delay time
      if (!FirstLoudFoundDelay.Reached(PREVIOUS_REACTION_DELAY))  // we wait for a ReactDelay
        break;                                                    // Exit if delay hasn't elapsed yet

      SilenceCounter.Reset();  // A loud wave was found so we reset silent counter

      // to make things easy : 1 wave = 6 cycles, 1 cycle = 1 ReactDelay
      if (CycleCounter.Reached(6))  // if it's the 6th cycle then..
      {
        if (LoudCounter.Reached(10))  // we increment the counter of loud waves, if it's 10 then..
        {
          state = LoudConfirmed;  // It's confirmed, loud music
          MONITOR_EVENT(EV_LOUD_CONFIRMED);
        } else {
          state = WaitForLoud;  // Wait for another one
        }
      }
      break;

    case LoudConfirmed:
      if (AUDIO_IS_LOUD(audio)) {  // It's still loud

        LOWER_THE_VOLUME();                                            // lower the volume
        CycleCounter.Reset();                                          // reset the counter of cycles the audio is no more loud
        LoudConfirmedDelay.Reset();                                    // reset the delay it takes to confirm a non-loud part
      } else if (LoudConfirmedDelay.Reached(PREVIOUS_REACTION_DELAY))  // we wait for a ReactDelay
      {
        if (CycleCounter.Reached(120)) {  // if we left the loud part (because we sent Vol-) for more than 100 cycles then...
          state = WaitForSilence;         // Go to the state of waiting for a quiet part (dialog)
          if (VOLUME_REDUCTION_COUNTER > 0) {
            MONITOR_EVENT(EV_VOLUME_LOWERED);
            RESET_FEEDBACK_TIMERS();
          }
        }
      }
      break;

    case WaitForSilence:

      if (AUDIO_IS_LOUD(audio)) {
        state = LoudConfirmed;
        break;
      } else if (AUDIO_IS_QUIET(audio)) {
        state = SilenceFound;
      }
      break;

    case SilenceFound:
      if (!AUDIO_IS_QUIET(audio)) {  // Still not confirmed that it's a quiet part
        CycleCounter.Reset();        // Reset the counter of cycles the silence remained
        QuietCounter.Reset();        // Reset the counter of quiet waves
        state = WaitForSilence;      // Return to waiting for silence
      } else if (SilenceFoundDelay.Reached(PREVIOUS_REACTION_DELAY)) {
        if (CycleCounter.Reached(6)) {     // One silent wave, then...
          if (QuietCounter.Reached(30)) {  // Increment counter of quiet waves

            state = SilenceConfirmed;  // No more music, silence confirmed
          }
        }
      }
      break;

    case SilenceConfirmed:  // left the loud area to quiet one, restore volume then return to init state

      if (AUDIO_IS_LOUD(audio)) {
        AbortRestoreDelay.Reset();  // Start a short delay
        state = AbortingRestore;    // New intermediate state
        MONITOR_EVENT(EV_RESTORE_ABORT);
        if (!CHARGING_ACTIVE && !TV_AUTO_POWER_OFF_ACTIVE) led.fadeIn(250, 10, 0, 15, 80);
        break;
      }

      RESTORE_VOLUME_TO_ORIGINAL_VALUE();

      if (VOLUME_REDUCTION_COUNTER == 0) {
        state = Init;
        MONITOR_EVENT(EV_VOLUME_RESTORED);
        if (!CHARGING_ACTIVE && !TV_AUTO_POWER_OFF_ACTIVE) led.fadeOut(0, 250, 0, 35, 165);
        FEEDBACK_MODE(BATTERY_VOLTAGE_STATUS);
      }
      break;

    case AbortingRestore:  // Pause before lowering again
      if (AbortRestoreDelay.Reached(VOLUME_COMMAND_INTERVAL)) {
        state = LoudConfirmed;  // Now proceed to lowering
      }
      break;
  }

  // Stream the audio window (min/max) and state to the Designer Monitor tab.
  MONITOR_SAMPLE(audio, (uint8_t)state);

  // Set the LED color based on system state
  // Prevent FEEDBACK_PATTERN from overriding solid LED feedback during active states
  if (state != SilenceConfirmed && state != AbortingRestore) {

    if (VOLUME_REDUCTION_COUNTER <= 4 && state == LoudConfirmed) {
      // Do nothing - keep the red LED from LOWER_THE_VOLUME()
    } else
      // If we not charging and volume was lowered warn by fading yellow color
      if (!CHARGING_ACTIVE && !TV_AUTO_POWER_OFF_ACTIVE && VOLUME_REDUCTION_COUNTER > 0 ) {
        FEEDBACK_LED_ACTIVE = true;

        /*                                  --- RED --- GREEN --- BLUE --
                                             min max - min max - min max     */
        if (DEADBAND_COUNTER > 0) FADE(0, 220, 20, 75, 100, 0, true);
        else if (DEADBAND_COUNTER < 0) FADE(50, 220, 0, 75, 50, 0, true);
        else FADE(25, 220, 10, 75, 0, 0, true);
      } else
        // But if we charging, fade battery voltage by dynamic colors
        if (digitalRead(PIN_CHARGE_CONTROL) == HIGH)
          FEEDBACK_PATTERN(0, 0, 0, 0, 0, 0, 0, 150, 0, FEEDBACK_LED_DYNAMIC_FADE_OUT, 0, true, VOLTAGE_DURING_PAUSED_CHARGING);
  }
}
