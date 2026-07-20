# SPIFFE ID Resolver

An SDV runtime service that provides the mapping between (UID, PID) pairs and their respective
SPIFFE IDs.

While a Service FQIN was designed to identify only service bundle instances, a SPIFFE ID can
represent any workload that communicates (RPC or pub/sub) over AAOS SDV's secure mesh. This includes
init-launched services and Android applications.

A SPIFFE ID is an URI with the following format: `spiffe://trust-domain-name/path`

Inside an AAOS SDV in-vehicle network, SPIFFE IDs have the following format:
`spiffe://vm-name/identity-provider/identity-specific-components`

Thus the SPIFFE ID's Trust Domain (URI authority) is the AAOS SDV VM Name and the URI path is
comprised of an identity provider followed by identity-specific path components.

SPIFFE IDs in AAOS SDV are vehicle-local, not globally unique.

For the definition of the identity providers and their path components see:
`//system/software_defined_vehicle/middleware/service_discovery/aidl/internal/google/sdv/identity/internal/ISpiffeIdResolver.aidl`

For details on SPIFFE ID usage in AAOS SDV and the motivation see go/aaos-sdv-program-identity.

The SPIFFE ID specification can be found in
https://github.com/spiffe/spiffe/blob/main/standards/SPIFFE-ID.md#2-spiffe-identity
