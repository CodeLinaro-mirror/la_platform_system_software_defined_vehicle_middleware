/*
 * Copyright (C) 2026 The Android Open Source Project
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *      http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#define LOG_TAG "sdv_dt_agent"

#include "get_service.h"
#include "power_state.h"
#include "service.h"

#include <aidl/google/sdv/vpm/BnPowerStateReportListener.h>
#include <aidl/google/sdv/vpm/IPowerStateClientApi.h>
#include <android/binder_process.h>
#include <log/log.h>

using ::aidl::google::sdv::vpm::BnPowerStateReportListener;
using ::aidl::google::sdv::vpm::IPowerStateClientApi;
using ::aidl::google::sdv::vpm::PowerStateReport;

namespace android::sdv::dt::agent {

class CorePowerStateChangeListener :
      public PowerStateChangeListener,
      public BnPowerStateReportListener {
public:
    virtual ::ndk::ScopedAStatus onPowerStateReportChanged(
            PowerStateReport new_power_state) override {
        ALOGI("Got onPowerStateReportChanged: %d", static_cast<int>(new_power_state));
        if (!android::sdv::dt::agent::HandlePowerStateChange(new_power_state)) {
            ALOGE("Failed to complete power state change %d!  Exiting.",
                  static_cast<int>(new_power_state));
            exit(EXIT_FAILURE);
        }
        return ::ndk::ScopedAStatus::ok();
    }
};

std::shared_ptr<PowerStateChangeListener> InitiatePowerStateMonitoring() {
    auto listener = ::ndk::SharedRefBase::make<CorePowerStateChangeListener>();
    PowerStateReport current_power_state;
    auto call_status = getCachedService<IPowerStateClientApi>()
                               ->subscribeToPowerStateReport(listener, &current_power_state);
    if (!call_status.isOk()) {
        ALOGE("IPowerStateClientApi::subscribeToPowerStateReport() failed! %s",
              call_status.getDescription().c_str());
        exit(EXIT_FAILURE);  // Fatal error. Impossible to recover.
    }

    ALOGI("Power state monitoring enabled.");

    return listener;
}

}  // namespace android::sdv::dt::agent
