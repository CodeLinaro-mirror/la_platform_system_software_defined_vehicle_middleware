// Copyright (C) 2026 The Android Open Source Project
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

use super::async_client::{
    MeshManagerAsyncClient, PeerUnitStream, PingRequest, SubscribePeerLocalServiceUnitsRequest,
};
use crate::identity::id_gen::SidValidator;
use crate::kv::{ServiceRegistry, ServiceUnitIdentifier};
use crate::mesh::proto_to_aidl::TryToAidl;
use anyhow::{Context, bail};
use futures::StreamExt;
use log::{debug, info, warn};
use sdv_authz::AuthzService;
use sdv_comms_id::{
    ServiceIdentity, names::PackageName, names::ServiceUnitName, names::UnitTypeName,
};
use sdv_sd_mesh_api::sdv_sd_mesh::{
    AddServiceUnitEvent, RemoveByIdentityEvent, RemoveServiceUnitEvent,
    peer_local_service_units_event::Event,
};
use std::borrow::Borrow;
use std::str::FromStr;
use std::sync::Arc;

/// Represents the client side of a connection to an sdv_sd_agent in a peer VM.
///
/// Tracks registration of service units in that peer, updating the local ServiceRegistry
/// accordingly.
///
/// check_liveness() must be called regularly to ensure the connection is still alive.
pub(crate) struct PeerConnection {
    vm_name: String,
    rpc_client: Box<dyn MeshManagerAsyncClient>,
    service_units_stream_reader: Option<tokio::task::JoinHandle<()>>,
}

impl PeerConnection {
    pub fn try_new(
        vm_name: &str,
        rpc_client: Box<dyn MeshManagerAsyncClient>,
        service_registry: Arc<ServiceRegistry>,
        authz_service: Arc<AuthzService>,
        tokio_runtime: Arc<tokio::runtime::Runtime>,
        sid_validator: Arc<SidValidator>,
    ) -> anyhow::Result<Self> {
        let service_units_stream_reader = subscribe_peer_service_unit_updates(
            vm_name,
            service_registry,
            authz_service,
            rpc_client.borrow(),
            tokio_runtime.borrow(),
            sid_validator,
        )?;
        debug!("Subscribed for a stream of service unit events from remote VM: {vm_name}");

        Ok(Self {
            vm_name: vm_name.to_owned(),
            rpc_client,
            service_units_stream_reader: Some(service_units_stream_reader),
        })
    }

    pub async fn check_liveness(&mut self) -> anyhow::Result<()> {
        if !self.is_stream_reader_alive() {
            bail!(format_dead_stream_reader_error(&self.vm_name));
        }

        let ping_result = self.ping().await.with_context(|| format_ping_error(&self.vm_name));

        if ping_result.is_err() {
            self.abort_service_units_stream_reader().await;
        }

        ping_result
    }

    async fn ping(&self) -> anyhow::Result<()> {
        self.rpc_client.ping(&PingRequest::default()).await?;
        Ok(())
    }

    pub async fn close(&mut self) {
        self.abort_service_units_stream_reader().await;
    }

    async fn abort_service_units_stream_reader(&mut self) {
        let maybe_join_handle = self.service_units_stream_reader.take();
        if let Some(join_handle) = maybe_join_handle {
            join_handle.abort();
            let _ = join_handle.await;
            debug!("Aborted task for reading service units stream from VM {}", self.vm_name);
        }
    }

    fn is_stream_reader_alive(&self) -> bool {
        match self.service_units_stream_reader.as_ref() {
            Some(join_handle) => !join_handle.is_finished(),
            None => false,
        }
    }
}

fn format_dead_stream_reader_error(vm_name: &str) -> String {
    format!("Task for reading service units stream from VM {vm_name} is dead.")
}

fn format_ping_error(vm_name: &str) -> String {
    format!("Ping to VM {vm_name} failed")
}

fn subscribe_peer_service_unit_updates(
    vm_name: &str,
    service_registry: Arc<ServiceRegistry>,
    authz_service: Arc<AuthzService>,
    rpc_client: &dyn MeshManagerAsyncClient,
    tokio_runtime: &tokio::runtime::Runtime,
    sid_validator: Arc<SidValidator>,
) -> anyhow::Result<tokio::task::JoinHandle<()>> {
    let service_units_stream = rpc_client
        .subscribe_peer_local_service_units(&SubscribePeerLocalServiceUnitsRequest {
            ..Default::default()
        })
        .inspect_err(|err| {
            warn!("Unable to get list of units local to a peer {vm_name}, {err:?}");
        })?;

    let join_handle = tokio_runtime.spawn(read_service_units_stream(
        service_units_stream,
        service_registry,
        authz_service,
        vm_name.to_owned(),
        sid_validator,
    ));

    Ok(join_handle)
}

async fn read_service_units_stream(
    mut peer_unit_stream: PeerUnitStream,
    service_registry: Arc<ServiceRegistry>,
    authz_service: Arc<AuthzService>,
    vm_name: String,
    sid_validator: Arc<SidValidator>,
) {
    debug!("Started task for reading service units stream from VM {vm_name}");
    while let Some(result) = peer_unit_stream.next().await {
        match result {
            Ok(event_proto) => match event_proto.event {
                Some(event) => {
                    process_service_unit_event(
                        event,
                        &service_registry,
                        &authz_service,
                        vm_name.as_ref(),
                        &sid_validator,
                    );
                }
                None => {
                    warn!(
                        "Received PeerLocalServiceUnitsEvent from {vm_name} with event field not \
                        set, terminating connection."
                    );
                    break;
                }
            },
            Err(error) => {
                warn!("gRPC event stream to {vm_name} terminated with error: {error}");
                break;
            }
        }
    }
    info!("Service units stream from VM {vm_name} has ended.");
}

fn process_add_service_unit_event(
    event: AddServiceUnitEvent,
    service_registry: &ServiceRegistry,
    authz_service: &AuthzService,
    vm_name: &str,
    sid_validator: &SidValidator,
) {
    let AddServiceUnitEvent { unit_definition, transport_metadata, .. } = event;
    let (Ok(definition), Ok(metadata)) =
        (unit_definition.try_to_aidl(), transport_metadata.try_to_aidl())
    else {
        warn!("Failed to convert remote definition or metadata from proto to aidl");
        return;
    };

    let identity = match ServiceIdentity::try_from(definition.identity.clone()) {
        Ok(id) => id,
        Err(err) => {
            warn!("Failed to convert identity from AIDL for VM {vm_name}: {err}");
            return;
        }
    };

    if identity.fqin().vm_name().as_ref() != vm_name {
        warn!(
            "VM name mismatch: Peer {vm_name} sent AddServiceUnitEvent for VM {}",
            identity.fqin().vm_name()
        );
        return;
    }

    if let Err(err) = sid_validator.validate(&identity) {
        warn!("SID validation failed for {}: {err}", identity.fqin());
        return;
    }

    let object_package_name = match PackageName::from_str(&definition.unitType.sdvPackageName) {
        Ok(name) => name,
        Err(err) => {
            warn!("Failed to validate Unit Type package name from VM {vm_name}: {err}");
            return;
        }
    };

    let object_unit_type_name = match UnitTypeName::from_str(&definition.unitType.typeName) {
        Ok(name) => name,
        Err(err) => {
            warn!("Failed to validate Unit Type Name from VM {vm_name}: {err}");
            return;
        }
    };

    let service_unit_name = match ServiceUnitName::from_str(&definition.serviceUnitName) {
        Ok(name) => name,
        Err(err) => {
            warn!("Failed to validate Service Unit Name from VM {vm_name}: {err}");
            return;
        }
    };

    if !authz_service.is_authorized_for_unit_type(
        identity.fqin(),
        &object_package_name,
        &object_unit_type_name,
        &definition.appMetadata,
        &service_unit_name,
    ) {
        warn!(
            "Authz violation: Subject FQIN {} from VM {vm_name} is not authorized for \
            Service Unit {service_unit_name}",
            identity.fqin()
        );
        return;
    }

    if let Err(err) = service_registry.add_remote_service_unit(definition, metadata) {
        warn!("Unable to populate units from VM {vm_name}: {err}");
    }
}

fn process_remove_service_unit_event(
    event: RemoveServiceUnitEvent,
    service_registry: &ServiceRegistry,
    vm_name: &str,
) {
    let Some(service_unit_identifier) = event.service_unit_identifier.as_ref() else {
        warn!("RemoveServiceUnitEvent from VM {vm_name} missing service_unit_identifier");
        return;
    };
    let sid = service_unit_identifier.sid;
    let Some(identity_aidl) = service_registry.find_identity_by_sid_v2(sid) else {
        warn!("Identity not found for SID {sid} when trying to remove service unit");
        return;
    };

    let identity = match ServiceIdentity::try_from(identity_aidl) {
        Ok(identity) => identity,
        Err(err) => {
            warn!("Failed to convert identity from AIDL for VM {vm_name}: {err}");
            return;
        }
    };

    if identity.fqin().vm_name().as_ref() != vm_name {
        warn!(
            "VM name mismatch: Peer {vm_name} tried to remove service unit for VM {}",
            identity.fqin().vm_name()
        );
        return;
    }

    let suid = ServiceUnitIdentifier {
        sid: sid.into(),
        name: service_unit_identifier.service_unit_name.clone(),
    };
    service_registry.remove_remote_service_unit(&suid);
}

fn process_remove_by_identity_event(
    event: RemoveByIdentityEvent,
    service_registry: &ServiceRegistry,
    vm_name: &str,
) {
    let Some(service_fqin) = event.service_fqin.as_ref() else {
        warn!("RemoveByIdentityEvent from VM {vm_name} missing service_fqin");
        return;
    };

    if service_fqin.sdv_vm_name != vm_name {
        warn!("VM name mismatch: Peer {vm_name} tried to remove {service_fqin}");
        return;
    }

    let Ok(fqin_aidl) = service_fqin.try_to_aidl() else {
        warn!("Failed to convert remote fqin from proto to aidl for VM {vm_name}");
        return;
    };

    let Some(identity) = service_registry.find_identity_by_fqin_v2(&fqin_aidl) else {
        warn!("Failed to find {service_fqin}");
        return;
    };

    service_registry.remove_by_identity_v2(&identity);
}

fn process_service_unit_event(
    peer_local_service_units_event: Event,
    service_registry: &ServiceRegistry,
    authz_service: &AuthzService,
    vm_name: &str,
    sid_validator: &SidValidator,
) {
    match peer_local_service_units_event {
        Event::AddServiceUnit(add_event) => {
            process_add_service_unit_event(
                add_event,
                service_registry,
                authz_service,
                vm_name,
                sid_validator,
            );
        }

        Event::RemoveServiceUnit(remove_event) => {
            process_remove_service_unit_event(remove_event, service_registry, vm_name);
        }

        Event::RemoveByIdentity(remove_event) => {
            process_remove_by_identity_event(remove_event, service_registry, vm_name);
        }
        _ => warn!("Received unsupported event"),
    }
}

#[cfg(test)]
pub(crate) mod test_support {
    use super::*;
    use crate::mesh::VvmConfig;
    use crate::mesh::vvm_config::{VmConfig, create_test_uds_ca_pub};
    use sdv_sd_mesh_api::sdv_sd_mesh::AddServiceUnitEvent;

    pub(crate) use crate::identity::id_gen::test_support::build_sid;
    use anyhow::anyhow;
    use futures::{Stream, task::Poll};
    use sdv_sd_mesh_api::sdv_sd_mesh::PeerLocalServiceUnitsEvent;
    use std::collections::VecDeque;
    use std::net::IpAddr;
    use std::net::Ipv4Addr;
    use std::net::SocketAddr;
    use std::pin::Pin;
    use std::time::Duration;
    use tokio::time::timeout;

    /// A peer unit stream "never" ends in order to send updates whenever they happen.
    pub(crate) struct FakePeerUnitStream {
        events: VecDeque<grpcio::Result<PeerLocalServiceUnitsEvent>>,
    }

    impl FakePeerUnitStream {
        /// Creates a new FakePeerUnitStream
        ///
        /// It will return the `events` in the given order when polled. Once there are no more
        /// events to be returned, it will return Poll::Pending instead. This way the stream
        /// is kept alive.
        pub(crate) fn new(events: Vec<grpcio::Result<PeerLocalServiceUnitsEvent>>) -> Self {
            Self { events: events.into() }
        }
    }

    impl Stream for FakePeerUnitStream {
        type Item = grpcio::Result<PeerLocalServiceUnitsEvent>;

        fn poll_next(
            self: Pin<&mut Self>,
            _cx: &mut futures::task::Context<'_>,
        ) -> Poll<Option<Self::Item>> {
            if self.events.is_empty() {
                Poll::Pending
            } else {
                Poll::Ready(self.get_mut().events.pop_front())
            }
        }
    }

    pub(crate) const VM_INSTANCE_1_NAME: &str = "instance1";
    pub(crate) const VM_INSTANCE_2_NAME: &str = "instance2";
    pub(crate) const VM_INSTANCE_3_NAME: &str = "instance3";

    /// Creates a vector of events with test definitions and metadata for 2 unit types of different
    /// kinds.
    pub(crate) fn create_service_unit_events(
        vm_name: &str,
        vvm_config: &VvmConfig,
    ) -> Vec<crate::Result<PeerLocalServiceUnitsEvent, grpcio::Error>> {
        use protobuf::MessageField;
        use sdv_sd_mesh_api::discovery::{
            ServiceUnitDefinition as ServiceUnitDefinitionProto, UnitType as UnitTypeProto,
        };
        use sdv_sd_mesh_api::identity::{
            ServiceFqin as ServiceFqinProto, ServiceIdentity as ServiceIdentityProto,
            service_identity::EcPublicKey as EcPublicKeyProto,
        };
        use sdv_sd_mesh_api::metadata::{
            ApplicationMetadata as ApplicationMetadataProto,
            PublisherUnitMetadata as PublisherUnitMetadataProto,
            ServerUnitMetadata as ServerUnitMetadataProto,
            TransportMetadata as TransportMetadataProto,
            application_metadata::TypedMetadata as TypedMetadataProto,
            application_metadata::typed_metadata::Metadata as MetadataProto,
        };
        use sdv_sd_mesh_api::sdv_sd_mesh::{
            AddServiceUnitEvent, peer_local_service_units_event::Event::AddServiceUnit,
        };
        use std::iter::zip;

        let mut unit_definition = Vec::new();
        let mut transport_metadata = Vec::new();

        let mut identity = ServiceIdentityProto {
            name: Some(ServiceFqinProto {
                sdv_vm_name: vm_name.to_string(),
                sdv_package_name: "com.google.sdv".to_string(),
                service_bundle_name: "WindowManager".to_string(),
                service_instance_name: "default".to_string(),
                ..Default::default()
            })
            .into(),
            sid: build_sid(vm_name, vvm_config, 0),
            public_key: Some(EcPublicKeyProto { key_value: vec![0; 32], ..Default::default() })
                .into(),
            ..Default::default()
        };

        let service_sud = ServiceUnitDefinitionProto {
            identity: Some(identity.clone()).into(),
            service_unit_name: "server-unit-name".to_string(),
            unit_type: Some(UnitTypeProto {
                sdv_package_name: "com.google.sdv".to_string(),
                type_name: "UnitTypeName".to_string(),
                ..Default::default()
            })
            .into(),
            app_metadata: Some(ApplicationMetadataProto {
                typed_metadata: Some(TypedMetadataProto {
                    metadata: Some(MetadataProto::ServerUnit(ServerUnitMetadataProto::default())),
                    ..Default::default()
                })
                .into(),
                ..Default::default()
            })
            .into(),
            ..Default::default()
        };
        unit_definition.push(service_sud);
        transport_metadata.push(TransportMetadataProto::default());

        identity.sid = build_sid(vm_name, vvm_config, 1);
        let topic_sud = ServiceUnitDefinitionProto {
            identity: Some(identity).into(),
            service_unit_name: "publisher-unit-name".to_string(),
            unit_type: Some(UnitTypeProto {
                sdv_package_name: "com.google.sdv".to_string(),
                type_name: "TopicTypeName".to_string(),
                ..Default::default()
            })
            .into(),
            app_metadata: Some(ApplicationMetadataProto {
                typed_metadata: Some(TypedMetadataProto {
                    metadata: Some(MetadataProto::PublisherUnit(
                        PublisherUnitMetadataProto::default(),
                    )),
                    ..Default::default()
                })
                .into(),
                ..Default::default()
            })
            .into(),
            ..Default::default()
        };
        unit_definition.push(topic_sud);
        transport_metadata.push(TransportMetadataProto::default());

        zip(unit_definition, transport_metadata)
            .map(|(service_unit, transport_metadata)| {
                Ok(PeerLocalServiceUnitsEvent {
                    event: Some(AddServiceUnit(AddServiceUnitEvent {
                        unit_definition: MessageField(Some(Box::new(service_unit))),
                        transport_metadata: MessageField(Some(Box::new(transport_metadata))),
                        ..Default::default()
                    })),
                    ..Default::default()
                })
            })
            .collect()
    }

    /// Creates a vector of events with test definitions and metadata for 2 unit types of different
    /// kinds.
    pub(crate) fn create_instance2_service_unit_events()
    -> Vec<crate::Result<PeerLocalServiceUnitsEvent, grpcio::Error>> {
        let vvm_config = crate::mesh::manager::test_support::create_test_vvm_config().unwrap();
        create_service_unit_events(VM_INSTANCE_2_NAME, &vvm_config)
    }

    /// Polls a condition until it returns true, with a timeout.
    pub(crate) async fn wait_for<F>(mut condition: F) -> anyhow::Result<()>
    where
        F: FnMut() -> bool + Send + 'static,
    {
        timeout(Duration::from_secs(5), async {
            loop {
                if condition() {
                    break;
                }
                tokio::time::sleep(Duration::from_millis(50)).await;
            }
        })
        .await
        .map_err(|_| anyhow!("wait_for() timed out"))?;
        Ok(())
    }

    /// Waits until the service units from the remote VM are present in the service
    /// registry.
    pub(crate) async fn wait_for_remote_service_units_registration(
        service_registry: Arc<ServiceRegistry>,
        vm_name: &str,
    ) -> anyhow::Result<()> {
        let vm_name = vm_name.to_string();
        wait_for(move || {
            let all_service_units = service_registry.get_all_service_units_by_vm_name(&vm_name);
            // Our mock async_client returns two service units. Thus MeshManager should have
            // correctly processed this result and added the corresponding service units to the
            // service registry.
            all_service_units.len() == 2
        })
        .await
    }

    /// Waits until the service units from the remote VM (instance2) are present in the service
    /// registry.
    pub(crate) async fn wait_for_instance2_service_units_registration(
        service_registry: Arc<ServiceRegistry>,
    ) -> anyhow::Result<()> {
        wait_for_remote_service_units_registration(service_registry, VM_INSTANCE_2_NAME).await
    }

    pub(crate) fn create_add_service_unit_event(vm_name: &str, sid: i64) -> AddServiceUnitEvent {
        use protobuf::MessageField;
        use sdv_sd_mesh_api::discovery::{
            ServiceUnitDefinition as ServiceUnitDefinitionProto, UnitType as UnitTypeProto,
        };
        use sdv_sd_mesh_api::identity::{
            ServiceFqin as ServiceFqinProto, ServiceIdentity as ServiceIdentityProto,
            service_identity::EcPublicKey as EcPublicKeyProto,
        };
        use sdv_sd_mesh_api::metadata::{
            ApplicationMetadata as ApplicationMetadataProto,
            ServerUnitMetadata as ServerUnitMetadataProto,
            TransportMetadata as TransportMetadataProto,
            application_metadata::TypedMetadata as TypedMetadataProto,
            application_metadata::typed_metadata::Metadata as MetadataProto,
        };

        let identity = ServiceIdentityProto {
            name: MessageField::some(ServiceFqinProto {
                sdv_vm_name: vm_name.to_string(),
                sdv_package_name: "com.google.sdv".to_string(),
                service_bundle_name: "WindowManager".to_string(),
                service_instance_name: "default".to_string(),
                ..Default::default()
            }),
            sid,
            public_key: MessageField::some(EcPublicKeyProto {
                key_value: vec![0; 32],
                ..Default::default()
            }),
            ..Default::default()
        };

        AddServiceUnitEvent {
            unit_definition: MessageField::some(ServiceUnitDefinitionProto {
                identity: MessageField::some(identity),
                service_unit_name: "main".to_string(),
                unit_type: MessageField::some(UnitTypeProto {
                    sdv_package_name: "com.google.sdv".to_string(),
                    type_name: "WindowManager".to_string(),
                    ..Default::default()
                }),
                app_metadata: MessageField::some(ApplicationMetadataProto {
                    typed_metadata: MessageField::some(TypedMetadataProto {
                        metadata: Some(MetadataProto::ServerUnit(
                            ServerUnitMetadataProto::default(),
                        )),
                        ..Default::default()
                    }),
                    ..Default::default()
                }),
                ..Default::default()
            }),
            transport_metadata: MessageField::some(TransportMetadataProto::default()),
            ..Default::default()
        }
    }

    pub(crate) fn create_test_vvm_config_2_remotes() -> anyhow::Result<VvmConfig> {
        let own_cfg = VmConfig::new_for_testing(
            VM_INSTANCE_1_NAME.to_owned().try_into()?,
            SocketAddr::new(IpAddr::V4(Ipv4Addr::new(192, 168, 98, 3)), 2001),
        );
        let remote_cfgs = vec![
            VmConfig::new_for_testing(
                VM_INSTANCE_2_NAME.to_owned().try_into()?,
                SocketAddr::new(IpAddr::V4(Ipv4Addr::new(192, 168, 98, 4)), 2002),
            ),
            VmConfig::new_for_testing(
                VM_INSTANCE_3_NAME.to_owned().try_into()?,
                SocketAddr::new(IpAddr::V4(Ipv4Addr::new(192, 168, 98, 5)), 2003),
            ),
        ];
        Ok(VvmConfig {
            uds_ca_pub: create_test_uds_ca_pub()?,
            uds_ca_rev_list: vvmtruststore::CertificateRevocationList::default(),
            policies: vec![],
            remote_cfgs,
            own_cfg,
        })
    }
}

#[cfg(test)]
mod tests {
    use super::test_support::create_add_service_unit_event;
    use super::test_support::create_test_vvm_config_2_remotes;
    use super::test_support::{
        FakePeerUnitStream, VM_INSTANCE_1_NAME, VM_INSTANCE_2_NAME, VM_INSTANCE_3_NAME, build_sid,
        create_instance2_service_unit_events, wait_for_instance2_service_units_registration,
    };
    use super::*;
    use crate::mesh::async_client::{MockMeshManagerAsyncClient, PingResponse};
    use crate::mesh::manager::test_support::create_test_authz_service;
    use crate::mesh::manager::test_support::create_test_vvm_config;
    use grpcio::{Error as GrpcError, RpcStatus, RpcStatusCode};
    use protobuf::MessageField;
    use sdv_sd_mesh_api::identity::ServiceFqin as ServiceFqinProto;
    use sdv_sd_mesh_api::identity::ServiceUnitIdentifier as ServiceUnitIdentifierProto;

    /// Tests that PeerConnection automatically subscribes to the stream of service unit updates
    /// and correctly process it, updating the given ServiceRegistry accordingly.
    #[test]
    fn peer_service_unit_stream_is_processed() -> anyhow::Result<()> {
        let mut mock_client = Box::new(MockMeshManagerAsyncClient::new());

        mock_client.expect_subscribe_peer_local_service_units().return_once(move |_| {
            Ok(Box::pin(FakePeerUnitStream::new(create_instance2_service_unit_events())))
        });

        let service_registry = Arc::new(ServiceRegistry::default());

        let tokio_runtime =
            Arc::new(tokio::runtime::Builder::new_current_thread().enable_all().build()?);

        let authz_service = crate::mesh::manager::test_support::create_test_authz_service();

        let vvm_config = create_test_vvm_config().unwrap();
        let sid_validator = Arc::new(SidValidator::create(&vvm_config).unwrap());
        let _peer_connection = PeerConnection::try_new(
            VM_INSTANCE_2_NAME,
            mock_client,
            service_registry.clone(),
            Arc::new(authz_service),
            tokio_runtime.clone(),
            sid_validator,
        )?;

        tokio_runtime.block_on(async {
            wait_for_instance2_service_units_registration(service_registry).await.unwrap();
        });

        Ok(())
    }

    /// check_liveness() should fail if the service units stream has finished.
    #[test]
    fn check_liveness_dead_stream_err() -> anyhow::Result<()> {
        let mut mock_client = Box::new(MockMeshManagerAsyncClient::new());

        // Returns a stream that will finish once all its events have been consumed.
        mock_client.expect_subscribe_peer_local_service_units().return_once(move |_| {
            Ok(Box::pin(futures::stream::iter(create_instance2_service_unit_events())))
        });

        mock_client.expect_ping().returning(|_request| Ok(PingResponse::default()));

        let service_registry = Arc::new(ServiceRegistry::default());

        let tokio_runtime =
            Arc::new(tokio::runtime::Builder::new_current_thread().enable_all().build()?);

        let authz_service = crate::mesh::manager::test_support::create_test_authz_service();

        let vvm_config = create_test_vvm_config().unwrap();
        let sid_validator = Arc::new(SidValidator::create(&vvm_config).unwrap());
        let mut peer_connection = PeerConnection::try_new(
            VM_INSTANCE_2_NAME,
            mock_client,
            service_registry.clone(),
            Arc::new(authz_service),
            tokio_runtime.clone(),
            sid_validator,
        )?;

        tokio_runtime.block_on(async move {
            // This will consume all events of the service units stream. The stream will then
            // finish.
            wait_for_instance2_service_units_registration(service_registry).await.unwrap();

            let err = peer_connection.check_liveness().await.expect_err(
                "A dead service unit stream reader should have caused check_liveness() failure",
            );
            assert_eq!(err.to_string(), format_dead_stream_reader_error(VM_INSTANCE_2_NAME));
        });

        Ok(())
    }

    #[test]
    fn check_liveness_ok() -> anyhow::Result<()> {
        let mut mock_client = Box::new(MockMeshManagerAsyncClient::new());

        mock_client.expect_subscribe_peer_local_service_units().return_once(move |_| {
            Ok(Box::pin(FakePeerUnitStream::new(create_instance2_service_unit_events())))
        });

        mock_client.expect_ping().returning(|_request| Ok(PingResponse::default()));

        let service_registry = Arc::new(ServiceRegistry::default());

        let tokio_runtime =
            Arc::new(tokio::runtime::Builder::new_current_thread().enable_all().build()?);

        let authz_service = crate::mesh::manager::test_support::create_test_authz_service();

        let vvm_config = create_test_vvm_config().unwrap();
        let sid_validator = Arc::new(SidValidator::create(&vvm_config).unwrap());
        let mut peer_connection = PeerConnection::try_new(
            VM_INSTANCE_2_NAME,
            mock_client,
            service_registry.clone(),
            Arc::new(authz_service),
            tokio_runtime.clone(),
            sid_validator,
        )?;

        tokio_runtime.block_on(async move {
            wait_for_instance2_service_units_registration(service_registry).await.unwrap();

            peer_connection.check_liveness().await.expect("connection should be considered alive");
        });

        Ok(())
    }

    /// check_liveness() fails if the Ping it send to the peer fails.
    #[test]
    fn check_liveness_ping_timeout_err() -> anyhow::Result<()> {
        let mut mock_client = Box::new(MockMeshManagerAsyncClient::new());

        mock_client.expect_subscribe_peer_local_service_units().return_once(move |_| {
            Ok(Box::pin(FakePeerUnitStream::new(create_instance2_service_unit_events())))
        });

        // Simulate ping failure due to an offline (or otherwise unresponsive) peer VM.
        mock_client.expect_ping().return_once(|_request| {
            Err(GrpcError::RpcFailure(RpcStatus::new(RpcStatusCode::DEADLINE_EXCEEDED)))
        });

        let service_registry = Arc::new(ServiceRegistry::default());

        let tokio_runtime =
            Arc::new(tokio::runtime::Builder::new_current_thread().enable_all().build()?);

        let authz_service = crate::mesh::manager::test_support::create_test_authz_service();

        let vvm_config = create_test_vvm_config().unwrap();
        let sid_validator = Arc::new(SidValidator::create(&vvm_config).unwrap());
        let mut peer_connection = PeerConnection::try_new(
            VM_INSTANCE_2_NAME,
            mock_client,
            service_registry.clone(),
            Arc::new(authz_service),
            tokio_runtime.clone(),
            sid_validator,
        )?;

        tokio_runtime.block_on(async move {
            wait_for_instance2_service_units_registration(service_registry).await.unwrap();

            let err = peer_connection
                .check_liveness()
                .await
                .expect_err("Ping failure should have caused check_liveness() to fail");

            assert_eq!(err.to_string(), format_ping_error(VM_INSTANCE_2_NAME));
        });

        Ok(())
    }

    #[test]
    fn test_process_add_service_unit_event_invalid_sid_namespace() -> anyhow::Result<()> {
        let service_registry = Arc::new(ServiceRegistry::default());
        let vvm_config = create_test_vvm_config().unwrap();
        let sid_validator = SidValidator::create(&vvm_config).unwrap();

        let instance1_sid = build_sid(VM_INSTANCE_1_NAME, &vvm_config, 123);

        // FQIN VM is instance2, but SID is for instance1
        let event = create_add_service_unit_event(VM_INSTANCE_2_NAME, instance1_sid);

        process_service_unit_event(
            Event::AddServiceUnit(event),
            &service_registry,
            &create_test_authz_service(),
            VM_INSTANCE_2_NAME,
            &sid_validator,
        );

        // Verify it was NOT added.
        assert!(service_registry.find_identity_by_sid_v2(instance1_sid).is_none());

        Ok(())
    }

    #[test]
    fn test_process_add_service_unit_event_vm_mismatch() -> anyhow::Result<()> {
        let service_registry = Arc::new(ServiceRegistry::default());
        let vvm_config = create_test_vvm_config_2_remotes()?;
        let sid_validator = SidValidator::create(&vvm_config).unwrap();
        let instance3_sid = build_sid(VM_INSTANCE_3_NAME, &vvm_config, 123);

        let event = create_add_service_unit_event(VM_INSTANCE_3_NAME, instance3_sid);

        // Peer VM is instance2, but event is for instance3
        process_service_unit_event(
            Event::AddServiceUnit(event),
            &service_registry,
            &create_test_authz_service(),
            VM_INSTANCE_2_NAME,
            &sid_validator,
        );

        // Verify it was NOT added because of VM mismatch (peer instance2 sending for instance3)
        assert!(service_registry.find_identity_by_sid_v2(instance3_sid).is_none());

        Ok(())
    }

    #[test]
    fn test_process_remove_service_unit_event_vm_mismatch() -> anyhow::Result<()> {
        let service_registry = Arc::new(ServiceRegistry::default());
        let vvm_config = create_test_vvm_config_2_remotes()?;
        let sid_validator = SidValidator::create(&vvm_config).unwrap();
        let instance3_sid = build_sid(VM_INSTANCE_3_NAME, &vvm_config, 123);

        // Create an Add event for a service in "instance3" VM.
        let add_event = create_add_service_unit_event(VM_INSTANCE_3_NAME, instance3_sid);

        // Send that event from instance3 (should succeed)
        process_service_unit_event(
            Event::AddServiceUnit(add_event),
            &service_registry,
            &create_test_authz_service(),
            VM_INSTANCE_3_NAME,
            &sid_validator,
        );

        // Verify it WAS added.
        assert_eq!(service_registry.get_all_service_units_by_vm_name(VM_INSTANCE_3_NAME).len(), 1);

        // Create a Remove event for that same service from "instance3" VM.
        let remove_event = Event::RemoveServiceUnit(RemoveServiceUnitEvent {
            service_unit_identifier: MessageField::some(ServiceUnitIdentifierProto {
                sid: instance3_sid,
                service_unit_name: "main".to_string(),
                ..Default::default()
            }),
            ..Default::default()
        });

        // "instance2" sends a Remove event for a service from "instance3"
        process_service_unit_event(
            remove_event.clone(),
            &service_registry,
            &create_test_authz_service(),
            VM_INSTANCE_2_NAME, // Peer is instance2
            &sid_validator,
        );

        // Verify it was NOT removed (should still be 1)
        // Reasoning is that a peer VM can only modify information about its own services.
        assert_eq!(service_registry.get_all_service_units_by_vm_name(VM_INSTANCE_3_NAME).len(), 1);

        // Now "instance3" VM sends that same Remove event.
        process_service_unit_event(
            remove_event,
            &service_registry,
            &create_test_authz_service(),
            VM_INSTANCE_3_NAME, // Peer is instance3 (owner)
            &sid_validator,
        );

        // Verify it WAS removed (should be 0)
        // A peer VM can modify information about its own services.
        assert_eq!(service_registry.get_all_service_units_by_vm_name(VM_INSTANCE_3_NAME).len(), 0);

        Ok(())
    }

    #[test]
    fn test_process_remove_by_identity_event_vm_mismatch() -> anyhow::Result<()> {
        let service_registry = Arc::new(ServiceRegistry::default());
        let vvm_config = create_test_vvm_config_2_remotes()?;
        let sid_validator = SidValidator::create(&vvm_config).unwrap();
        let instance3_sid = build_sid("instance3", &vvm_config, 123);

        let add_event = create_add_service_unit_event("instance3", instance3_sid);

        // Register the service as coming from instance3 (should succeed)
        process_service_unit_event(
            Event::AddServiceUnit(add_event),
            &service_registry,
            &create_test_authz_service(),
            "instance3",
            &sid_validator,
        );

        // Verify it WAS added.
        assert_eq!(service_registry.get_all_service_units_by_vm_name("instance3").len(), 1);

        // Now simulate instance2 trying to remove it by identity.
        let remove_event = Event::RemoveByIdentity(RemoveByIdentityEvent {
            service_fqin: MessageField::some(ServiceFqinProto {
                sdv_vm_name: "instance3".to_string(),
                sdv_package_name: "com.google.sdv".to_string(),
                service_bundle_name: "WindowManager".to_string(),
                service_instance_name: "default".to_string(),
                ..Default::default()
            }),
            ..Default::default()
        });

        // Peer VM is instance2, but tries to remove service for instance3
        process_service_unit_event(
            remove_event.clone(),
            &service_registry,
            &create_test_authz_service(),
            "instance2", // Peer is instance2
            &sid_validator,
        );

        // Verify it was NOT removed (should still be 1)
        // Reasoning is that a peer VM can only modify information about its own services.
        assert_eq!(service_registry.get_all_service_units_by_vm_name("instance3").len(), 1);

        // Now "instance3" VM sends that same Remove event.
        process_service_unit_event(
            remove_event,
            &service_registry,
            &create_test_authz_service(),
            "instance3", // Peer is instance3 (owner)
            &sid_validator,
        );

        // Verify it WAS removed (should be 0)
        // A peer VM can modify information about its own services.
        assert_eq!(service_registry.get_all_service_units_by_vm_name("instance3").len(), 0);

        Ok(())
    }
}
