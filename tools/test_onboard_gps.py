#!/usr/bin/env python3
"""Execute production onboard GPS + GPSv2 manager with pinned MicroNMEA.

Only UART, GPIO, I2C and RTC hardware are stubbed. UTC conversion uses timegm.
Both onboard and optional-UART manager paths are compiled and exercised.
"""

from pathlib import Path
import os
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
LIB = ROOT / ".pio/libdeps/ProMicro_ra62_companion_radio_ble/MicroNMEA/src"

ARDUINO = r'''#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <ctype.h>
#include <stdlib.h>
#include <stdio.h>
#include <deque>
#include <string>
#include <vector>
extern uint32_t now_ms;
extern int pin_values[64];
extern unsigned pin_writes[64];
inline uint32_t millis() { return now_ms; }
inline void delay(unsigned ms) { now_ms += ms; }
inline void yield() { ++now_ms; }
enum {OUTPUT=1, INPUT=0, HIGH=1, LOW=0};
inline void pinMode(int,int) {}
inline void digitalWrite(int pin,int value) { if(pin>=0 && pin<64) {pin_values[pin]=value;++pin_writes[pin];} }
inline int digitalRead(int pin) { return pin_values[pin]; }
class Stream {
public:
  virtual ~Stream() = default;
  virtual int available() = 0;
  virtual int read() = 0;
  virtual size_t write(uint8_t) { return 1; }
  size_t print(const char* s) {size_t n=0;while(*s)n+=write(*s++);return n;}
  size_t print(char c) {return write(c);}
  size_t println(const char* s) {return print(s)+print("\r\n");}
  size_t println() {return print("\r\n");}
};
class TestUart : public Stream {
public:
  std::deque<char> input;
  unsigned reads=0, begins=0, ends=0;
  uint32_t baud=0;
  int rx=-1,tx=-1;
  bool started=false;
  int available() override {return static_cast<int>(input.size());}
  int read() override {if(input.empty())return -1;++reads;int c=input.front();input.pop_front();return c;}
  void feed(const std::string& s) {for(char c:s)input.push_back(c);}
  void setPins(int r,int t) {rx=r;tx=t;}
  void begin(uint32_t b) {started=true;baud=b;++begins;}
  void end() {started=false;input.clear();++ends;}
};
extern TestUart Serial1;
'''

MESH = r'''#pragma once
#include <Arduino.h>
#include <MeshCore.h>
'''

RTC = r'''#pragma once
#include <stdint.h>
#include <time.h>
class DateTime {
  uint32_t value;
public:
  DateTime(int y,int m,int d,int h,int min,int s) {
    struct tm date={};date.tm_year=y-1900;date.tm_mon=m-1;date.tm_mday=d;
    date.tm_hour=h;date.tm_min=min;date.tm_sec=s;
    value=static_cast<uint32_t>(timegm(&date));
  }
  DateTime(const char* date,const char* time) {
    struct tm fields={};
    strptime(date,"%b %d %Y",&fields);
    strptime(time,"%H:%M:%S",&fields);
    value=static_cast<uint32_t>(timegm(&fields));
  }
  uint32_t unixtime() const {return value;}
};
'''

WIRE = r'''#pragma once
class TwoWire {
public:
  void beginTransmission(unsigned) {}
  int endTransmission() {return 1;}
};
extern TwoWire Wire;
'''

CAYENNE = r'''#pragma once
class CayenneLPP {
public:
  unsigned gps_records=0;
  void addGPS(unsigned,double,double,double) {++gps_records;}
};
'''

SOURCE = r'''
#include <cassert>
#include <cmath>
#include <helpers/sensors/MicroNMEALocationProvider.h>
#include <helpers/sensors/OptionalUartNmeaLocationProvider.h>
#include <helpers/sensors/EnvironmentSensorManager.h>
#include <helpers/CommonGpsPrefs.h>
#include <Wire.h>
uint32_t now_ms=0;
int pin_values[64]={};
unsigned pin_writes[64]={};
TestUart Serial1;
TwoWire Wire;
void LocationProvider::sendSentence(const char*) {}

// Stub the hardware clock, not the production RTC interface used by the drivers.
class TestClock final : public mesh::RTCClock {
public:
  unsigned writes=0;
  uint32_t value=0;
  void setCurrentTime(uint32_t t) override {++writes;value=t;}
  uint32_t getCurrentTime() override {return value;}
};
static unsigned checks=0;
#define CHECK(x) do {++checks;if(!(x)){fprintf(stderr,"line %d: %s\n",__LINE__,#x);abort();}} while(0)
static std::string sentence(const std::string& payload) {
  unsigned char sum=0;for(char c:payload)sum^=c;
  char tail[8];snprintf(tail,sizeof(tail),"*%02X\r\n",sum);
  return "$"+payload+tail;
}
static std::string rmc(unsigned sec=0,const char* date="280926",const char* status="A",const char* time=nullptr) {
  char utc[16];snprintf(utc,sizeof(utc),"1200%02u.00",sec);
  std::string payload="GNRMC,";
  return sentence(payload+(time?time:utc)+","+status+",5545.000,N,03737.000,E,0.0,0.0,"+date+",,,A");
}
static std::string gga(const char* time="120000.00",const char* quality="1") {
  return sentence(std::string("GNGGA,")+time+",5545.000,N,03737.000,E,"+quality+",08,1.0,123.0,M,0.0,M,,");
}
static void sample(MicroNMEALocationProvider& gps,TestUart& uart,unsigned sec,const char* date="280926") {
  now_ms+=1000;uart.feed(rmc(sec,date));gps.loop();
}
static void testFreshnessAndRtc() {
  now_ms=0;
  TestUart uart;TestClock clock;
  NmeaGpsDriver driver(uart,-1,-1);
  MicroNMEALocationProvider gps(driver,&clock);
  CHECK(!gps.isActive() && !gps.isValid());
  gps.begin();uart.feed(gga());uart.feed(rmc());gps.loop();
  CHECK(gps.isValid() && gps.satellitesCount()==8);
  for(unsigned i=0;i<5;++i){now_ms+=1000;gps.loop();}
  CHECK(clock.writes==0); // No advancing RMC, regardless of loop ticks.
  sample(gps,uart,1);CHECK(clock.writes==0);
  sample(gps,uart,2);CHECK(clock.writes==1);
  CHECK(clock.value==DateTime(2026,9,28,12,0,2).unixtime());
  CHECK(gps.getLastValidTimeSync()==clock.value && !gps.waitingTimeSync());
  const long rmc_time=gps.getTimestamp();
  uart.feed(gga("235959.00"));gps.loop();
  CHECK(gps.getTimestamp()==rmc_time); // GGA cannot mutate the cached RMC date/time.
  now_ms+=9999;CHECK(gps.isValid());
  now_ms+=1;CHECK(!gps.isValid() && gps.getTimestamp()==0 && gps.satellitesCount()==0);
  clock.value+=1801;const uint32_t advanced_rtc=clock.value;
  now_ms+=1800001;gps.loop();
  CHECK(!gps.isValid() && clock.writes==1 && clock.value==advanced_rtc);
  // Even repeated identical RMC at the periodic sync deadline cannot write RTC.
  for(unsigned i=0;i<4;++i)sample(gps,uart,2);
  CHECK(clock.writes==1);
  gps.syncTime();sample(gps,uart,10);sample(gps,uart,11);
  CHECK(clock.writes==1);sample(gps,uart,12);CHECK(clock.writes==2);
  CHECK(clock.value==DateTime(2026,9,28,12,0,12).unixtime());
  gps.syncTime();sample(gps,uart,20);sample(gps,uart,19);sample(gps,uart,20);
  CHECK(clock.writes==2);sample(gps,uart,21);CHECK(clock.writes==3);
  gps.syncTime();sample(gps,uart,30);sample(gps,uart,40);sample(gps,uart,41);
  CHECK(clock.writes==3);sample(gps,uart,42);CHECK(clock.writes==4);
  uart.feed(rmc(43,"280926","V"));gps.loop();CHECK(!gps.isValid());
  gps.stop();CHECK(!gps.isActive() && !gps.isValid() && gps.getTimestamp()==0);
}
static void testDatesAndQualification() {
  for(const char* date : {"", "280923", "310226", "290226", "000926", "281326", "280026"}) {
    TestUart uart;TestClock clock;
    NmeaGpsDriver driver(uart,-1,-1);
    MicroNMEALocationProvider gps(driver,&clock);gps.begin();
    for(unsigned i=0;i<3;++i)sample(gps,uart,i,date);
    CHECK(clock.writes==0 && gps.getTimestamp()==0);
  }
  for(const char* time : {"", "240000.00", "126000.00", "120060.00"}) {
    TestUart uart;TestClock clock;
    NmeaGpsDriver driver(uart,-1,-1);
    MicroNMEALocationProvider gps(driver,&clock);gps.begin();
    uart.feed(rmc());gps.loop(); // Missing UTC must not inherit the old parsed time.
    uart.feed(rmc(1,"280926","A",time));gps.loop();
    CHECK(clock.writes==0 && gps.getTimestamp()==0);
  }
  for(const char* date : {"290228", "280940"}) {
    TestUart uart;TestClock clock;
    NmeaGpsDriver driver(uart,-1,-1);
    MicroNMEALocationProvider gps(driver,&clock);gps.begin();
    for(unsigned i=0;i<3;++i)sample(gps,uart,i,date);
    CHECK(clock.writes==1 && gps.isValid()); // No obsolete year<2030 cutoff.
  }
  TestUart uart;TestClock clock;
  NmeaGpsDriver driver(uart,-1,-1);
  MicroNMEALocationProvider gps(driver,&clock);gps.begin();
  sample(gps,uart,0);sample(gps,uart,1);
  now_ms+=10000;sample(gps,uart,2);CHECK(clock.writes==0);
  sample(gps,uart,3);CHECK(clock.writes==0);sample(gps,uart,4);CHECK(clock.writes==1);
  gps.syncTime();uart.feed(sentence("GNXXX,120000.00,A"));gps.loop();CHECK(!gps.hasRecentInput());
  std::string bad=rmc();bad[bad.size()-4]='X';uart.feed(bad);gps.loop();CHECK(!gps.hasRecentInput());
}
static void testBudgetLifecycleWrap() {
  TestUart uart;TestClock clock;RefCountedDigitalPin shared(15);shared.begin();
  shared.claim(); // Another peripheral owns the same rail.
  // Reset, output power, and a separately sensed hardware switch are distinct.
  constexpr int reset_pin=14, enable_pin=13, switch_pin=16;
  digitalWrite(switch_pin,HIGH);
  NmeaGpsDriver driver(uart,-1,-1,reset_pin,enable_pin,&shared,
                       GPS_EN_ACTIVE,GPS_RESET_ACTIVE,GPS_BAUD_RATE,switch_pin);
  MicroNMEALocationProvider gps(driver,&clock);
  gps.stop();CHECK(digitalRead(15)==HIGH);
  gps.begin();const unsigned writes=pin_writes[15];gps.begin();CHECK(pin_writes[15]==writes);
  const unsigned reset_writes=pin_writes[reset_pin];
  gps.reset();CHECK(pin_writes[15]==writes && digitalRead(enable_pin)==GPS_EN_ACTIVE);
  CHECK(pin_writes[reset_pin]==reset_writes+2 && digitalRead(reset_pin)!=GPS_RESET_ACTIVE);
  gps.stop();gps.stop();CHECK(digitalRead(15)==HIGH);
  shared.release();CHECK(digitalRead(15)==LOW); // No leaked begin()/reset() claims.
  uart.feed(rmc()+rmc(1)+rmc(2));gps.begin();gps.loop();
  CHECK(clock.writes==0 && !gps.isValid()); // Buffered previous session is discarded.
  uart.feed(rmc());gps.loop();CHECK(gps.isValid());
  uart.feed(std::string(2000,'X'));unsigned before=uart.reads;gps.loop();CHECK(uart.reads-before==256);
  gps.stop();before=uart.reads;gps.loop();CHECK(uart.reads==before);
  uart.input.clear();gps.begin();uart.feed("$GNRMC,1200");gps.loop();gps.reset();
  uart.feed(rmc());gps.loop();CHECK(gps.isValid()); // Partial parser state was cleared.
  digitalWrite(switch_pin,LOW);CHECK(!gps.isActive() && !gps.isValid());
  uart.feed(rmc());before=uart.reads;gps.loop();CHECK(uart.reads==before);
  gps.stop();digitalWrite(switch_pin,HIGH);uart.input.clear();now_ms=0xfffffff0U;gps.begin();
  sample(gps,uart,0);sample(gps,uart,1);sample(gps,uart,2);
  CHECK(gps.isValid() && clock.writes==1);
  now_ms+=10000;CHECK(!gps.isValid() && gps.getTimestamp()==0);
  gps.stop();CHECK(digitalRead(15)==LOW);
}

class TestManager : public EnvironmentSensorManager {
public:
  explicit TestManager(LocationProvider& provider):EnvironmentSensorManager(provider){}
  bool awake() const {return gps_wake;}
  void dropProvider(){_location=nullptr;gps_detected=false;}
};

// Exercise the real companion apply hook, common GPS preferences and manager.
// Only the preferences backing store is a fixture; restore uses the same hook.
struct GpsPrefs : CommonGpsPrefs {
  bool enabled=true;
  uint32_t period=0, gps_interval=60;
  uint8_t gps_source=0;
  void structure() override {}
  bool isGpsEnabled() const override { return enabled; }
  void setGpsEnabled(bool value) override { enabled=value; }
  uint32_t getGpsPeriod() const override { return period; }
  void setGpsPeriod(uint32_t value) override { period=value; }
  CommonGpsPrefs* getGpsPrefs() { return this; }
};
struct Companion {
  SensorManager& sensors;
  GpsPrefs _prefs;
  static constexpr uint8_t GPS_SOURCE_HW=0;
  explicit Companion(SensorManager& s):sensors(s){}
  /* APPLY_GPS_PREFS */
};
static void testCompanionInterval() {
  now_ms=0xfffff000U;
  Serial1.input.clear();TestClock clock;
#if SMARTUI_OPTIONAL_UART_GPS
  OptionalUartNmeaLocationProvider<TestUart> gps(Serial1,&clock,PIN_GPS_RX,PIN_GPS_TX,13);
#else
  NmeaGpsDriver driver(Serial1);
  MicroNMEALocationProvider gps(driver,&clock);
#endif
  TestManager manager(gps);CHECK(manager.begin());
  Companion node(manager);
  node.applyGpsPrefs();manager.loop(); // No fix yet: must not wait a full minute.
  CHECK(manager.awake() && gps.getGpsPeriod()==0);
  auto fix=[&](uint32_t elapsed, const char* lat) {
    now_ms+=elapsed;
    Serial1.feed(sentence(std::string("GNGGA,120000.00,")+lat+
                          ",N,03737.000,E,1,08,1.0,123.0,M,0.0,M,,"));
    manager.loop();CHECK(gps.isValid());
  };
  fix(1000,"5545.000");CHECK(std::fabs(manager.node_lat-55.75)<0.00001);
  fix(1000,"5530.000");CHECK(std::fabs(manager.node_lat-55.75)<0.00001);
  fix(58000,"5515.000");CHECK(std::fabs(manager.node_lat-55.75)<0.00001);
  fix(1000,"5530.000");CHECK(std::fabs(manager.node_lat-55.50)<0.00001);
  // Shortening a live interval does not leave the old deadline in force.
  node._prefs.gps_interval=0;node.applyGpsPrefs();
  fix(1000,"5515.000");CHECK(std::fabs(manager.node_lat-55.25)<0.00001);
  fix(999,"5530.000");CHECK(std::fabs(manager.node_lat-55.25)<0.00001);
  fix(1,"5530.000");CHECK(std::fabs(manager.node_lat-55.50)<0.00001);
  // Reapplying preferences may leave a cached previous fix while the receiver
  // is reacquiring. Do not spend a full day waiting on that old sample.
  node._prefs.gps_interval=86400;node.applyGpsPrefs();manager.loop();
  fix(1000,"5545.000");CHECK(std::fabs(manager.node_lat-55.75)<0.00001);
  fix(86399999U,"5515.000");CHECK(std::fabs(manager.node_lat-55.75)<0.00001);
  fix(1,"5530.000");CHECK(std::fabs(manager.node_lat-55.50)<0.00001);
  // A rollback can reapply unchanged settings. Preserve both a live fix and
  // the original interval: no early copy and no postponement on reapply.
  const unsigned begins = Serial1.begins, ends = Serial1.ends;
  node.applyGpsPrefs();manager.loop();
  CHECK(gps.isValid() && Serial1.begins==begins && Serial1.ends==ends);
  fix(1000,"5515.000");CHECK(std::fabs(manager.node_lat-55.50)<0.00001);
  fix(86398999U,"5545.000");CHECK(std::fabs(manager.node_lat-55.50)<0.00001);
  fix(1,"5515.000");CHECK(std::fabs(manager.node_lat-55.25)<0.00001);
  fix(1,"5530.000");CHECK(std::fabs(manager.node_lat-55.25)<0.00001);
  // A three-sample clock qualification must not start over on reapply.
  gps.syncTime();
  Serial1.feed(rmc(1));manager.loop();now_ms+=1000;
  Serial1.feed(rmc(2));manager.loop();CHECK(clock.writes==0);
  node.applyGpsPrefs();now_ms+=1000;
  Serial1.feed(rmc(3));manager.loop();CHECK(clock.writes==1);
  // After OFF/ON, a previously cached fix is not current receiver data.
  node._prefs.enabled=false;node.applyGpsPrefs();manager.loop();
  node._prefs.enabled=true;node.applyGpsPrefs();manager.loop();
  CHECK(!gps.isValid() && std::fabs(manager.node_lat-55.25)<0.00001);
  fix(1000,"5530.000");CHECK(std::fabs(manager.node_lat-55.50)<0.00001);
#if !SMARTUI_OPTIONAL_UART_GPS
  node._prefs.period=30;node.applyGpsPrefs();CHECK(gps.getGpsPeriod()==30);
#endif
  node._prefs.enabled=false;node.applyGpsPrefs();
  manager.loop();CHECK(!gps.isActive() && !manager.awake());
}

static void testScheduler() {
  now_ms=100;
  Serial1.input.clear();TestClock clock;
#if SMARTUI_OPTIONAL_UART_GPS
  OptionalUartNmeaLocationProvider<TestUart> gps(Serial1,&clock,PIN_GPS_RX,PIN_GPS_TX,13);
#else
  NmeaGpsDriver driver(Serial1);
  MicroNMEALocationProvider gps(driver,&clock);
#endif
  uint8_t saving=1;gps.setPowerSavingProfile(saving,2,3);
  TestManager manager(gps);CHECK(manager.begin());
  CHECK(!gps.isGpsOn() && !manager.awake() && !gps.isActive());
  const unsigned boot_begins=Serial1.begins;
#if SMARTUI_OPTIONAL_UART_GPS
  CHECK(boot_begins==0); // An optional module must not open UART during startup.
#endif
  gps.syncTime();now_ms+=10000000;manager.loop();
  CHECK(!manager.awake() && !gps.isActive() && Serial1.begins==boot_begins);
  CHECK(manager.setSettingValue("gps","1"));manager.loop();CHECK(manager.awake());
  CHECK(Serial1.started);
#if SMARTUI_OPTIONAL_UART_GPS
  CHECK(Serial1.rx==PIN_GPS_RX && Serial1.tx==PIN_GPS_TX);
#endif
  // Repeated ON must not restart or discard a partially qualified fix.
  Serial1.feed(rmc());manager.loop();CHECK(manager.setSettingValue("gps","1"));
  now_ms+=500;Serial1.feed(rmc(1));manager.loop();
  CHECK(clock.writes==0 && manager.awake());
  CHECK(manager.setSettingValue("gps_interval","60"));
  now_ms+=500;Serial1.feed(gga());Serial1.feed(rmc(2));manager.loop();
  CHECK(clock.writes==1 && !manager.awake() && gps.isGpsOn());
  CHECK(std::fabs(manager.node_lat-55.75)<0.00001 && std::fabs(manager.node_altitude-123.0)<0.001);
  CHECK(!gps.isActive()); // Last fix copied before early sleep clears provider.
  Companion node(manager);node.applyGpsPrefs();
  CHECK(!gps.isActive() && !manager.awake() && gps.isGpsOn());
  now_ms+=2999;manager.loop();CHECK(!manager.awake());
  now_ms+=1;manager.loop();CHECK(manager.awake());
  now_ms+=2000;manager.loop();CHECK(!manager.awake()); // No fix: bounded wake window.
  saving=0;manager.loop();CHECK(manager.awake() && gps.isGpsOn());
  now_ms+=100000;manager.loop();CHECK(manager.awake());
  saving=1;manager.loop();CHECK(manager.awake());
  now_ms+=2000;manager.loop();CHECK(!manager.awake());
  CHECK(manager.setSettingValue("gps","0"));gps.syncTime();
  now_ms+=100000;manager.loop();CHECK(!manager.awake() && !gps.isGpsOn());
  saving=0;manager.loop();CHECK(!manager.awake());
  CayenneLPP telemetry;manager.querySensors(TELEM_PERM_LOCATION,telemetry);CHECK(telemetry.gps_records==0);
  // Deadline arithmetic remains correct across millis() rollover.
  saving=1;now_ms=0xfffffff0U;CHECK(manager.setSettingValue("gps","1"));manager.loop();
  now_ms+=1999;manager.loop();CHECK(manager.awake());
  now_ms+=1;manager.loop();CHECK(!manager.awake());
  now_ms+=2999;manager.loop();CHECK(!manager.awake());
  now_ms+=1;manager.loop();CHECK(manager.awake());
  CHECK(manager.setSettingValue("gps","0"));manager.dropProvider();
  manager.loop();CHECK(manager.begin());manager.loop();CHECK(!manager.setSettingValue("gps","1"));
}
int main() {
  testFreshnessAndRtc();testDatesAndQualification();testBudgetLifecycleWrap();testScheduler();testCompanionInterval();
  printf("PASS: %u onboard GPS/GPSv2 checks (real providers + MicroNMEA + manager, optional=%d)\n",checks,SMARTUI_OPTIONAL_UART_GPS);
}
'''


def host_path(path: Path) -> str:
    if os.name != "nt":
        return str(path)
    return "/mnt/" + path.drive[0].lower() + path.as_posix()[2:]


def main() -> None:
    if not (LIB / "MicroNMEA.cpp").exists():
        raise SystemExit("Install pinned ProMicro PlatformIO dependencies first.")
    mesh = (ROOT / "examples/companion_radio/MyMesh.h").read_text(encoding="utf-8")
    start = mesh.index("  void applyGpsPrefs() {")
    hook = mesh[start:mesh.index("\n  }", start) + 4]
    code = SOURCE.replace("  /* APPLY_GPS_PREFS */", hook)
    with tempfile.TemporaryDirectory(prefix="smartui-onboard-gps-") as raw:
        folder = Path(raw)
        for name, content in (("Arduino.h", ARDUINO), ("Mesh.h", MESH), ("RTClib.h", RTC),
                              ("Wire.h", WIRE), ("CayenneLPP.h", CAYENNE), ("test.cpp", code)):
            (folder / name).write_text(content, encoding="utf-8")
        include = [arg for path in (folder, ROOT / "src", LIB) for arg in ("-I", host_path(path))]
        sources = [folder / "test.cpp", LIB / "MicroNMEA.cpp",
                   ROOT / "src/helpers/sensors/EnvironmentSensorManager.cpp",
                   ROOT / "src/helpers/CommonGpsPrefs.cpp"]
        for optional in (0, 1):
            binary = folder / f"gps-{optional}"
            args = ["-std=c++17", "-Wall", "-Wextra", "-Werror", "-Wno-unused-parameter", "-O2",
                    "-DUART_TYPE=TestUart", "-DENV_INCLUDE_GPS=1", "-DENV_SKIP_GPS_DETECT=1",
                    "-DPIN_GPS_TX=4", "-DPIN_GPS_RX=3",
                    f"-DSMARTUI_OPTIONAL_UART_GPS={optional}", *include,
                    *map(host_path, sources), "-o", host_path(binary)]
            compiler = ["wsl", "--exec", "g++"] if os.name == "nt" else [shutil.which("g++") or "g++"]
            subprocess.run([*compiler, *args], check=True, timeout=60)
            run = ["wsl", "--exec", host_path(binary)] if os.name == "nt" else [str(binary)]
            subprocess.run(run, check=True, timeout=20)


if __name__ == "__main__":
    main()
