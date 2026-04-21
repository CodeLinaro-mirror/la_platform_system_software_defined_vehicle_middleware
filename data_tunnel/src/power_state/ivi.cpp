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

#include <aidl/google/sdv/privileged/gatewaynetworking/BnNetworkStateListener.h>
#include <aidl/google/sdv/privileged/gatewaynetworking/IPrivilegedGatewayNetworking.h>
#include <aidl/google/sdv/vpm/IPowerStateClientApi.h>
#include <android/multinetwork.h>
#include <log/log.h>
#include <net/if.h>
#include <netinet/in.h>

#include <cinttypes>

using ::aidl::google::sdv::privileged::gatewaynetworking::CarPowerState;
using ::aidl::google::sdv::privileged::gatewaynetworking::IPrivilegedGatewayNetworking;
using ::aidl::google::sdv::vpm::PowerStateReport;
using ::ndk::ScopedAStatus;

namespace android::sdv::dt::agent {

namespace {
PowerStateReport toVpmPowerStateReport(CarPowerState powerState) {
    switch (powerState) {
        case CarPowerState::INVALID:
            return PowerStateReport::REPORT_UNSPECIFIED;
        case CarPowerState::WAIT_FOR_VHAL:
            return PowerStateReport::REPORT_UNSPECIFIED;
        case CarPowerState::SUSPEND_ENTER:
            return PowerStateReport::SUSPEND_TO_RAM_ENTER;
        case CarPowerState::SUSPEND_EXIT:
            return PowerStateReport::SUSPEND_TO_RAM_EXIT;
        case CarPowerState::SHUTDOWN_ENTER:
            return PowerStateReport::POWER_OFF_ENTER;
        case CarPowerState::ON:
            return PowerStateReport::ON;
        case CarPowerState::SHUTDOWN_PREPARE:
            return PowerStateReport::POWER_OFF_ENTER;
        case CarPowerState::SHUTDOWN_CANCELLED:
            return PowerStateReport::SHUTDOWN_CANCELLED;
        case CarPowerState::HIBERNATION_ENTER:
            return PowerStateReport::SUSPEND_TO_DISK_ENTER;
        case CarPowerState::HIBERNATION_EXIT:
            return PowerStateReport::SUSPEND_TO_DISK_EXIT;
        case CarPowerState::PRE_SHUTDOWN_PREPARE:
            return PowerStateReport::POWER_OFF_ENTER;
        case CarPowerState::POST_SUSPEND_ENTER:
            return PowerStateReport::SUSPEND_TO_RAM_POST_FINISH;
        case CarPowerState::POST_SHUTDOWN_ENTER:
            return PowerStateReport::POWER_OFF_POST_FINISH;
        case CarPowerState::POST_HIBERNATION_ENTER:
            return PowerStateReport::SUSPEND_TO_DISK_POST_FINISH;
    }
    // No default to get compile errors when CarPowerState changes (unlikely).
}
}  // namespace

class IviPowerStateChangeListener :
      public PowerStateChangeListener,
      public aidl::google::sdv::privileged::gatewaynetworking::BnNetworkStateListener {
public:
    virtual ::ndk::ScopedAStatus onCarPowerStateChanged(
            ::aidl::google::sdv::privileged::gatewaynetworking::CarPowerState new_power_state)
            override;
    virtual ::ndk::ScopedAStatus onSdvNetworkHandleChanged(int64_t network_handle) override;
};

ScopedAStatus IviPowerStateChangeListener::onCarPowerStateChanged(CarPowerState new_power_state) {
    auto vpm_power_state = toVpmPowerStateReport(new_power_state);
    ALOGI("Got onPowerStateReportChanged: VHAL %d / VPM %d", static_cast<int>(new_power_state),
          static_cast<int>(vpm_power_state));
    if (!android::sdv::dt::agent::HandlePowerStateChange(vpm_power_state)) {
        ALOGE("Failed to complete power state change %d (vpm)!  Exiting.",
              static_cast<int>(vpm_power_state));
        exit(EXIT_FAILURE);
    }
    return ::ndk::ScopedAStatus::ok();
}

ScopedAStatus IviPowerStateChangeListener::onSdvNetworkHandleChanged(int64_t handle) {
    ALOGI("Got onSdvNetworkHandleChanged: handle = %" PRIx64, handle);
    if (handle != NETWORK_UNSPECIFIED) {
        int res = android_setprocnetwork(handle);
        if (res != 0) {
            ALOGE("android_setprocnetwork failed with %d", res);
        } else {
            ALOGD("Process network updated!");
        }
    }

    // Reuse the power state handler for stop / restart data tunnel.
    // setprocnetwork - stop - start to ensure the network handle is applied.
    onCarPowerStateChanged(CarPowerState::POST_SUSPEND_ENTER);
    if (handle != NETWORK_UNSPECIFIED) {
        onCarPowerStateChanged(CarPowerState::SUSPEND_EXIT);
    }

    return ::ndk::ScopedAStatus::ok();
}

std::shared_ptr<PowerStateChangeListener> InitiatePowerStateMonitoring() {
    auto listener = ::ndk::SharedRefBase::make<IviPowerStateChangeListener>();
    PowerStateReport current_power_state;
    auto call_status =
            getCachedService<IPrivilegedGatewayNetworking>()->registerNetworkStateListener(
                    listener);
    if (!call_status.isOk()) {
        ALOGE("IPrivilegedGatewayNetworking::registerNetworkStateListener() failed! %s",
              call_status.getDescription().c_str());
        exit(EXIT_FAILURE);  // Fatal error. Impossible to recover.
    }

    ALOGI("Power state monitoring enabled.");
    return listener;
}

}  // namespace android::sdv::dt::agent
