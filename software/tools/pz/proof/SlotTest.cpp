/*
 * SlotTest — the Phase 3 proof applet.
 *
 * Built OUT of the firmware tree by tools/pz/build_applet.py, linked for a
 * flash slot against the running core's symbols, and transferred over USB
 * with send.py. If this shows up in the Quadrants applet list and runs,
 * the loadable-slots architecture is proven end to end.
 *
 * Behavior: counts clock pulses on TR, outputs a rising CV staircase on
 * OUT A and a gate on OUT B every 8th step. Encoder adjusts the count.
 * No mutable globals — all state is instance members (slot-app rule).
 */
#include <Arduino.h>
#include "HemisphereApplet.h"
#include "pz_slot_entry.h"

using namespace HS;

class SlotTest : public HemisphereApplet {
public:
  const char* applet_name() const override { return "SlotTest"; }

  void Start() override {
    counter = 0;
  }

  void Controller() override {
    if (Clock(0)) ++counter;
    Out(0, (counter & 0x07) * (12 << 7) / 8); // staircase, ~1V span
    GateOut(1, (counter & 0x07) == 0x07);     // gate on every 8th step
  }

  void View() override {
    gfxPrint(1, 15, "SLOT PROOF!");
    gfxPrint(1, 25, "count:");
    gfxPrint(40, 25, counter);
    gfxFrame(1, 38, 62, 10);
    gfxRect(1, 38, (counter & 0x07) * 8 + 6, 10);
  }

  uint64_t OnDataRequest() override {
    return (uint64_t)counter;
  }

  void OnDataReceive(uint64_t data) override {
    counter = (int)data;
  }

  void OnEncoderMove(int direction) override {
    counter += direction;
  }

protected:
  void SetHelp() override {
    help[HELP_DIGITAL1] = "Count";
    help[HELP_OUT1]     = "Stairs";
    help[HELP_OUT2]     = "Gate/8";
    help[HELP_EXTRA1]   = "Loaded from slot!";
  }

private:
  int counter = 0;
};

PZ_SLOT_APPLET(SlotTest, "SlotTest", strhash("SlotTest"), HS::CAT_UTILITY)
