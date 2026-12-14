#!/usr/bin/env python3
"""Exercise the production ESP32 sleep guard; no physical current claim."""
from pathlib import Path
import os
import shutil
import subprocess
import tempfile
from test_ui_sessions_v006 import function

ROOT = Path(__file__).resolve().parents[1]
CODE = r'''
#include "SmartUiSleepPolicy.h"
#include "UiTiming.h"
#include <cassert>
#include <cstddef>
uint32_t now;
uint32_t millis() { return now; }
struct Panel { bool on=false; bool isOn() const { return on; } };
struct UITask {
  Panel panel; Panel* _display=&panel;
  uint32_t _uptime_last_millis=0;
  uint64_t _uptime_accumulated_ms=0;
  unsigned long _display_wake_lock_until=0, _alert_expiry=0;
  bool hasActiveComposeSession() const { return false; }
  void updateUptime(uint32_t);
  bool shouldHoldLightSleepLock() const;
  bool tick(uint32_t ms) {
    now=ms;
    updateUptime(now);
    return smartui::holdCompanionLightSleep(false, false, false, shouldHoldLightSleepLock(), false);
  }
};
/* UI_HOOKS */
int main() {
  using namespace smartui;
  assert(!holdCompanionLightSleep(false, false, false, false, false));
  for (unsigned bits = 1; bits < 32; ++bits)
    assert(holdCompanionLightSleep(bits&1, bits&2, bits&4, bits&8, bits&16));
  assert(!serialServiceWindow(false, 0, 0));
  assert(serialServiceWindow(true, 0, 0));
  assert(serialServiceWindow(true, 119999, 0));
  assert(!serialServiceWindow(true, 120000, 0));
  assert(serialServiceWindow(true, 0x20, 0xfffffff0));
  assert(!serialServiceWindow(true, 120000, 0xfffffff0));

  UITask ui;
  assert(!ui.tick(0xfffffff0U));
  ui._display_wake_lock_until=optionalDeadlineAfter(now,16);
  ui._alert_expiry=optionalDeadlineAfter(now,32);
  assert(ui.tick(0) && ui._display_wake_lock_until==1);
  assert(ui.tick(1) && ui._display_wake_lock_until==0);
  assert(ui.tick(15) && ui._alert_expiry==16);
  assert(!ui.tick(16) && ui._alert_expiry==0);
  for (unsigned d=1; d<=16; d+=15) {
    assert(!ui.tick(d + 0x7fffffffU));
    assert(!ui.tick(d + 0x80000000U));
  }
  // A lit panel masks the timer in shouldHoldLightSleepLock(). The regular
  // tick must retire expired windows even while another reason holds the lock.
  ui.panel.on=true;
  ui._display_wake_lock_until=optionalDeadlineAfter(now,2000);
  ui._alert_expiry=optionalDeadlineAfter(now,500);
  assert(ui.tick(now+500) && !ui._alert_expiry && ui._display_wake_lock_until);
  assert(ui.tick(now+1500) && !ui._display_wake_lock_until);
  ui.panel.on=false;
  assert(!ui.tick(now+0x80000000U));
  ui._display_wake_lock_until=optionalDeadlineAfter(now,100);
  assert(ui.tick(now+99) && !ui.tick(now+1));
}
'''

def main():
    source = (ROOT / 'examples/companion_radio/main.cpp').read_text(encoding='utf-8')
    assert 'ESP_PM_NO_LIGHT_SLEEP' in source
    assert 'ui_task.shouldHoldLightSleepLock()' in source
    assert 'connection_controller.consoleActive(millis())' in source
    assert 'connection_controller.status().selected == CompanionMode::USB' in source
    assert source.index('holdCompanionLightSleep(') < source.index('vTaskDelay(')
    with tempfile.TemporaryDirectory(prefix='smartui-sleep-') as raw:
        work = Path(raw)
        shutil.copy2(ROOT / 'src/helpers/SmartUiSleepPolicy.h', work)
        ui = ROOT / 'src/helpers/ui/companion-new'
        shutil.copy2(ui / 'UiTiming.h', work)
        source = (ui / 'UITask.cpp').read_text(encoding='utf-8')
        loop = function(source, 'void UITask::loop()')
        assert loop.index('updateUptime(') < loop.index('nightModeHandler()')
        hooks = "\n".join(function(source, signature) for signature in (
            'void UITask::updateUptime(', 'bool UITask::shouldHoldLightSleepLock() const'))
        (work / 'test.cpp').write_text(CODE.replace('/* UI_HOOKS */', hooks), encoding='utf-8')
        if os.name == 'nt':
            path = '/mnt/' + work.drive[0].lower() + work.as_posix()[2:]
            compile_cmd = ['wsl', '--exec', 'g++', '-std=c++11', '-Wall', '-Wextra', '-Werror', path+'/test.cpp', '-o', path+'/test']
            run_cmd = ['wsl', '--exec', path+'/test']
        else:
            compile_cmd = ['g++', '-std=c++11', '-Wall', '-Wextra', '-Werror', str(work/'test.cpp'), '-o', str(work/'test')]
            run_cmd = [str(work/'test')]
        subprocess.run(compile_cmd, check=True, timeout=30)
        subprocess.run(run_cmd, check=True, timeout=10)
    print('[PASS] ESP32 runtime sleep guard, wrap, UI expiry and half-range boundaries')

if __name__ == '__main__':
    main()
