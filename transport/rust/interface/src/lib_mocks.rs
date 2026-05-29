/*
 * Copyright (C) 2026 The Android Open Source Project
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

//! SDV Middleware Communication auto-mock APIs

use async_trait::async_trait;
use futures::Stream;
use std::collections::HashMap;
use std::pin::Pin;
use std::sync::Arc;

use sdv_comms::rpc::{RpcMethod, UnaryRpcMethod};
use sdv_mw_rs_comms::{
    Availability, ByteBuffersStream, ClientAttributes, ClientOptions, ClientTransport, Communicate,
    InstantRead, Publication, Publish, PublisherAttributes, ReadHistory, ServerAttributes,
    ServerTransport, Subscribe, SubscribeOptions, TypeName, UnitQuery,
};
use sdv_status_rs::SdvResult;

mockall::mock! {
    /// Middleware Factory mocks
    pub Communicate {}

    #[async_trait]
    impl Communicate for Communicate {
        async fn create_publish(&self, attributes: &PublisherAttributes)
        -> SdvResult<Box<dyn Publish>>;
        async fn find_publication(&self, attributes: &UnitQuery) -> SdvResult<Arc<dyn Publication>>;
        async fn subscribe_by_type(
            &self,
            type_name: &TypeName,
            options: &SubscribeOptions,
        ) -> SdvResult<Box<dyn Subscribe>>;
        async fn create_subscribe_handle(
            &self,
            type_name: &TypeName,
            topic_name: &str,
            options: &SubscribeOptions,
        ) -> SdvResult<Box<dyn Subscribe>>;
        async fn observe_by_type(
            &self,
            type_name: &TypeName,
            options: &SubscribeOptions,
        ) -> SdvResult<ByteBuffersStream>;
        async fn create_message_stream(
            &self,
            type_name: &TypeName,
            topic_name: &str,
            options: &SubscribeOptions,
        ) -> SdvResult<ByteBuffersStream>;
        async fn create_history_handle(
            &self,
            type_name: &TypeName,
            topic_name: &str,
            options: &SubscribeOptions,
        ) -> SdvResult<Box<dyn crate::ReadHistory>>;
        async fn create_instant_reader_handle(
            &self,
            type_name: &TypeName,
            topic_name: &str,
        ) -> SdvResult<Box<dyn crate::InstantRead>>;
        async fn create_server_transport(
            &self,
            attributes: &ServerAttributes,
            method_map: HashMap<String, UnaryRpcMethod>,
        ) -> SdvResult<Box<dyn ServerTransport>>;
        async fn create_server_transport_all_methods(
            &self,
            attributes: &ServerAttributes,
            method_map: HashMap<String, RpcMethod>,
        ) -> SdvResult<Box<dyn ServerTransport>>;
        async fn create_client_transport(
            &self,
            attributes: &ClientAttributes,
        ) -> SdvResult<Box<dyn ClientTransport>>;
        async fn create_client_transport_for_channel(
            &self,
            type_name: &TypeName,
            channel: &str,
            options: &ClientOptions,
        ) -> SdvResult<Box<dyn ClientTransport>>;
        async fn create_registration_event_stream(
            &self,
            attributes: &UnitQuery,
        ) -> SdvResult<Pin<Box<dyn Stream<Item = Availability> + Send>>>;
    }
}

mockall::mock! {
    /// Middleware Pub/Sub mocks
    pub Publish {}

    impl Publish for Publish {
        fn publish_messages(&self, messages: &[Box<[u8]>]) -> SdvResult<()>;
        fn publish_flat_batch(&self, buffer: &[u8]) -> SdvResult<()>;
        fn get_max_message_size(&self) -> SdvResult<usize>;
        fn get_queue_capacity(&self) -> SdvResult<usize>;
    }
}
