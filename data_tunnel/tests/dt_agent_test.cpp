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

#include "service.h"

#include <aidl/google/sdv/data_tunnel/BnSubscriptionReadinessListener.h>
#include <aidl/google/sdv/data_tunnel/IAgentService.h>
#include <aidl/google/sdv/data_tunnel/SubscriptionParams.h>
#include <aidl/google/sdv/data_tunnel/SubscriptionResult.h>
#include <aidl/google/sdv/identity/IIdentityAgent.h>
#include <aidl/google/sdv/service_discovery/discovery/IServiceDiscoveryAgent.h>
#include <aidl/google/sdv/service_discovery/discovery/IServiceRegistrationAgent.h>
#include <aidl/google/sdv/service_discovery/discovery/ITransportSupportAgent.h>
#include <android-base/logging.h>
#include <android-base/scopeguard.h>
#include <android/binder_ibinder_platform.h>
#include <android/binder_libbinder.h>
#include <android/binder_manager.h>
#include <android/binder_process.h>
#include <binder/ProcessState.h>
#include <fmq/AidlMessageQueue.h>
#include <gtest/gtest.h>

#include <libsdv_dt_core.h>
#include <string.h>
#include <sys/system_properties.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#include <condition_variable>
#include <cstdlib>
#include <fstream>
#include <future>
#include <map>
#include <memory>
#include <mutex>
#include <random>
#include <string>
#include <vector>

#include <sdv/status.hpp>

namespace android::sdv::dt::agent::test {

using IdentityAgent = ::aidl::google::sdv::identity::IIdentityAgent;
using ServiceFqin = ::aidl::google::sdv::identity::ServiceFqin;
using ServiceIdentity = ::aidl::google::sdv::identity::ServiceIdentity;
using UnitIdentifier = ::aidl::google::sdv::identity::UnitIdentifier;

using AccessControl = ::aidl::google::sdv::service_discovery::common::AccessControl;
using ApplicationMetadata =
        ::aidl::google::sdv::service_discovery::common::metadata::ApplicationMetadata;
using PublisherUnitMetadata =
        ::aidl::google::sdv::service_discovery::common::metadata::PublisherUnitMetadata;
using RegistrationToken = ::aidl::google::sdv::service_discovery::common::RegistrationToken;
using ServiceDiscoveryAgent =
        ::aidl::google::sdv::service_discovery::discovery::IServiceDiscoveryAgent;
using ServiceRegistrationAgent =
        ::aidl::google::sdv::service_discovery::discovery::IServiceRegistrationAgent;
using ServiceUnitDefinition =
        ::aidl::google::sdv::service_discovery::discovery::ServiceUnitDefinition;
using TransportSupportAgent =
        ::aidl::google::sdv::service_discovery::discovery::ITransportSupportAgent;
using UnitType = ::aidl::google::sdv::service_discovery::common::UnitType;

using DataTunnelAgent = ::aidl::google::sdv::data_tunnel::IAgentService;
using PublicationDescriptor = ::aidl::google::sdv::data_tunnel::PublicationDescriptor;

using ::aidl::android::hardware::common::fmq::MQDescriptor;
using ::aidl::android::hardware::common::fmq::UnsynchronizedWrite;
using ::android::AidlMessageQueue;

using AidlMQ = AidlMessageQueue<int8_t, UnsynchronizedWrite>;
using AidlMQDescriptor = MQDescriptor<int8_t, UnsynchronizedWrite>;

using core::CommChannel;

template <class T>
static std::shared_ptr<T> GetService() {
    static auto ptr = []() {
        std::string service_name = std::string(T::descriptor) + "/default";
        ndk::SpAIBinder service(AServiceManager_waitForService(service_name.c_str()));
        return T::fromBinder(service);
    }();

    return ptr;
}

// Sample Binder Class
struct SampleBinderData {
    static void* OnCreate(void* args) { return args; }
    static void OnDestroy(void*) {}
    static binder_status_t OnTransact(AIBinder*, transaction_code_t, const AParcel*, AParcel*) {
        return STATUS_OK;
    }

    static AIBinder* GetProcessAIBinder() {
        static const std::string kClassDescriptor = "CommStackDataTunnelAgentTest";
        static const AIBinder_Class* clazz =
                AIBinder_Class_define(kClassDescriptor.c_str(), SampleBinderData::OnCreate,
                                      SampleBinderData::OnDestroy, SampleBinderData::OnTransact);
        static AIBinder* binder = AIBinder_new(clazz, nullptr);
        return binder;
    }
};

const char* g_executable_path = nullptr;

struct TokenReceiverState {
    std::mutex mutex;
    std::condition_variable cv;
    bool has_token = false;
    RegistrationToken received_token;

    static TokenReceiverState& Get() {
        static TokenReceiverState* instance = new TokenReceiverState();
        return *instance;
    }
};

class TokenReceiverBinder {
public:
    static const char* kClassDescriptor;
    static const AIBinder_Class* kClass;

    static void* OnCreate(void* args) { return args; }
    static void OnDestroy(void* /*userData*/) {}

    static binder_status_t OnTransact(AIBinder* /*binder*/, transaction_code_t code,
                                      const AParcel* in, AParcel* /*out*/) {
        if (code == 1) {  // transaction code 1
            RegistrationToken token;
            if (token.readFromParcel(in) == STATUS_OK) {
                auto& state = TokenReceiverState::Get();
                std::lock_guard<std::mutex> lock(state.mutex);
                state.received_token = token;
                state.has_token = true;
                state.cv.notify_one();
                return STATUS_OK;
            }
        }
        return STATUS_UNKNOWN_TRANSACTION;
    }

    TokenReceiverBinder() { binder_ = AIBinder_new(kClass, this); }

    ~TokenReceiverBinder() {
        if (binder_) {
            AIBinder_decStrong(binder_);
        }
    }

    AIBinder* GetBinder() { return binder_; }

    static bool WaitForToken(RegistrationToken* out_token, std::chrono::seconds timeout) {
        auto& state = TokenReceiverState::Get();
        std::unique_lock<std::mutex> lock(state.mutex);
        if (state.cv.wait_for(lock, timeout, [&state] { return state.has_token; })) {
            *out_token = state.received_token;
            state.has_token = false;  // reset
            return true;
        }
        return false;
    }

private:
    AIBinder* binder_ = nullptr;
};

const char* TokenReceiverBinder::kClassDescriptor = "android.sdv.dt.agent.test.TokenReceiverBinder";
const AIBinder_Class* TokenReceiverBinder::kClass =
        AIBinder_Class_define(TokenReceiverBinder::kClassDescriptor, TokenReceiverBinder::OnCreate,
                              TokenReceiverBinder::OnDestroy, TokenReceiverBinder::OnTransact);

class DataTunnel_IAgentService_AIDL_Test : public testing::Test {
protected:
    DataTunnel_IAgentService_AIDL_Test() {}
};

static const ServiceIdentity::EcPublicKey kPublicKey =
        ServiceIdentity::EcPublicKey{{0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 0, 1, 2, 3, 4, 5,
                                      6, 7, 8, 9, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 0, 1}};

static const ServiceFqin kFqin = ServiceFqin{
        /*sdvVmName*/ "",
        /*sdvPackageName*/ "com.android.sdv.data_tunnel.agent_test",
        /*serviceBundleName*/ "DataTunnelAgentTest",
        /*serviceInstanceName*/ "default",
};

// ReadCallback will increment counters of messages seen, broken out by publication ID and message
// type.  This struct defines a type to serve as key in the map of counters.
struct CounterKey {
    core::TopicId publication_id;
    CommChannel::Message::Type type;

    CounterKey(const CommChannel::Message& msg) :
          publication_id(static_cast<core::TopicId>(msg.args_[0])), type(msg.type()) {}
    CounterKey(core::TopicId pub_id, CommChannel::Message::Type type) :
          publication_id(pub_id), type(type) {}

    bool operator<(const CounterKey& o) const {
        if (publication_id == o.publication_id) {
            return type < o.type;
        }
        return publication_id < o.publication_id;
    }
};

// Although DTAgent can accept a second Connect() from the same process, IdentityAgent does not
// support create a second identity for a single process. Thus, all tests in this file share the
// same IdentityAgent session. While the data tunnel agent session can be reset by calling
// ConnectToDataTunnelAgent multiple times.
struct DtAgentTestState {
    std::shared_ptr<DataTunnelAgent> dt_agent;
    ndk::SpAIBinder link_to_death;
    ServiceIdentity service_identity;
    std::unique_ptr<CommChannel> comm_channel;

    // Returns a copy of the counters.
    std::map<CounterKey, int> GetCounters() {
        std::lock_guard<std::mutex> counters_guard(msg_counters_mutex_);
        return msg_counters;
    }

    void ClearCounters() {
        std::lock_guard<std::mutex> counters_guard(msg_counters_mutex_);
        return msg_counters.clear();
    }

    bool IncrementCounter(const CounterKey& key) {
        std::lock_guard<std::mutex> counters_guard(msg_counters_mutex_);
        return msg_counters[key]++;
    }

private:
    std::mutex msg_counters_mutex_;
    std::map<CounterKey, int> msg_counters;
};

static void ReadCallback(const CommChannel::Message& msg, void* state_ptr, int32_t) {
    auto& state = *static_cast<DtAgentTestState*>(state_ptr);
    state.IncrementCounter(CounterKey(msg));
}

std::unique_ptr<DtAgentTestState> InitializeDtAgentTestState() {
    auto result = std::make_unique<DtAgentTestState>();

    // Start up test instance of DT Agent
    result->dt_agent = StartTestService();
    CHECK(result->dt_agent);

    auto id_agent = GetService<IdentityAgent>();
    CHECK(id_agent);
    result->link_to_death.set(SampleBinderData::GetProcessAIBinder());
    auto call_status = id_agent->createIdentity(kPublicKey, kFqin, result->link_to_death,
                                                &result->service_identity);
    CHECK(call_status.isOk()) << "IdentityAgent::createIdentity() failed! "
                              << call_status.getDescription();

    ::aidl::google::sdv::data_tunnel::ClientDescriptor client_descriptor;
    call_status = result->dt_agent->Connect(result->service_identity.sid, &client_descriptor);
    CHECK(call_status.isOk()) << "IAgentService::Connect() failed! "
                              << call_status.getDescription();

    // Build CommChannel and verify it's in proper state.
    int fd_read = client_descriptor.comm_pipe_handle.fds[0].release();
    int fd_write = client_descriptor.comm_pipe_handle.fds[1].release();
    result->comm_channel =
            CommChannel::FromPipeFds(fd_read, fd_write, ReadCallback, result.get(), 0);
    CHECK(result->comm_channel->IsConnected()) << "Comm channel is in a bad state";

    return result;
}

DtAgentTestState& GetDtAgentTestState() {
    static std::unique_ptr<DtAgentTestState> global_state = InitializeDtAgentTestState();
    return *global_state;
}

struct SubscriptionReadinessListener :
      public aidl::google::sdv::data_tunnel::BnSubscriptionReadinessListener {
    ndk::ScopedAStatus onSubscriptionReady(int32_t status_code) override {
        result_promise.set_value(status_code);
        return ndk::ScopedAStatus::ok();
    }

    std::promise<int32_t> result_promise;
};

TEST_F(DataTunnel_IAgentService_AIDL_Test, ConnectTwiceWithExistingClientAlive_Fail) {
    auto& state = GetDtAgentTestState();

    ::aidl::google::sdv::data_tunnel::ClientDescriptor client_descriptor;
    auto call_status = state.dt_agent->Connect(state.service_identity.sid, &client_descriptor);

    ASSERT_FALSE(call_status.isOk());
}

TEST_F(DataTunnel_IAgentService_AIDL_Test, ConnectTwiceWithExistingClientNotAlive_Success) {
    auto& state = GetDtAgentTestState();

    // Simulate the case when the CommChannel is closed by the client.
    state.comm_channel.reset();

    // Sleep briefly to give DT Agent time to process disconnect
    sleep(3);

    ::aidl::google::sdv::data_tunnel::ClientDescriptor client_descriptor;
    auto call_status = state.dt_agent->Connect(state.service_identity.sid, &client_descriptor);

    ASSERT_TRUE(call_status.isOk()) << call_status.getDescription();

    // Restore CommChannel for other tests.
    int fd_read = client_descriptor.comm_pipe_handle.fds[0].release();
    int fd_write = client_descriptor.comm_pipe_handle.fds[1].release();
    state.comm_channel = CommChannel::FromPipeFds(fd_read, fd_write, ReadCallback, &state, 0);
    CHECK(state.comm_channel->IsConnected()) << "Comm channel is in a bad state";
}

TEST_F(DataTunnel_IAgentService_AIDL_Test, Essentials) {
    auto sd_agent = GetService<ServiceDiscoveryAgent>();
    ASSERT_NE(sd_agent, nullptr);
    auto sr_agent = GetService<ServiceRegistrationAgent>();
    ASSERT_NE(sr_agent, nullptr);

    /*
     * Create identity and connect to DT agent
     */
    auto& state = GetDtAgentTestState();

    /*
     *  Prepare buffers
     */
    constexpr size_t message_size = 128;
    constexpr size_t message_count = 32;

    int8_t pub_buff[message_size];
    int8_t sub_buff[message_size];
    memset(pub_buff, 0xCC, message_size);
    memset(sub_buff, 0xAA, message_size);

    /*
     * Register Service Unit
     */
    const char* service_unit_name = "data-tunnel-agent-test";
    auto unit_type = UnitType{/*sdvPackageName*/ kFqin.sdvPackageName,
                              /*serviceBundleName*/ kFqin.serviceBundleName,
                              /*typeName*/ "Default"};

    auto access_control = AccessControl{};
    auto app_metadata =
            ApplicationMetadata{/*typedMetadata*/ ApplicationMetadata::TypedMetadata{
                                        PublisherUnitMetadata{/*version*/ 1, message_size,
                                                              message_count}},
                                /*valueHolder*/ {0, 1, 2, 3, 4}};

    RegistrationToken registration_token;
    auto call_status = sr_agent->registerServiceUnit(service_unit_name, unit_type, access_control,
                                                     app_metadata, &registration_token);
    ASSERT_TRUE(call_status.isOk()) << "IServiceRegistrationAgent::registerServiceUnit() failed! "
                                    << call_status.getDescription();

    /*
     * Create an FMQ instance for the publisher
     */
    auto pub_mq = std::make_unique<AidlMQ>(message_size * message_count);
    ASSERT_TRUE(pub_mq->isValid()) << "Unable to create FMQ for publisher!";

    // Get the descriptor and seal future mappings against writing even before
    // sending it to DT Agent.
    auto pub_mq_desc = pub_mq->dupeDesc();
    CHECK(ashmem_set_prot_region(pub_mq_desc.handle.fds[0].get(), PROT_READ) == 0)
            << "Error from ashmem_set_prot_region: " << errno;

    /*
     * Create a publication (associated with the newly registered Service Unit)
     */
    PublicationDescriptor publication_descriptor_publ;
    call_status = state.dt_agent->RegisterPublication(registration_token, pub_mq_desc,
                                                      &publication_descriptor_publ);
    ASSERT_TRUE(call_status.isOk())
            << "IAgentService::RegisterPublication() failed! " << call_status.getDescription();

    /*
     * Validate if Publisher's publication descriptor is configured properly
     */
    ASSERT_EQ(static_cast<int>(message_size), publication_descriptor_publ.message_size)
            << "Message size value returned by IAgentService::RegisterPublication() is incorrect!";
    ASSERT_EQ(static_cast<int>(message_count), publication_descriptor_publ.message_count)
            << "Message count value returned by IAgentService::RegisterPublication() is incorrect!";

    /*
     * Use Service Discovery to lookup for the test service using it's fqin and service name
     */
    std::optional<ServiceUnitDefinition> service_unit_definition;
    call_status = sd_agent->getServiceUnit(state.service_identity.name, service_unit_name,
                                           &service_unit_definition);
    ASSERT_TRUE(call_status.isOk())
            << "IServiceDiscovery::getServiceUnit() failed! " << call_status.getDescription();

    ASSERT_TRUE(service_unit_definition.has_value())
            << "IServiceDiscovery::getServiceUnit() returned nothing!";

    /*
     * Subscribe to the newly created publication
     */
    auto readiness_listener = ndk::SharedRefBase::make<SubscriptionReadinessListener>();
    auto unit_identifier = UnitIdentifier{/*identity*/ service_unit_definition->identity,
                                          /*unit_name*/ service_unit_name};

    aidl::google::sdv::data_tunnel::SubscriptionParams sub_params{
            .unit_identifier = unit_identifier,
            .readiness_listener = readiness_listener,
    };
    aidl::google::sdv::data_tunnel::SubscriptionResult sub_result;
    call_status = state.dt_agent->SubscribeToPublicationExtended(sub_params, &sub_result);
    ASSERT_TRUE(call_status.isOk()) << "IAgentService::SubscribeToPublicationExtended() failed! "
                                    << call_status.getDescription();

    auto ready_future = readiness_listener->result_promise.get_future();
    ASSERT_EQ(ready_future.wait_for(std::chrono::seconds(1)), std::future_status::ready);
    ASSERT_EQ(ready_future.get(), static_cast<int32_t>(::sdv::SdvStatusCode::kOk));

    /*
     * Validate if Subscriber's publication descriptor is configured properly
     */
    ASSERT_EQ(static_cast<int>(message_size), sub_result.publication_descriptor.message_size)
            << "Message size value returned by IAgentService::SubscribeToPublicationExtended() is "
               "incorrect!";
    ASSERT_EQ(static_cast<int>(message_count), sub_result.publication_descriptor.message_count)
            << "Message count value returned by IAgentService::SubscribeToPublicationExtended() is "
               "incorrect!";

    /*
     * Create an FMQ instance for the subscriber
     */
    auto sub_mq = std::make_unique<AidlMQ>(sub_result.publication_descriptor.mq_desc, false);
    ASSERT_TRUE(sub_mq->isValid()) << "Unable to create FMQ for from a publisher's descriptor !";

    /*
     * Write to the FMQ buffer
     */
    ASSERT_TRUE(pub_mq->write(pub_buff, message_size))
            << "Unable to write into publisher's FMQ buffer!";

    /*
     * Read from the FMQ buffer
     */
    ASSERT_EQ(sub_mq->availableToRead(), message_size)
            << "availableToRead() returns unexpected value!";
    ASSERT_TRUE(sub_mq->read(sub_buff, message_size))
            << "Unable to read from subscriber's FMQ buffer!";
    // Validate the result
    ASSERT_EQ(memcmp(pub_buff, sub_buff, message_size), 0)
            << "The received messages isn't the same as the published one!";

    /*
     * Subscribe using "old" SubscribeToPublication
     */
    auto publication_descriptor_subs = PublicationDescriptor();
    call_status =
            state.dt_agent->SubscribeToPublication(unit_identifier, &publication_descriptor_subs);
    ASSERT_TRUE(call_status.isOk())
            << "IAgentService::SubscribeToPublication() failed! " << call_status.getDescription();

    /*
     * Validate if Subscriber's publication descriptor is configured properly
     */
    ASSERT_EQ(static_cast<int>(message_size), publication_descriptor_subs.message_size)
            << "Message size value returned by IAgentService::SubscribeToPublication() is "
               "incorrect!";
    ASSERT_EQ(static_cast<int>(message_count), publication_descriptor_subs.message_count)
            << "Message count value returned by IAgentService::SubscribeToPublication() is "
               "incorrect!";

    /*
     * Create an FMQ instance for the subscriber
     */
    sub_mq = std::make_unique<AidlMQ>(publication_descriptor_subs.mq_desc, false);
    ASSERT_TRUE(sub_mq->isValid()) << "Unable to create FMQ for from a publisher's descriptor !";

    /*
     * Read from the FMQ buffer -- same data already published
     */
    ASSERT_EQ(sub_mq->availableToRead(), message_size)
            << "availableToRead() returns unexpected value!";
    ASSERT_TRUE(sub_mq->read(sub_buff, message_size))
            << "Unable to read from subscriber's FMQ buffer!";
    // Validate the result
    ASSERT_EQ(memcmp(pub_buff, sub_buff, message_size), 0)
            << "The received messages isn't the same as the published one!";
}

TEST_F(DataTunnel_IAgentService_AIDL_Test, RegisterPublicationWithEmptyMQDescriptor) {
    auto sr_agent = GetService<ServiceRegistrationAgent>();
    ASSERT_NE(sr_agent, nullptr);

    /*
     * Create identity and connect to DT agent
     */
    auto& state = GetDtAgentTestState();

    /*
     * Register Service Unit
     */
    const char* service_unit_name = "dt-agent-invalid-mq-desc-1";
    auto unit_type = UnitType{/*sdvPackageName*/ kFqin.sdvPackageName,
                              /*serviceBundleName*/ kFqin.serviceBundleName,
                              /*typeName*/ "Default"};

    constexpr size_t message_size = 128;
    constexpr size_t message_count = 32;
    auto access_control = AccessControl{};
    auto app_metadata =
            ApplicationMetadata{/*typedMetadata*/ ApplicationMetadata::TypedMetadata{
                                        PublisherUnitMetadata{/*version*/ 1, message_size,
                                                              message_count}},
                                /*valueHolder*/ {0, 1, 2, 3, 4}};

    RegistrationToken registration_token;
    auto call_status = sr_agent->registerServiceUnit(service_unit_name, unit_type, access_control,
                                                     app_metadata, &registration_token);
    ASSERT_TRUE(call_status.isOk()) << "IServiceRegistrationAgent::registerServiceUnit() failed! "
                                    << call_status.getDescription();

    // Call RegisterPublication with an empty descriptor
    PublicationDescriptor publication_descriptor_publ;
    call_status = state.dt_agent->RegisterPublication(registration_token, AidlMQDescriptor(),
                                                      &publication_descriptor_publ);
    ASSERT_FALSE(call_status.isOk())
            << "IAgentService::RegisterPublication() should not have succeeded! "
            << call_status.getDescription();
    ASSERT_EQ(call_status.getExceptionCode(), EX_ILLEGAL_ARGUMENT);
}

TEST_F(DataTunnel_IAgentService_AIDL_Test, RegisterPublicationWithInvalidMQDescriptor) {
    auto sr_agent = GetService<ServiceRegistrationAgent>();
    ASSERT_NE(sr_agent, nullptr);

    /*
     * Create identity and connect to DT agent
     */
    auto& state = GetDtAgentTestState();

    /*
     * Register Service Unit
     */
    const char* service_unit_name = "dt-agent-invalid-mq-desc-2";
    auto unit_type = UnitType{/*sdvPackageName*/ kFqin.sdvPackageName,
                              /*serviceBundleName*/ kFqin.serviceBundleName,
                              /*typeName*/ "Default"};

    constexpr size_t message_size = 128;
    constexpr size_t message_count = 32;
    auto access_control = AccessControl{};
    auto app_metadata =
            ApplicationMetadata{/*typedMetadata*/ ApplicationMetadata::TypedMetadata{
                                        PublisherUnitMetadata{/*version*/ 1, message_size,
                                                              message_count}},
                                /*valueHolder*/ {0, 1, 2, 3, 4}};

    RegistrationToken registration_token;
    auto call_status = sr_agent->registerServiceUnit(service_unit_name, unit_type, access_control,
                                                     app_metadata, &registration_token);
    ASSERT_TRUE(call_status.isOk()) << "IServiceRegistrationAgent::registerServiceUnit() failed! "
                                    << call_status.getDescription();

    // Call RegisterPublication with an empty descriptor
    PublicationDescriptor publication_descriptor_publ;
    auto mq_desc = AidlMQDescriptor();
    mq_desc.handle.fds.emplace_back();  // Empty ScopedFileDescriptor
    call_status = state.dt_agent->RegisterPublication(registration_token, AidlMQDescriptor(),
                                                      &publication_descriptor_publ);
    ASSERT_FALSE(call_status.isOk())
            << "IAgentService::RegisterPublication() should not have succeeded! "
            << call_status.getDescription();
    ASSERT_EQ(call_status.getExceptionCode(), EX_ILLEGAL_ARGUMENT);
}

PublicationDescriptor MakePublication(std::string service_unit_name,
                                      std::unique_ptr<AidlMQ>* mq_out = nullptr) {
    constexpr size_t message_size = 128;
    constexpr size_t message_count = 32;
    auto unit_type = UnitType{/*sdvPackageName*/ kFqin.sdvPackageName,
                              /*serviceBundleName*/ kFqin.serviceBundleName,
                              /*typeName*/ "Default"};

    auto access_control = AccessControl{};
    auto app_metadata =
            ApplicationMetadata{/*typedMetadata*/ ApplicationMetadata::TypedMetadata{
                                        PublisherUnitMetadata{/*version*/ 1, message_size,
                                                              message_count}},
                                /*valueHolder*/ {0, 1, 2, 3, 4}};

    auto sr_agent = GetService<ServiceRegistrationAgent>();
    CHECK(sr_agent != nullptr);

    RegistrationToken registration_token;
    auto call_status = sr_agent->registerServiceUnit(service_unit_name, unit_type, access_control,
                                                     app_metadata, &registration_token);
    CHECK(call_status.isOk()) << "IServiceRegistrationAgent::registerServiceUnit() failed!"
                              << call_status.getDescription();
    auto dt_agent = GetDtAgentTestState().dt_agent;

    // Create FMQ instance.
    auto pub_mq = std::make_unique<AidlMQ>(message_size * message_count);
    CHECK(pub_mq->isValid()) << "Unable to create FMQ for publisher!";

    // Register publication, passing in FMQ descriptor.
    PublicationDescriptor publication_descriptor;
    call_status = dt_agent->RegisterPublication(registration_token, pub_mq->dupeDesc(),
                                                &publication_descriptor);
    CHECK(call_status.isOk()) << "IAgentService::RegisterPublication() failed! "
                              << call_status.getDescription();
    if (mq_out) {
        *mq_out = std::move(pub_mq);
    }
    return publication_descriptor;
}

PublicationDescriptor MakeSubscriber(const ServiceIdentity& service_identity,
                                     std::string service_unit_name) {
    auto unit_identifier = UnitIdentifier{/*identity*/ service_identity,
                                          /*unit_name*/ service_unit_name};
    auto dt_agent = GetDtAgentTestState().dt_agent;
    PublicationDescriptor publication_descriptor;
    auto call_status = dt_agent->SubscribeToPublication(unit_identifier, &publication_descriptor);
    CHECK(call_status.isOk()) << "IAgentService::SubscribeToPublication() failed! "
                              << call_status.getDescription();
    return publication_descriptor;
}

TEST_F(DataTunnel_IAgentService_AIDL_Test, NotificationState) {
    using Message = CommChannel::Message;
    using Message::Type::DataAvailable;
    using Message::Type::Exception;

    // How long to wait for messages to propagate through DT Agent and
    // back to the CommChannel after an event that may have generated some.
    static const auto kPropagationWait = std::chrono::seconds(1);

    /*
     * Get identity and DT Agent connection
     */
    auto& state = GetDtAgentTestState();

    auto& comm_channel = *state.comm_channel;

    // Make first publication
    std::unique_ptr<AidlMQ> pub1_mq;
    auto pub1 = MakePublication("pub-one", &pub1_mq);
    core::TopicId pub1_id = static_cast<core::TopicId>(pub1.publication_id);
    auto pub1_data_available = Message::DataAvailableMessage(pub1_id, 1);

    // Go ahead and write a message to the MQ for the first publication.
    int8_t message_buffer[128];
    pub1_mq->write(message_buffer, sizeof(message_buffer));

    // Make second publication
    auto pub2 = MakePublication("pub-two");
    core::TopicId pub2_id = static_cast<core::TopicId>(pub2.publication_id);
    auto pub2_data_available = Message::DataAvailableMessage(pub2_id, 1);

    // Make subscriber to first publication
    auto sub1 = MakeSubscriber(state.service_identity, "pub-one");

    // Make subscriber to second publication
    auto sub2 = MakeSubscriber(state.service_identity, "pub-two");

    // Send initial notifications and verify nothing comes through.
    state.ClearCounters();  // Reset all counters
    comm_channel.SendMessage(pub1_data_available);
    comm_channel.SendMessage(pub2_data_available);
    std::this_thread::sleep_for(kPropagationWait);
    ASSERT_EQ(state.GetCounters().size(), 0ul);  // Should have received no messages.

    // Enable notifications for pub-one
    comm_channel.SendMessage(Message::SetNotificationStateMessage(pub1_id, true));
    std::this_thread::sleep_for(kPropagationWait);
    {
        // We get an initial DataAvailable notification because data was already present.
        auto counters = state.GetCounters();
        ASSERT_EQ(counters.size(), 1ul);
        ASSERT_EQ(counters.at(CounterKey(pub1_id, DataAvailable)), 1);
    }

    // Send availability messages for both pubs again
    state.ClearCounters();  // Reset all counters
    comm_channel.SendMessage(pub1_data_available);
    comm_channel.SendMessage(pub2_data_available);
    std::this_thread::sleep_for(kPropagationWait);
    {
        // Only first pub gets the message.
        auto counters = state.GetCounters();
        ASSERT_EQ(counters.size(), 1ul);
        ASSERT_EQ(counters.at(CounterKey(pub1_id, DataAvailable)), 1);
    }

    // Enable notifications for pub-one again, get another Data Available
    state.ClearCounters();  // Reset all counters
    comm_channel.SendMessage(Message::SetNotificationStateMessage(pub1_id, true));
    std::this_thread::sleep_for(kPropagationWait);
    {
        // We get an initial DataAvailable notification because data was already present.
        auto counters = state.GetCounters();
        ASSERT_EQ(counters.size(), 1ul);
        ASSERT_EQ(counters.at(CounterKey(pub1_id, DataAvailable)), 1);
    }

    // Send availability messages for both pubs, only notified for pub1.
    state.ClearCounters();  // Reset all counters
    comm_channel.SendMessage(pub1_data_available);
    comm_channel.SendMessage(pub2_data_available);
    std::this_thread::sleep_for(kPropagationWait);
    {
        auto counters = state.GetCounters();
        ASSERT_EQ(counters.size(), 1ul);
        ASSERT_EQ(counters.at(CounterKey(pub1_id, DataAvailable)), 1);
    }

    // Enable notifications for pub-two, but no DataAvailable since it's empty.
    state.ClearCounters();  // Reset all counters
    comm_channel.SendMessage(Message::SetNotificationStateMessage(pub2_id, true));
    {
        auto counters = state.GetCounters();
        ASSERT_EQ(counters.size(), 0ul);
    }

    // Send availability message for pub2 only, notified only for pub2
    state.ClearCounters();  // Reset all counters
    comm_channel.SendMessage(pub2_data_available);
    std::this_thread::sleep_for(kPropagationWait);
    {
        // Still get exactly one message for pub2
        auto counters = state.GetCounters();
        ASSERT_EQ(counters.size(), 1ul);
        ASSERT_EQ(counters.at(CounterKey(pub2_id, DataAvailable)), 1);
    }

    // Disable notifications for pub-two
    comm_channel.SendMessage(Message::SetNotificationStateMessage(pub1_id, false));

    // Send availability messages for both pubs, only notified for pub2.
    state.ClearCounters();  // Reset all counters
    comm_channel.SendMessage(pub1_data_available);
    comm_channel.SendMessage(pub2_data_available);
    std::this_thread::sleep_for(kPropagationWait);
    {
        auto counters = state.GetCounters();
        ASSERT_EQ(counters.size(), 1ul);
        ASSERT_EQ(counters.at(CounterKey(pub2_id, DataAvailable)), 1);
    }

    // Disable notifications for pub-one again (another idempotency check)
    comm_channel.SendMessage(Message::SetNotificationStateMessage(pub1_id, false));

    // Send availability messages for both pubs, only notified for pub2.
    state.ClearCounters();  // Reset all counters
    comm_channel.SendMessage(pub1_data_available);
    comm_channel.SendMessage(pub2_data_available);
    std::this_thread::sleep_for(kPropagationWait);
    {
        auto counters = state.GetCounters();
        ASSERT_EQ(counters.size(), 1ul);
        ASSERT_EQ(counters.at(CounterKey(pub2_id, DataAvailable)), 1);
    }

    // Disable notifications for pub-two
    comm_channel.SendMessage(Message::SetNotificationStateMessage(pub2_id, false));

    // Check nothing goes through, now.
    state.ClearCounters();  // Reset all counters
    comm_channel.SendMessage(pub1_data_available);
    comm_channel.SendMessage(pub2_data_available);
    std::this_thread::sleep_for(kPropagationWait);
    ASSERT_EQ(state.GetCounters().size(), 0ul);
}

TEST_F(DataTunnel_IAgentService_AIDL_Test, DumpsysLongArgument_DoesNotLeakStack) {
    auto& state = GetDtAgentTestState();
    ndk::SpAIBinder binder_holder = state.dt_agent->asBinder();
    AIBinder* binder = binder_holder.get();
    ASSERT_NE(binder, nullptr);

    // Create a pipe to capture dumpsys output
    int fds[2];
    ASSERT_EQ(pipe(fds), 0) << "Failed to create pipe: " << strerror(errno);

    // Create a very long invalid argument (e.g., 1000 'X' characters)
    std::string long_arg(1000, 'X');
    const char* args[] = {long_arg.c_str()};
    ASSERT_EQ(strlen(args[0]), 1000UL);

    // Invoke dump (it should return STATUS_UNKNOWN_ERROR because the argument is invalid)
    binder_status_t status = AIBinder_dump(binder, fds[1], args, 1);
    ASSERT_EQ(status, STATUS_UNKNOWN_ERROR);

    // Close the write end of the pipe in this process so read doesn't block forever
    close(fds[1]);

    // Read the output from the pipe
    std::string output;
    char read_buf[256];
    ssize_t bytes_read;
    while ((bytes_read = read(fds[0], read_buf, sizeof(read_buf))) > 0) {
        output.append(read_buf, bytes_read);
    }
    close(fds[0]);

    // Verify the output matches exactly the expected format, without stack garbage
    std::string expected_prefix = "Invalid argument [";
    std::string expected_suffix = "]!\n";
    std::string expected_output = expected_prefix + long_arg + expected_suffix;

    ASSERT_EQ(output.size(), expected_output.size());
    ASSERT_EQ(output, expected_output) << "Output contains unexpected data (potential stack leak)!";
}

TEST_F(DataTunnel_IAgentService_AIDL_Test,
       RegisterPublicationWithForgedSidInToken_RegistersUnderRealSid) {
    auto& state = GetDtAgentTestState();
    const int64_t real_sid = state.service_identity.sid;
    const int64_t forged_sid = real_sid + 1;

    // 1. Start publisher creation by registering unit with ServiceRegistrationAgent
    constexpr size_t message_size = 128;
    constexpr size_t message_count = 32;
    const char* service_unit_name = "data-tunnel-agent-forged-sid-test";
    auto unit_type = UnitType{/*sdvPackageName*/ kFqin.sdvPackageName,
                              /*serviceBundleName*/ kFqin.serviceBundleName,
                              /*typeName*/ "Default"};

    auto access_control = AccessControl{};
    auto app_metadata =
            ApplicationMetadata{/*typedMetadata*/ ApplicationMetadata::TypedMetadata{
                                        PublisherUnitMetadata{/*version*/ 1, message_size,
                                                              message_count}},
                                /*valueHolder*/ {0, 1, 2, 3, 4}};

    auto sr_agent = GetService<ServiceRegistrationAgent>();
    ASSERT_NE(sr_agent, nullptr);

    RegistrationToken token;
    auto call_status = sr_agent->registerServiceUnit(service_unit_name, unit_type, access_control,
                                                     app_metadata, &token);
    ASSERT_TRUE(call_status.isOk())
            << "registerServiceUnit failed: " << call_status.getDescription();

    // 2. Forge the SID in the token's identity field
    token.identity.sid = forged_sid;

    // Create an FMQ instance for the publisher
    auto pub_mq = std::make_unique<AidlMQ>(message_size * message_count);
    ASSERT_TRUE(pub_mq->isValid()) << "Unable to create FMQ for publisher!";

    auto pub_mq_desc = pub_mq->dupeDesc();
    CHECK(ashmem_set_prot_region(pub_mq_desc.handle.fds[0].get(), PROT_READ) == 0)
            << "Error from ashmem_set_prot_region: " << errno;

    // 3. Call RegisterPublication. This should succeed because the binder token is valid
    // and matches our caller SID, but it should register under real_sid, ignoring forged_sid.
    PublicationDescriptor publication_descriptor_publ;
    call_status =
            state.dt_agent->RegisterPublication(token, pub_mq_desc, &publication_descriptor_publ);
    ASSERT_TRUE(call_status.isOk())
            << "RegisterPublication failed: " << call_status.getDescription();

    // 4. Try to subscribe to the publication using the forged SID. This should fail
    // because no publication was registered under the forged SID.
    ServiceIdentity forged_identity = state.service_identity;
    forged_identity.sid = forged_sid;

    auto forged_unit_identifier = UnitIdentifier{/*identity*/ forged_identity,
                                                 /*unit_name*/ service_unit_name};

    PublicationDescriptor sub_desc_forged;
    auto sub_status_forged =
            state.dt_agent->SubscribeToPublication(forged_unit_identifier, &sub_desc_forged);
    ASSERT_FALSE(sub_status_forged.isOk()) << "Subscribed to forged SID but it should have failed!";

    // 5. Verify we can subscribe to the publication using the real SID. This should succeed
    // because the publication was correctly registered under real_sid.
    auto real_unit_identifier = UnitIdentifier{/*identity*/ state.service_identity,
                                               /*unit_name*/ service_unit_name};

    PublicationDescriptor sub_desc_real;
    auto sub_status_real =
            state.dt_agent->SubscribeToPublication(real_unit_identifier, &sub_desc_real);
    ASSERT_TRUE(sub_status_real.isOk())
            << "Failed to subscribe using real SID: " << sub_status_real.getDescription();
}

// Helper function to register identity and unit for child processes
static bool RegisterChildIdentityAndUnit(const ServiceFqin& fqin, const char* unit_name,
                                         ServiceIdentity* out_identity,
                                         RegistrationToken* out_token) {
    auto id_agent = GetService<IdentityAgent>();
    if (!id_agent) {
        ALOGE("Child: IdentityAgent not found!");
        return false;
    }
    auto sr_agent = GetService<ServiceRegistrationAgent>();
    if (!sr_agent) {
        ALOGE("Child: ServiceRegistrationAgent not found!");
        return false;
    }

    ndk::SpAIBinder link_to_death(SampleBinderData::GetProcessAIBinder());
    auto status = id_agent->createIdentity(kPublicKey, fqin, link_to_death, out_identity);
    if (!status.isOk()) {
        ALOGE("Child: createIdentity failed! %s", status.getDescription().c_str());
        return false;
    }

    auto unit_type = UnitType{/*sdvPackageName*/ fqin.sdvPackageName,
                              /*serviceBundleName*/ fqin.serviceBundleName,
                              /*typeName*/ "Default"};
    auto access_control = AccessControl{};
    constexpr size_t message_size = 128;
    constexpr size_t message_count = 32;
    auto app_metadata =
            ApplicationMetadata{/*typedMetadata*/ ApplicationMetadata::TypedMetadata{
                                        PublisherUnitMetadata{/*version*/ 1, message_size,
                                                              message_count}},
                                /*valueHolder*/ {0, 1, 2, 3, 4}};

    status = sr_agent->registerServiceUnit(unit_name, unit_type, access_control, app_metadata,
                                           out_token);
    if (!status.isOk()) {
        ALOGE("Child: registerServiceUnit failed! %s", status.getDescription().c_str());
        return false;
    }
    return true;
}

static int RunStolenTokenChildProcess(const char* service_name) {
    // Start thread pool in child
    ABinderProcess_startThreadPool();

    AIBinder* parent_binder = AServiceManager_waitForService(service_name);
    if (!parent_binder) {
        ALOGE("Child: Failed to get parent binder for service %s!", service_name);
        return 1;
    }
    if (!AIBinder_associateClass(parent_binder, TokenReceiverBinder::kClass)) {
        ALOGE("Child: Failed to associate class with parent binder!");
        return 1;
    }

    ServiceFqin child_fqin = kFqin;
    child_fqin.sdvPackageName = "com.android.sdv.data_tunnel.agent_test_child";

    ServiceIdentity child_identity;
    RegistrationToken registration_token;
    if (!RegisterChildIdentityAndUnit(child_fqin, "data-tunnel-agent-spoof-test-child",
                                      &child_identity, &registration_token)) {
        return 2;
    }

    // Pass the token back to the parent
    AParcel* in = nullptr;
    if (AIBinder_prepareTransaction(parent_binder, &in) != STATUS_OK) {
        ALOGE("Child: AIBinder_prepareTransaction failed!");
        return 3;
    }
    if (registration_token.writeToParcel(in) != STATUS_OK) {
        ALOGE("Child: writeToParcel failed!");
        return 4;
    }
    AParcel* out = nullptr;
    if (AIBinder_transact(parent_binder, 1, &in, &out, 0) != STATUS_OK) {
        ALOGE("Child: AIBinder_transact failed!");
        return 5;
    }
    AParcel_delete(out);

    return 0;
}

int RunMismatchedSidFqinChildProcess(int write_fd) {
    // Initialize Binder thread pool
    ABinderProcess_startThreadPool();

    // Create a different identity for the victim (child)
    ServiceFqin victim_fqin = ServiceFqin{
            .sdvVmName = "",
            .sdvPackageName = "com.android.sdv.data_tunnel.agent_test",
            .serviceBundleName = "DataTunnelAgentTest",
            .serviceInstanceName = "victim",
    };

    ServiceIdentity victim_identity;
    RegistrationToken victim_registration_token;
    if (!RegisterChildIdentityAndUnit(victim_fqin, "victim-unit-test", &victim_identity,
                                      &victim_registration_token)) {
        return 2;
    }

    // Fetch the system DT Agent
    auto dt_agent = GetService<DataTunnelAgent>();
    if (!dt_agent) {
        ALOGE("Child: Failed to get system DT agent service!");
        return 3;
    }

    // Connect victim to the DT Agent
    ::aidl::google::sdv::data_tunnel::ClientDescriptor client_descriptor;
    auto call_status = dt_agent->Connect(victim_identity.sid, &client_descriptor);
    if (!call_status.isOk()) {
        ALOGE("Child: Connect failed! %s", call_status.getDescription().c_str());
        return 4;
    }

    // Create FMQ for publisher
    constexpr size_t message_size = 128;
    constexpr size_t message_count = 32;
    auto pub_mq = std::make_unique<AidlMQ>(message_size * message_count);
    auto pub_mq_desc = pub_mq->dupeDesc();
    if (ashmem_set_prot_region(pub_mq_desc.handle.fds[0].get(), PROT_READ) != 0) {
        ALOGE("Child: ashmem_set_prot_region failed!");
        return 7;
    }

    // Register the publication under the victim identity
    PublicationDescriptor victim_publication_desc;
    call_status = dt_agent->RegisterPublication(victim_registration_token, pub_mq_desc,
                                                &victim_publication_desc);
    if (!call_status.isOk()) {
        ALOGE("Child: RegisterPublication failed! %s", call_status.getDescription().c_str());
        return 8;
    }

    // Write the victim SID to the pipe
    int64_t victim_sid = victim_identity.sid;
    if (write(write_fd, &victim_sid, sizeof(victim_sid)) != sizeof(victim_sid)) {
        ALOGE("Child: Failed to write SID to pipe!");
        return 9;
    }
    close(write_fd);

    // Keep the child process alive to maintain the identity and publication;
    // The parent will kill it when no longer needed.
    while (true) {
        sleep(1);
    }
    return 0;
}
TEST_F(DataTunnel_IAgentService_AIDL_Test, RegisterPublicationWithStolenToken_Fails) {
    // Start thread pool so we can receive binder transactions
    ABinderProcess_startThreadPool();

    auto sd_agent = GetService<ServiceDiscoveryAgent>();
    ASSERT_NE(sd_agent, nullptr);

    auto& state = GetDtAgentTestState();
    const int64_t real_sid = state.service_identity.sid;

    // Create the receiver binder and register it
    auto receiver = std::make_unique<TokenReceiverBinder>();
    const char* service_name = "sdv_dt_agent_test_receiver";
    auto status = AServiceManager_addService(receiver->GetBinder(), service_name);
    ASSERT_EQ(status, STATUS_OK) << "Failed to register TokenReceiverBinder service!";

    pid_t pid = fork();
    ASSERT_NE(pid, -1);

    if (pid == 0) {
        // Child process: execute ourselves with the special flag
        // Exec is required here because libbinder is not fork()-safe; the exec means we do a
        // necessary complete re-initialization of binder in the child.
        if (g_executable_path == nullptr) {
            fprintf(stderr, "Child: g_executable_path is null!\n");
            exit(1);
        }
        execl(g_executable_path, g_executable_path, "--run-stolen-token", service_name, nullptr);
        // If execl returns, it failed!
        ALOGE("Child: execl failed: %s", strerror(errno));
        exit(1);
    }

    // Parent process
    RegistrationToken child_token;
    bool got_token = TokenReceiverBinder::WaitForToken(&child_token, std::chrono::seconds(5));

    // Wait for child to exit and harvest it
    int child_status = 0;
    waitpid(pid, &child_status, 0);
    ASSERT_TRUE(WIFEXITED(child_status) && WEXITSTATUS(child_status) == 0)
            << "Child process failed with exit status: " << WEXITSTATUS(child_status);

    ASSERT_TRUE(got_token) << "Failed to receive token from child process!";

    // Verify token contains child SID (which should be different than real_sid)
    const int64_t child_sid = child_token.identity.sid;
    ASSERT_NE(child_sid, real_sid) << "Child SID is equal to parent's SID!";

    /*
     * Create an FMQ instance for the publisher
     */
    constexpr size_t message_size = 128;
    constexpr size_t message_count = 32;
    auto pub_mq = std::make_unique<AidlMQ>(message_size * message_count);
    ASSERT_TRUE(pub_mq->isValid()) << "Unable to create FMQ for publisher!";

    auto pub_mq_desc = pub_mq->dupeDesc();
    CHECK(ashmem_set_prot_region(pub_mq_desc.handle.fds[0].get(), PROT_READ) == 0)
            << "Error from ashmem_set_prot_region: " << errno;

    /*
     * Try to call RegisterPublication using child's token (which has child_sid != real_sid).
     * This should fail with EX_SERVICE_SPECIFIC / ERROR_ACCESS_DENIED because of the SID mismatch.
     */
    PublicationDescriptor publication_descriptor_publ;
    auto call_status = state.dt_agent->RegisterPublication(child_token, pub_mq_desc,
                                                           &publication_descriptor_publ);
    ASSERT_FALSE(call_status.isOk()) << "RegisterPublication should have failed but succeeded!";
    ASSERT_EQ(call_status.getServiceSpecificError(),
              static_cast<int32_t>(
                      ::aidl::google::sdv::data_tunnel::IAgentService::ERROR_ACCESS_DENIED))
            << "Expected ERROR_ACCESS_DENIED, got: " << call_status.getDescription();
}

TEST_F(DataTunnel_IAgentService_AIDL_Test, SubscribeToPublication_MismatchedSidAndFqin_Fail) {
    auto& state = GetDtAgentTestState();

    // Create a pipe for child-to-parent communication
    int pipefd[2];
    ASSERT_NE(pipe(pipefd), -1) << "Failed to create pipe!";

    pid_t pid = fork();
    ASSERT_NE(pid, -1) << "Failed to fork child process!";

    if (pid == 0) {
        // --- Child Process (before exec) ---
        close(pipefd[0]);  // Close read end

        // Exec ourselves with the --child_victim flag and the write fd.
        // This clears the parent's binder context and allows the child to establish a fresh binder
        // context.
        std::string fd_str = std::to_string(pipefd[1]);
        if (g_executable_path == nullptr) {
            fprintf(stderr, "Child: g_executable_path is null!\n");
            exit(1);
        }
        execl(g_executable_path, g_executable_path, "--mismatched_sid_fqin_child", fd_str.c_str(),
              nullptr);

        // If execl returns, it failed!
        ALOGE("Child: execl failed! %s", strerror(errno));
        _exit(99);
    } else {
        // --- Parent Process (Attacker) ---
        close(pipefd[1]);  // Close write end

        // Read the victim's SID from the pipe
        int64_t victim_sid = 0;
        int read_bytes = read(pipefd[0], &victim_sid, sizeof(victim_sid));
        close(pipefd[0]);

        if (read_bytes != static_cast<int>(sizeof(victim_sid))) {
            int status = 0;
            pid_t result = waitpid(pid, &status, WNOHANG);
            if (result == pid) {
                if (WIFEXITED(status)) {
                    FAIL() << "Parent: Failed to read victim's SID from pipe! Child exited with "
                              "code: "
                           << WEXITSTATUS(status);
                } else if (WIFSIGNALED(status)) {
                    FAIL() << "Parent: Failed to read victim's SID from pipe! Child was terminated "
                              "by signal: "
                           << WTERMSIG(status);
                } else {
                    FAIL() << "Parent: Failed to read victim's SID from pipe! Child exited "
                              "abnormally.";
                }
            } else {
                FAIL() << "Parent: Failed to read victim's SID from pipe! Child is still running.";
            }
        }
        ASSERT_NE(victim_sid, 0) << "Parent: Received invalid victim's SID!";

        // Fetch the system DT Agent
        auto dt_agent = GetService<DataTunnelAgent>();
        ASSERT_NE(dt_agent, nullptr) << "Parent: Failed to get system DT agent!";

        // Connect the parent to the system DT Agent
        ::aidl::google::sdv::data_tunnel::ClientDescriptor parent_client_desc;
        auto connect_status = dt_agent->Connect(state.service_identity.sid, &parent_client_desc);
        ASSERT_TRUE(connect_status.isOk()) << "Parent: Failed to connect to system DT Agent! "
                                           << connect_status.getDescription();

        // Attempt the exploit: Subscribe to the victim's publication on the system DT Agent
        // We use our own authorized FQIN as the target's FQIN (the decoy FQIN) in the request,
        // but we pass the victim's SID.
        auto unit_identifier = UnitIdentifier{
                .service_identity =
                        ServiceIdentity{
                                .sid = victim_sid,  // Victim's SID
                                .publicKey = kPublicKey,
                                .name = state.service_identity
                                                .name,  // Decoy FQIN (our own authorized FQIN)
                        },
                .unit_name = "victim-unit-test",
        };

        // Read the original AuthZ enforcement setting to make this test side-effect-free
        char orig_authz[PROP_VALUE_MAX] = {0};
        int len = __system_property_get("sdv.authz.enable", orig_authz);
        std::string orig_authz_str = (len > 0) ? orig_authz : "disabled";

        auto restore_authz_guard = android::base::make_scope_guard([orig_authz_str]() {
            if (__system_property_set("sdv.authz.enable", orig_authz_str.c_str()) != 0) {
                ALOGE("Parent: Failed to restore sdv.authz.enable to %s", orig_authz_str.c_str());
            }
        });

        // Temporarily enable strict AuthZ enforcement for the exploit attempt if not already strict
        if (orig_authz_str != "strict") {
            ASSERT_EQ(__system_property_set("sdv.authz.enable", "strict"), 0)
                    << "Parent: Failed to set sdv.authz.enable to strict!";
        }

        auto publication_descriptor_subs = PublicationDescriptor();
        auto subscribe_status =
                dt_agent->SubscribeToPublication(unit_identifier, &publication_descriptor_subs);

        std::vector<uint8_t> last_message;
        auto last_msg_status = dt_agent->GetLastPublicationMessage(unit_identifier, &last_message);

        // --- Clean up the child process first ---
        kill(pid, SIGKILL);
        waitpid(pid, nullptr, 0);

        // --- Evaluate the Exploit Attempt ---
        // Without the fix, the AuthZ check on the decoy FQIN passes, the topic is resolved by the
        // victim's SID, and the subscription and get-last-message calls SUCCEED. With the fix, the
        // target SID is resolved to the victim's FQIN, which we are NOT authorized to access. Thus,
        // the AuthZ check must FAIL and return ERROR_ACCESS_DENIED.

        // Assert that the exploit was successfully BLOCKED for SubscribeToPublication.
        ASSERT_FALSE(subscribe_status.isOk())
                << "Exploit succeeded! The attacker was able to subscribe to the victim's topic.";
        ASSERT_EQ(subscribe_status.getServiceSpecificError(), DataTunnelAgent::ERROR_ACCESS_DENIED)
                << "Expected ERROR_ACCESS_DENIED for SubscribeToPublication, got: "
                << subscribe_status.getDescription();

        // Assert that the exploit was successfully BLOCKED for GetLastPublicationMessage.
        ASSERT_FALSE(last_msg_status.isOk())
                << "Exploit succeeded! The attacker was able to get the victim's last message.";
        ASSERT_EQ(last_msg_status.getServiceSpecificError(), DataTunnelAgent::ERROR_ACCESS_DENIED)
                << "Expected ERROR_ACCESS_DENIED for GetLastPublicationMessage, got: "
                << last_msg_status.getDescription();
    }
}

}  // namespace android::sdv::dt::agent::test

int main(int argc, char** argv) {
    android::sdv::dt::agent::test::g_executable_path = argv[0];
    if (argc > 1 && strcmp(argv[1], "--run-stolen-token") == 0) {
        if (argc < 3) {
            return 1;
        }
        return android::sdv::dt::agent::test::RunStolenTokenChildProcess(argv[2]);
    }
    if (argc > 1 && strcmp(argv[1], "--mismatched_sid_fqin_child") == 0) {
        if (argc < 3) {
            return 1;
        }
        int write_fd = std::atoi(argv[2]);
        return android::sdv::dt::agent::test::RunMismatchedSidFqinChildProcess(write_fd);
    }
    testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}
