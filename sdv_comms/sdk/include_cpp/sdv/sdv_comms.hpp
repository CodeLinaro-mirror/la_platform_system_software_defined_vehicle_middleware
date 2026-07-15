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

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include <sdv/dt_history_reader.hpp>
#include <sdv/dt_instant_reader.hpp>
#include <sdv/dt_publisher.hpp>
#include <sdv/dt_subscriber.hpp>
#include <sdv/identity.hpp>
#include <sdv/sd_common.hpp>
#include <sdv/sd_listener.hpp>
#include <sdv/status.hpp>

namespace sdv_comms {

class SdvComms {
public:
    virtual ~SdvComms() = default;

    /**
     * Returns the Identity of the Service Bundle for which this SdvComms instance was created.
     *
     * Return value:
     *    ServiceIdentity of the Service Bundle.
     */
    virtual sdv::SdvResult<id::ServiceIdentity> GetSelfIdentity() const = 0;

    template <typename T>
    using CreateResult = sdv::SdvResult<std::unique_ptr<T>>;

    /**
     * Create a listener for Service Units matching the given Unit Type.
     *
     * Blocking.
     *
     * Parameters:
     *    [IN] unit_type: UnitType to match Service Units against.
     *    [IN] listener_cb: Callback to receive notifications of matching service unit changes.
     *
     * Return value:
     *    An SdvResult containing either a ServiceUnitChangeListener, or a non-OK SdvStatus
     *    if an error was encountered.
     */
    virtual CreateResult<sd::ServiceUnitChangeListener> CreateServiceUnitChangeListenerByType(
            const sd::UnitType& unit_type,
            sd::ServiceUnitChangeListener::ListenerCallback listener_cb) = 0;

    /**
     * Create a listener for Service Units matching the given Unit Type and Topic Name.
     *
     * Blocking.
     *
     * Parameters:
     *    [IN] unit_type: UnitType to match Service Units against.
     *    [IN] topic_name: Topic name to match Service Units against.
     *    [IN] listener_cb: Callback to receive notifications of matching service unit changes.
     *
     * Return value:
     *    An SdvResult containing either a ServiceUnitChangeListener, or a non-OK SdvStatus
     *    if an error was encountered.
     */
    virtual CreateResult<sd::ServiceUnitChangeListener> CreateServiceUnitChangeListenerByTopic(
            const sd::UnitType& unit_type, const std::string& topic_name,
            sd::ServiceUnitChangeListener::ListenerCallback listener_cb) = 0;

    /**
     * Create a listener for Service Units matching the given Unit Name criteria.
     *
     * Blocking.
     *
     * Parameters:
     *    [IN] unit_name_args: UnitNameDiscoveryArgs to match Service Units against.
     *    [IN] listener_cb: Callback to receive notifications of matching service unit changes.
     *
     * Return value:
     *    An SdvResult containing either a ServiceUnitChangeListener, or a non-OK SdvStatus
     *    if an error was encountered.
     */
    virtual CreateResult<sd::ServiceUnitChangeListener> CreateServiceUnitChangeListenerByName(
            const sd::UnitNameDiscoveryArgs& unit_name_args,
            sd::ServiceUnitChangeListener::ListenerCallback listener_cb) = 0;

    /**
     * Find Service Units matching the given Unit Type.
     *
     * Blocking.
     *
     * Parameters:
     *    [IN] unit_type: UnitType of desired Service Units.
     *
     * Return value:
     *    A vector of ServiceUnitDefinitions for matching Service Units,
     *    or a non-Ok SdvStatus if an error was encountered.
     */
    virtual sd::ServiceUnitListResult ListUnitsByType(const sd::UnitType& unit_type) const = 0;

    /**
     * Find Service Units matching the given UnitNameDiscoveryArgs.
     *
     * Blocking.
     *
     * Parameters:
     *    [IN] unit_name_args: UnitNameDiscoveryArgs to match desired
     *                         Service Units.
     *
     * Return value:
     *    A vector of ServiceUnitDefinitions for matching Service Units,
     *    or a non-Ok SdvStatus if an error was encountered.
     */
    virtual sd::ServiceUnitListResult ListUnitsByName(
            const sd::UnitNameDiscoveryArgs& unit_name_args) const = 0;

    /**
     * Find a specific Service Unit by FQIN and unit name.
     *
     * Blocking.
     *
     * Parameters:
     *    [IN] fqin: FQIN of the Service Bundle hosting the desired Service Unit.
     *    [IN] unit_name: name of desired Service Unit.
     *
     * Return value:
     *    A ServiceUnitDefinition for the matching Service Unit, a kNotFound SdvStatus
     *    if no matching unit was found, or another non-OK SdvStatus if some other
     *    failure occurred.
     */
    virtual sd::ServiceUnitResult GetUnit(const id::ServiceFqin& fqin,
                                          const std::string& unit_name) const = 0;

    /**
     * Registers and creates a new DataTunnel publication with the provided
     * UnitRegistrationArgs.
     *
     * Blocking.
     *
     * Parameters:
     *    [IN] unit_reg_args: Unit registration arguments of the new publication;
     *                        Ownership of this object is passed to the Publisher.
     *
     * Return value:
     *    SdvResult containing either a Publisher or a non-OK SdvStatus.
     */
    virtual CreateResult<dt::Publisher> CreatePublisher(sd::UnitRegistrationArgs unit_reg_args) = 0;

    /**
     * Creates a subscriber that aggregates all publications with the given unit_type
     * and topic name.
     *
     * Remote blocking.
     *
     * Parameters:
     *    [IN] unit_id: UnitIdentifier of the publication to subscribe to
     *    [IN] options: See Subscriber::CreateOptions struct for details.
     *
     * Return value:
     *    SdvResult containing either a Subscriber or a non-OK SdvStatus.
     */
    virtual CreateResult<dt::Subscriber> CreateSubscriber(
            const id::UnitIdentifier& unit_id, dt::Subscriber::CreateOptions options) = 0;

    // CreateSubscriber with default options.
    // See dt::Subscriber::CreateOptions definition for default values.
    CreateResult<dt::Subscriber> CreateSubscriber(const id::UnitIdentifier& unit_id) {
        return CreateSubscriber(unit_id, dt::Subscriber::CreateOptions{});
    }

    /**
     * Subscribes to all publications of specified unit_type and topic name, wires them into a
     * single DataTunnel publication and creates a DataTunnel subscription for it.
     * The subscription is made dynamically to all current and future publications of the specified
     * UnitType and topic name.
     *
     * Remote blocking.
     *
     * Parameters:
     *    [IN] unit_type: Unit Type to subscribe.
     *    [IN] topic_name: Topic name to subscribe.
     *    [IN] options: See Subscriber::CreateOptions struct for details.
     *
     * Return value:
     *    SdvResult containing either a Subscriber or a non-OK SdvStatus.
     */
    virtual CreateResult<dt::Subscriber> CreateSubscriberForTopic(
            const sd::UnitType& unit_type, const std::string& topic_name,
            dt::Subscriber::CreateOptions options) = 0;

    CreateResult<dt::Subscriber> CreateSubscriberForTopic(const sd::UnitType& unit_type,
                                                          const std::string& topic_name) {
        return CreateSubscriberForTopic(unit_type, topic_name, dt::Subscriber::CreateOptions{});
    }

    /**
     * Remote blocking.
     * Subscribes to a publication specified in unit_id and creates a "history_size"
     * aggregator for the publication.
     *
     * Parameters:
     *    [IN] unit_id: Unit Identifier of the publication to subscribe
     *    [IN] history_size: Depth of the history aggregator in messages
     *
     * Return value:
     *    SdvResult containing a unique_ptr to the HistoryReader.
     */
    virtual CreateResult<dt::HistoryReader> CreateHistoryReader(const id::UnitIdentifier& unit_id,
                                                                uint32_t history_size) = 0;

    /**
     * Remote blocking.
     * Subscribes to all publications of specified unit_type and topic, wires them into a
     * single DataTunnel publication and creates a "history_size"-size history aggregator
     * for it.
     *
     * Parameters:
     *    [IN] unit_type: Unit Type of the publication
     *    [IN] topic_name: Topic name of the publication
     *    [IN] history_size: Depth of the history aggregator in messages
     *
     * Return value:
     *    SdvResult containing a unique_ptr to the HistoryReader.
     */
    virtual CreateResult<dt::HistoryReader> CreateHistoryReaderForTopic(
            const sd::UnitType& unit_type, const std::string& topic_name,
            uint32_t history_size) = 0;

    /**
     * Non-blocking.
     * Creates a new InstantReader for the given UnitType and topic name.
     *
     * Parameters:
     *    [IN] unit_type: Unit Type of the publication.
     *    [IN] topic_name: The topic name of the publication.
     *
     * Return value:
     *    SdvResult containing a unique_ptr to the InstantReader.
     */
    virtual CreateResult<dt::InstantReader> CreateInstantReaderForTopic(
            const sd::UnitType& unit_type, const std::string& topic_name) = 0;
};

/**
 * Get a reference to a singleton SdvComms instance for the current process, initializing
 * and registering this process's identity if necessary.
 *
 * It's okay to call this multiple times per process, but note:
 *  - Calling a second time with a different FQIN than the first will result in error.
 *  - If the function returns an error on the first call, it will continue to error on
 *    all subsequent calls.
 *
 * Parameters:
 *    [IN] fqin: FQIN to associate with this SdvComms instance when registering.
 *
 * Return value:
 *    An SdvResult containing either a reference to the singleton SdvComms instance, or a
 *    non-OK SdvStatus if an error was encountered.
 */
sdv::SdvResult<std::reference_wrapper<SdvComms>> GetSdvComms(const id::ServiceFqin& fqin);

}  // namespace sdv_comms
