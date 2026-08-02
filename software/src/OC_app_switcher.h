// Copyright 2019 Patrick Dowling
//
// Author: Patrick Dowling (pld@gurkenkiste.com)
//
// Permission is hereby granted, free of charge, to any person obtaining a copy
// of this software and associated documentation files (the "Software"), to deal
// in the Software without restriction, including without limitation the rights
// to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
// copies of the Software, and to permit persons to whom the Software is
// furnished to do so, subject to the following conditions:
// 
// The above copyright notice and this permission notice shall be included in
// all copies or substantial portions of the Software.
// 
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
// FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
// AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
// LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
// THE SOFTWARE.
// 
// See http://creativecommons.org/licenses/MIT/ for more information.
//
#ifndef OC_APP_SWITCHER_H_
#define OC_APP_SWITCHER_H_

#include <array>
#include <tuple>
#include "OC_apps.h"
#include "OC_io.h"
#include "OC_storage.h"
#include "util/util_templates.h"

// lightweight type switcher
struct RuntimeSlot {
  void* instance = nullptr;
  void (*Process)(void* data, OC::IOFrame * ioframe);
  void (*InitDefaults)(void* data);
  const uint16_t id() const { if (instance) return static_cast<OC::AppBase *>(instance)->id(); return 0; }
  const char* name() const { if (instance) return static_cast<OC::AppBase *>(instance)->name(); return "?_?"; }
  const OC::IOSettings& io_settings() const { return static_cast<OC::AppBase *>(instance)->io_settings(); }
};

namespace OC { 

// Minimal app-switching helper/manager/general dogsbody.
// Use with care.
class AppSwitcher {
public:
  AppSwitcher() { }
  ~AppSwitcher() { }

  void Init(bool reset_settings);

  void set_current_app(size_t index);
  inline AppBase *current_app() const { return static_cast<AppBase *>(current_app_.instance); }
  inline const RuntimeSlot &current_slot() const { return current_app_; }

  inline void Process(IOFrame *ioframe) __attribute__((always_inline)) {
    if (current_app_.instance) {
      IO::Read(ioframe, &current_app_.io_settings());
      current_app_.Process(current_app_.instance, ioframe);
      IO::Write(ioframe, &current_app_.io_settings());
    }
  }

private:
  RuntimeSlot current_app_;

  DISALLOW_COPY_AND_ASSIGN(AppSwitcher);
};

extern AppSwitcher app_switcher;

// Helpers

// creates direct call binding for Process functions (avoids vtable)
template <typename AppType>
RuntimeSlot bind_to_slot(AppType *app) {
  if (!app) return {};

  RuntimeSlot slot;
  slot.instance = app;
  slot.Process = [](void* data, IOFrame * ioframe) {
    static_cast<AppType*>(data)->Process(ioframe);
  };
  slot.InitDefaults = [](void* data) {
    static_cast<AppType*>(data)->InitDefaults();
  };
  return slot;
}

// Runtime registry of full-screen apps.
//
// Phase 1 of the loadable-slots project: replaces the compile-time
// AppContainer<...> tuple. Built-in apps are static instances registered at
// startup (see apps/_config.h); later, flash slots will register factory-
// created apps through the same interface.
//
// Entries are RuntimeSlots (upstream's vtable-avoiding dispatch binding):
// built-ins bind their concrete type via bind_to_slot(&instance); apps only
// known as AppBase* (e.g. slot-loaded) use the AppBase overload, which
// dispatches through the virtual Process as before.
class AppRegistry {
public:
  static constexpr size_t kMaxApps = 32;

  // Returns false if full or an app with the same ID is already registered.
  bool Register(const RuntimeSlot &slot) {
    if (count_ >= kMaxApps || !slot.instance || FindAppByID(slot.id())) return false;
    apps_[count_++] = slot;
    return true;
  }

  // For apps only known through the base class (slot-loaded): dispatch via
  // the ProcessV virtual bridge, since Process itself is per-class and
  // non-virtual (upstream 471f2db4).
  bool Register(AppBase *app) {
    if (!app) return false;
    RuntimeSlot slot;
    slot.instance = app;
    slot.Process = [](void* data, IOFrame * ioframe) {
      static_cast<AppBase*>(data)->ProcessV(ioframe);
    };
    slot.InitDefaults = [](void* data) {
      static_cast<AppBase*>(data)->InitDefaults();
    };
    return Register(slot);
  }

  // Loadable slots: remove a registered app (order-preserving) before its
  // flash slot is erased. Only ever reaches slot apps, which register after
  // every built-in, so built-in indices are unaffected. The instance memory
  // leaks until reboot; the caller guarantees it is not the current app.
  bool UnregisterByID(uint16_t id) {
    const size_t i = IndexOfAppByID(id);
    if (i >= count_) return false;
    for (size_t k = i; k + 1 < count_; ++k) apps_[k] = apps_[k + 1];
    apps_[--count_] = RuntimeSlot{};
    return true;
  }

  bool RegisterAll(const RuntimeSlot *table, size_t n) {
    bool ok = true;
    for (size_t i = 0; i < n; ++i) ok = Register(table[i]) && ok;
    return ok;
  }

  size_t num_apps() const {
    return count_;
  }

  inline const RuntimeSlot& operator [](size_t i) const {
    return apps_[i < count_ ? i : 0];
  }

  template <typename T>
  void for_each(T op) {
    for (size_t i = 0; i < count_; ++i) op(apps_[i]);
  }

  AppBase *FindAppByID(uint16_t id) const {
    for (size_t i = 0; i < count_; ++i)
      if (apps_[i].id() == id) return static_cast<AppBase *>(apps_[i].instance);
    return nullptr;
  }

  size_t IndexOfAppByID(uint16_t id) const {
    for (size_t i = 0; i < count_; ++i)
      if (apps_[i].id() == id) return i;
    return count_;
  }

private:
  RuntimeSlot apps_[kMaxApps] = {};
  size_t count_ = 0;
};

// Defined in apps/_config.h (included by OC_apps.cpp); declared here so the
// slot scanner can register slot-loaded full-screen apps.
extern AppRegistry app_container;

} // OC

#endif // OC_APP_SWITCHER_H_
