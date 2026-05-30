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

#include <sdv/service_fqin.h>
#include <sdv/service_identity.h>
#include <sdv/unit_discovery.h>

#include <string>
#include <string_view>

#include <sdv/status.hpp>

namespace sdv_comms {

using sdv::SdvResult;

namespace id {

/* Describes the Service Fully Qualified Instance Name.
 *
 * This name comprises the following components:
 *   1) SDV VM Name: The SDV VM Instance on which this Service Bundle is
 *          executing.
 *   2) SDV Package Name: The Package Name within which the Service Bundle was
 *          shipped.
 *   3) Service Bundle Name: The Service Bundle Name as declared in the Package
 *          Manifest.
 *   4) Service Instance Name: The Service Instance Name as assigned by the
 *          Orchestrator when the Service Bundle was loaded.
 *
 * All methods of ServiceFqin are non-blocking and thread-safe.
 */
class ServiceFqin {
public:
    ServiceFqin() = delete;

    // ServiceFqin is copyable.
    ServiceFqin(const ServiceFqin&) = default;

    /**
     * Create a ServiceFqin from its wrapped ABI struct.
     * Validates the struct before construction.
     */
    static SdvResult<ServiceFqin> FromAbiStruct(const ASDV_ServiceFqin& data);

    /**
     * Create a ServiceFqin from its human-readable string representation.
     *
     * Parameters:
     *    [IN] fqin_str: String representation of FQIN to be parsed.
     *
     * Return value:
     *    SdvResult that contains SdvStatus of the method call and, if
     *    method succeeded, a ServiceFqin wrapper.
     */
    static SdvResult<ServiceFqin> FromString(const std::string& fqin_str);

    /**
     * Create a ServiceFqin from its component fields.
     *
     * Each component has a length limit, given below; given limits do not
     * include the NUL terminator.
     *
     * Parameters:
     *    [IN] sdv_vm_name: 127 char max.
     *    [IN] sdv_package_name: 31 char max.
     *    [IN] service_bundle_name: 47 character max.
     *    [IN] service_instance_name: Number 47 character max.
     *
     * Return value:
     *    SdvResult that contains SdvStatus of the method call and, if
     *    method succeeded, a ServiceFqin wrapper.
     */
    static SdvResult<ServiceFqin> Create(const std::string& sdv_vm_name,
                                         const std::string& sdv_package_name,
                                         const std::string& service_bundle_name,
                                         const std::string& service_instance_name);

    // Equality operator.
    bool operator==(const ServiceFqin& o) const;

    // Access raw ABI struct
    const ASDV_ServiceFqin& AsAbiStruct() const { return inner_abi_fqin_; }

    // Produce a string representation of the ServiceFqin.
    // This representation will be suitable for passing to FromString.
    // The return value could be empty in the event of an error.
    std::string ToString() const;

    // Accessors for components.
    std::string_view sdv_vm_name() const;
    std::string_view sdv_package_name() const;
    std::string_view service_bundle_name() const;
    std::string_view service_instance_name() const;

private:
    explicit ServiceFqin(const ASDV_ServiceFqin& data);

    ASDV_ServiceFqin inner_abi_fqin_;
};

static const size_t kServicePublicKeySize = 32;

/// A X25519 Public Key that is used for SDV Service authentication.
struct ServicePublicKey {
    // Equality operator
    bool operator==(const ServicePublicKey& o) const;

    unsigned char data[kServicePublicKeySize] = {0};
};

/* Defines the Service Identity of a Service Bundle.
 * The Identity of a Service Bundle consists of three components:
 *   1) SID (Service Identifier): A vehicle wide unique 64 bit number assigned to the running
 *          instance of the Service Bundle.
 *   2) FQIN (Fully Qualified Instance Name): The full human readable name of the running instance
 *          of the Service Bundle.
 *   3) PublicKey: The X5509 Public Key corresponding to the Private Key held by the running
 *          instance of the Service Bundle.
 */
class ServiceIdentity {
public:
    ServiceIdentity() = delete;

    // Copyable.
    ServiceIdentity(const ServiceIdentity&) = default;

    /**
     * Create a ServiceIdentity from its wrapped ABI struct.
     * Validates the struct before construction.
     */
    static SdvResult<ServiceIdentity> FromAbiStruct(const ASDV_ServiceIdentity& data);

    /**
     * Create a ServiceIdentity from its component fields.
     *
     * Parameters:
     *    [IN] sid
     *    [IN] fqin
     *    [IN] public_key
     *
     * Return value:
     *    SdvResult that contains SdvStatus of the method call and, if
     *    method succeeded, a ServiceIdentity wrapper.
     */
    static SdvResult<ServiceIdentity> Create(unsigned long sid, const ServiceFqin& fqin,
                                             const ServicePublicKey& public_key);

    // Equality operator
    bool operator==(const ServiceIdentity& o) const;

    // Access raw ABI struct
    const ASDV_ServiceIdentity& AsAbiStruct() const { return inner_abi_service_id_; }

    // Accessor for SID.
    unsigned long sid() const;

    // Accessor for contained ServiceFqin.
    // Returned reference has same lifetime as the ServiceIdentity.
    const ServiceFqin& fqin() const;

    // Accessor for contained ServicePublicKey.
    // Returned reference has same lifetime as the ServiceIdentity.
    const ServicePublicKey& public_key() const;

private:
    explicit ServiceIdentity(const ASDV_ServiceIdentity& data);

    ASDV_ServiceIdentity inner_abi_service_id_;
};

/*  Defines an identifier used to uniquely identify a Service Unit.
 *  The Unit Identifier consists of the following components:
 *   1) Service Identity:  The identifier associated with the Service Bundle
 *          hosting the identified Service Unit.
 *   2) Unit Name: The Service Bundle specific name of the individual Service
 *          Unit being identified
 */
class UnitIdentifier {
public:
    UnitIdentifier() = delete;

    // Copyable.
    UnitIdentifier(const UnitIdentifier&) = default;

    /**
     * Create a UnitIdentifier from its wrapped ABI struct.
     * Validates the struct before construction.
     */
    static SdvResult<UnitIdentifier> FromAbiStruct(const ASDV_UnitIdentifier& data);

    /**
     * Create a ServiceIdentity from its component fields.
     *
     * Parameters:
     *    [IN] service_identity
     *    [IN] unit_name
     *
     * Return value:
     *    SdvResult that contains SdvStatus of the method call and, if
     *    method succeeded, a UnitIdentifier wrapper.
     */
    static SdvResult<UnitIdentifier> Create(const ServiceIdentity& service_identity,
                                            const std::string& unit_name);

    bool operator==(const UnitIdentifier& o) const;

    // Access raw ABI struct
    const ASDV_UnitIdentifier& AsAbiStruct() const { return inner_abi_unit_id_; }

    // Accessor for contained ServiceIdentity.
    // Returned reference has same lifetime as the UnitIdentifier.
    const ServiceIdentity& service_identity() const;

    // Accessor for contained Unit Name.
    // Returned pointer has same lifetime as the UnitIdentifier.
    std::string_view unit_name() const;

private:
    explicit UnitIdentifier(const ASDV_UnitIdentifier& data);

    ASDV_UnitIdentifier inner_abi_unit_id_;
};

}  // namespace id
}  // namespace sdv_comms