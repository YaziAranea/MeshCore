#pragma once

#include "NmeaGpsDriver.h"
#include "LocationProvider.h"
#include <MicroNMEA.h>
#include <RTClib.h>
#include <helpers/RTCClockQuality.h>
#include <string.h>
#include "GpsGuard.h"   // epochFromFields(); the guard itself only with GPS_GUARD

#ifndef GPS_PERIODIC_ACQUISITION_TIMEOUT_MS
    #define GPS_PERIODIC_ACQUISITION_TIMEOUT_MS 300000UL
#endif
// default limit for the periodic window before the first fix since boot (a cold start
// can take up to ~30 min with a weak sky view); 0 = keep searching until a fix.
// Can be changed at runtime with `gps firstfix`.
#ifndef GPS_FIRST_FIX_TIMEOUT_MS
    #define GPS_FIRST_FIX_TIMEOUT_MS 3600000UL
#endif

// in periodic mode, keep reading after the first valid fix until enough satellites
// are used or the settle time has elapsed
#ifndef GPS_MIN_SATS_FOR_FIX
    #define GPS_MIN_SATS_FOR_FIX 5
#endif
#ifndef GPS_FIX_SETTLE_MS
    #define GPS_FIX_SETTLE_MS 10000UL
#endif

// a 2D fix does not replace a 3D fix younger than this (it is less precise)
#ifndef GPS_3D_FIX_PREFERRED_MS
    #define GPS_3D_FIX_PREFERRED_MS 300000UL
#endif

class MicroNMEALocationProvider : public LocationProvider {
    // MicroNMEA never writes past the length it is given, but its fixed-width field
    // skips can read a few bytes past the end of a malformed sentence. The zeroed tail
    // lets those reads stop on NUL bytes instead of reading the members that follow.
    static constexpr size_t NMEA_BUFFER_LEN = 100;
    static constexpr size_t NMEA_BUFFER_TAIL = 16;
    char _nmeaBuffer[NMEA_BUFFER_LEN + NMEA_BUFFER_TAIL] = {};
    MicroNMEA nmea;
    mesh::RTCClock* _clock;
    NmeaGpsDriver* _driver;
    uint32_t _gpsPeriodSeconds = 0;
    uint32_t _firstFixTimeoutSeconds = GPS_FIRST_FIX_TIMEOUT_MS / 1000UL;
    unsigned long _nextAcquisition = 0;
    unsigned long _acquisitionStarted = 0;
    unsigned long _firstFixInWindow = 0;
    bool _goodFixInWindow = false;   // a fix that lets the GPS sleep (3D, or fix mode unknown)
    bool _acquiringPeriodically = false;
    unsigned long _onceDeadline = 0;

    // Freshness and time qualification: a fix, the satellite count and the RMC date/time
    // count only while the receiver keeps sending them, and the clock is set only from
    // distinct, advancing UTC samples (never from loop ticks or repeated sentences).
    bool _input_seen = false, _fix_seen = false, _rmc_seen = false, _synced = false;
    uint8_t _time_samples = 0;
    uint32_t _last_input = 0, _last_fix = 0, _last_rmc = 0;
    uint32_t _last_time_sample = 0, _candidate_time = 0, _rmc_timestamp = 0;
    uint32_t _last_time_sync = 0;
    uint32_t _discard_rx = 0;
    static const uint32_t INPUT_TIMEOUT_MS = 10000;
    static const uint32_t TIME_SYNC_INTERVAL_MS = 1800000;
    static const unsigned READ_BUDGET = 256;   // bytes per loop()

    void clearFreshness() {
        // clear() alone leaves a partial sentence in MicroNMEA's input buffer.
        // Only NMEA_BUFFER_LEN is handed over, so the zeroed tail stays zero.
        nmea.setBuffer(_nmeaBuffer, NMEA_BUFFER_LEN);
        nmea.clear();
        _input_seen = _fix_seen = _rmc_seen = false;
        _time_samples = 0;
        _candidate_time = _rmc_timestamp = 0;
        // bytes queued now belong to the previous session or to a partial sentence
        const int queued = _driver->available();
        _discard_rx = queued > 0 ? static_cast<uint32_t>(queued) : 0;
    }

    void expireFreshness(uint32_t now) {
        if (_fix_seen && static_cast<uint32_t>(now - _last_fix) >= INPUT_TIMEOUT_MS) {
            _fix_seen = false;
        }
        if (_rmc_seen && static_cast<uint32_t>(now - _last_rmc) >= INPUT_TIMEOUT_MS) {
            _rmc_seen = false;
        }
        if (_time_samples && static_cast<uint32_t>(now - _last_time_sample) >= INPUT_TIMEOUT_MS) {
            _time_samples = 0;
        }
    }

    bool validDate() const {
        const unsigned y = nmea.getYear(), m = nmea.getMonth(), d = nmea.getDay();
        if (y < 2024 || y > 2099 || m < 1 || m > 12 || d < 1 ||
            nmea.getHour() > 23 || nmea.getMinute() > 59 || nmea.getSecond() > 59) return false;
        static const uint8_t days[] = {31,28,31,30,31,30,31,31,30,31,30,31};
        unsigned limit = days[m - 1];
        if (m == 2 && y % 4 == 0 && (y % 100 != 0 || y % 400 == 0)) ++limit;
        return d <= limit;
    }

    static bool rmcHasDateTime(const char* sentence) {
        const char* field = strchr(sentence, ',');
        if (!field) return false;
        ++field;
        for (unsigned i = 0; i < 6; ++i) {
            if (field[i] < '0' || field[i] > '9') return false;
        }
        if (field[6] != '.' && field[6] != ',') return false;
        for (unsigned i = 1; i < 9; ++i) {
            field = strchr(field, ',');
            if (!field) return false;
            ++field;
        }
        for (unsigned i = 0; i < 6; ++i) {
            if (field[i] < '0' || field[i] > '9') return false;
        }
        return field[6] == ',' || field[6] == '*';
    }

    // A complete sentence with a valid checksum: GGA/RMC refresh the input, the fix
    // and (RMC only) the date/time; a usable fix is saved as the last fix.
    void acceptSentence(uint32_t now) {
        const char* sentence = nmea.getSentence();
        if (!sentence || sentence[0] != '$' || !MicroNMEA::testChecksum(sentence)) return;
        const char* messageId = nmea.getMessageID();
        const bool rmc = strcmp(messageId, "RMC") == 0;
        if (!rmc && strcmp(messageId, "GGA") != 0) return;
        _input_seen = true;
        _last_input = now;
        _fix_seen = nmea.isValid() && nmea.getLatitude() >= -90000000L &&
            nmea.getLatitude() <= 90000000L && nmea.getLongitude() >= -180000000L &&
            nmea.getLongitude() <= 180000000L;
        if (_fix_seen) _last_fix = now;
        else _time_samples = 0;
#ifdef GPS_GUARD
        if (!nmea.isValid()) _guard.noFix(nmea.getNumSatellites());
#endif
        bool rmcTime = false;
        if (rmc) {
            // MicroNMEA keeps the previous fields when a field is empty: take the date/time
            // only when this RMC carries both, in range (epochFromFields() checks it too).
            const uint32_t epoch = (rmcHasDateTime(sentence) && validDate()) ? currentEpoch() : 0;
            if (epoch == 0) {
                _rmc_seen = false;
                _time_samples = 0;
            } else {
                _rmc_timestamp = epoch;
                _rmc_seen = true;
                _last_rmc = now;
                rmcTime = true;
            }
        }
        // the fix first: GPS_GUARD only accepts the time while a trusted fix is current
        const bool fixSaved = _fix_seen && saveFix();
        if (rmcTime) qualifyTime(now);
        if (fixSaved) onFixSaved();
    }

    void qualifyTime(uint32_t now) {
        if (!_fix_seen || !meshRtcTimestampPlausible(_rmc_timestamp)) {
            _time_samples = 0;
            return;
        }
        // Qualification belongs to distinct, advancing UTC samples. Repeated
        // sentences and loop ticks cannot qualify or refresh an old timestamp.
        const bool advancing = _time_samples == 0 || _rmc_timestamp > _candidate_time;
        if (_time_samples == 0 || _rmc_timestamp < _candidate_time ||
            _rmc_timestamp > _candidate_time + 5) {
            _time_samples = 1;
            _last_time_sample = now;
        } else if (_rmc_timestamp > _candidate_time) {
            if (_time_samples < 3) ++_time_samples;
            _last_time_sample = now;
        }
        _candidate_time = _rmc_timestamp;
        if (_clock && advancing && _time_samples >= 3 &&
            (_time_sync_needed || !_synced ||
             static_cast<uint32_t>(now - _last_time_sync) >= TIME_SYNC_INTERVAL_MS) &&
            timeSyncAllowed(_rmc_timestamp)) {
            _clock->setCurrentTime(_rmc_timestamp);
            _last_valid_time_sync = _rmc_timestamp;
            _time_sync_needed = false;
            _synced = true;
            _last_time_sync = now;
        }
    }

    // periodic acquisition bookkeeping after a saved fix
    void onFixSaved() {
        if (_firstFixInWindow == 0) {
            _firstFixInWindow = millis();
            fixStatsFix((uint32_t)(_firstFixInWindow - _acquisitionStarted));
        }
        // after a 2D fix the GPS stays on (up to the acquisition timeout)
        // to give the receiver a chance to get a 3D fix
        const uint8_t mode = currentFixMode();
        if (mode == 0 || mode == 3) _goodFixInWindow = true;
        if (_acquiringPeriodically && _goodFixInWindow) {
            // stay on until a pending time sync has been tried, even past the settle
            // time: after a hot start the fix can come before the time is steady, and
            // the window would close unsynced until the next period. The acquisition
            // timeout in loop() still bounds it.
            if (timeSyncSettled() &&
                (nmea.getNumSatellites() >= GPS_MIN_SATS_FOR_FIX ||
                 (uint32_t)(millis() - _firstFixInWindow) >= GPS_FIX_SETTLE_MS)) {
                finishPeriodicAcquisition();
            }
        }
    }

    uint32_t _uart_bytes = 0;
    uint32_t _nmea_checksum_ok = 0;
    uint32_t _nmea_checksum_bad = 0;
    uint32_t _begin_calls = 0;
    uint32_t _stop_calls = 0;
    unsigned long _last_uart_ms = 0;
    unsigned long _last_nmea_ms = 0;
    bool _uart_seen = false;
    bool _nmea_seen = false;
    uint8_t _gsa_fix_mode = 0;      // fix mode from the last GSA: 1 = none, 2 = 2D, 3 = 3D
    unsigned long _gsa_ms = 0;

    static bool isGsa(const char* id) {   // GPGSA, GNGSA, BDGSA, ...
        const size_t n = strlen(id);
        return n >= 3 && strcmp(id + n - 3, "GSA") == 0;
    }
    // $--GSA,<mode A/M>,<fix 1/2/3>,...
    void parseGsa(const char* s) {
        s = strchr(s, ',');
        if (s != NULL) s = strchr(s + 1, ',');
        if (s != NULL && s[1] >= '1' && s[1] <= '3') {
            _gsa_fix_mode = s[1] - '0';
            _gsa_ms = millis();
        }
    }
    // 0 (unknown) if the receiver does not send GSA, or sent none recently
    uint8_t currentFixMode() const {
        return (_gsa_fix_mode != 0 && (uint32_t)(millis() - _gsa_ms) <= 2000) ? _gsa_fix_mode : 0;
    }
#ifdef GPS_GUARD
    GpsGuard _guard;
#endif

    static uint32_t ageMs(unsigned long timestamp) {
        return (uint32_t)(millis() - timestamp);
    }

    static void formatAge(char* out, size_t out_size, bool seen, unsigned long timestamp) {
        if (!seen) {
            snprintf(out, out_size, "never");
        } else {
            snprintf(out, out_size, "%lu", (unsigned long)ageMs(timestamp));
        }
    }

    void startPeriodicAcquisition() {
        _driver->begin();
        _driver->reset();
        clearFreshness();  // after the reset: drop what the receiver queued while it was off
        _acquiringPeriodically = true;
        _acquisitionStarted = millis();
        _firstFixInWindow = 0;
        _goodFixInWindow = false;
    }

    void finishPeriodicAcquisition() {
        if (_firstFixInWindow == 0) fixStatsMiss();
        _driver->stop();
        clearFreshness();  // the parser keeps the last time as valid otherwise
        _acquiringPeriodically = false;
        _nextAcquisition = millis() + _gpsPeriodSeconds * 1000UL;
    }

    bool saveFix() {
        // only store a fix when the snapshot is coherent (sats > 0).
        // Returns true if the fix was accepted (stored, or kept out by a recent 3D fix).
        if (nmea.getNumSatellites() == 0) return false;
#ifdef GPS_GUARD
        // only plausible, stable fixes become the last fix (position, telemetry, time sync)
        if (!_guard.acceptFix(nmea.getLatitude(), nmea.getLongitude(), nmea.getNumSatellites(),
                              nmea.getHDOP(), getTimestamp())) return false;
#endif
        const uint8_t mode = currentFixMode();
        // a 2D fix is valid but less precise: keep a recent 3D fix instead
        if (mode == 2 && _lastFix.valid && _lastFix.fixMode == 3 &&
            (uint32_t)(millis() - _lastFix.acquiredAt) < GPS_3D_FIX_PREFERRED_MS) return true;

        LastFix fix;
        fix.latitude = nmea.getLatitude();
        fix.longitude = nmea.getLongitude();
        // altitude comes from GGA only: keep the previous one if not available
        if (!nmea.getAltitude(fix.altitude)) {
            fix.altitude = _lastFix.valid ? _lastFix.altitude : 0;
        }
        fix.satellites = nmea.getNumSatellites();
        fix.timestamp = getTimestamp();
        fix.acquiredAt = millis();
        fix.fixMode = mode;
        fix.valid = true;
        _lastFix = fix;
        return true;
    }

    // the time sync has had its chance: done, not needed, or refused by GPS_GUARD.
    // qualifyTime() tries it on the sample that qualifies the time (the third advancing one).
    bool timeSyncSettled() const {
        return _clock == nullptr || !_time_sync_needed || _time_samples >= 3;
    }

    // a qualified time from a current fix
    bool hasQualifiedTime() {
        return _clock != nullptr && isValid() && _time_samples >= 3 && getTimestamp() != 0;
    }

    // the receiver's current date and time, or 0 if a field is out of range
    uint32_t currentEpoch() {
        return GpsGuard::epochFromFields(nmea.getYear(), nmea.getMonth(), nmea.getDay(),
                                         nmea.getHour(), nmea.getMinute(), nmea.getSecond());
    }

    bool timeSyncAllowed(uint32_t gps_time) {
#ifdef GPS_GUARD
        return _guard.acceptTime(gps_time, _clock->getCurrentTime());
#else
        (void)gps_time;
        return true;
#endif
    }

public:
    MicroNMEALocationProvider(NmeaGpsDriver& driver, mesh::RTCClock* clock = nullptr)
        : nmea(_nmeaBuffer, NMEA_BUFFER_LEN), _clock(clock), _driver(&driver) {}

    void begin() override {
        _begin_calls++;
        _onceDeadline = 0;
        const bool wasActive = _driver->isActive();
        _driver->begin();
        if (!wasActive) {
            // A new session: the previous session's partial sentence, queued bytes and
            // fix/time freshness are dropped, and the clock is synced again. Calling
            // begin() on a running receiver keeps a partially qualified fix.
            clearFreshness();
            _time_sync_needed = true;
            _acquisitionStarted = millis();
            _firstFixInWindow = 0;
            _goodFixInWindow = false;
        }
        if (_gpsPeriodSeconds > 0 && _driver->isActive()) {
            clearFreshness();
            _acquiringPeriodically = true;
            _acquisitionStarted = millis();
            _firstFixInWindow = 0;
            _goodFixInWindow = false;
        }
    }

    void reset() override {
        // the driver pulses the reset pin and reconfigures the receiver (GPS_L76K)
        _driver->reset();
        clearFreshness();   // a partial sentence must not survive the reset
    }

    void stop() override {
        _stop_calls++;
        _onceDeadline = 0;
        _acquiringPeriodically = false;
        _driver->stop();
        clearFreshness();
        _time_sync_needed = false;   // begin() asks for a new sync
    }

    bool isActive() override {
        return _driver->isActive();
    }

    bool hasHardwareEnableState() const override {
        return _driver->hasHardwareEnableState();
    }

    bool isHardwareEnabled() const override {
        return _driver->isHardwareEnabled();
    }

    bool detect(uint32_t timeout_ms) override {
        return _driver->detect(timeout_ms);
    }

    void setGpsPeriod(uint32_t seconds) override {
        _gpsPeriodSeconds = seconds;
        _nextAcquisition = millis();
        _acquiringPeriodically = false;
    }

    uint32_t getGpsPeriod() const override {
        return _gpsPeriodSeconds;
    }

    void setFirstFixTimeout(uint32_t seconds) override {
        _firstFixTimeoutSeconds = seconds;
    }

    uint32_t getFirstFixTimeout() const override {
        return _firstFixTimeoutSeconds;
    }

    uint32_t getAcquisitionAge() const override {
        return (uint32_t)(millis() - _acquisitionStarted) / 1000UL;
    }

    bool startOnce() override {
        if (_gpsOn) { // already on, acquire now
            _nextAcquisition = millis();
            return true;
        }
        setGpsOn(true);
        _onceDeadline = millis() + GPS_PERIODIC_ACQUISITION_TIMEOUT_MS;
        return true;
    }

    void syncTime() override {
        clearFreshness();   // the time is qualified again from new samples
        LocationProvider::syncTime();
    }

    // Receiver input status (SmartUI): a stopped receiver is ignored even without a
    // power gate, and its input counts only while it keeps arriving.
    bool supportsInputStatus() const override { return true; }
    bool hasRecentInput() const override {
        return _driver->isActive() && _input_seen &&
            static_cast<uint32_t>(millis() - _last_input) < INPUT_TIMEOUT_MS;
    }

    // Position, altitude and satellite count describe the last saved fix
    // Before the first saved fix, fall back to the live parser state
    // (not with GPS_GUARD: an unverified position is never reported).
#ifdef GPS_GUARD
    GpsGuard* getGuard() override { return &_guard; }
    bool hasValidFix() override { return _lastFix.valid; }
    long getLatitude() override { return _lastFix.latitude; }
    long getLongitude() override { return _lastFix.longitude; }
    long getAltitude() override { return _lastFix.altitude; }
#else
    long getLatitude() override {
        return _lastFix.valid ? _lastFix.latitude : nmea.getLatitude();
    }
    long getLongitude() override {
        return _lastFix.valid ? _lastFix.longitude : nmea.getLongitude();
    }
    long getAltitude() override {
        if (_lastFix.valid) return _lastFix.altitude;
        long alt = 0;
        nmea.getAltitude(alt);
        return alt;
    }
#endif

    // GPS time minus clock time, from a current fix with a qualified time
    bool getClockOffset(long& offset) override {
        if (!hasQualifiedTime()) return false;
        offset = (long)getTimestamp() - (long)_clock->getCurrentTime();
        return true;
    }

    // write the current GPS time to the clock now (caller has done its own checks)
    bool applyTimeNow() override {
        if (!hasQualifiedTime()) return false;
        _clock->setCurrentTime(getTimestamp());
        _last_valid_time_sync = (unsigned long)getTimestamp();
        _time_sync_needed = false;
        _synced = true;
        _last_time_sync = millis();
        return true;
    }

    // Satellites in use, live: 0 once the receiver stops sending GGA/RMC
    // (the last fix keeps its own count in getLastFix()).
    long satellitesCount() override { return hasRecentInput() ? nmea.getNumSatellites() : 0; }

    // a current fix: the receiver is on, keeps sending, and its last GGA/RMC had a fix
    bool isValid() override {
        return _driver->isActive() && hasRecentInput() && _fix_seen && nmea.isValid() &&
            static_cast<uint32_t>(millis() - _last_fix) < INPUT_TIMEOUT_MS;
    }

    // UTC of the last fresh RMC with a complete, in-range date and time, 0 otherwise.
    // GGA carries no date, so it cannot change this value.
    long getTimestamp() override {
        if (!_driver->isActive() || !_rmc_seen ||
            static_cast<uint32_t>(millis() - _last_rmc) >= INPUT_TIMEOUT_MS) return 0;
        return static_cast<long>(_rmc_timestamp);
    }

    void drain() override { _driver->drain(); }
    const char* getSentence() const { return nmea.getSentence(); }

    void sendSentence(const char* sentence) override {
        if (_driver->isActive()) _driver->sendNmeaSentence(sentence);
    }

    bool waitFor(const char* prefix, uint32_t timeout_ms) override {
        const size_t prefixLength = strlen(prefix);
        const uint32_t deadline = millis() + timeout_ms;
        while ((int32_t)(millis() - deadline) < 0) {
            if (_driver->available() > 0) {
                const char c = (char)_driver->read();
#ifdef GPS_NMEA_DEBUG
                Serial.print(c);
#endif
                if (nmea.process(c) && strncmp(nmea.getSentence(), prefix, prefixLength) == 0) {
                    return true;
                }
            } else {
                yield();
            }
        }
        return false;
    }

    void loop() override {
        if (_driver->pollGpsSwitch()) _gpsOn = true;

        if (_onceDeadline != 0) {
            if (_goodFixInWindow && (long)(_onceDeadline - (millis() + GPS_FIX_SETTLE_MS)) > 0) {
                _onceDeadline = millis() + GPS_FIX_SETTLE_MS;
            }
            if ((long)(millis() - _onceDeadline) >= 0) {
                if (_driver->isActive()) {
                    setGpsOn(false);
                } else { // do not stop twice
                    _gpsOn = false;
                    _onceDeadline = 0;
                    _acquiringPeriodically = false;
                }
            }
        }

        if (_gpsOn && _gpsPeriodSeconds > 0 && !_acquiringPeriodically &&
            (long)(millis() - _nextAcquisition) >= 0) {
            startPeriodicAcquisition();
        }

        // A stopped receiver is ignored even without a power gate: its leftover UART
        // input must not refresh the fix or the time (begin() discards it).
        const uint32_t now = millis();
        if (_driver->isActive()) {
            expireFreshness(now);
            if (!_time_sync_needed && _synced && _clock != nullptr &&
                static_cast<uint32_t>(now - _last_time_sync) >= TIME_SYNC_INTERVAL_MS) {
                _time_sync_needed = true;   // periodic re-sync
            }
        }
        // UART noise must not starve the cooperative radio/UI loop.
        for (unsigned budget = 0; budget < READ_BUDGET && _driver->isActive() &&
                                  _driver->available() > 0; ++budget) {
            const int value = _driver->read();
            if (value < 0) break;
            if (_discard_rx) { --_discard_rx; continue; }
            const char c = static_cast<char>(value);
            ++_uart_bytes;
            _last_uart_ms = now;
            _uart_seen = true;
#ifdef GPS_NMEA_DEBUG
            Serial.print(c);
#endif
            const bool parsed = nmea.process(c);
            if ((c == '\0' || c == '\r' || c == '\n') && nmea.getSentence()[0] != '\0') {
                if (MicroNMEA::testChecksum(nmea.getSentence())) {
                    ++_nmea_checksum_ok;
                    _last_nmea_ms = now;
                    _nmea_seen = true;
                    if (isGsa(nmea.getMessageID())) parseGsa(nmea.getSentence());
                    // fix, time sync, last fix and periodic window: GGA/RMC only
                    if (parsed) acceptSentence(now);
                } else {
                    ++_nmea_checksum_bad;
                }
            }
        }

        // a longer limit until a first fix has been obtained (cold start can be long)
        if (_acquiringPeriodically) {
            const uint32_t limit = _lastFix.valid ? GPS_PERIODIC_ACQUISITION_TIMEOUT_MS
                                                  : _firstFixTimeoutSeconds * 1000UL;
            if (limit > 0 && (uint32_t)(millis() - _acquisitionStarted) >= limit) {
                finishPeriodicAcquisition();
            }
        }
    }

    void formatDiagnostics(char* out, size_t out_size) override {
        if (out_size == 0) return;

        char uart_age[11];
        char nmea_age[11];
        char fix_age[11];
        formatAge(uart_age, sizeof(uart_age), _uart_seen, _last_uart_ms);
        formatAge(nmea_age, sizeof(nmea_age), _nmea_seen, _last_nmea_ms);
        formatAge(fix_age, sizeof(fix_age), _lastFix.valid, _lastFix.acquiredAt);

        // Compact enough for CommonCLI's 160-byte reply buffer, including the
        // "req:" prefix added by CommonCLI.
        snprintf(out, out_size,
            "en:%u ub:%lu ua:%s ok:%lu bad:%lu na:%s sat:%ld fix:%u fa:%s bc:%lu sc:%lu",
            isActive() ? 1U : 0U,
            (unsigned long)_uart_bytes,
            uart_age,
            (unsigned long)_nmea_checksum_ok,
            (unsigned long)_nmea_checksum_bad,
            nmea_age,
            satellitesCount(),
            isValid() ? 1U : 0U,
            fix_age,
            (unsigned long)_begin_calls,
            (unsigned long)_stop_calls);
        // fix mode from GSA (1 none, 2 2D, 3 3D, 0 no recent GSA)
        const size_t len = strlen(out);
        if (len < out_size) snprintf(out + len, out_size - len, " fm:%u", currentFixMode());
    }
};
