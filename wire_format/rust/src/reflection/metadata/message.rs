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

use std::collections::{HashMap, HashSet};

use protobuf::reflect::Syntax;

use crate::reflection::metadata::map::MapMetadata;
use crate::reflection::metadata::simple::SimpleMetadata;

/// Protobuf Message metadata that contains information relevant to wire format de/serialization, message
/// full name, field names declared in the message and fields whose presence can be tracked
#[derive(Debug, Clone, Eq, PartialEq)]
pub struct MessageMetadata {
    // File's syntax, can either be proto2 or proto3
    pub(crate) syntax: Syntax,
    // Map from field number to the metadata associated with the field
    pub(crate) fields_metadata: HashMap<u32, FieldMetadata>,
    // Message's proto full name
    message_full_name: String,
    // Map from field name to the field number
    pub(crate) field_name_to_number: HashMap<String, u32>,
    // Set of fields declared within oneofs, plus message fields in proto3 syntax that track their
    // presence (singular message fields and `optional` fields)
    pub(crate) oneofs_and_proto3_presence_tracked_fields: HashSet<u32>,
}

/// Metadata for a message field
#[derive(Debug, Clone, Eq, PartialEq)]
pub enum FieldMetadata {
    /// Singular field
    Singular(SingularTypeMetadata),
    /// Repeated field
    Repeated(SingularTypeMetadata),
    /// Map field
    Map(Box<MapMetadata>),
}

/// Singular (non-repeated, non-map) metadata
#[derive(Debug, Clone, Eq, PartialEq)]
pub enum SingularTypeMetadata {
    /// Simple field type
    Simple(SimpleMetadata),
    /// Message field type
    Message(Box<MessageMetadata>),
}

impl MessageMetadata {
    pub(crate) fn new(
        syntax: Syntax,
        message_full_name: String,
        fields_metadata: HashMap<u32, FieldMetadata>,
        field_name_to_number: HashMap<String, u32>,
        oneofs_and_proto3_presence_tracked_fields: HashSet<u32>,
    ) -> Self {
        Self {
            syntax,
            message_full_name,
            fields_metadata,
            field_name_to_number,
            oneofs_and_proto3_presence_tracked_fields,
        }
    }

    pub(crate) fn remove_field(&mut self, field_number: &u32) -> Option<FieldMetadata> {
        self.fields_metadata.remove(field_number)
    }

    /// Get metadata for field with number `field_number`
    pub fn get_field_metadata(&self, field_number: &u32) -> Option<&FieldMetadata> {
        self.fields_metadata.get(field_number)
    }

    /// Get metadata for field with name `field_name`
    pub fn get_field_metadata_by_name(&self, field_name: &str) -> Option<&FieldMetadata> {
        self.field_name_to_number
            .get(field_name)
            .and_then(|field_number| self.fields_metadata.get(field_number))
    }

    /// Get the field number for field with name `field_name`
    pub fn get_field_number(&self, field_name: &str) -> Option<&u32> {
        self.field_name_to_number.get(field_name)
    }

    /// Returns an iterator over all the fields' metadata along with their field number
    pub fn fields(&self) -> impl Iterator<Item = (&u32, &FieldMetadata)> {
        self.fields_metadata.iter()
    }

    /// Checks whether a field with number `field_number` tracks its presence in the message.
    /// Field presence is tracked for all oneofs, singular fields of all types in proto2 syntax,
    /// singular fields with an embedded message type in proto3 syntax and fields that have the
    /// `optional` label in proto3 syntax.
    pub fn is_field_presence_tracked(&self, field_number: &u32) -> bool {
        (self.syntax == Syntax::Proto2
            && self
                .get_field_metadata(field_number)
                .is_some_and(|field_metadata| matches!(field_metadata, FieldMetadata::Singular(_))))
            || (self.oneofs_and_proto3_presence_tracked_fields.contains(field_number))
    }

    /// Get the message's full name
    pub fn get_message_full_name(&self) -> &str {
        &self.message_full_name
    }
}
