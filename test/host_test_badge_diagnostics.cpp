#include <cstdio>
#include <cstring>
#include <string>

#include "../tools/hostsim/HostSim.h"
#include "../src/badge/main.cpp"

int __heap_start = 0;
int *__brkval = 0;

namespace {

bool require(bool condition, const char *message) {
  if (!condition) {
    std::printf("FAIL: %s\n", message);
    return false;
  }
  return true;
}

void bootBadge(bool testMode) {
  hostsim::reset();
  modeTest = 0;
  bootModeTest = 0;
  zone = FIRST_REAL_ZONE;
  clockSetAt = 0;
  clockSetSeconds = 0;
  clockIsSet = false;
  state = IDLE;
  activeOutput = STUDY_OUTPUT;
  t0 = 0;
  ackDeadline = 0;
  scheduledStart = 0;
  activeSeq = 0;
  latency = 0;
  zoneZeroSeq = 0;
  activeZone = FIRST_REAL_ZONE;
  lastRssi = 0;
  lastSnrQuarter = 0;
  received = false;
  onTime = false;
  blockDone = 0;
  calRemaining = 0;
  intervalMs = TEST_INTERVAL_MS;
  calMode = false;
  walkMode = false;
  testBlockActive = false;
  commandLength = 0;
  commandTooLong = false;
  buttonRawLast = false;
  buttonStable = false;
  pressActive = false;
  longHandled = false;
  pressSuppressed = false;
  rawEdgeAt = 0;
  pressStarted = 0;
  firstEdgeMicros = 0;
  pressToTx = 0;
  pressEdgePending = false;
  pressTimingActive = false;
  ledPulseUntil = 0;
  heartbeatAt = 0;
  ledSolidUntil = 0;
  blockDoneUntil = 0;
  ledPulseActive = false;
  ledSolidActive = false;
  blockDoneActive = false;
  errorBlinks = 0;
  zoneBlinks = 0;
  blinkAt = 0;
  ledPhase = false;
  hostsim::setButtonPressed(testMode);
  setup();
  if (testMode) {
    hostsim::setButtonPressed(false);
    loop();
    hostsim::advanceMs(DEBOUNCE_MS);
    loop();
  }
  Serial.output.clear();
}

void bootManual() { bootBadge(false); }

void serialCommand(const char *command) {
  hostsim::queueSerial(std::string(command) + "\n");
  loop();
}

void acknowledgeActive() {
  char packet[PACKET_ACK_BYTES + TEXT_TERMINATOR_BYTES];
  Protocol::buildAck(packet, sizeof packet, activeSeq);
  hostsim::injectRadio(packet);
  loop();
}

void shortButtonPress() {
  hostsim::setButtonPressed(true);
  loop();
  hostsim::advanceMs(DEBOUNCE_MS);
  loop();
  hostsim::setButtonPressed(false);
  loop();
  hostsim::advanceMs(DEBOUNCE_MS);
  loop();
}

void startTestBlock() {
  serialCommand("START");
}

bool completeTestBlock() {
  startTestBlock();
  for (uint8_t trial = 1; trial <= TEST_TRIALS; trial++) {
    if (state != WAIT_ACK) {
      return false;
    }
    acknowledgeActive();
    if (trial < TEST_TRIALS) {
      hostsim::setTimeMs(scheduledStart);
      loop();
    }
  }
  return state == BLOCK_DONE;
}

bool timeoutCompleteTestBlock() {
  startTestBlock();
  for (uint8_t trial = 1; trial < TEST_TRIALS; trial++) {
    if (state != WAIT_ACK) {
      return false;
    }
    acknowledgeActive();
    hostsim::setTimeMs(scheduledStart);
    loop();
  }
  if (state != WAIT_ACK) {
    return false;
  }
  hostsim::setTimeMs(ackDeadline);
  loop();
  return state == BLOCK_DONE;
}

void runWithoutFurtherPressesForThirteenMinutes() {
  hostsim::advanceMs(13UL * 60UL * 1000UL);
  for (uint8_t pass = 0; pass < 80; pass++) {
    if (state == WAIT_ACK) {
      acknowledgeActive();
    } else if (state == BLOCK_DONE) {
      hostsim::advanceMs(BLOCK_DONE_MS);
      loop();
    } else if (state == TEST_GAP && testBlockActive) {
      hostsim::setTimeMs(scheduledStart);
      loop();
    } else {
      loop();
    }
    if (!testBlockActive && state == IDLE) {
      break;
    }
  }
}

bool checkManualAfterBlock(const char *endMethod) {
  size_t before = LoRa.txPackets.size();
  shortButtonPress();
  size_t afterPress = LoRa.txPackets.size();
  runWithoutFurtherPressesForThirteenMinutes();
  size_t added = LoRa.txPackets.size() - before;
  bool passed = added == 1 && modeTest == 0 && !testBlockActive && state == IDLE;
  std::printf("BUG1 %s after one press + 13 min: alerts=%u modeTest=%u "
              "blockActive=%u state=%d\n",
              endMethod, static_cast<unsigned>(added), modeTest,
              testBlockActive ? 1 : 0, static_cast<int>(state));
  if (afterPress > before + 1) {
    std::printf("BUG1 %s press itself added %u alerts\n", endMethod,
                static_cast<unsigned>(afterPress - before));
  }
  return require(passed, "post-block press yields one total alert and returns to boot mode");
}

bool bug1AfterCompletion() {
  bootManual();
  bool okay = require(completeTestBlock(), "TEST block reaches BLOCK_DONE");
  hostsim::setTimeMs(blockDoneUntil);
  loop();
  bool ended = modeTest == 0 && !testBlockActive && state == IDLE;
  okay = require(ended, "completion restores MANUAL mode and clears block") && okay;
  okay = checkManualAfterBlock("completion") && okay;

  bootManual();
  bool timeoutEnded = timeoutCompleteTestBlock() && modeTest == 0 &&
                      !testBlockActive && state == BLOCK_DONE;
  return require(timeoutEnded, "timeout completion restores MANUAL mode") && okay;
}

bool bug1BootTestStaysTest() {
  bootBadge(true);
  bool okay = require(modeTest == 1 && bootModeTest == 1,
                      "TEST boot selects TEST mode");
  okay = require(completeTestBlock() && modeTest == 1,
                 "TEST boot stays TEST after block completion") && okay;

  bootBadge(true);
  startTestBlock();
  serialCommand("STOP");
  acknowledgeActive();
  okay = require(modeTest == 1 && !testBlockActive && state == IDLE,
                 "TEST boot stays TEST after STOP with pending ACK") && okay;

  bootBadge(true);
  startTestBlock();
  acknowledgeActive();
  shortButtonPress();
  okay = require(modeTest == 1 && !testBlockActive && state == IDLE,
                 "TEST boot stays TEST after short-press abort") && okay;
  return okay;
}

bool bug1AfterStop() {
  bootManual();
  startTestBlock();
  serialCommand("STOP");
  acknowledgeActive();
  bool ended = modeTest == 0 && !testBlockActive && state == IDLE;
  bool okay = require(ended, "STOP during pending ACK restores MANUAL mode") ;
  return checkManualAfterBlock("STOP-pending-ACK") && okay;
}

bool bug1AfterAbort() {
  bootManual();
  startTestBlock();
  acknowledgeActive();
  if (state != TEST_GAP) {
    return require(false, "first ACK leaves TEST_GAP for short-press abort");
  }
  size_t beforeAbort = LoRa.txPackets.size();
  shortButtonPress();
  bool abortDidNotSend = LoRa.txPackets.size() == beforeAbort;
  bool ended = modeTest == 0 && !testBlockActive && state == IDLE;
  bool okay = require(abortDidNotSend, "abort press itself sends no manual alert");
  okay = require(ended, "short-press abort restores MANUAL mode") && okay;
  return checkManualAfterBlock("short-abort") && okay;
}

bool bug1() {
  bool okay = bug1AfterCompletion();
  okay = bug1AfterStop() && okay;
  okay = bug1AfterAbort() && okay;
  okay = bug1BootTestStaysTest() && okay;
  if (okay) {
    std::puts("PASS BUG1: each end path returns to boot-selected MANUAL mode");
  }
  return okay;
}

bool bug2() {
  bootManual();
  serialCommand("WALK");
  bool okay = state == WAIT_ACK && activeSeq == 1;
  for (uint16_t trial = 1; trial <= MAX_TRIALS && okay; trial++) {
    if (state != WAIT_ACK || activeSeq != trial) {
      okay = false;
      break;
    }
    acknowledgeActive();
    if (trial < MAX_TRIALS) {
      hostsim::setTimeMs(scheduledStart);
      loop();
    }
  }
  if (!okay) {
    return require(false, "WALK reaches and ACKs zone-0 sequence 250");
  }
  hostsim::setTimeMs(scheduledStart);
  loop();
  bool fullStop = state == IDLE && zoneZeroSeq == MAX_TRIALS;
  size_t before = LoRa.txPackets.size();
  shortButtonPress();
  bool manualTrial = LoRa.txPackets.size() == before + 1 && state == WAIT_ACK;
  Serial.output.clear();
  acknowledgeActive();
  bool studyRow = Serial.output.find("Zone 1,") != std::string::npos;
  bool saved = logCount == 1 && store.count == 1 &&
               EEPROM.read(EEPROM_LOG_ADDR) == FIRST_REAL_ZONE;
  bool passed = fullStop && manualTrial && studyRow && saved;
  std::printf("BUG2 diagnostic: walkMode=%u, study-row=%u, logCount=%u, "
              "EEPROM-zone=%u\n",
              walkMode, studyRow ? 1 : 0, logCount,
              static_cast<unsigned>(EEPROM.read(EEPROM_LOG_ADDR)));
  return require(passed,
                 "after sequence 250, MANUAL press prints a study row and saves EEPROM row");
}

bool startPending(bool calibration) {
  bootManual();
  serialCommand(calibration ? "CAL 2 1" : "WALK");
  return state == WAIT_ACK && activeZone == CAL_ZONE;
}

bool bug3Case(bool calibration, bool ack) {
  bool okay = startPending(calibration);
  if (!okay) {
    return require(false, "CAL/WALK command starts zone-0 trial");
  }
  size_t sends = LoRa.txPackets.size();
  serialCommand("STOP");
  bool pending = state == WAIT_ACK;
  Serial.output.clear();
  if (ack) {
    acknowledgeActive();
  } else {
    hostsim::setTimeMs(ackDeadline);
    loop();
  }
  const char *expectedPrefix = calibration ? "CAL," : "WALK,";
  const char *unexpectedPrefix = "Zone 0,";
  bool keepsFormat = Serial.output.find(expectedPrefix) != std::string::npos;
  bool mislabeled = Serial.output.find(unexpectedPrefix) != std::string::npos;
  hostsim::advanceMs(10000);
  loop();
  bool noSchedule = LoRa.txPackets.size() == sends && state == IDLE;
  bool passed = pending && keepsFormat && !mislabeled && noSchedule;
  std::printf("BUG3 %s/%s: format=%s, state=%d, sends=%u\n",
              calibration ? "CAL" : "WALK", ack ? "ACK" : "timeout",
              keepsFormat ? "preserved" : "lost", static_cast<int>(state),
              static_cast<unsigned>(LoRa.txPackets.size()));
  return require(passed,
                 "STOP preserves pending CAL/WALK result format and prevents rescheduling");
}

bool bug3() {
  bool okay = bug3Case(true, true);
  okay = bug3Case(true, false) && okay;
  okay = bug3Case(false, true) && okay;
  okay = bug3Case(false, false) && okay;
  return okay;
}

bool bug4Bounce() {
  bootManual();
  hostsim::setButtonPressed(true);
  loop();
  uint32_t firstEdge = firstEdgeMicros;
  hostsim::advanceMs(8);
  hostsim::setButtonPressed(false);
  loop();
  hostsim::advanceMs(5);
  hostsim::setButtonPressed(true);
  loop();
  hostsim::advanceMs(DEBOUNCE_MS);
  loop();
  uint32_t elapsedTicks = pressToTx;
  bool measuredFirstEdge = elapsedTicks >= 400 && firstEdgeMicros == firstEdge;
  std::printf("BUG4 bounce: first-edge=%lu us, PressToTx=%lu tenths-ms\n",
              static_cast<unsigned long>(firstEdge),
              static_cast<unsigned long>(elapsedTicks));
  return require(measuredFirstEdge,
                 "PressToTx uses the first raw edge across contact bounce");
}

bool bug4Glitch() {
  bootManual();
  hostsim::setButtonPressed(true);
  loop();
  hostsim::advanceMs(10);
  hostsim::setButtonPressed(false);
  loop();
  hostsim::advanceMs(DEBOUNCE_MS);
  loop();
  bool clean = firstEdgeMicros == 0 && !pressEdgePending && LoRa.txPackets.empty();
  std::printf("BUG4 glitch: firstEdgeMicros=%lu, pressEdgePending=%u, tx=%u\n",
              static_cast<unsigned long>(firstEdgeMicros),
              pressEdgePending ? 1 : 0,
              static_cast<unsigned>(LoRa.txPackets.size()));
  return require(clean, "released glitch clears the unused press timestamp and pending flag");
}

bool bug4() {
  bool okay = bug4Bounce();
  okay = bug4Glitch() && okay;
  return okay;
}

bool bug5SetCountWhileAckPending() {
  bootManual();
  shortButtonPress();
  if (state != WAIT_ACK) {
    return require(false, "manual button press starts a pending trial");
  }
  const uint8_t sentBefore = store.sent[FIRST_REAL_ZONE];
  const uint8_t receivedBefore = store.received[FIRST_REAL_ZONE];
  serialCommand("SETCOUNT 1 17 19");
  const bool unchanged = store.sent[FIRST_REAL_ZONE] == sentBefore &&
                         store.received[FIRST_REAL_ZONE] == receivedBefore;
  Serial.output.clear();
  acknowledgeActive();
  const bool rowMatchesPacket = Serial.output.find("Zone 1,1,") != std::string::npos;
  return require(unchanged && rowMatchesPacket,
                 "SETCOUNT is rejected during ACK wait and active trial sequence stays intact");
}

bool bug6ReceivedCounterLimit() {
  bootManual();
  store.sent[FIRST_REAL_ZONE] = MAX_TRIALS - 1;
  store.received[FIRST_REAL_ZONE] = MAX_TRIALS;
  shortButtonPress();
  if (state != WAIT_ACK || activeSeq != MAX_TRIALS) {
    return require(false, "last allowed trial starts with received counter already at maximum");
  }
  acknowledgeActive();
  bool okay = require(store.received[FIRST_REAL_ZONE] == MAX_TRIALS,
                      "successful ACK does not increment received counter beyond MAX_TRIALS");
  store.received[FIRST_REAL_ZONE] = MAX_TRIALS + 1;
  saveHeader();
  loadStore();
  return require(store.received[FIRST_REAL_ZONE] == MAX_TRIALS,
                 "boot clamps a previously stored received counter above MAX_TRIALS") && okay;
}

bool bug7PendingAckGlitchClearsSuppression() {
  bootManual();
  shortButtonPress();
  if (state != WAIT_ACK) {
    return require(false, "first press starts trial before ACK-glitch test");
  }
  hostsim::setButtonPressed(true);
  loop();
  hostsim::advanceMs(DEBOUNCE_MS - 1);
  hostsim::setButtonPressed(false);
  loop();
  hostsim::advanceMs(DEBOUNCE_MS);
  loop();
  const bool clearedBeforeAck = !pressSuppressed && !pressTimingActive && firstEdgeMicros == 0;
  acknowledgeActive();
  const bool acceptedNext = state == IDLE;
  shortButtonPress();
  return require(clearedBeforeAck && acceptedNext && state == WAIT_ACK && activeSeq == 2,
                 "sub-debounce press during ACK leaves no suppression and next real press sends");
}

bool bug8HeaderPowerCutEveryByte() {
  bool okay = true;
  for (uint16_t cut = 1; cut <= sizeof(StoreHeader) + 1; cut++) {
    bootManual();
    store.sent[FIRST_REAL_ZONE] = 11;
    store.received[FIRST_REAL_ZONE] = 7;
    store.head = 1;
    store.count = 1;
    logHead = 1;
    logCount = 1;
    EEPROM.update(EEPROM_LOG_ADDR, 0x3C);
    saveHeader();

    store.sent[FIRST_REAL_ZONE] = 12;
    store.received[FIRST_REAL_ZONE] = 8;
    EEPROM.failAfterWrites(cut);
    bool interrupted = false;
    try {
      saveHeader();
    } catch (...) {
      interrupted = true;
    }
    EEPROM.clearFailure();
    loadStore();
    const bool intact = ((store.sent[FIRST_REAL_ZONE] == 11 &&
                          store.received[FIRST_REAL_ZONE] == 7) ||
                         (store.sent[FIRST_REAL_ZONE] == 12 &&
                          store.received[FIRST_REAL_ZONE] == 8)) &&
                        store.count == 1 && logCount == 1 &&
                        EEPROM.read(EEPROM_LOG_ADDR) == 0x3C;
    if (!interrupted || !intact) {
      std::printf("CUT %u interrupted=%u sent=%u recv=%u count=%u\n",
                  static_cast<unsigned>(cut), interrupted ? 1 : 0,
                  static_cast<unsigned>(store.sent[FIRST_REAL_ZONE]),
                  static_cast<unsigned>(store.received[FIRST_REAL_ZONE]),
                  static_cast<unsigned>(store.count));
      okay = false;
    }
  }
  return require(okay, "power cut after each header byte preserves a complete valid header");
}

bool bug9PendingAckSerialGatingAndBoundedInput() {
  bootManual();
  shortButtonPress();
  if (state != WAIT_ACK) {
    return require(false, "manual trial starts before pending-ACK command test");
  }
  serialCommand("STATUS");
  serialCommand("DUMP");
  serialCommand("ZONE 2");
  serialCommand("SETTIME 12:34:56");
  serialCommand("SETCOUNT 1 17 19");
  serialCommand("CLEAR YES");
  const bool protectedState = state == WAIT_ACK && zone == FIRST_REAL_ZONE &&
                              clockSetSeconds == 0 && store.sent[FIRST_REAL_ZONE] == 1 &&
                              store.received[FIRST_REAL_ZONE] == 0 && store.count == 0;
  acknowledgeActive();
  if (!protectedState || state != IDLE) {
    return require(false, "non-STOP commands do not alter a pending trial");
  }

  bootManual();
  shortButtonPress();
  std::string flood(100, 'x');
  hostsim::queueSerial(flood);
  acknowledgeActive();
  const bool bounded = Serial.inputPosition <= 8 && state == IDLE;
  bootBadge(true);
  startTestBlock();
  if (state != WAIT_ACK || !testBlockActive) {
    return require(false, "TEST block starts before ZONE lock test");
  }
  acknowledgeActive();
  if (state != TEST_GAP) {
    return require(false, "first TEST ACK schedules the next trial");
  }
  serialCommand("ZONE 2");
  const bool zoneLocked = zone == FIRST_REAL_ZONE && testBlockActive;
  return require(bounded && zoneLocked,
                 "bounded serial polling protects ACK and ZONE stays locked through TEST block");
}

bool bug10BadgeTxDeadlineReinitializesRadio() {
  bootManual();
  const uint16_t beginsBefore = LoRa.beginCount;
  LoRa.txStuck = true;
  shortButtonPress();
  const bool reported = Serial.output.find("# TX timeout") != std::string::npos;
  const bool reinitialized = LoRa.beginCount > beginsBefore;
  return require(reported && reinitialized && LoRa.asyncEndCount > 0 && state == IDLE,
                 "stuck badge TX reaches deadline, reports failure, and reinitializes radio");
}

bool bug11ClockWarningDoesNotBlockManualStart() {
  hostsim::reset();
  hostsim::setButtonPressed(false);
  setup();
  const bool warned = Serial.output.find("# clock not set") != std::string::npos;
  shortButtonPress();
  const bool pressStarted = state == WAIT_ACK;
  acknowledgeActive();
  serialCommand("SETTIME 12:34:56");
  loop();
  loop();
  loop();
  const bool setAccepted = clockSetSeconds == 12UL * 3600UL + 34UL * 60UL + 56UL;
  Serial.output.clear();
  serialCommand("STATUS");
  const bool warningCleared = Serial.output.find("# clock not set") == std::string::npos &&
                              Serial.output.find("time=12:34:56") != std::string::npos;
  return require(warned && pressStarted && setAccepted && warningCleared,
                 "boot warns, manual press starts, SETTIME clears warning and sets STATUS time");
}

bool bug12AckSequenceLatencyAndChecksumAreEnforced() {
  bootManual();
  shortButtonPress();
  hostsim::injectRadio("ACK|#002");
  loop();
  const bool wrongAckRejected = state == WAIT_ACK && store.received[FIRST_REAL_ZONE] == 0;
  hostsim::advanceMs(123);
  acknowledgeActive();
  const bool measuredLatency = latency > 0 && Serial.output.find(",0.000,1,") == std::string::npos;

  bootManual();
  store.sent[FIRST_REAL_ZONE] = 4;
  saveHeader();
  const uint8_t newest = activeHeaderCopy;
  EEPROM.update((uint16_t)newest * EEPROM_HEADER_COPY_BYTES + EEPROM_HEADER_CHECKSUM_ADDR,
                (uint8_t)(EEPROM.read((uint16_t)newest * EEPROM_HEADER_COPY_BYTES +
                                      EEPROM_HEADER_CHECKSUM_ADDR) ^ 0x5A));
  loadStore();
  return require(wrongAckRejected && measuredLatency && store.sent[FIRST_REAL_ZONE] == 0,
                 "wrong ACK sequence is rejected, nonzero latency is measured, checksum selects valid copy");
}

bool bug13TxDonePollingDoesNotNeedDio0() {
  bootManual();
  const bool completed = radioEndPacketWithDeadline();
  bootManual();
  LoRa.radioResetsDuringTx = true;
  const bool resetRejected = !radioEndPacketWithDeadline();
  bootManual();
  LoRa.radioResetsDuringTx = true;
  const uint16_t startsBefore = LoRa.beginCount;
  shortButtonPress();
  const bool resetLoggedAsFailure = state == IDLE && store.sent[FIRST_REAL_ZONE] == 1 &&
                                    store.received[FIRST_REAL_ZONE] == 0 &&
                                    Serial.output.find("Zone 1,1,") != std::string::npos &&
                                    Serial.output.find(",-,0,") != std::string::npos &&
                                    LoRa.beginCount > startsBefore;
  return require(completed && resetRejected && resetLoggedAsFailure,
                 "SPI detects TX_DONE without DIO0 and radio reset is logged as failed trial");
}

bool bug14TxFailureAdvancesOrEndsModes() {
  LoRa.txStuck = false;
  bootBadge(true);
  LoRa.txStuck = true;
  startTestBlock();
  loop();
  const bool testAdvanced = testBlockActive && blockDone == 1 && state == TEST_GAP;

  LoRa.txStuck = false;
  bootManual();
  LoRa.txStuck = true;
  serialCommand("CAL 2 1");
  loop();
  const bool calAdvanced = calMode && calRemaining == 1 && state == CAL_GAP;

  LoRa.txStuck = false;
  bootManual();
  LoRa.txStuck = true;
  serialCommand("WALK");
  loop();
  const bool walkAdvanced = walkMode && state == WALK_GAP;

  LoRa.txStuck = false;
  bootManual();
  LoRa.txStuck = true;
  shortButtonPress();
  LoRa.txStuck = false;
  shortButtonPress();
  const bool manualRecovered = state == WAIT_ACK && activeOutput == STUDY_OUTPUT;
  acknowledgeActive();
  const bool normalRow = Serial.output.find("Zone 1,2,") != std::string::npos;
  return require(testAdvanced && calAdvanced && walkAdvanced && manualRecovered && normalRow,
                 "TX failure advances TEST/CAL/WALK like ACK timeout and later manual press logs normally");
}

bool bug15UptimeTimeSentSurvivesRebootInDump() {
  bootManual();
  hostsim::setTimeMs(12345UL);
  shortButtonPress();
  const bool noClockSet = !clockIsSet && state == WAIT_ACK;
  char expectedTime[TIME_TEXT_BYTES];
  Protocol::formatTime(expectedTime, t0 / MILLISECONDS_PER_SECOND);
  const bool expectedElapsedTime = std::strcmp(expectedTime, "00:00:12") == 0;
  acknowledgeActive();
  const std::string rowPrefix = std::string("Zone 1,1,") + expectedTime + ",";
  const bool liveTimeMatches = Serial.output.find(rowPrefix) != std::string::npos;
  const bool recordSaved = logCount == 1 && store.count == 1 &&
                           EEPROM.read(EEPROM_LOG_ADDR) == FIRST_REAL_ZONE;

  hostsim::setTimeMs(0);
  logCount = 0;
  store.count = 0;
  Serial.output.clear();
  setup(); // Simulate restart without erasing the simulated EEPROM.
  Serial.output.clear();
  serialCommand("DUMP");
  const bool clockStillUnset = !clockIsSet;
  const bool dumpMatches = Serial.output.find(rowPrefix) != std::string::npos;
  return require(noClockSet && expectedElapsedTime && liveTimeMatches && recordSaved &&
                     clockStillUnset && dumpMatches && logCount == 1,
                 "unset-clock TimeSent is uptime and its EEPROM row survives restart and DUMP");
}

}

int main(int argc, char **argv) {
  if (argc != 2) {
    std::fprintf(stderr, "usage: host_test_badge_diagnostics SCENARIO\n");
    return 2;
  }
  if (std::strcmp(argv[1], "bug1") == 0) {
    return bug1() ? 0 : 1;
  }
  if (std::strcmp(argv[1], "bug2") == 0) {
    return bug2() ? 0 : 1;
  }
  if (std::strcmp(argv[1], "bug3") == 0) {
    return bug3() ? 0 : 1;
  }
  if (std::strcmp(argv[1], "bug4") == 0) {
    return bug4() ? 0 : 1;
  }
  if (std::strcmp(argv[1], "bug5") == 0) {
    return bug5SetCountWhileAckPending() ? 0 : 1;
  }
  if (std::strcmp(argv[1], "bug6") == 0) {
    return bug6ReceivedCounterLimit() ? 0 : 1;
  }
  if (std::strcmp(argv[1], "bug7") == 0) {
    return bug7PendingAckGlitchClearsSuppression() ? 0 : 1;
  }
  if (std::strcmp(argv[1], "bug8") == 0) {
    return bug8HeaderPowerCutEveryByte() ? 0 : 1;
  }
  if (std::strcmp(argv[1], "bug9") == 0) {
    return bug9PendingAckSerialGatingAndBoundedInput() ? 0 : 1;
  }
  if (std::strcmp(argv[1], "bug10") == 0) {
    return bug10BadgeTxDeadlineReinitializesRadio() ? 0 : 1;
  }
  if (std::strcmp(argv[1], "bug11") == 0) {
    return bug11ClockWarningDoesNotBlockManualStart() ? 0 : 1;
  }
  if (std::strcmp(argv[1], "bug12") == 0) {
    return bug12AckSequenceLatencyAndChecksumAreEnforced() ? 0 : 1;
  }
  if (std::strcmp(argv[1], "bug13") == 0) {
    return bug13TxDonePollingDoesNotNeedDio0() ? 0 : 1;
  }
  if (std::strcmp(argv[1], "bug14") == 0) {
    return bug14TxFailureAdvancesOrEndsModes() ? 0 : 1;
  }
  if (std::strcmp(argv[1], "bug15") == 0) {
    return bug15UptimeTimeSentSurvivesRebootInDump() ? 0 : 1;
  }
  std::fprintf(stderr, "unknown scenario: %s\n", argv[1]);
  return 2;
}
