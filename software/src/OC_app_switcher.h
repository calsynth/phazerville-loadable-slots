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
#include "OC_storage.h"
#include "util/util_templates.h"

namespace OC { 

// Minimal app-switching helper/manager/general dogsbody.
// Use with care.
class AppSwitcher {
public:
  AppSwitcher() { }
  ~AppSwitcher() { }

  void Init(bool reset_settings);

  void set_current_app(size_t index);
  inline AppBase *current_app() const { return current_app_; }

  inline void Process(IOFrame *ioframe) __attribute__((always_inline)) {
    if (current_app_) {
      IO::Read(ioframe, &current_app_->io_settings());
      current_app_->Process(ioframe);
      IO::Write(ioframe, &current_app_->io_settings());
    }
  }

private:
  AppBase *current_app_ = nullptr;

  DISALLOW_COPY_AND_ASSIGN(AppSwitcher);
};

extern AppSwitcher app_switcher;

// Runtime registry of full-screen apps.
//
// Phase 1 of the loadable-slots project: replaces the compile-time
// AppContainer<...> tuple. Built-in apps are static instances registered at
// startup (see apps/_config.h); later, flash slots will register factory-
// created apps through the same interface.
class AppRegistry {
public:
  static constexpr size_t kMaxApps = 32;

  // Returns false if full or an app with the same ID is already registered.
  bool Register(AppBase *app) {
    if (count_ >= kMaxApps || FindAppByID(app->id())) return false;
    apps_[count_++] = app;
    return true;
  }

  bool RegisterAll(AppBase *const *table, size_t n) {
    bool ok = true;
    for (size_t i = 0; i < n; ++i) ok = Register(table[i]) && ok;
    return ok;
  }

  size_t num_apps() const {
    return count_;
  }

  inline AppBase * operator [](size_t i) const { return apps_[i]; }

  template <typename T>
  void for_each(T op) {
    for (size_t i = 0; i < count_; ++i) op(apps_[i]);
  }

  AppBase *FindAppByID(uint16_t id) const {
    for (size_t i = 0; i < count_; ++i)
      if (apps_[i]->id() == id) return apps_[i];
    return nullptr;
  }

  size_t IndexOfAppByID(uint16_t id) const {
    for (size_t i = 0; i < count_; ++i)
      if (apps_[i]->id() == id) return i;
    return count_;
  }

private:
  AppBase *apps_[kMaxApps] = {};
  size_t count_ = 0;
};

// Defined in apps/_config.h (included by OC_apps.cpp); declared here so the
// slot scanner can register slot-loaded full-screen apps.
extern AppRegistry app_container;

} // OC

#endif // OC_APP_SWITCHER_H_
