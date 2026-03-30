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

#pragma once

#include <net/if.h>
#include <netinet/in.h>

#include <memory>

namespace android::sdv::dt::agent {

/**
 * PowerStateChangeListener is different on core (VPM based) and on IVI (VHAL based).
 */
class PowerStateChangeListener {
public:
    virtual ~PowerStateChangeListener() = default;
};

/**
 * Returns platform specific `PowerStateChangeListener`.
 */
std::shared_ptr<PowerStateChangeListener> InitiatePowerStateMonitoring();

}  // namespace android::sdv::dt::agent
