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

#include "identity.hpp"

#include <sdv/unit_discovery.h>
#include <sdv/unit_type.h>

#include <string_view>
#include <variant>
#include <vector>

#include <sdv/status.hpp>

struct ASDV_PublisherUnitMetadata;
struct ASDV_ServerUnitMetadata;
struct ASDV_InferredMetadata;
struct ASDV_ServiceUnitDefinition;

// Service Discovery data classes shared across one-time lookups, listeners,
// and service registration.

namespace sdv_comms {

// Forward declarations for friends.
namespace dt {
class HistoryReaderImpl;
class PublisherImpl;
class SubscriberImpl;
}  // namespace dt

namespace sd {

// Forward declarations for friends.
class UnitRegistrationArgs;

// Forward declaration for ServiceUnit*Result aliases.
struct ServiceUnitDefinition;

// Result types for one-time lookup functions in SdvComms.
using ServiceUnitListResult = sdv::SdvResult<std::vector<ServiceUnitDefinition>>;
using ServiceUnitResult = sdv::SdvResult<ServiceUnitDefinition>;

/*  Defines a Unit Type.
 *
 *  This name comprises the following components:
 *   1) SDV Package Name: The Package Name of the Service Bundle owning the UnitType.
 *   2) Service Bundle Name: The name of the Service Bundle that owns the Unit Type.
 *   3) Unit Type Name: The Unit Type Name as declared in the Service Bundle definition.
 */
class UnitType {
public:
    UnitType() = delete;

    // Copyable.
    UnitType(const UnitType&) = default;

    /**
     * Create a UnitType from its wrapped ABI struct.
     * Validates the struct before construction.
     */
    static sdv::SdvResult<UnitType> FromAbiStruct(const ASDV_UnitType& abi_unit_type);

    /**
     * Create a UnitType from its human-readable string representation.
     *
     * Parameters:
     *    [IN] unit_type_str: String representation of UnitType to be parsed.
     *
     * Return value:
     *    SdvResult that contains SdvStatus of the method call and, if
     *    method succeeded, a valid UnitType.
     */
    static sdv::SdvResult<UnitType> FromString(const std::string& unit_type_str);

    /**
     * Create a UnitType from its component fields.
     *
     * Each component has a length limit, given below.
     *
     * Parameters:
     *    [IN] sdv_package_name: 127 char max.
     *    [IN] service_bundle_name: 47 character max.
     *    [IN] unit_type_name: Number 47 character max.
     *
     * Return value:
     *    SdvResult that contains SdvStatus of the method call and, if
     *    method succeeded, a valid UnitType.
     */
    static sdv::SdvResult<UnitType> Create(const std::string& sdv_package_name,
                                           const std::string& service_bundle_name,
                                           const std::string& unit_type_name);

    // Access raw ABI struct
    const ASDV_UnitType& AsAbiStruct() const { return inner_abi_unit_type_; }

    // Produce a string representation of the UnitType.
    // This representation will be suitable for passing to FromString.
    std::string ToString() const;

    // Component accessors
    std::string_view sdv_package_name() const;
    std::string_view service_bundle_name() const;
    std::string_view unit_type_name() const;

private:
    explicit UnitType(const ASDV_UnitType& abi_unit_type);

    ASDV_UnitType inner_abi_unit_type_;
};

// Service Unit Metadata types

using NoUnitMetadata = std::monostate;
class ServerUnitMetadata;
class PublisherUnitMetadata;

// A union of mutually-exclusive metadata types that can be used Service Unit registration.
// NoUnitMetadata is used to indicate 'no metadata'.
typedef std::variant<NoUnitMetadata, ServerUnitMetadata, PublisherUnitMetadata> UnitMetadata;

// Standardized metadata associated with a Server.
class ServerUnitMetadata {
public:
    // Copyable and movable.
    ServerUnitMetadata(const ServerUnitMetadata&);
    ServerUnitMetadata(ServerUnitMetadata&&);

    // Destructor to clean up underlying record.
    ~ServerUnitMetadata();

    // Create and return a new instance.
    // Returned object could be !IsValid() in the case of an internal error.
    static ServerUnitMetadata Create();

    // Test whether an instance contains a valid reference.
    // An instance will become invalid when moved-from, or some interfaces
    // may return an invalid instances to indicate error.
    bool IsValid() const;

    // Set / get version number.
    sdv::SdvStatus SetVersion(uint32_t version);
    uint32_t GetVersion() const;

    bool operator==(const ServerUnitMetadata& other) const;

private:
    friend class UnitRegistrationArgs;

    ServerUnitMetadata() = delete;
    explicit ServerUnitMetadata(ASDV_ServerUnitMetadata*);

    ASDV_ServerUnitMetadata* ToMutableABIPtr();

    ASDV_ServerUnitMetadata* handle_ = nullptr;
};

// Standardized metadata associated with a Publisher.
class PublisherUnitMetadata {
public:
    // Copyable and movable.
    PublisherUnitMetadata(const PublisherUnitMetadata&);
    PublisherUnitMetadata(PublisherUnitMetadata&&);

    // Destructor to clean up underlying record.
    ~PublisherUnitMetadata();

    // Create and return a new instance.
    // Returned object could be !IsValid() in the case of an internal error.
    static PublisherUnitMetadata Create();

    // Test whether an instance contains a valid reference.
    // An instance will become invalid when moved-from, or some interfaces
    // may return an invalid instances to indicate error.
    bool IsValid() const;

    // Attribute setters.
    sdv::SdvStatus SetVersion(uint32_t version);
    sdv::SdvStatus SetMessageSize(uint32_t message_size);
    sdv::SdvStatus SetMessageCount(uint32_t message_count);
    sdv::SdvStatus SetTopic(const std::string& topic);

    // Attribute getters.
    uint32_t GetVersion() const;
    uint32_t GetMessageSize() const;
    uint32_t GetMessageCount() const;
    std::string GetTopic() const;

    bool operator==(const PublisherUnitMetadata& other) const;

private:
    friend class UnitRegistrationArgs;
    friend class dt::PublisherImpl;
    friend class dt::SubscriberImpl;
    friend class dt::HistoryReaderImpl;

    PublisherUnitMetadata() = delete;
    explicit PublisherUnitMetadata(ASDV_PublisherUnitMetadata*);

    ASDV_PublisherUnitMetadata* ToMutableABIPtr();

    // Pointer to owned underlying data.
    ASDV_PublisherUnitMetadata* handle_ = nullptr;
};

/**
 * Describes the arguments for Service Unit discovery by name.
 *
 * These arguments comprises the following components:
 * 1) [REQUIRED] SDV Package Name: The Package Name within which the Service Bundle was shipped.
 * 2) [REQUIRED] Service Bundle Name: The Service Bundle Name as declared in the Package Manifest.
 * 3) [OPTIONAL] Service Unit Name: The Service Unit Name as assigned by the Orchestrator
 *    when the Service Bundle was loaded. This value may be empty.
 * 4) [OPTIONAL] SDV VM Name: The SDV VM Instance on which this Service is registered. This value
 *    may be empty.
 *
 * [Service Naming Conventions]
 * (https://androidpartner.devsite.corp.google.com/automotive/sdv/core-areas/naming-conventions)
 */
class UnitNameDiscoveryArgs {
public:
    // Copyable.
    UnitNameDiscoveryArgs(const UnitNameDiscoveryArgs&) = default;

    /**
     * Create a UnitNameDiscoveryArgs from its component fields.
     *
     * Each component has a length limit, given below; given limits do not
     * include the NUL terminator.
     *
     * Parameters:
     *    [IN] sdv_package_name: 127 char max.
     *    [IN] service_bundle_name: 47 character max.
     *    [IN] unit_name: 31 character max.
     *    [IN] sdv_vm_name: 31 character max.
     *
     * Return value:
     *    SdvResult that contains SdvStatus of the method call and, if
     *    method succeeded, a UnitNameDiscoveryArgs wrapper.
     */
    static sdv::SdvResult<UnitNameDiscoveryArgs> Create(const std::string& sdv_package_name,
                                                        const std::string& service_bundle_name,
                                                        const std::string& unit_name = "",
                                                        const std::string& sdv_vm_name = "");

    // Access raw ABI struct
    const ASDV_UnitNameDiscoveryArgs& AsAbiStruct() const { return inner_abi_unda_; }

    // Component accessors
    std::string_view sdv_package_name() const;
    std::string_view service_bundle_name() const;

    // If unit_name or sdv_vm_name is unset, these return empty strings.
    [[deprecated("Use service_unit_name instead")]]
    std::string_view unit_name() const;
    std::string_view service_unit_name() const;
    std::string_view sdv_vm_name() const;

private:
    UnitNameDiscoveryArgs();

    ASDV_UnitNameDiscoveryArgs inner_abi_unda_;
};

// Definition of a single Service Unit returned by a discovery operation.
struct ServiceUnitDefinition {
    /// Location of a service unit relative to the caller of the API.
    enum class RelativeLocation { Unknown, LocalSdvInstance, LocalHardware, Remote };

    id::UnitIdentifier unit_identifier;
    UnitType unit_type;
    RelativeLocation location = RelativeLocation::Unknown;
    UnitMetadata unit_metadata;
    std::vector<uint8_t> application_metadata;
};

}  // namespace sd
}  // namespace sdv_comms
