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

use sdv_comms_bindgen::ASDV_SubscriptionFlags_FetchLastMessage;

/// Wraps Subscriber and SubscriberStream options (V1, deprecated).
#[deprecated(note = "Use `SubscriberOptionsV2` with builder pattern instead")]
#[derive(Debug, Clone, Copy, Default, PartialEq, Eq)]
pub struct SubscriberOptions {
    /// If true, the subscriber will receive the last message that was
    /// published to the topic. Otherwise, the subscriber will only receive
    /// messages published after the subscription created.
    pub fetch_last_message: bool,
}

#[allow(deprecated)]
impl SubscriberOptions {
    pub(crate) fn as_raw_flags(&self) -> u64 {
        if self.fetch_last_message { ASDV_SubscriptionFlags_FetchLastMessage } else { 0 }
    }
}

#[allow(deprecated)]
impl From<SubscriberOptions> for SubscriberOptionsV2 {
    fn from(options: SubscriberOptions) -> Self {
        SubscriberOptionsV2::builder()
            .fetch_last_message(options.fetch_last_message)
            .require_publisher_exists(true)
            .build()
    }
}

/// Wraps Subscriber and SubscriberStream options (V2).
///
/// This struct can only be created via the builder pattern using [SubscriberOptionsV2::builder].
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub struct SubscriberOptionsV2 {
    fetch_last_message: bool,
    require_publisher_exists: bool,
}

impl Default for SubscriberOptionsV2 {
    fn default() -> Self {
        SubscriberOptionsV2Builder::default().build()
    }
}

impl SubscriberOptionsV2 {
    /// Returns a new builder for constructing [SubscriberOptionsV2].
    pub fn builder() -> SubscriberOptionsV2Builder {
        SubscriberOptionsV2Builder::default()
    }

    /// If true, the subscriber will receive the last message that was
    /// published to the topic. Otherwise, the subscriber will only receive
    /// messages published after the subscription created.
    pub fn fetch_last_message(&self) -> bool {
        self.fetch_last_message
    }

    /// If true, the subscription will fail if there are no active publishers.
    /// By default (false), the subscription will succeed even if no publishers
    /// are defined yet.
    pub fn require_publisher_exists(&self) -> bool {
        self.require_publisher_exists
    }

    pub(crate) fn as_raw_flags(&self) -> u64 {
        if self.fetch_last_message { ASDV_SubscriptionFlags_FetchLastMessage } else { 0 }
    }
}

/// Builder for [SubscriberOptionsV2].
#[derive(Debug, Clone, Copy, Default)]
pub struct SubscriberOptionsV2Builder {
    fetch_last_message: bool,
    require_publisher_exists: bool,
}

impl SubscriberOptionsV2Builder {
    /// If true, the subscriber will receive the last message that was
    /// published to the topic. Otherwise, the subscriber will only receive
    /// messages published after the subscription created.
    pub fn fetch_last_message(mut self, fetch_last_message: bool) -> Self {
        self.fetch_last_message = fetch_last_message;
        self
    }

    /// If true, the subscription will fail if there are no active publishers.
    /// By default (false), the subscription will succeed even if no publishers
    /// are defined yet.
    pub fn require_publisher_exists(mut self, require_publisher_exists: bool) -> Self {
        self.require_publisher_exists = require_publisher_exists;
        self
    }

    /// Builds and returns the [SubscriberOptionsV2] instance.
    pub fn build(self) -> SubscriberOptionsV2 {
        SubscriberOptionsV2 {
            fetch_last_message: self.fetch_last_message,
            require_publisher_exists: self.require_publisher_exists,
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn test_builder_default() {
        let options = SubscriberOptionsV2::builder().build();
        assert!(!options.fetch_last_message());
        assert!(!options.require_publisher_exists());
        assert_eq!(options.as_raw_flags(), 0);
    }

    #[test]
    fn test_default_trait() {
        let options = SubscriberOptionsV2::default();
        assert!(!options.fetch_last_message());
        assert!(!options.require_publisher_exists());
        assert_eq!(options.as_raw_flags(), 0);
    }

    #[test]
    fn test_builder_fetch_last_message() {
        let options = SubscriberOptionsV2::builder().fetch_last_message(true).build();
        assert!(options.fetch_last_message());
        assert!(!options.require_publisher_exists());
        assert_eq!(options.as_raw_flags(), ASDV_SubscriptionFlags_FetchLastMessage);
    }

    #[test]
    fn test_builder_require_publisher_exists() {
        let options = SubscriberOptionsV2::builder().require_publisher_exists(true).build();
        assert!(!options.fetch_last_message());
        assert!(options.require_publisher_exists());
        assert_eq!(options.as_raw_flags(), 0);
    }

    #[test]
    fn test_builder_all_flags() {
        let options = SubscriberOptionsV2::builder()
            .fetch_last_message(true)
            .require_publisher_exists(true)
            .build();
        assert!(options.fetch_last_message());
        assert!(options.require_publisher_exists());
        assert_eq!(options.as_raw_flags(), ASDV_SubscriptionFlags_FetchLastMessage);
    }

    #[test]
    #[allow(deprecated)]
    fn test_from_v1_options() {
        let v1_default = SubscriberOptions::default();
        let v2_from_default: SubscriberOptionsV2 = v1_default.into();
        assert!(!v2_from_default.fetch_last_message());
        assert!(v2_from_default.require_publisher_exists());
        assert_eq!(v2_from_default.as_raw_flags(), 0);

        let v1_fetch = SubscriberOptions { fetch_last_message: true };
        let v2_from_fetch: SubscriberOptionsV2 = v1_fetch.into();
        assert!(v2_from_fetch.fetch_last_message());
        assert!(v2_from_fetch.require_publisher_exists());
        assert_eq!(v2_from_fetch.as_raw_flags(), ASDV_SubscriptionFlags_FetchLastMessage);
    }

    #[test]
    #[allow(deprecated)]
    fn test_v1_raw_flags() {
        let v1_default = SubscriberOptions::default();
        assert_eq!(v1_default.as_raw_flags(), 0);

        let v1_fetch = SubscriberOptions { fetch_last_message: true };
        assert_eq!(v1_fetch.as_raw_flags(), ASDV_SubscriptionFlags_FetchLastMessage);
    }
}
