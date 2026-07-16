// Copyright (C) 2026 The Android Open Source Project
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//      http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.
#pragma once

#include <android-base/logging.h>
#include <type_traits>

#include <condition_variable>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <optional>
#include <tuple>
#include <vector>

#include <sdv/status.hpp>

// Helper classes for handling callbacks in the Comms Stack C++ SDK.

namespace sdv_comms {

// Templated func/clear functions for an ABI VTable defined by DEFINE_ONCE_CALLBACK.
//
// ValueType is the type of the value passed as the second parameter to the Func callback.
// It must be default-constructible.
//
// These expect cb_data to be a pointer to std::promise<sdv::SdvResult<ValueType>>.
template <typename ValueType>
struct OnceTrampoline {
    using ResultType = sdv::SdvResult<ValueType>;
    using PromiseType = std::promise<ResultType>;

    static void Func(void* cb_data_as_void, ValueType value, sdv_status_t status) {
        if (!cb_data_as_void) {
            LOG(ERROR) << "Got OnceTrampoline::Func() called with null cb_data!";
            return;
        }
        PromiseType* promise = static_cast<PromiseType*>(cb_data_as_void);
        if (status != ASDV_STATUS_OK) {
            promise->set_value(android::base::unexpected(sdv::SdvStatus(status)));
        } else {
            promise->set_value(value);
        }
        delete promise;
    }

    static void Clear(void* cb_data_as_void) {
        if (!cb_data_as_void) {
            LOG(ERROR) << "Got OnceTrampoline::Clear() called with null cb_data!";
            return;
        }
        PromiseType* promise = static_cast<PromiseType*>(cb_data_as_void);
        promise->set_value(android::base::unexpected(sdv::SdvStatus(ASDV_STATUS_UNKNOWN)));
        delete promise;
    }
};

// Templated func/clear functions for an ABI VTable defined by DEFINE_CALLBACK.
//
// ValueType is the type of the second parameter passed to func.
//
// These expect cb_data to be a pointer to std::function that takes an std::optional of
// the ValueType and status code and returns sdv_status_t.
//
// The purpose of std::optional here is to provide a means of indicating end-of-stream;
// for a normal Func invocation, the provided value is passed on to the callback.
// When Clear is invoked, the callback is fired one more time before it's deleted,
// with std::nullopt as the parameter.
template <typename ValueType>
struct RepeatedTrampoline {
    using CallbackType = std::function<sdv_status_t(std::optional<ValueType>)>;

    static sdv_status_t Func(void* cb_data_as_void, ValueType value) {
        if (!cb_data_as_void) {
            LOG(ERROR) << "Got RepeatedTrampoline::Func() called with null cb_data!";
            return ASDV_STATUS_INVALID_ARGUMENT;
        }
        CallbackType* callback = static_cast<CallbackType*>(cb_data_as_void);
        return (*callback)(value);
    }

    static void Clear(void* cb_data_as_void) {
        if (!cb_data_as_void) {
            LOG(ERROR) << "Got RepeatedTrampoline::Clear() called with null cb_data!";
            return;
        }
        CallbackType* callback = static_cast<CallbackType*>(cb_data_as_void);
        // Fire callback with nullopt to signal termination.
        (*callback)(std::nullopt);
        delete callback;
    }
};

// nth_param_type extracts the type of the nth param of a function pointer.
// Negative numbers count back from the last parameter.
// Used for extracting VTable struct type and callback ValueType from
// an ABI function that takes a VTable parameter.

// Base template declaration needed so we can specialize it below.
template <typename F, int N>
struct nth_param_type;

// Template pattern matching: First parameter is a pointer to a function, and
// the second is the index of the param whose type we want.  This extracts
// the return type and args parameter pack from the function pointer so we can
// then get the type of one of the args.
template <int N, typename R, typename... A>
struct nth_param_type<R (*)(A...), N> {
    using type = std::tuple_element<((sizeof...(A) + N) % sizeof...(A)), std::tuple<A...>>::type;
};

// Get type of VTable struct from specified parameter of ABI function.
// A negative ArgIndex counts backwards from the last parameter, e.g. -1 is
// the last parameter, -2 is the second to last parameter, etc.
template <auto AbiFunc, int ArgIndex>
using VTableTypeForAbiFuncArg = nth_param_type<decltype(AbiFunc), ArgIndex>::type;

namespace detail {
template <typename T>
auto DetectFunc(int) -> decltype(std::declval<T>().func, std::true_type{});
template <typename T>
auto DetectFunc(...) -> std::false_type;
template <typename T>
struct HasFunc : decltype(DetectFunc<T>(0)) {};
template <typename T>
auto DetectCb(int) -> decltype(std::declval<T>().cb, std::true_type{});
template <typename T>
auto DetectCb(...) -> std::false_type;
template <typename T>
struct HasCb : decltype(DetectCb<T>(0)) {};
template <typename T, typename = void>
struct VTableFuncType;
template <typename T>  // Prioritize `HasCb` over `HasFunc`.
struct VTableFuncType<T, std::enable_if_t<HasFunc<T>::value && !HasCb<T>::value>> {
    using type = decltype(std::declval<T>().func);
};
template <typename T>
struct VTableFuncType<T, std::enable_if_t<HasCb<T>::value>> {
    using type = decltype(std::declval<T>().cb);
};
template <typename VTableType, typename TrampolineType, typename PromiseType>
VTableType CreateOnceVTable(PromiseType* promise) {
    if constexpr (HasFunc<VTableType>::value) {
        return VTableType{.func = &TrampolineType::Func,
                          .clear = &TrampolineType::Clear,
                          .cb_data = promise};
    } else {
        return VTableType{.cb = &TrampolineType::Func,
                          .cb_context_destroy = &TrampolineType::Clear,
                          .cb_context = promise};
    }
}
template <typename VTableType, typename Trampoline>
VTableType CreateRepeatedVTable(typename Trampoline::CallbackType* cb_data) {
    if constexpr (HasFunc<VTableType>::value) {
        return VTableType{.func = &Trampoline::Func,
                          .clear = &Trampoline::Clear,
                          .cb_data = cb_data};
    } else {
        return VTableType{.cb = &Trampoline::Func,
                          .cb_context_destroy = &Trampoline::Clear,
                          .cb_context = cb_data};
    }
}
} // namespace detail

// Get type of value ABI will pass to func; always the second parameter to VTableType::func.
template <typename VTableType>
using ValueTypeForVTable =
    nth_param_type<typename detail::VTableFuncType<VTableType>::type, 1>::type;

// Helper template to synchronously execute a FFI/ABI function that returns a single
// result via asynchronous callback.  Sets up vtable with promise-resolving callback
// and waits for the associated future.
//
// The result vtable must be the ABI function's last parameter.
//
// Template parameters:
//   AbiFunc: An ABI function pointer to be executed.
//   Args: Parameter types to pass to the ABI function.
template <auto AbiFunc, typename... Args>
auto MakeSynchronousAbiCall(Args&&... args) {
    // VTable for a one-shot async result is always the last parameter.
    constexpr int kOnceVTableArgIdx = -1;
    using VTableType = VTableTypeForAbiFuncArg<AbiFunc, kOnceVTableArgIdx>;
    using AbiValueType = ValueTypeForVTable<VTableType>;
    using TrampolineType = OnceTrampoline<AbiValueType>;
    using PromiseType = typename TrampolineType::PromiseType;
    using ResultType = typename TrampolineType::ResultType;

    // SAFETY: We make this the .cb_data of a vtable that we expect the caller to pass to
    // an ABI function that is guaranteed to eventually call func or clear, either of which
    // will resolve and then delete the promise.
    PromiseType* promise = new PromiseType();
    auto result_future = promise->get_future();

    VTableType completion_vtable = detail::CreateOnceVTable<VTableType, TrampolineType>(promise);

    if constexpr (std::is_void_v<decltype(AbiFunc(std::forward<Args>(args)...,
                                                  completion_vtable))>) {
        AbiFunc(std::forward<Args>(args)..., completion_vtable);
    } else {
        auto status = AbiFunc(std::forward<Args>(args)..., completion_vtable);
        if (status != ASDV_STATUS_OK) {
            // If the ABI function failed synchronously return that error.  We won't
            // leak the promise because the ABI guarantees that either OnceCallback::Func
            // or OnceCallback::Clear will be called.
            return ResultType(android::base::unexpected(sdv::SdvStatus(status)));
        }
    }
    return result_future.get();
}

// Builds and returns a VTable that will invoke a repeated callback.
// Template and function parameters work like MakeOnceVTable; see documentation there.
template <auto AbiFunc, int VTableArgIdx, typename CallbackType>
auto MakeRepeatedVTable(CallbackType callback) {
    using VTableType = VTableTypeForAbiFuncArg<AbiFunc, VTableArgIdx>;
    using AbiValueType = ValueTypeForVTable<VTableType>;
    // Trampoline type that will provide func and clear and defines CallbackType.
    using Trampoline = RepeatedTrampoline<AbiValueType>;

    // SAFETY: We don't use a smart pointer here but expect the client to pass this to
    // an ABI function that guarantees that Trampoline::Clear is eventually called.
    auto cb_data = new Trampoline::CallbackType(std::move(callback));

    return detail::CreateRepeatedVTable<VTableType, Trampoline>(cb_data);
}

// Meant to support testing of SDK APIs that create repeated callbacks, this
// class provides a RecordEvent method that can be used as a repeating callback.
//
// It simply records the values it receives in a vector, and provides
// methods for waiting on events to arrive and to access recorded events.
template <typename EventType>
class RepeatedCallbackRecorder {
public:
    // Record a callback firing; note that the signature here matches the signature
    // of a repeated callback exposed in the SDK for the given EventType.
    sdv::SdvStatusCode RecordEvent(std::optional<EventType> event) {
        // Scope to limit lock lifetime.
        {
            std::lock_guard<std::mutex> lock(mutex_);
            events_.emplace_back(std::move(event));
        }
        cvar_.notify_one();
        return sdv::SdvStatusCode::kOk;
    }

    // Get the current count of events.
    size_t GetEventCount() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return events_.size();
    }

    // Retrieve a const ref to the event at a specific index.
    // Requires idx to be in-bound.
    const std::optional<EventType>& GetEvent(size_t idx) const {
        std::lock_guard<std::mutex> lock(mutex_);
        CHECK(idx < events_.size());
        return events_[idx];
    }

    // Waits until at least N events have been accumulated or a timeout expires.
    // Returns true if the requested number were received, or false if timeout happened.
    bool WaitForNthEvent(size_t min_events,
                         std::chrono::milliseconds timeout = std::chrono::seconds(2)) {
        std::unique_lock<std::mutex> lock(mutex_);
        return cvar_.wait_for(lock, timeout,
                              [this, min_events]() { return events_.size() >= min_events; });
    }

private:
    std::vector<std::optional<EventType>> events_;

    mutable std::mutex mutex_;
    std::condition_variable cvar_;
};

// Creates a RepeatedCallbackRecorder and a callable object that can be passed
// as a repeated callback to an SDK method and forwards calls to the recorder's
// RecordEvent method.
template <typename EventType>
auto MakeEventRecordingCallback() {
    auto recorder = std::make_shared<RepeatedCallbackRecorder<EventType>>();
    auto callback = [recorder](std::optional<EventType> ev) {
        return recorder->RecordEvent(std::move(ev));
    };
    return std::make_pair(recorder, callback);
}

}  // namespace sdv_comms
